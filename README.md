# Phosphor Fortune

A recreation of the classic xscreensaver **Phosphor** hack — the green-screen terminal from late-'90s Linux desktops — running on a cheap ESP32 board with a 2.8" display. It types out random `fortune` quotes in glowing phosphor green, letter by letter, with a blinking block cursor. Fresh characters flare bright and settle into a steady glow, and the screen fades out before each new quote.

Quotes come from plain text files on a microSD card in the classic `fortune` format, so you can drop in the original fortune-mod collection, the extra files in this repo, or your own.

## Features

- Phosphor-style typing, glow and fade on a 320×240 screen
- Reads any number of fortune files from `/fortunes` on the SD card
- Larger files come up proportionally more often, like the original `fortune`
- Trivia support: an `@pause` line holds the question on screen for 8 seconds before typing the answer
- Handles UTF-8 text, including Spanish accents (á é í ó ú ñ ü ¿ ¡)
- Retries automatically if the SD card returns a bad read

## Hardware

| Item | Details |
|---|---|
| Board | **ESP32-32E 2.8" display module** (LCDWiki/Elecrow E32R28T), ESP32-WROOM-32E, 4 MB flash |
| Display | 2.8" TFT, 240×320, **ILI9341V** driver, SPI |
| Storage | Built-in microSD slot |
| Power | USB |

Pin assignments, set in `src/main.cpp`:

| Signal | GPIO |
|---|---|
| LCD SCK / MOSI / MISO | 14 / 13 / 12 |
| LCD CS / DC | 15 / 2 |
| LCD backlight | 21 (high = on) |
| LCD reset | tied to EN |
| Touch CS (kept high, unused) | 33 |
| SD SCK / MOSI / MISO / CS | 18 / 23 / 19 / 5 |

Some ESP32-32E boards ship with an **ST7789** display instead of the ILI9341. If you have one of those, change the display library to Adafruit ST7789 (constructor and `begin` call in `src/main.cpp`).

The very similar "Cheap Yellow Display" (ESP32-2432S028R) uses the same display pins and should work, though it hasn't been tested.

### SD card

- Format it **FAT32** (FAT16 also works). exFAT is not supported, and cards over 32 GB usually come formatted exFAT.
- Use a small name-brand card: 2–16 GB from SanDisk, Samsung or Kingston. The ESP32 talks to the card in SPI mode, and some cards, especially large or off-brand ones, give corrupted reads in that mode even though they work fine in a computer. If quotes are missing or garbled, try another card first.

## Installation

### 1. Build and flash (PlatformIO)

```bash
git clone https://github.com/cskramer/phosphor-fortune.git
cd phosphor-fortune
pio run -t upload
pio device monitor        # optional: 115200 baud
```

PlatformIO installs the Adafruit GFX and Adafruit ILI9341 libraries automatically.

**Arduino IDE instead:** install the *Adafruit GFX Library* and *Adafruit ILI9341* libraries plus the ESP32 board package. Copy `src/main.cpp` into a folder named `phosphor_fortune` as `phosphor_fortune.ino`, select **ESP32 Dev Module**, and upload.

### 2. Prepare the SD card

1. Create a folder named `fortunes` at the top level of the card.
2. Copy the files from this repo's `fortunes/` folder into it.
3. Optional: add the classic fortune-mod collection (see below).
4. Eject the card safely, put it in the board, and press reset.

The serial monitor reports what it found, for example `44 fortune files, 2766695 bytes`, then logs each quote it picks.

### Classic fortune-mod files

