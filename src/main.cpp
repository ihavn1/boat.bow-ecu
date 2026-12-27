#include <memory>
#include <ArduinoJson.h>
#include <SPIFFS.h>
#include <Preferences.h>
#include <Wire.h>
#include <INA226.h>
#include <esp_wifi.h>
#include "ecu_nvs_verify.h"
#include "ecu_combined_shutdown_persistence.h"
#include "ecu_onewire_temperature.h"
#include "ecu_shutdown_coordinator.h"
#include "ecu_shutdown_interfaces.h"
#include "esp32_shutdown_adapters.h"
#include "esp32_shutdown_monitor.h"
#include "battery/battery_helper.h"
#include "battery/sensors/ina226_sensor.h"
#include "battery/storage/nvs_storage_provider.h"
#include "sensesp_app_builder.h"
#include "sensesp/signalk/signalk_output.h"
#include "sensesp/ui/config_item.h"
#include "sensesp/ui/ui_controls.h"
#include "sensesp_onewire/onewire_temperature.h"

#include "services/BoatBowControlApp.h"
#include "bow_battery_config.h"
#include "secrets.h"

#ifndef AP_PASSWORD
#error "AP_PASSWORD not defined. Define it in src/secrets.h."
#endif

#ifndef OTA_PASSWORD
#error "OTA_PASSWORD not defined. Define it in src/secrets.h."
#endif

using namespace sensesp;

// ========================================
// Configuration Variables (persisted in SPIFFS)
// ========================================
float g_config_meters_per_pulse = 0.01f;  // Default: 1cm per pulse
String g_config_path_meters_per_pulse = "/Calibration/MetersPerPulse";

namespace {
    bool findConfigFile(const String& config_path, String& filename) {
        const String hash_path = String("/") + Base64Sha1(config_path);
        const String paths_to_check[] = {hash_path, hash_path + "\n"};

        for (const auto& path : paths_to_check) {
            if (SPIFFS.exists(path)) {
                filename = path;
                return true;
            }
        }

        if (config_path.length() < 32 && SPIFFS.exists(config_path)) {
            filename = config_path;
            return true;
        }

        return false;
    }

    void updateApPasswordIfDefault(const char* ap_password) {
        const String config_path = "/System/WiFi Settings";
        String filename;
        if (!findConfigFile(config_path, filename)) {
            return;
        }

        File file = SPIFFS.open(filename, "r");
        if (!file) {
            return;
        }

        DynamicJsonDocument doc(1024);
        auto error = deserializeJson(doc, file);
        file.close();
        if (error) {
            return;
        }

        bool updated = false;
        const String default_password = "thisisfine";

        if (doc["apSettings"].is<JsonVariant>()) {
            JsonObject ap_settings = doc["apSettings"].as<JsonObject>();
            String current = ap_settings["password"] | "";
            if (current.length() == 0 || current == default_password) {
                ap_settings["password"] = ap_password;
                updated = true;
            }
        } else if (doc["ap_mode"].is<String>()) {
            String ap_mode = doc["ap_mode"].as<String>();
            String current = doc["password"] | "";
            if ((ap_mode == "Access Point" || ap_mode == "Hotspot") &&
                (current.length() == 0 || current == default_password)) {
                doc["password"] = ap_password;
                updated = true;
            }
        }

        if (!updated) {
            return;
        }

        File out = SPIFFS.open(filename, "w");
        if (!out) {
            return;
        }
        serializeJson(doc, out);
        out.close();
    }
}

