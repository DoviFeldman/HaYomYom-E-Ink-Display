// Hardware probe: identify the board, panel, touch, RTC and physical controls.
// Prints a report over UART, then continuously reports any input activity.

#include <M5Unified.h>
#include <Wire.h>

static const char* boardName(m5::board_t b) {
  switch (b) {
    case m5::board_t::board_M5PaperS3:   return "M5PaperS3";
    case m5::board_t::board_M5Paper:     return "M5Paper (original, ESP32)";
    case m5::board_t::board_M5PaperDIY:  return "M5PaperDIY";
    case m5::board_t::board_M5PaperMono: return "M5PaperMono";
    case m5::board_t::board_M5PaperColor:return "M5PaperColor";
    case m5::board_t::board_unknown:     return "UNKNOWN";
    default:                             return "other M5 board";
  }
}

// GPIOs plausibly wired to physical buttons / a scroll wheel on an S3 e-paper board.
// NOTE: GPIO 26-32 are the SPI flash lines and 33-37 the octal-PSRAM data lines
// on this module -- driving them resets the chip. 43/44 are the UART0 console.
// All of those are excluded.
static const int kCandidates[] = {
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
  19, 20, 21, 38, 39, 40, 41, 42, 45, 46, 47, 48
};
static const size_t kNumCandidates = sizeof(kCandidates)/sizeof(kCandidates[0]);
static int lastState[kNumCandidates];
static bool usable[kNumCandidates];

void setup() {
  auto cfg = M5.config();
  cfg.internal_spk = false;
  M5.begin(cfg);

  Serial.begin(115200);
  delay(2500);   // let the USB-serial bridge settle so we don't lose the header

  Serial.println();
  Serial.println("================ HARDWARE PROBE ================");
  Serial.printf("detected board   : %s (id=%d)\n",
                boardName(M5.getBoard()), (int)M5.getBoard());
  Serial.printf("display          : %d x %d, colour depth %d\n",
                M5.Display.width(), M5.Display.height(), M5.Display.getColorDepth());
  Serial.printf("is e-paper (epd) : %s\n", M5.Display.isEPD() ? "yes" : "no");
  Serial.printf("touch present    : %s\n", M5.Display.touch() ? "YES" : "no");
  Serial.printf("RTC present      : %s\n", M5.Rtc.isEnabled() ? "YES" : "no");
  Serial.printf("PSRAM            : %u bytes\n", (unsigned)ESP.getPsramSize());
  Serial.printf("flash            : %u bytes\n", (unsigned)ESP.getFlashChipSize());
  Serial.printf("battery level    : %d %%\n", M5.Power.getBatteryLevel());

  if (M5.Rtc.isEnabled()) {
    auto t = M5.Rtc.getDateTime();
    Serial.printf("RTC datetime     : %04d-%02d-%02d %02d:%02d:%02d\n",
                  t.date.year, t.date.month, t.date.date,
                  t.time.hours, t.time.minutes, t.time.seconds);
  }

  Serial.println("--- I2C scan (internal bus) ---");
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) Serial.printf("  device at 0x%02X\n", addr);
  }

  Serial.println("--- probing GPIOs for buttons ---");
  for (size_t i = 0; i < kNumCandidates; i++) {
    int p = kCandidates[i];
    usable[i] = true;
    pinMode(p, INPUT_PULLUP);
    delayMicroseconds(200);
    lastState[i] = digitalRead(p);
  }
  Serial.print("idle-LOW pins (already pulled down, likely not buttons):");
  for (size_t i = 0; i < kNumCandidates; i++)
    if (lastState[i] == LOW) Serial.printf(" %d", kCandidates[i]);
  Serial.println();

  Serial.println();
  Serial.println(">>> Now press each control one at a time.");
  Serial.println(">>> Try: wheel up, wheel down, wheel press, and every other button.");
  Serial.println(">>> Each press should print a line naming the GPIO.");
  Serial.println("===============================================");
}

void loop() {
  M5.update();

  if (M5.BtnA.wasPressed()) Serial.println("[M5Unified] BtnA pressed");
  if (M5.BtnB.wasPressed()) Serial.println("[M5Unified] BtnB pressed");
  if (M5.BtnC.wasPressed()) Serial.println("[M5Unified] BtnC pressed");
  if (M5.BtnPWR.wasPressed()) Serial.println("[M5Unified] BtnPWR pressed");

  if (M5.Display.touch()) {
    auto count = M5.Touch.getCount();
    for (size_t i = 0; i < count; i++) {
      auto d = M5.Touch.getDetail(i);
      if (d.wasPressed()) Serial.printf("[touch] pressed at x=%d y=%d\n", d.x, d.y);
    }
  }

  for (size_t i = 0; i < kNumCandidates; i++) {
    if (!usable[i]) continue;
    int now = digitalRead(kCandidates[i]);
    if (now != lastState[i]) {
      Serial.printf("[gpio] GPIO%-2d -> %s\n", kCandidates[i], now ? "HIGH (released)" : "LOW  (pressed)");
      lastState[i] = now;
    }
  }
  delay(15);
}
