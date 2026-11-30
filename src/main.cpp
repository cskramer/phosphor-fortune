#include <Arduino.h>
// Phosphor-style fortune display for ESP32 "Cheap Yellow Display" (2.8", 320x240)
// SD card layout: /fortunes/<any files> - classic fortune format,
// entries separated by a line containing only %
// Files may be UTF-8; Spanish accents are converted for the built-in font.
// Trivia: a line containing only @pause inside an entry stops typing for
// QA_PAUSE_MS (question first, then the answer after the pause).
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <SPI.h>
#include <SD.h>
#include <vector>

SPIClass lcdSPI(HSPI);
SPIClass sdSPI(VSPI);

// ---- Pins (standard CYD) ----
#define SD_CS   5
#define SD_SCK  18
#define SD_MISO 19
#define SD_MOSI 23
#define TFT_BL_PIN 21
#define LCD_SCK  14
#define LCD_MISO 12
#define LCD_MOSI 13
#define LCD_CS   15
#define LCD_DC   2
#define TOUCH_CS 33

// Same display setup as the working ESP32-32E weather station
Adafruit_ILI9341 tft(&lcdSPI, LCD_DC, LCD_CS, -1);

// ---- Grid: GLCD font at size 2 = 12x16 cells ----
const int CW = 12, CH = 16;
const int COLS = 320 / CW;   // 26
const int ROWS = 240 / CH;   // 15

const uint8_t LIVE_LEVEL = 150;   // steady glow
const uint8_t NEW_LEVEL  = 255;   // fresh "hot" phosphor
const uint8_t RISE_DECAY = 5;     // hot -> steady per tick
const uint8_t DIE_DECAY  = 6;     // fade-out per tick
const uint32_t TICK_MS   = 20;
const uint32_t TYPE_MS   = 45;    // typing speed
const uint32_t PAUSE_MS  = 6000;  // pause after each fortune
const uint32_t QA_PAUSE_MS = 8000; // pause between trivia question and answer
const char PAUSE_CH = '\x01';      // internal marker for @pause

struct Cell { char c; uint8_t v; bool dying; bool dirty; };
Cell grid[ROWS][COLS];
int cx = 0, cy = 0;

struct FFile { String path; size_t size; };
std::vector<FFile> files;
size_t totalBytes = 0;

String pending;          // text waiting to be typed
size_t pendPos = 0;
uint32_t lastTick = 0, lastType = 0, pauseUntil = 0;
bool cursorOn = true; uint32_t lastBlink = 0;
bool needClear = false;   // fade the screen and restart at the top
uint32_t typePauseUntil = 0;  // trivia: hold typing until this time

// ---------- Colour ----------
uint16_t phosphor(uint8_t v) {
  // green ramp; the hottest values bloom toward white like a real P1 tube
  uint8_t g = v;
  uint8_t rb = v > 200 ? (v - 200) * 4 : 0;
  return tft.color565(rb, g, rb);
}

// ---------- Grid ops ----------
void markAllDirty() {
  for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) grid[r][c].dirty = true;
}

void scrollUp() {
  for (int r = 0; r < ROWS - 1; r++)
    for (int c = 0; c < COLS; c++) grid[r][c] = grid[r + 1][c];
  for (int c = 0; c < COLS; c++) grid[ROWS - 1][c] = {' ', 0, false, true};
  markAllDirty();
}

void newline() {
  cx = 0;
  if (++cy >= ROWS) { scrollUp(); cy = ROWS - 1; }
}

void putChar(char ch) {
  if (ch == '\n') { newline(); return; }
  if (cx >= COLS) newline();
  Cell &cell = grid[cy][cx];
  if (ch == ' ') {                       // spaces let old glyph fade instead of vanishing
    if (cell.c != ' ') { cell.dying = true; }
  } else {
    cell = {ch, NEW_LEVEL, false, true};
  }
  cx++;
}

void drawCell(int r, int c) {
  Cell &cell = grid[r][c];
  int x = c * CW, y = r * CH;
  bool isCursor = (r == cy && c == cx && cursorOn);
  if (isCursor) { tft.fillRect(x, y, CW, CH, phosphor(LIVE_LEVEL)); return; }
  if (cell.c == ' ' || cell.v == 0) { tft.fillRect(x, y, CW, CH, ILI9341_BLACK); return; }
  tft.drawChar(x, y, (uint8_t)cell.c, phosphor(cell.v), ILI9341_BLACK, 2);
}

