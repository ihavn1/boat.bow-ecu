#pragma once

#include "battery/battery_config.h"

inline sensesp::BatteryConfig makeBowBatteryConfig() {
  return sensesp::BatteryConfig(
      "Bow Battery", "bow", 100.0f, 100.0f,
      "electrical.batteries.bow.voltage",
      "electrical.batteries.bow.current",
      "electrical.batteries.bow.capacity.nominal",
      "electrical.batteries.bow.capacity.remaining",
      "electrical.batteries.bow.capacity.stateOfCharge",
      "electrical.batteries.bow.capacity.actual", 12.0f);
}
