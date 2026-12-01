// ---------------------------------------------------------------------------
// Hayom Yom daily e-paper display
// Elecrow CrowPanel ESP32 Display 4.2" (E), SKU DIE07300S v1.0
//   ESP32-S3-WROOM-1-N8R8, 400x300 SSD1683 e-paper, rotary + two buttons
//   (silkscreened MENU and EXIT; referred to here as top and bottom)
//
// Fully offline. The Hebrew date is computed on-device and all 385 daily
// entries live in flash. No WiFi, no network, no clock server.
//
// Controls
//   rotary up / down     scroll the entry a page at a time
//   top button           previous day
//   bottom button        next day
//   hold bottom (800ms)  open / close the date picker
//   in the picker        rotary changes the value, top/bottom move fields
//   the rotary's centre press is never required for anything
//
// The board may sit unplugged and has no battery-backed clock, so the day you
// settle on becomes the saved default: rest on one for COMMIT_DWELL_MS and it
// is written to NVS, on the assumption it is the true today.
// ---------------------------------------------------------------------------

#include <GxEPD2_BW.h>
#include <SPI.h>
#include <Preferences.h>
#include <string.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>

#include "config.h"
#include "input.h"
#include "hebcal.h"
#include "HayomYomData.h"

#define PANEL GxEPD2_420_GDEY042T81          // SSD1683, 400x300, confirmed
GxEPD2_BW<PANEL, PANEL::HEIGHT> display(PANEL(EPD_CS, EPD_DC, EPD_RES, EPD_BUSY));

// ------------------------------- layout -----------------------------------

static const int SCRW = 400, SCRH = 300;
static const int MARGIN   = 10;
static const int HEADER_H = 54;
static const int FOOTER_H = 20;
static const int BODY_TOP = HEADER_H + 4;
static const int BODY_H   = SCRH - FOOTER_H - BODY_TOP;

// Two body fonts. Most entries render in the larger one; long entries fall
// back to the compact built-in font so the day still fits in few pages.
enum BodyFont { FONT_NICE, FONT_COMPACT };
static const int LINEH_NICE = 20, LINEH_COMPACT = 10;

// ------------------------------- state ------------------------------------

static Preferences prefs;
enum Mode { MODE_READ, MODE_PICK };
static Mode  mode        = MODE_READ;
static int32_t curRD     = 0;
static int    scrollPage = 0;
static int    totalPages = 1;
static BodyFont bodyFont = FONT_NICE;
static int    linesPerPage = 10;

static int32_t pickY = 0, pickM = 0, pickD = 0;
static int     pickField = 0;               // 0=day 1=month 2=year

static char hintText[40] = "";
static uint32_t hintUntil = 0;
static uint32_t lastInputAt = 0;
static int  refreshCount = 0;               // force a full refresh periodically

static const int MAX_LINES = 500;
static String lines[MAX_LINES];
static int    lineCount = 0;

// --------------------------- data lookup ----------------------------------

static int dataMonthFor(int32_t hy, int32_t hm) {
  if (hm == 12 && !hebrewLeap(hy)) {
#if REGULAR_ADAR_USES_ADAR_II
    return 13;
#else
    return 12;
#endif
  }
  return hm;
}

static const char* entryFor(int32_t rd) {
  int32_t hy, hm, hd;
  hebrewFromFixed(rd, &hy, &hm, &hd);
  int dm = dataMonthFor(hy, hm);
  if (dm < 1 || dm > 13 || hd < 1 || hd > 30) return nullptr;
  uint16_t idx = HY_SLOT[dm][hd];
  return (idx == 0xFFFF) ? nullptr : HY_TEXT[idx];
}

// ---------------------------- text layout ---------------------------------

static void applyBodyFont(BodyFont f) {
  if (f == FONT_NICE) { display.setFont(&FreeSans9pt7b); display.setTextSize(1); }
  else                { display.setFont(NULL);           display.setTextSize(1); }
}

