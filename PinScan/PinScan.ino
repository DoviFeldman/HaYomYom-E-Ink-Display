// Connectivity scan: decide, per GPIO, whether anything outside the chip is
// holding it. Apply an internal pull-up, read; apply a pull-down, read.
//   both reads agree  -> an external device is driving/pulling the line (WIRED)
//   reads follow pull -> nothing is attached (floating)
// This finds a panel's BUSY / RST / CS lines even though an SPI e-paper has no
// I2C identity and cannot be autodetected.
//
// Excluded: 1/2/4/6 (the four buttons), 0 (boot strap), 19/20 (USB),
// 26-32 (SPI flash), 33-37 (octal PSRAM), 43/44 (UART0 console).

#include <Arduino.h>

static const int kPins[] = {
  3, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 21,
  38, 39, 40, 41, 42, 45, 46, 47, 48
};
static const size_t kN = sizeof(kPins) / sizeof(kPins[0]);

static int readWith(int pin, int mode) {
  pinMode(pin, mode);
  delayMicroseconds(1200);          // let the weak internal pull settle
  int v = 0;
  for (int i = 0; i < 5; i++) { v += digitalRead(pin); delayMicroseconds(150); }
  return v >= 3 ? 1 : 0;            // majority vote
}

void setup() {
  Serial.begin(115200);
  delay(2500);
  Serial.println();
  Serial.println(F("============ GPIO CONNECTIVITY SCAN ============"));
  Serial.println(F("pin  pull-up  pull-dn  verdict"));

  int wired = 0;
  for (size_t i = 0; i < kN; i++) {
    int p = kPins[i];
    int up = readWith(p, INPUT_PULLUP);
    int dn = readWith(p, INPUT_PULLDOWN);
    const char* verdict;
    if (up == 1 && dn == 0)      verdict = "floating (nothing attached)";
    else if (up == 1 && dn == 1) { verdict = "WIRED - held HIGH externally"; wired++; }
    else if (up == 0 && dn == 0) { verdict = "WIRED - held LOW externally";  wired++; }
    else                          verdict = "unstable / oscillating";
    Serial.printf("%-4d %-8d %-8d %s\n", p, up, dn, verdict);
    pinMode(p, INPUT);             // leave it high-impedance again
  }

  Serial.printf("\n%d of %u free pins look externally connected.\n", wired, (unsigned)kN);
  Serial.println(F("A panel typically shows up as a driven BUSY line, plus"));
  Serial.println(F("pull-ups on CS/RST. All-floating suggests the panel is"));
  Serial.println(F("unpowered or physically disconnected."));
  Serial.println(F("================================================"));
}

void loop() { delay(1000); }
