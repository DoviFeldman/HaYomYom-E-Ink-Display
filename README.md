# Hayom Yom e-paper display

A fully offline daily *Hayom Yom* display for an ESP32-S3 M5Paper-class e-ink board.

## Hardware

**Elecrow CrowPanel ESP32 Display 4.2" (E)** -- SKU DIE07300S v1.0

| | |
|---|---|
| MCU | ESP32-S3-WROOM-1-N8R8, 240 MHz |
| PSRAM / flash | 8 MB / 8 MB |
| Panel | 4.2" 400x300 mono e-paper, **SSD1683** (`GxEPD2_420_GDEY042T81`) |
| USB bridge | CH340 on `/dev/cu.usbserial-110` |
| MAC | 44:1B:F6:95:5A:08 |
| Storage | microSD (TF) slot, unused so far |

## Pin map

From the board silkscreen, all confirmed by probing:

| GPIO | function |
|---|---|
| 48 | LCD_BUSY |
| 47 | LCD_RES |
| 46 | LCD_D/C |
| 45 | LCD_SPI_CS |
| 12 | LCD_SPI_CLK |
| 11 | LCD_SPI_MOSI |
| **7** | **e-paper power enable** |
| 10 / 40 / 39 / 13 | TF card CS / MOSI / CLK / MISO |
| 6 / 5 / 4 | rotary up / press / down |
| 2 | top button (silkscreened MENU) |
| 1 | bottom button (silkscreened EXIT) |

**GPIO7 is the critical one.** Without driving it HIGH the panel never releases
BUSY and every refresh dies with `Busy Timeout!`. It is not obvious from the
silkscreen's e-paper block, which lists only the six signal pins.

**Do not `pinMode()` GPIO 26-37 or 43/44.** 26-32 are the SPI flash lines,
33-37 the octal-PSRAM data lines, 43/44 the UART0 console. Driving any of them
causes a `TG1WDT_SYS_RST` reboot loop.

## Controls

| input | reading mode | date picker |
|---|---|---|
| wheel up | scroll up one page | value up |
| wheel down | scroll down one page | value down |
| top button | previous day | previous field |
| bottom button | next day | next field |
| **hold** bottom (800 ms) | open picker | set and close |
| rotary centre press | *never required* | *never required* |

The centre press is deliberately unused, as requested. On-screen guidance is a
single faint grey line along the bottom edge; each press also prints a short
confirmation ("Next day", "Scrolled down", "Date set") that fades after 2.5 s.

## When the day rolls over

There is **no RTC chip and no WiFi**, so the board cannot know the time of day
at all. Rather than fake a clock, rollover is purely elapsed-time based:

- **12 hours after power-on**, the day advances once
- **every 24 hours after that**, it advances again

Set by `FIRST_SWITCH_H` / `EVERY_SWITCH_H` in `config.h`. The counter is
`esp_timer_get_time()`, a 64-bit microsecond counter, so unlike `millis()` it
never wraps.

Saving is **immediate**: the day is written to flash the instant it changes,
whether by button, picker, or automatic advance. It is *not* deferred.

Interaction with power cycles:
- booting **never** moves the day and **never** overwrites what is saved
- the saved day always wins; the build date is only a fallback for a genuinely
  empty NVS (first flash ever), and is recorded immediately so later boots
  restore silently
- e-paper keeps its image with the power off, so when the panel already shows
  the saved day the boot repaint is skipped entirely -- plugging in does
  nothing visible at all
- a day reached by hand restarts the 12-hour cycle, so it never flips moments
  later
- automatic advances are held off while you are actively pressing

`BUILD_LOCAL_EPOCH` is still passed at compile time, but now serves only one
purpose: choosing the starting day on a **fresh flash** (when NVS has no saved
day). Nothing keeps running time after boot.

```bash
UTCOFF=$(date +%z); SIGN=${UTCOFF:0:1}; H=${UTCOFF:1:2}; M=${UTCOFF:3:2}
OFF=$((10#$H*3600 + 10#$M*60)); [ "$SIGN" = "-" ] && OFF=$((-OFF))
LOCAL_EPOCH=$(( $(date +%s) + OFF + 45 ))
arduino-cli compile -b "$FQBN" --build-property "compiler.cpp.extra_flags=-DBUILD_LOCAL_EPOCH=${LOCAL_EPOCH}ULL" HayomYom
```

To exercise rollover without waiting 12 hours, override the intervals (both
are `#ifndef`-guarded):

```
-DFIRST_SWITCH_H=0 -DEVERY_SWITCH_H=0
```