static int textW(const String& s) {
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return w;
}

// Greedy word wrap into `lines`, honouring existing paragraph breaks.
static void wrapText(const char* text, int maxWidth) {
  lineCount = 0;
  if (!text) return;
  String para;
  const char* p = text;
  while (true) {
    if (*p == '\n' || *p == '\0') {
      String word, line;
      for (size_t i = 0; i <= para.length(); i++) {
        char c = (i < para.length()) ? para[i] : ' ';
        if (c == ' ') {
          if (word.length()) {
            String probe = line.length() ? line + " " + word : word;
            if (textW(probe) > maxWidth && line.length()) {
              if (lineCount < MAX_LINES) lines[lineCount++] = line;
              line = word;
            } else line = probe;
            word = "";
          }
        } else word += c;
      }
      if (line.length() && lineCount < MAX_LINES) lines[lineCount++] = line;
      if (lineCount < MAX_LINES) lines[lineCount++] = "";
      para = "";
      if (*p == '\0') break;
    } else para += *p;
    p++;
  }
  while (lineCount > 0 && lines[lineCount - 1].length() == 0) lineCount--;
}

// Lay the entry out, preferring the readable font and only shrinking when that
// would spill onto extra pages.
static void layoutEntry(const char* txt) {
  const int w = SCRW - 2 * MARGIN;
  applyBodyFont(FONT_NICE);
  wrapText(txt, w);
  int fitNice = BODY_H / LINEH_NICE;
  if (lineCount <= fitNice) {
    bodyFont = FONT_NICE; linesPerPage = fitNice;
  } else {
    applyBodyFont(FONT_COMPACT);
    wrapText(txt, w);
    bodyFont = FONT_COMPACT; linesPerPage = BODY_H / LINEH_COMPACT;
  }
  if (linesPerPage < 1) linesPerPage = 1;
  totalPages = (lineCount + linesPerPage - 1) / linesPerPage;
  if (totalPages < 1) totalPages = 1;
  if (scrollPage >= totalPages) scrollPage = totalPages - 1;
  if (scrollPage < 0) scrollPage = 0;
}

// ------------------------------ drawing -----------------------------------

static void setHint(const char* t) {
  snprintf(hintText, sizeof(hintText), "%s", t);
  hintUntil = millis() + HINT_SHOW_MS;
}

static const char* ordinalSuffix(int32_t d) {
  if (d % 100 >= 11 && d % 100 <= 13) return "th";
  switch (d % 10) { case 1: return "st"; case 2: return "nd"; case 3: return "rd"; }
  return "th";
}
static const char* GREG_MONTH[13] = {"", "January","February","March","April","May","June",
                                     "July","August","September","October","November","December"};
static const char* GREG_MON_SHORT[13] = {"", "Jan","Feb","Mar","Apr","May","Jun",
                                         "Jul","Aug","Sep","Oct","Nov","Dec"};
