// ---------------------------------------------------------------------------
// Elecrow CrowPanel ESP32 Display 4.2" (E)  --  SKU DIE07300S v1.0
// ESP32-S3-WROOM-1-N8R8, 400x300 SPI e-paper, TF slot, rotary + 2 buttons.
// The two side buttons are silkscreened MENU and EXIT; we call them top and
// bottom, which is how they are physically arranged and how the UI names them.
// Pin assignments are from the board silkscreen and confirmed by probing.
// ---------------------------------------------------------------------------
#pragma once

// E-paper panel
#define EPD_BUSY   48
#define EPD_RES    47
#define EPD_DC     46
#define EPD_CS     45
#define EPD_CLK    12
#define EPD_MOSI   11
#define EPD_PWR     7   // power rail for the panel; without it BUSY never clears

// TF / microSD (unused for now -- reserved for the photo feature)
#define SD_CS      10
#define SD_MOSI    40
#define SD_CLK     39
#define SD_MISO    13

// Controls. The rotary's centre press (GPIO5) is deliberately never required.
#define PIN_WHEEL_UP     6   // rotary up     -> scroll up   / value up
#define PIN_WHEEL_DOWN   4   // rotary down   -> scroll down / value down
#define PIN_WHEEL_PRESS  5   // rotary centre -> intentionally unused
#define PIN_BTN_TOP      2   // top button    -> previous day
#define PIN_BTN_BOTTOM   1   // bottom button -> next day; hold -> date picker

// Timings
#define HOLD_MS          800   // hold the bottom button to open/close the picker
#define COMMIT_DWELL_MS 8000   // rest this long on a day and it becomes default
#define HINT_SHOW_MS    2500   // how long a press confirmation stays up

// Day rollover is purely elapsed-time based -- there is no clock on this board.
// From power-on (or from whenever you settle on a day), the first switch comes
// after FIRST_SWITCH_H hours, and every EVERY_SWITCH_H hours after that.
#ifndef FIRST_SWITCH_H
#define FIRST_SWITCH_H  12
#endif
#ifndef EVERY_SWITCH_H
#define EVERY_SWITCH_H  24
#endif

#define SERIAL_MIRROR 1        // mirror each view to USB serial

// In a regular year there is one Adar. The source ships Adar I and Adar II;
// a regular Adar uses the Adar II text, because that is where Purim falls.
#define REGULAR_ADAR_USES_ADAR_II 1
