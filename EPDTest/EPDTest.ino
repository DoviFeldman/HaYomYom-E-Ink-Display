// Panel bring-up for the Elecrow CrowPanel ESP32 4.2" e-paper (DIE07300S v1.0).
// Pinout from the board silkscreen:
//   IO48 BUSY, IO47 RES, IO46 D/C, IO45 CS, IO12 CLK, IO11 MOSI
// 4.2" panels are 400x300. Two controllers are common in this size, so this
// sketch reports which driver class was compiled in; if the screen stays blank
// we switch to the other.

#include <GxEPD2_BW.h>
#include <SPI.h>

#define EPD_BUSY 48
#define EPD_RES  47
#define EPD_DC   46
#define EPD_CS   45
#define EPD_CLK  12
#define EPD_MOSI 11
#define EPD_PWR   7      // e-paper power enable (silkscreen IO7)

#ifndef DRIVER_CHOICE
#define DRIVER_CHOICE 1
#endif

#if DRIVER_CHOICE == 1
  #define PANEL GxEPD2_420_GDEY042T81      // SSD1683, 400x300
  static const char* kDriverName = "GxEPD2_420_GDEY042T81 (SSD1683)";
#else
  #define PANEL GxEPD2_420                 // UC8176 / IL0398, 400x300
  static const char* kDriverName = "GxEPD2_420 (UC8176 / GDEW042T2)";
#endif

GxEPD2_BW<PANEL, PANEL::HEIGHT> display(PANEL(EPD_CS, EPD_DC, EPD_RES, EPD_BUSY));

void setup() {
  Serial.begin(115200);
  delay(2500);
  Serial.println();
  Serial.println(F("===== e-paper bring-up ====="));
  Serial.printf("driver: %s\n", kDriverName);

  pinMode(EPD_BUSY, INPUT);
  Serial.printf("BUSY with no power enable: %d\n", digitalRead(EPD_BUSY));

  // CrowPanel gates the e-paper rail behind a GPIO (IO7 on the silkscreen).
  // Without it the panel never releases BUSY and every refresh times out.
  pinMode(EPD_PWR, OUTPUT);
  digitalWrite(EPD_PWR, HIGH);
  delay(200);
  Serial.printf("BUSY after enabling IO%d: %d  (0 = idle/ready)\n",
                EPD_PWR, digitalRead(EPD_BUSY));

  display.init(115200, true, 2, false);
  SPI.end();
  SPI.begin(EPD_CLK, -1, EPD_MOSI, EPD_CS);   // this board's SPI pins

  Serial.printf("panel geometry: %d x %d\n", display.width(), display.height());
  Serial.println(F("drawing test pattern..."));
  uint32_t t0 = millis();

  display.setRotation(0);
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.drawRect(0, 0, display.width(), display.height(), GxEPD_BLACK);
    display.drawRect(3, 3, display.width() - 6, display.height() - 6, GxEPD_BLACK);

    display.setTextColor(GxEPD_BLACK);
    display.setTextSize(3);
    display.setCursor(24, 40);
    display.print("PANEL OK");

    display.setTextSize(2);
    display.setCursor(24, 90);
    display.print("Hayom Yom display");
    display.setCursor(24, 118);
    display.printf("%d x %d", display.width(), display.height());

    display.setTextSize(1);
    display.setCursor(24, 160);
    display.print("If you can read this, the pinout and");
    display.setCursor(24, 174);
    display.print("driver are both correct.");

    // Corner markers, to confirm the full area addresses correctly
    display.fillRect(0, 0, 18, 18, GxEPD_BLACK);
    display.fillRect(display.width() - 18, 0, 18, 18, GxEPD_BLACK);
    display.fillRect(0, display.height() - 18, 18, 18, GxEPD_BLACK);
    display.fillRect(display.width() - 18, display.height() - 18, 18, 18, GxEPD_BLACK);

    // A greyscale-ish ramp of dither bars, to judge contrast
    for (int i = 0; i < 8; i++)
      for (int y = 210; y < 250; y++)
        for (int x = 24 + i * 44; x < 24 + i * 44 + 40; x++)
          if (((x + y) % (i + 2)) == 0) display.drawPixel(x, y, GxEPD_BLACK);
  } while (display.nextPage());

  Serial.printf("refresh took %lu ms\n", (unsigned long)(millis() - t0));
  Serial.printf("BUSY after refresh: %d\n", digitalRead(EPD_BUSY));
  Serial.println(F("done -- look at the screen"));
  display.hibernate();
}

void loop() { delay(1000); }