static const char* WEEKDAY[7] = {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Shabbos"};

static void paintHeader() {
  int32_t hy, hm, hd, gy, gm, gd;
  hebrewFromFixed(curRD, &hy, &hm, &hd);
  gregorianFromFixed(curRD, &gy, &gm, &gd);
  int dow = (int)fmodp(curRD, 7);

  char buf[80];
  display.setTextColor(GxEPD_BLACK);

  display.setFont(&FreeSansBold12pt7b);
  snprintf(buf, sizeof(buf), "%d %s %d", (int)hd, HY_MONTH_NAME[dataMonthFor(hy, hm)], (int)hy);
  display.setCursor(MARGIN, MARGIN + 18);
  display.print(buf);

  display.setFont(&FreeSans9pt7b);
  snprintf(buf, sizeof(buf), "%s, %s %d%s %d",
           WEEKDAY[dow], GREG_MON_SHORT[gm], (int)gd, ordinalSuffix(gd), (int)gy);
  display.setCursor(MARGIN, MARGIN + 40);
  display.print(buf);

  display.drawFastHLine(MARGIN, HEADER_H - 4, SCRW - 2 * MARGIN, GxEPD_BLACK);
}

static void paintFooter() {
  const int base = SCRH - 6;
  display.setFont(NULL);
  display.setTextSize(1);
  display.setTextColor(GxEPD_BLACK);

  // Deliberately terse standing hint.
  const char* subtle = (mode == MODE_PICK)
      ? "wheel value  top/bottom field  hold bottom set"
      : "wheel scroll  top back  bottom next  hold date";
  display.setCursor(MARGIN, base - 8);
  display.print(subtle);

  if (totalPages > 1 && mode == MODE_READ) {
    char pg[16];
    snprintf(pg, sizeof(pg), "%d/%d", scrollPage + 1, totalPages);
    display.setCursor(SCRW - MARGIN - (int)strlen(pg) * 6, base - 8);
    display.print(pg);
  }

  // Louder, transient confirmation of the press just made.
  if (hintText[0] && millis() < hintUntil) {
    display.setFont(&FreeSansBold9pt7b);
    display.setCursor(MARGIN, base - 22);
    display.print(hintText);
  }
}

static void paintReading() {
  const char* txt = entryFor(curRD);
  paintHeader();
  if (!txt) {
    display.setFont(&FreeSans9pt7b);
    display.setCursor(MARGIN, BODY_TOP + 20);
    display.print("No entry for this date.");
  } else {
    layoutEntry(txt);
    applyBodyFont(bodyFont);
    const int lineH = (bodyFont == FONT_NICE) ? LINEH_NICE : LINEH_COMPACT;
    int start = scrollPage * linesPerPage;
    int y = BODY_TOP + lineH - 4;
    for (int i = start; i < start + linesPerPage && i < lineCount; i++) {
      if (lines[i].length()) { display.setCursor(MARGIN, y); display.print(lines[i]); }
      y += lineH;
    }
  }
  paintFooter();
}

static void paintPicker() {
  display.setTextColor(GxEPD_BLACK);
  display.setFont(&FreeSansBold12pt7b);
  display.setCursor(MARGIN, MARGIN + 18);
  display.print("Choose a date");
  display.drawFastHLine(MARGIN, HEADER_H - 4, SCRW - 2 * MARGIN, GxEPD_BLACK);

  const char* labels[3] = {"Day", "Month", "Year"};
  char vals[3][20];
  snprintf(vals[0], sizeof(vals[0]), "%d", (int)pickD);
  snprintf(vals[1], sizeof(vals[1]), "%s", GREG_MONTH[pickM]);
  snprintf(vals[2], sizeof(vals[2]), "%d", (int)pickY);

  int y = BODY_TOP + 6;
  for (int i = 0; i < 3; i++) {
    bool sel = (pickField == i);
    if (sel) {
      display.fillRect(MARGIN - 4, y - 2, SCRW - 2 * MARGIN + 8, 26, GxEPD_BLACK);
      display.setTextColor(GxEPD_WHITE);
    } else {
      display.setTextColor(GxEPD_BLACK);
    }
    display.setFont(&FreeSans9pt7b);
    display.setCursor(MARGIN + 2, y + 17);
    display.print(labels[i]);
    display.setCursor(MARGIN + 110, y + 17);
    display.print(vals[i]);
    y += 30;
  }

  // The Hebrew date the picked civil date maps to, live.
  int32_t rd = fixedFromGregorian(pickY, pickM, pickD);
  int32_t hy, hm, hd;
  hebrewFromFixed(rd, &hy, &hm, &hd);
  char heb[64];
  snprintf(heb, sizeof(heb), "%d %s %d", (int)hd, HY_MONTH_NAME[dataMonthFor(hy, hm)], (int)hy);
  display.setTextColor(GxEPD_BLACK);
  display.setFont(&FreeSans9pt7b);
  display.setCursor(MARGIN, y + 18);
  display.print("= ");
  display.print(heb);

  paintFooter();
}

static void serialMirror() {
#if SERIAL_MIRROR
  int32_t hy, hm, hd, gy, gm, gd;
  hebrewFromFixed(curRD, &hy, &hm, &hd);
  gregorianFromFixed(curRD, &gy, &gm, &gd);
  Serial.println(F("---------------------------------------------"));
  if (mode == MODE_PICK) {
    int32_t prd = fixedFromGregorian(pickY, pickM, pickD), py2, pm2, pd2;
    hebrewFromFixed(prd, &py2, &pm2, &pd2);
    static const char* fld[3] = {"day", "month", "year"};
    Serial.printf("PICKER  %04d-%02d-%02d  (%d %s %d)  field=%s\n",
                  (int)pickY, (int)pickM, (int)pickD,
                  (int)pd2, HY_MONTH_NAME[dataMonthFor(py2, pm2)], (int)py2, fld[pickField]);
  } else {
    Serial.printf("READING %04d-%02d-%02d  =  %d %s %d   page %d/%d  font=%s\n",
                  (int)gy, (int)gm, (int)gd, (int)hd,
                  HY_MONTH_NAME[dataMonthFor(hy, hm)], (int)hy,
                  scrollPage + 1, totalPages, bodyFont == FONT_NICE ? "nice" : "compact");
  }
  if (hintText[0]) Serial.printf("  hint: %s\n", hintText);
#endif
}

// Full-screen repaint.
static void redraw() {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    (mode == MODE_PICK) ? paintPicker() : paintReading();
  } while (display.nextPage());
  refreshCount++;
  serialMirror();
}