To get the original quote collection Phosphor used, download [fortune-mod](https://github.com/shlomif/fortune-mod) as a ZIP and copy the files **with no extension** from `fortune-mod/datfiles/` into `fortunes/`. Leave out:

- the `off/` folder, which holds the offensive set that wasn't installed by default
- `CMakeLists.txt` and other build files

`.dat` index files aren't needed. The display finds quotes by their `%` separators, and ignores any `.dat` files.

### Ham radio exam questions

The official NCVEC question pools are public domain. To generate fortune files from the JSON transcriptions in [russolsen/ham_radio_question_pool](https://github.com/russolsen/ham_radio_question_pool):

```bash
git clone https://github.com/russolsen/ham_radio_question_pool.git
P=ham_radio_question_pool
python3 tools/hampool2fortune.py $P/technician-2026-2030/technician-2026-2030.json --title Technician > fortunes/ham-technician
python3 tools/hampool2fortune.py $P/general-2023-2027/general-2023-2027.json       --title General    > fortunes/ham-general
python3 tools/hampool2fortune.py $P/extra-2024-2028/extra-2024-2028.json           --title Extra      > fortunes/ham-extra
```

If the JSON file names differ, check the pool folder with `ls`. Each question shows its ID, the question and the four choices, then pauses before revealing the answer. Questions that need a diagram are skipped by default, since the screen can't show the figure. `--include-figures` keeps them anyway.

When a new pool takes effect, regenerate the files from the updated repo. Pools are announced at [ncvec.org](https://ncvec.org/).

## Fortune file format

Plain text. Quotes are separated by a line containing only `%`:

```
A lie can travel halfway around the world while the truth is putting on
its shoes.
		-- Mark Twain
%
Next quote here.
%
```

- Wrapped lines are joined back into paragraphs and re-wrapped to fit the screen, which is about 26 columns × 15 rows.
- Indented lines (starting with a space or tab) and blank lines keep their line breaks. Use them for lists, poems and answer choices.
- A line starting with `--` is shown on its own line, like an attribution.

### Trivia: question, pause, answer

Put `@pause` on its own line between the question and the answer:

```
Q: Who won the first Heisman Trophy, in 1935?
@pause
A: Jay Berwanger of the University of Chicago.
%
```

Typing stops at `@pause` for 8 seconds (`QA_PAUSE_MS`), with the cursor blinking, then the answer is typed out.

### Adding your own

Create a new file, such as `fortunes/mine`, in any text editor, with `%` lines between entries. Save it as UTF-8 or plain ASCII. File names can be anything except names ending in `.dat` or starting with `.`. Files must sit directly in `/fortunes`, not in subfolders.

## Included collections

| File | Contents |
|---|---|
| `mine` | Mark Twain and other quotes, plus assorted facts |
| `espanol` | ~250 intermediate Spanish sentences, idioms and proverbs, each with an English translation |
| `mountains` | Mountaineering history, records, disasters and trivia |
| `weather` | Weather records, phenomena, terms and oddities |
| `colorado` | Colorado history, geography and oddities |
| `movies` | Film history and behind-the-scenes trivia |
| `college-football` | ~100 college football trivia questions, using `@pause` |
| `bulldogs` | English Bulldog facts |
| `gsp` | German Shorthaired Pointer facts |
| `cb750` | Honda CB750 history and specs |
| `chevy_c` | Chevrolet C/K pickup history and specs |

The trivia and fact files were written for this project and haven't been checked line by line against sources. Corrections are welcome.

## Tuning

Constants at the top of `src/main.cpp`:

| Constant | Default | Effect |
|---|---|---|
| `TYPE_MS` | 45 | ms per typed character |
| `PAUSE_MS` | 6000 | how long a finished quote stays on screen |
| `QA_PAUSE_MS` | 8000 | trivia pause between question and answer |
| `LIVE_LEVEL` | 150 | brightness of settled text (0–255) |
| `RISE_DECAY` / `DIE_DECAY` | 5 / 6 | speed of the glow settling and fading out |

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| Backlight on, screen black or white | Wrong display driver. Check whether the board has an ILI9341 or an ST7789. |
| `Card Failed!` errors, or `(bad read, trying another)` in the monitor | The SD card doesn't cooperate in SPI mode. Try a different, smaller card. |
| `0 fortune files` | The folder must be named exactly `fortunes`, at the top of the card, and the card must be FAT32. |
| Accented letters show as `?` | The file isn't UTF-8, or uses characters the built-in font lacks. |

## Credits

- Inspired by **Phosphor** by Jamie Zawinski, part of [xscreensaver](https://www.jwz.org/xscreensaver/).
- Classic quotes from [fortune-mod](https://github.com/shlomif/fortune-mod), distributed under its own license. See that project for details.
- Amateur radio question pools by the [NCVEC Question Pool Committee](https://ncvec.org/) (public domain), via [russolsen/ham_radio_question_pool](https://github.com/russolsen/ham_radio_question_pool).