void tickPhosphor() {
  for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
    Cell &cell = grid[r][c];
    if (cell.dying) {
      cell.v = cell.v > DIE_DECAY ? cell.v - DIE_DECAY : 0;
      if (cell.v == 0) { cell.c = ' '; cell.dying = false; }
      cell.dirty = true;
    } else if (cell.c != ' ' && cell.v > LIVE_LEVEL) {
      cell.v = max<int>(LIVE_LEVEL, cell.v - RISE_DECAY);
      cell.dirty = true;
    }
    if (cell.dirty) { drawCell(r, c); cell.dirty = false; }
  }
}

// ---------- Text conversion: UTF-8 -> CP437 (the built-in font's character set) ----------
String toCP437(const String &s) {
  String o; o.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (c < 0x80) { o += (char)c; continue; }
    if ((c & 0xE0) == 0xC0 && i + 1 < s.length()) {
      uint16_t u = ((c & 0x1F) << 6) | (s[++i] & 0x3F);
      char m = '?';
      switch (u) {
        case 0xE1: m = 0xA0; break;  case 0xE9: m = 0x82; break;  // á é
        case 0xED: m = 0xA1; break;  case 0xF3: m = 0xA2; break;  // í ó
        case 0xFA: m = 0xA3; break;  case 0xF1: m = 0xA4; break;  // ú ñ
        case 0xD1: m = 0xA5; break;  case 0xFC: m = 0x81; break;  // Ñ ü
        case 0xC9: m = 0x90; break;  case 0xBF: m = 0xA8; break;  // É ¿
        case 0xA1: m = 0xAD; break;                               // ¡
        case 0xC1: m = 'A'; break;   case 0xCD: m = 'I'; break;   // Á Í (not in font)
        case 0xD3: m = 'O'; break;   case 0xDA: m = 'U'; break;   // Ó Ú
      }
      o += m; continue;
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < s.length()) {               // curly quotes, dashes
      uint16_t u = ((c & 0x0F) << 12) | ((s[i+1] & 0x3F) << 6) | (s[i+2] & 0x3F);
      i += 2;
      o += (u == 0x2018 || u == 0x2019) ? '\'' : (u == 0x201C || u == 0x201D) ? '"' : '-';
      continue;
    }
    o += '?';
  }
  return o;
}

// ---------- Fortune loading ----------
void scanFortunes() {
  File dir = SD.open("/fortunes");
  if (!dir) return;
  File f;
  while ((f = dir.openNextFile())) {
    String name = f.name();
    int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    if (!f.isDirectory() && f.size() > 0 && !name.endsWith(".dat") && !name.startsWith(".")) {
      files.push_back({String("/fortunes/") + name, (size_t)f.size()});
      totalBytes += f.size();
    }
    f.close();
  }
}

// Read a block of the file into memory and parse it there. This never loops on the
// SD card, so a failed read can't hang the display.
const size_t BLOCK = 4096;
static char block[BLOCK + 1];

size_t readBlock(File &f, size_t pos) {
  if (!f.seek(pos)) return 0;
  int n = f.read((uint8_t *)block, BLOCK);
  if (n < 0) n = 0;
  block[n] = 0;
  return n;
}