// Repaint just the footer strip, so clearing the transient hint does not cost
// a full-panel flash. Every 8th update is promoted to a full refresh to clear
// e-ink ghosting.
static void redrawFooterOnly() {
  if (++refreshCount % 8 == 0) { redraw(); return; }
  const int top = SCRH - FOOTER_H - 20;
  display.setPartialWindow(0, top, SCRW, SCRH - top);
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    paintFooter();
  } while (display.nextPage());
  serialMirror();
}

// --------------------------- day rollover ---------------------------------
//
// This board has no RTC and no network, so there is no wall clock to switch on.
// Instead the day advances on elapsed time since power-on: the first change
// comes FIRST_SWITCH_H hours after boot, then every EVERY_SWITCH_H hours.
// Settling on a day restarts that cycle, so a day you pick by hand is never
// yanked away moments later.
//
// esp_timer_get_time() is a 64-bit microsecond counter, so unlike millis() it
// does not wrap (millis() rolls over every ~49 days, well inside this device's
// expected uptime).

#ifndef BUILD_LOCAL_EPOCH
#define BUILD_LOCAL_EPOCH 0
#endif
static const int32_t RD_EPOCH_1970 = 719163;   // fixedFromGregorian(1970,1,1)

static int64_t nextSwitchUs = 0;

static void scheduleSwitchIn(int hours) {
  nextSwitchUs = esp_timer_get_time() + (int64_t)hours * 3600LL * 1000000LL;
#if SERIAL_MIRROR
  Serial.printf("  [rollover] next day change in %d hours\n", hours);
#endif
}

// Date the firmware was flashed, used only to pick the starting day on a fresh
// flash. Nothing keeps running time after that.
static int32_t buildDateRD() {
  if (BUILD_LOCAL_EPOCH == 0) return 0;
  return (int32_t)((int64_t)BUILD_LOCAL_EPOCH / 86400) + RD_EPOCH_1970;
}

// --------------------------- persistence ----------------------------------

// Write the current day (and scroll position) to flash IMMEDIATELY.
// This used to happen only after 8 seconds of stillness, which meant that
// plugging in, pressing next, and unplugging a second later never saved
// anything -- every boot came back to the last day that had sat still.
static void persistView() {
  prefs.begin("hayomyom", false);
  prefs.putInt("rd", (int32_t)curRD);
  prefs.putInt("page", (int32_t)scrollPage);
  prefs.end();
#if SERIAL_MIRROR
  int32_t gy, gm, gd; gregorianFromFixed(curRD, &gy, &gm, &gd);
  Serial.printf("  [nvs] saved %04d-%02d-%02d (immediately)\n", (int)gy, (int)gm, (int)gd);
#endif
}

