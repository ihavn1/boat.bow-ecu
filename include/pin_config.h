#pragma once

#include <cstdint>

/**
 * @file pin_config.h
 * @brief Centralized GPIO pin configuration for the anchor chain counter system
 * 
 * All hardware pin assignments are defined here as constexpr constants.
 * This makes it easy to reconfigure for different hardware setups.
 */

// GPIO Pin Configuration
struct PinConfig {
    // Sensor inputs
    static constexpr uint8_t PULSE_INPUT = 32;  ///< Pulse input from chain counter sensor
    static constexpr uint8_t DIRECTION = 26;    ///< Direction sensing (HIGH = chain out, LOW = chain in)
    static constexpr uint8_t ANCHOR_HOME = 33;  ///< Anchor home position sensor (LOW = at home)

    // Battery monitoring
    static constexpr uint8_t BATTERY_ONEWIRE = 25;  ///< Dallas temperature bus
    static constexpr uint8_t I2C_SDA = 21;          ///< INA226 I2C data
    static constexpr uint8_t I2C_SCL = 22;          ///< INA226 I2C clock
    
    // Winch outputs (active-LOW: write LOW to activate, HIGH to deactivate)
    static constexpr uint8_t WINCH_UP = 27;     ///< Winch control - UP (retrieve chain)
    static constexpr uint8_t WINCH_DOWN = 14;   ///< Winch control - DOWN (deploy chain)
    
    // Remote control inputs
    static constexpr uint8_t REMOTE_UP = 12;    ///< Physical remote UP button (active HIGH)
    static constexpr uint8_t REMOTE_DOWN = 13;  ///< Physical remote DOWN button (active HIGH)
    static constexpr uint8_t REMOTE_FUNC3 = 15; ///< Physical remote button - Bow PORT thruster (active HIGH)
    static constexpr uint8_t REMOTE_FUNC4 = 16; ///< Physical remote button - Bow STARBOARD thruster (active HIGH)
    
    // Bow propeller relays (active-LOW: write LOW to activate, HIGH to deactivate)
    static constexpr uint8_t BOW_PORT = 4;      ///< Bow propeller port (left) thruster relay
    static constexpr uint8_t BOW_STARBOARD = 5; ///< Bow propeller starboard (right) thruster relay

    // Shared power-fail shutdown input
    static constexpr uint8_t SHUTDOWN = 34;     ///< Active-low shutdown warning
    
    // Legacy aliases for backward compatibility
    static constexpr uint8_t REMOTE_OUT1 = BOW_PORT;       ///< Alias for BOW_PORT
    static constexpr uint8_t REMOTE_OUT2 = BOW_STARBOARD;  ///< Alias for BOW_STARBOARD
};