// ========================================
// Global Application Instance
// ========================================
BoatBowControlApp app;
namespace {
constexpr const char* CHAIN_NAMESPACE = "bow-chain";
constexpr const char* CHAIN_KEY = "pulse-count";
sensesp::BatteryMonitor* bow_battery_monitor = nullptr;

long loadPulseCount() {
    Preferences preferences;
    if (!preferences.begin(CHAIN_NAMESPACE, true)) {
        return 0;
    }
    long pulse_count = preferences.getLong(CHAIN_KEY, 0);
    preferences.end();
    return pulse_count;
}

bool savePulseCount(long pulse_count) {
    Preferences preferences;
    if (!preferences.begin(CHAIN_NAMESPACE, false)) {
        return false;
    }
    const bool saved = ecu_common::writeAndVerifyNvsValue(
        pulse_count, sizeof(pulse_count),
        [&preferences](long value) {
            return preferences.putLong(CHAIN_KEY, value);
        },
        [&preferences](long& value) {
            value = preferences.getLong(CHAIN_KEY, 0);
            return true;
        });
    preferences.end();
    return saved;
}

class BowChainPersistence : public ecu_common::IShutdownPersistence {
public:
    bool save() override {
        return savePulseCount(app.getStateManager().getPulseCount());
    }
};

class BowBatteryPersistence : public ecu_common::IShutdownPersistence {
public:
    bool save() override {
        return bow_battery_monitor != nullptr &&
               bow_battery_monitor->save_state();
    }
};

class BowPersistence : public ecu_common::IShutdownPersistence {
public:
    bool save() override {
        ecu_common::CombinedShutdownPersistence combined(chain_, battery_);
        return combined.save();
    }

private:
    BowChainPersistence chain_;
    BowBatteryPersistence battery_;
};
}

void setup() {
    // Initialize logging (must be first)
    SetupLogging();
    debugD("=== Boat Anchor Chain Counter and Bow Control System ===");
    debugD("Build: %s @ %s", __DATE__, __TIME__);

    // Setup SensESP with network and web UI FIRST (creates sensesp_app global)
    // This must happen before app.initialize() which calls event_loop()
    SensESPAppBuilder builder;
    updateApPasswordIfDefault(AP_PASSWORD);
    sensesp_app = builder
                      .set_wifi_access_point("bow-ecu", AP_PASSWORD)
                      ->set_hostname("bow-ecu")
                      ->enable_ota(OTA_PASSWORD)
                      ->get_app();

    // Register SensESP configuration items before application initialization
    // Meters per pulse is a calibration value persisted in SPIFFS
    ConfigItem(new NumberConfig(g_config_meters_per_pulse, g_config_path_meters_per_pulse))
        ->set_title("Meters Per Pulse")
        ->set_description("Calibration: distance in meters for each chain counter pulse")
        ->set_sort_order(200);

    // Now initialize the application hardware and services (uses sensesp_app)
    app.initialize();

    app.getStateManager().setPulseCount(loadPulseCount());
    static ecu_common::IClock* clock = new ecu_common::Esp32Clock();
    static ecu_common::IShutdownPersistence* persistence = new BowPersistence();
    static ecu_common::ISleepController* sleeper =
        new ecu_common::Esp32DeepSleepController();
    static ecu_common::ShutdownCoordinator* coordinator =
        new ecu_common::ShutdownCoordinator(*clock, *persistence, *sleeper, 0);
    static ecu_common::Esp32ShutdownMonitor* monitor =
        new ecu_common::Esp32ShutdownMonitor(PinConfig::SHUTDOWN, *coordinator);
    monitor->begin();
    
    // Load the configured value into the state manager
    app.getStateManager().setMetersPerPulse(g_config_meters_per_pulse);

    // Set up the single Bow Battery on the shared INA226 and OneWire paths.
    Wire.begin(PinConfig::I2C_SDA, PinConfig::I2C_SCL);
    static INA226 bow_battery_ina(0x40);
    static sensesp::INA226Sensor bow_battery_sensor(
        bow_battery_ina, 0.0075f, 0.250f, INA226_256_SAMPLES);
    static sensesp::NVSStorageProvider bow_battery_storage;
    static const sensesp::BatteryConfig bow_battery_config =
        makeBowBatteryConfig();
    bow_battery_monitor = setupBatterySensor(
        bow_battery_sensor, 1000, bow_battery_config, bow_battery_storage);

    static auto* bow_temperature_sensors =
        new sensesp::onewire::DallasTemperatureSensors(
            PinConfig::BATTERY_ONEWIRE);
    ecu_common::addOneWireTemperature(
        bow_temperature_sensors, 2000, "bowBatteryTemperature",
        "electrical.batteries.bow.temperature", "Bow Battery Temperature",
        310, 320, 330);

    // SensESP 3.5 starts during builder setup; start application integration
    app.startSignalK();

    debugD("Setup complete - waiting for SignalK connection");
}

void loop() {
    // Process inputs and tick the event loop
    app.processInputs();
}
