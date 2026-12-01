// Edge- and hold-detection state for one physical button.
// Lives in a header so the .ino's auto-generated prototypes can see the type.
#pragma once
#include <stdint.h>

struct Btn {
  int pin;
  bool down = false;
  bool holdFired = false;
  uint32_t downAt = 0;
};