String pickOnce(bool &ok) {
  ok = false;
  if (files.empty()) { ok = true; return "No fortunes found.\nPut files in /fortunes on the SD card.\n"; }
  size_t r = esp_random() % totalBytes;
  int i = 0;
  while (r >= files[i].size) { r -= files[i].size; i++; }

  File f = SD.open(files[i].path);
  Serial.printf("Fortune from %s @ %u\n", files[i].path.c_str(), (unsigned)r);
  if (!f) return "SD read failed: " + files[i].path + "\n";

  size_t n = readBlock(f, r);
  size_t p = 0;
  if (r > 0) {                               // skip ahead to the start of the next entry
    char *sep = strstr(block, "\n%\n");
    if (!sep) sep = strstr(block, "\n%\r\n");
    if (sep) p = (sep - block) + (sep[2] == '\r' ? 4 : 3);
    else n = 0;                              // landed in the last (or a huge) entry
  }
  if (n == 0 || p >= n) { n = readBlock(f, 0); p = 0; }   // start of file instead
  f.close();
  if (n == 0) return "SD read failed: " + files[i].path + "\n";

  // Reflow: join wrapped lines into paragraphs, keep indented lines and blanks
  String out;
  bool first = true;
  while (p < n) {
    size_t e = p;
    while (e < n && block[e] != '\n') e++;
    char saved = block[e]; block[e] = 0;
    String line(block + p);
    block[e] = saved;
    p = e + 1;
    if (line.endsWith("\r")) line.remove(line.length() - 1);
    line.replace("\t", "    ");
    line = toCP437(line);
    if (line == "%") break;
    { String t = line; t.trim();
      if (t == "@pause") { out += "\n"; out += PAUSE_CH; out += "\n"; first = true; continue; } }
    bool keepBreak = line.length() == 0 || line[0] == ' ';
    if (!first) out += keepBreak ? "\n" : " ";
    if (keepBreak) line.trim();
    if (line.startsWith("--")) out += "\n  ";  // attribution / translation on its own line
    out += line;
    first = false;
    if (out.length() > 1200) break;
  }
  out.trim();
  // Reject text that came back corrupted from the card
  size_t bad = 0;
  for (size_t k = 0; k < out.length(); k++) {
    uint8_t b = out[k];
    if ((b < 32 && b != '\n' && b != PAUSE_CH) || b == '?' || b == 0x7F) bad++;
  }
  ok = out.length() > 0 && bad * 10 < out.length();
  return out;
}

// Try a few times so a bad read just means a different quote, not an error on screen
String pickFortune() {
  bool ok;
  String s;
  for (int tries = 0; tries < 6; tries++) {
    s = pickOnce(ok);
    if (ok) return s;
    Serial.println("  (bad read, trying another)");
    delay(20);
  }
  return s;
}

// Word-wrap aware: start a new line if the next word won't fit
void typeNext() {
  char ch = pending[pendPos];
  if (ch == PAUSE_CH) { typePauseUntil = millis() + QA_PAUSE_MS; pendPos++; return; }
  if (ch != ' ' && ch != '\n' && cx > 0 && (pendPos == 0 || pending[pendPos - 1] == ' ')) {
    int len = 0;
    while (pendPos + len < pending.length() && pending[pendPos + len] != ' ' && pending[pendPos + len] != '\n' && pending[pendPos + len] != PAUSE_CH) len++;
    if (len <= COLS && cx + len > COLS) newline();
  }
  if (ch == ' ' && cx == 0) { pendPos++; return; }  // no leading spaces after a wrap
  putChar(ch);
  pendPos++;
}

// ---------- Setup / loop ----------
void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL_PIN, OUTPUT); digitalWrite(TFT_BL_PIN, HIGH);
  pinMode(TOUCH_CS, OUTPUT); digitalWrite(TOUCH_CS, HIGH);   // keep touch chip off the bus
  lcdSPI.begin(LCD_SCK, LCD_MISO, LCD_MOSI, LCD_CS);
  tft.begin(20000000);
  tft.cp437(true);
  tft.setRotation(1);
  tft.fillScreen(ILI9341_BLACK);

  for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) grid[r][c] = {' ', 0, false, false};

  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (SD.begin(SD_CS, sdSPI, 20000000) && SD.cardType() != CARD_NONE) scanFortunes();
  Serial.printf("%d fortune files, %u bytes\n", (int)files.size(), (unsigned)totalBytes);
}

void loop() {
  uint32_t now = millis();

  if (now - lastBlink > 500) {               // blinking block cursor
    cursorOn = !cursorOn; lastBlink = now;
    if (cy < ROWS && cx < COLS) grid[cy][cx].dirty = true;
  }

  if (pendPos >= pending.length() && now > pauseUntil) {
    if (pending.length()) {                  // finished typing: hold it on screen
      pauseUntil = now + PAUSE_MS; pending = ""; pendPos = 0; needClear = true;
    } else if (needClear) {                  // let everything fade out, cursor home
      for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++)
        if (grid[r][c].c != ' ') grid[r][c].dying = true;
      if (cx < COLS) grid[cy][cx].dirty = true;
      cx = 0; cy = 0; needClear = false;
      pauseUntil = now + 1000;
    } else {
      pending = pickFortune(); pendPos = 0;
    }
  }

  if (pendPos < pending.length() && now - lastType > TYPE_MS && (int32_t)(now - typePauseUntil) >= 0) {
    grid[cy][min(cx, COLS - 1)].dirty = true;   // clear old cursor spot
    typeNext();
    lastType = now;
  }

  if (now - lastTick > TICK_MS) { tickPhosphor(); lastTick = now; }
}