Note that the test build then rewrites NVS every couple of seconds, so erase
NVS **after** flashing the real firmware, not before:
`esptool --port <port> erase-region 0x9000 0x5000`

## How it knows the date without WiFi

The Hebrew calendar is computed on-device in pure integer arithmetic
(`hebcal.h`) -- no network, no clock server, no lookup tables. The *day* is
whatever was last saved or last chosen; see "When the day rolls over".


## Data

**Not included in this repo:** the *Hayom Yom* text itself (`hayomYomsFull.json`)
and the generated `HayomYom/HayomYomData.h`, because the text is copyrighted.
Put your own copy of the JSON in the repo root and run
`python3 tools/pack_data.py` (or `python3 tools/pack_data.py path/to/file.json`)
to generate `HayomYom/HayomYomData.h` before compiling.

The data is 385 entries, English, **zero gaps** — every Hebrew date
from Tishrei 1 to Elul 29 including both Adar I and Adar II.

Normalisations applied:
- entry 295 (`month: "Chai", day: "18 Elul"`) repaired to Elul 18 — it fills the
  only hole in the table
- `iyyar` → Iyar, `Sh'vat` → Shvat
- typographic quotes, non-breaking hyphens and ellipses folded to ASCII so the
  built-in font covers every character

**Adar in a regular year:** the source ships both Adar I (30 days) and Adar II
(29). A non-leap year has one 29-day Adar, mapped to the **Adar II** text, since
that is where Purim falls. Adar I remains reachable via the picker in a leap
year. Flip `REGULAR_ADAR_USES_ADAR_II` in `config.h` to change this.

The *Hayom Yom* text is © Kehot Publication Society; it came from your own file
and is embedded only on your own device.

## Calendar correctness

`tools/hebcal.py` is the reference implementation. It reproduces 1 Tishrei for
5760, 5775, 5780, 5784, 5785, 5786 and 5787 exactly, and round-trips every day
from 1900 to 2100 with no mismatch. `hebcal.h` was diffed against it over all
73,414 of those days and is bit-identical.

## Layout

- `HayomYom/` — firmware
- `HWProbe/` — board/panel/touch/RTC/I2C identification, plus live GPIO
  activity: this is what found the four button pins
- `PinScan/` — per-GPIO connectivity scan (pull-up vs pull-down) that found
  which pins an external device is holding
- `EPDTest/` — panel bring-up: proves the pinout, driver class and power rail
- `tools/` — `hebcal.py` reference calendar, `pack_data.py` data packer

## Verified on hardware (headless, over serial)

- boots to today and resolves the correct entry (18 Tishrei 5787)
- bottom steps forward, top steps back, across a month boundary
- wheel reports scroll position and clamps with "End of entry" / "Top of entry"
- hold the bottom button to open the picker; wheel changes the value;
  top/bottom move between day / month / year; day wraps 30 -> 1 rather than
  allowing September 31st
- picker shows the live Hebrew equivalent, and correctly shifts the Hebrew date
  by 11 days for the same civil date one year apart
- holding the bottom button applies the picked date
- NVS write and restore both confirmed by log line

- renders on the panel: today's entry drew correctly at 400x300 in the larger
  font, full refresh ~1.84 s

Layout adapts: the readable FreeSans9pt font is used whenever the entry fits a
single screen, and long entries fall back to the compact font rather than
spilling over many pages. That puts roughly 320 of 385 days on one screen.

- a day change survives an immediate power cycle: changed the day, reset within
  a second, and it came back on the new day with no repaint
- a boot with the day already on the panel performs no panel write at all

**Not verified:** how the picker and multi-page entries look on the panel.

### Fixed: day reverting on every plug-in

Originally the day was only written to flash after `COMMIT_DWELL_MS` (8 s) of
stillness. Plugging in, pressing next, and unplugging a second later therefore
saved nothing, and every boot restored the last day that had happened to sit
still -- which looked like the device "going back to the day it was made". The
dwell-commit is gone; writes happen the moment the day changes.

## Open questions

**Hebrew days begin at nightfall.** Rollover is a fixed 12-then-24-hour cycle
from power-on, so where it lands relative to nightfall depends on when the
device was last plugged in. This is the behaviour that was asked for, and it
needs no clock. Switching at true sunset would need a latitude/longitude and a
solar calculation -- doable offline if ever wanted.

**Drift.** The interval is measured by the ESP32's timer, which drifts on the
order of seconds per day -- irrelevant at day granularity.

## Not yet done

Photo display (WiFi upload and SD card) is deliberately left out, as requested.
The TF slot is wired CS 10, MOSI 40, CLK 39, MISO 13.