static int32_t loadDefault() {
  prefs.begin("hayomyom", true);
  int32_t rd = prefs.getInt("rd", 0);
  prefs.end();
#if SERIAL_MIRROR
  if (rd) {
    int32_t gy, gm, gd; gregorianFromFixed(rd, &gy, &gm, &gd);
    Serial.printf("restored saved day %04d-%02d-%02d from NVS\n", (int)gy, (int)gm, (int)gd);
  } else Serial.println(F("no saved day in NVS -- using build date"));
#endif
  return rd;
}

// ------------------------------- input ------------------------------------

static Btn bUp{PIN_WHEEL_UP}, bDown{PIN_WHEEL_DOWN},
           bTop{PIN_BTN_TOP}, bBottom{PIN_BTN_BOTTOM};

static bool rawDown(const Btn& b) {
  return b.pin >= 0 && digitalRead(b.pin) == LOW;
}

// -------------------------- actions ---------------------------------------

static void goToRD(int32_t rd, const char* why) {
  curRD = rd; scrollPage = 0;
  lastInputAt = millis();
  setHint(why);
  persistView();                       // save now, not in 8 seconds
  scheduleSwitchIn(FIRST_SWITCH_H);    // hand-picked: restart the cycle
  redraw();
}

static void scrollBy(int delta) {
  int np = scrollPage + delta;
  if (np < 0) np = 0;
  if (np > totalPages - 1) np = totalPages - 1;
  lastInputAt = millis();
  if (np == scrollPage) {                  // already at an end; text unchanged
    setHint(delta > 0 ? "End of entry" : "Top of entry");
    redrawFooterOnly();
    return;
  }
  scrollPage = np;
  setHint(delta > 0 ? "Scrolled down" : "Scrolled up");
  persistView();
  redraw();
}

static void enterPicker() {
  mode = MODE_PICK;
  gregorianFromFixed(curRD, &pickY, &pickM, &pickD);
  pickField = 0;
  setHint("Choose a date");
  lastInputAt = millis();
  redraw();
}

static void leavePicker() {
  mode = MODE_READ;
  goToRD(fixedFromGregorian(pickY, pickM, pickD), "Date set");
}

static int daysInGregorianMonth(int32_t y, int32_t m) {
  static const int d[13] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
  return (m == 2 && gregorianLeap(y)) ? 29 : d[m];
}

static void pickAdjust(int delta) {
  if (pickField == 0) {
    int dim = daysInGregorianMonth(pickY, pickM);
    pickD += delta;
    if (pickD < 1) pickD = dim;
    if (pickD > dim) pickD = 1;
  } else if (pickField == 1) {
    pickM += delta;
    if (pickM < 1) pickM = 12;
    if (pickM > 12) pickM = 1;
    int dim = daysInGregorianMonth(pickY, pickM);
    if (pickD > dim) pickD = dim;
  } else {
    pickY += delta;
    if (pickY < 1900) pickY = 1900;
    if (pickY > 2100) pickY = 2100;
    int dim = daysInGregorianMonth(pickY, pickM);
    if (pickD > dim) pickD = dim;
  }
  lastInputAt = millis();
  redraw();
}

// -------------------------------- setup -----------------------------------

