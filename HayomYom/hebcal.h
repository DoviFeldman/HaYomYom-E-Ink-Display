// Civil <-> Hebrew date conversion, pure integer arithmetic, no network needed.
// Direct port of tools/hebcal.py, which is validated against known Rosh Hashana
// dates and a full round-trip over 1900-2100. Month numbering is ecclesiastical:
// 1=Nissan .. 6=Elul, 7=Tishrei .. 11=Shvat, 12=Adar (or Adar I), 13=Adar II.
#pragma once
#include <stdint.h>

static const int32_t HEBREW_EPOCH = -1373427;  // RD of 1 Tishrei AM 1

// Floor division / modulo that behave correctly for negative operands.
static inline int32_t fdiv(int32_t a, int32_t b) {
  int32_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
  return q;
}
static inline int32_t fmodp(int32_t a, int32_t b) { return a - b * fdiv(a, b); }

static inline bool gregorianLeap(int32_t y) {
  return (y % 4 == 0) && (y % 100 != 0 || y % 400 == 0);
}

static inline int32_t fixedFromGregorian(int32_t y, int32_t m, int32_t d) {
  int32_t c = 0;
  if (m > 2) c = gregorianLeap(y) ? -1 : -2;
  return 365 * (y - 1) + fdiv(y - 1, 4) - fdiv(y - 1, 100) + fdiv(y - 1, 400)
       + fdiv(367 * m - 362, 12) + c + d;
}

static inline void gregorianFromFixed(int32_t rd, int32_t* gy, int32_t* gm, int32_t* gd) {
  int32_t d0 = rd - 1;
  int32_t n400 = fdiv(d0, 146097), d1 = fmodp(d0, 146097);
  int32_t n100 = fdiv(d1, 36524),  d2 = fmodp(d1, 36524);
  int32_t n4   = fdiv(d2, 1461),   d3 = fmodp(d2, 1461);
  int32_t n1   = fdiv(d3, 365);
  int32_t y = 400 * n400 + 100 * n100 + 4 * n4 + n1;
  if (n100 != 4 && n1 != 4) y += 1;
  int32_t prior = rd - fixedFromGregorian(y, 1, 1);
  int32_t corr = 0;
  if (rd >= fixedFromGregorian(y, 3, 1)) corr = gregorianLeap(y) ? 1 : 2;
  int32_t m = fdiv(12 * (prior + corr) + 373, 367);
  *gy = y; *gm = m; *gd = rd - fixedFromGregorian(y, m, 1) + 1;
}

static inline bool hebrewLeap(int32_t y)      { return fmodp(7 * y + 1, 19) < 7; }
static inline int32_t lastMonthOfHebrewYear(int32_t y) { return hebrewLeap(y) ? 13 : 12; }

static inline int32_t hebrewElapsedDays(int32_t y) {
  int64_t months = fdiv(235 * (int64_t)y - 234, 19);
  int64_t parts  = 12084 + 13753 * months;
  int64_t day    = 29 * months + parts / 25920;
  if (fmodp((int32_t)(3 * (day + 1)), 7) < 3) day += 1;
  return (int32_t)day;
}

static inline int32_t hebrewYearDelay(int32_t y) {
  int32_t last = hebrewElapsedDays(y - 1);
  int32_t present = hebrewElapsedDays(y);
  int32_t next = hebrewElapsedDays(y + 1);
  if (next - present == 356) return 2;
  if (present - last == 382) return 1;
  return 0;
}

static inline int32_t hebrewNewYear(int32_t y) {
  return HEBREW_EPOCH + hebrewElapsedDays(y) + hebrewYearDelay(y);
}
static inline int32_t daysInHebrewYear(int32_t y) {
  return hebrewNewYear(y + 1) - hebrewNewYear(y);
}
static inline bool longCheshvan(int32_t y) { return daysInHebrewYear(y) % 10 == 5; }
static inline bool shortKislev(int32_t y)  { return daysInHebrewYear(y) % 10 == 3; }

static inline int32_t daysInHebrewMonth(int32_t y, int32_t m) {
  if (m == 2 || m == 4 || m == 6 || m == 10 || m == 13) return 29;
  if (m == 12 && !hebrewLeap(y)) return 29;
  if (m == 8 && !longCheshvan(y)) return 29;
  if (m == 9 && shortKislev(y))   return 29;
  return 30;
}

static inline int32_t fixedFromHebrew(int32_t y, int32_t m, int32_t d) {
  int32_t rd = hebrewNewYear(y) + d - 1;
  if (m < 7) {
    for (int32_t mm = 7; mm <= lastMonthOfHebrewYear(y); mm++) rd += daysInHebrewMonth(y, mm);
    for (int32_t mm = 1; mm < m; mm++) rd += daysInHebrewMonth(y, mm);
  } else {
    for (int32_t mm = 7; mm < m; mm++) rd += daysInHebrewMonth(y, mm);
  }
  return rd;
}

static inline void hebrewFromFixed(int32_t rd, int32_t* hy, int32_t* hm, int32_t* hd) {
  int32_t approx = (int32_t)fdiv((int64_t)98496 * (rd - HEBREW_EPOCH), 35975351) + 1;
  int32_t y = approx - 1;
  while (hebrewNewYear(y + 1) <= rd) y++;
  int32_t m = (rd < fixedFromHebrew(y, 1, 1)) ? 7 : 1;
  while (rd > fixedFromHebrew(y, m, daysInHebrewMonth(y, m))) m++;
  *hy = y; *hm = m; *hd = rd - fixedFromHebrew(y, m, 1) + 1;
}