void setup() {
  Serial.begin(115200);
  delay(1500);

  // The panel rail must come up before anything touches BUSY.
  pinMode(EPD_PWR, OUTPUT);
  digitalWrite(EPD_PWR, HIGH);
  delay(200);

  display.init(115200, true, 2, false);
  SPI.end();
  SPI.begin(EPD_CLK, -1, EPD_MOSI, EPD_CS);
  display.setRotation(0);

  int pins[] = {PIN_WHEEL_UP, PIN_WHEEL_DOWN, PIN_BTN_TOP, PIN_BTN_BOTTOM};
  for (int p : pins) if (p >= 0) pinMode(p, INPUT_PULLUP);

#if SERIAL_MIRROR
  Serial.println();
  Serial.println(F("===== Hayom Yom display ====="));
  Serial.printf("panel %dx%d  buttons up=%d down=%d top=%d bottom=%d\n",
                display.width(), display.height(),
                PIN_WHEEL_UP, PIN_WHEEL_DOWN, PIN_BTN_TOP, PIN_BTN_BOTTOM);
#endif

  // Restore exactly what was showing. The saved day always wins -- booting must
  // never move the day or overwrite it. The build date is only a fallback for a
  // genuinely empty NVS (first flash ever).
  int32_t rd = loadDefault();
  prefs.begin("hayomyom", true);
  int32_t storedPage = prefs.getInt("page", 0);
  prefs.end();

  const bool haveSaved = (rd != 0);
  if (!haveSaved) rd = (buildDateRD() != 0) ? buildDateRD() : fixedFromGregorian(2026, 10, 5);
  curRD = rd;
  scrollPage = haveSaved ? storedPage : 0;

  lastInputAt = millis();
  scheduleSwitchIn(FIRST_SWITCH_H);   // start the countdown from power-on

  if (haveSaved) {
    // E-paper keeps its image with the power off, so the correct day is already
    // on the glass. Repainting would only make it flash for no reason. Lay the
    // text out anyway so scrolling knows the page count.
    const char* t = entryFor(curRD);
    if (t) layoutEntry(t);
#if SERIAL_MIRROR
    Serial.println(F("panel already shows this day -- not repainting"));
#endif
    serialMirror();
  } else {
    // Nothing saved yet (first flash). Draw it, then record it so every later
    // boot restores silently instead of re-deriving and flashing again.
    redraw();
    persistView();
  }
}

// --------------------------------- loop -----------------------------------

void loop() {
  uint32_t now = millis();
  Btn* all[4] = {&bUp, &bDown, &bTop, &bBottom};

  for (Btn* b : all) {
    bool d = rawDown(*b);
    if (d && !b->down) { b->down = true; b->downAt = now; b->holdFired = false; }
    else if (!d && b->down) {
      b->down = false;
      if (!b->holdFired) {
        if (b == &bUp)   { (mode == MODE_READ) ? scrollBy(-1) : pickAdjust(+1); }
        if (b == &bDown) { (mode == MODE_READ) ? scrollBy(+1) : pickAdjust(-1); }
        if (b == &bTop) {
          if (mode == MODE_READ) goToRD(curRD - 1, "Previous day");
          else { pickField = (pickField + 2) % 3; lastInputAt = now; redraw(); }
        }
        if (b == &bBottom) {
          if (mode == MODE_READ) goToRD(curRD + 1, "Next day");
          else { pickField = (pickField + 1) % 3; lastInputAt = now; redraw(); }
        }
      }
    }
    // Holding the bottom button toggles the picker, so the rotary press is never needed.
    if (b == &bBottom && b->down && !b->holdFired && (now - b->downAt) >= HOLD_MS) {
      b->holdFired = true;
      (mode == MODE_READ) ? enterPicker() : leavePicker();
    }
  }

  // Advance the day on elapsed time. Held off while you are actively pressing,
  // so it never interrupts you mid-browse.
  if (mode == MODE_READ && esp_timer_get_time() >= nextSwitchUs
      && (now - lastInputAt) >= 3000) {
    curRD += 1; scrollPage = 0;
    setHint("New day");
    persistView();
    scheduleSwitchIn(EVERY_SWITCH_H);
    redraw();
  }

  // Clear the transient confirmation once it expires.
  if (hintText[0] && now >= hintUntil) {
    hintText[0] = '\0';
    redrawFooterOnly();
  }

  delay(15);
}
