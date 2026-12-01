/*
  Mini TV "METR" — ESP32-S3-Zero + ST7789V3 1.69" 240x280 (SPI)
  Stream: http://<relay-host>:8090/metr.mjpg  (multipart/x-mixed-replace, JPEG 280x158, ~12 fps, ~4-6 KB/frame)
  Libraries: TFT_eSPI (Bodmer), TJpg_Decoder (Bodmer). Board: "ESP32S3 Dev Module", PSRAM: QSPI PSRAM,
  USB CDC On Boot: Enabled.

  TFT_eSPI: edit User_Setup.h (or use the defines below via User_Setup_Select / build flags):
    #define ST7789_DRIVER
    #define TFT_WIDTH  240
    #define TFT_HEIGHT 280
    #define TFT_MOSI 11   // SDA
    #define TFT_SCLK 12   // SCL
    #define TFT_CS   10
    #define TFT_DC    9
    #define TFT_RST   8
    #define TFT_BL    7
    #define TFT_BACKLIGHT_ON HIGH
    #define TFT_MISO -1
    #define SPI_FREQUENCY 40000000
    #define USE_HSPI_PORT        // needed on ESP32-S3 with TFT_eSPI
  Note: ST7789V3 240x280 has a 20-px row offset; TFT_eSPI handles it when TFT_HEIGHT=280.

  External: set USE_EXTERNAL 1 (add ?key=... also to metr.mp3). Limits: 10 clients total, 2 per IP.
  Audio (optional, step 2): http://<relay-host>:8090/metr.mp3 (48 kbps mono) ->
  ESP32-audioI2S library -> MAX98357A: BCLK=GPIO4, LRC=GPIO5, DIN=GPIO6, run on core 0.
*/
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include <Preferences.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "splash.h"
#include "types.h"
#include <ESPmDNS.h>
#include "logo.h"
// ---- runtime settings (NVS "tv", editable at http://minitv.local) ----
static volatile int cfgLogoX = 226, cfgLogoY = 24, cfgSnow = 3, cfgBand = 4, cfgTargetS = 7, cfgUrlMode = 1, cfgVolume = 50;
static volatile bool cfgScan = true, cfgLogo = true;
static const int TEMP_PAD = 6, TEMP_S_DEF = 3;  // half of the earlier scale 5, bottom-left
static int tempOverlayH(int sc) {
  if (sc < 2) sc = 2; if (sc > 8) sc = 8;
  int o = sc >= 4 ? 2 : 1;
  return 7 * sc + 2 * o;
}
static const int TEMP_X_DEF = TEMP_PAD;
// 240 - (7*3 + 2) - 6 = 211
static volatile bool cfgTemp = true, cfgTempBg = true;
static volatile int cfgTempX = TEMP_X_DEF, cfgTempY = 211, cfgTempS = TEMP_S_DEF;
static volatile int cfgTempBgA = 55;  // black opacity 0..100, default ~55%
static String lastSsid = "";          // last successful Wi-Fi (NVS tv/ls)
static String cfgUrl = "";               // custom stream URL (mode 2)
static volatile bool reconnectReq = false;
static volatile uint32_t rebuffers = 0, drops = 0;
static volatile float shownFps = 0, bufSec = 0;
static volatile bool videoPlaying = false, cfgMute = false, cfgHiss = true, videoEverPlayed = false;
static volatile int32_t pDelay = 0; static volatile uint32_t clockShifts = 0;
static volatile int cfgAvOff = 0, vLatMs = 0, cfgHissVol = 30;
static uint32_t decT[3];
// "source clock" from arrival: relay sends a backlog burst on connect, so raw arrival time is not capture time.
// stamp = contentMs + windowed-min(arrival - contentMs)  (min over 10-20 s, tracks source rate drift)
struct Anchor { uint32_t blk = 0, t0 = 0; int32_t cur = 0, prev = 0, out = 0; bool init = false;
  void reset() { init = false; }
  int32_t update(int32_t v, int32_t slew) { uint32_t n = millis(); if (!init) { init = true; blk = t0 = n; cur = prev = out = v; }
    if (n - blk > 10000) { prev = cur; cur = v; blk = n; } if (v < cur) cur = v;
    int32_t m = cur < prev ? cur : prev, d = m - out;          // slew-limited: no sudden stamp jumps (= no freezes / rushes)
    if (n - t0 < 15000) { out = m; return out; }        // connect burst: follow freely
    out += d > slew ? slew : (d < -slew ? -slew : d); return out; } };
static Anchor vAnchor; static uint32_t vFrameIdx = 0, vStampNow = 0;
#define LOGO_X cfgLogoX
#define LOGO_Y cfgLogoY

#include "secrets.h"
const char* WIFI_SSID = SECRET_WIFI_SSID;      // default network (added to NVS if empty)
const char* WIFI_PASS = SECRET_WIFI_PASS;
const char* AP_SSID = "MiniTV-Setup";
const char* AP_PASS = SECRET_AP_PASS;
const char* URL_LAN = SECRET_URL_LAN;
const char* URL_EXT = SECRET_URL_EXT;
String streamUrl() { if (cfgUrlMode == 0) return URL_LAN; if (cfgUrlMode == 2 && cfgUrl.length() > 7) return cfgUrl; return URL_EXT; }
// LAN (no key) or from anywhere via public IP with key:
#define USE_EXTERNAL 1
#if USE_EXTERNAL
const char* STREAM_URL = SECRET_URL_EXT;
#else
const char* STREAM_URL = SECRET_URL_LAN;
#endif

TFT_eSPI tft;
static uint8_t* jpgBuf;
static const size_t JPG_MAX = 60 * 1024;
static const int SW = 280, SH = 158;     // source frame
static const int DW = 280, DH = 240;     // screen (landscape)
// ---- jitter buffer of COMPRESSED JPEG frames in a PSRAM byte ring ----
#define ARENA_SZ (1360 * 1024)           // ~1.33 MB
#define NREC 160                         // max frames (cap by count)
#define TARGET_MS (cfgTargetS * 1000)     // target fill (default 7 s)
#define START_MS (TARGET_MS * 6 / 7)      // buffered time before playback (~6 s)
#define REFILL_MS (TARGET_MS * 4 / 7)     // after an underrun (~4 s)
static uint8_t* arena;
static Rec rec[NREC];
static volatile int rHead = 0, rTail = 0, rCount = 0;
static volatile uint32_t wHead = 0, rBytes = 0;
static portMUX_TYPE ringMux = portMUX_INITIALIZER_UNLOCKED;
static uint16_t* srcBufs[3];             // decoded 280x158 frames (PSRAM), decode pipeline
static uint16_t* decDst;                 // where the decoder writes
static QueueHandle_t freeQ, readyQ;      // decoded-buffer indices
static volatile int dropReq = 0;         // overfill drops, executed by decode task
static uint16_t* fb;                     // scaled 280x240 frame, PSRAM
static const int CH = 20;                // DMA chunk rows
static uint16_t* dmaBuf[2];              // internal-RAM DMA chunks 280x20
static uint16_t xmap[DW], ymap[DH];
static volatile uint32_t badFrames = 0, goodFrames = 0, shown = 0;
static volatile float arrivalMs = 83.0f;   // EMA of frame arrival interval

bool tftOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  uint16_t* dst = decDst;
  for (int r = 0; r < h; r++) {
    int yy = y + r; if (yy >= SH) break;
    int cw = w; if (x + cw > SW) cw = SW - x; if (cw <= 0) continue;
    memcpy(dst + yy * SW + x, bitmap + r * w, cw * 2);
  }
  return true;
}

void buildMaps() {
  float sc = (float)DH / SH;            // fill height, crop centre horizontally
  float visW = DW / sc;
  float x0 = (SW - visW) / 2.0f;
  for (int x = 0; x < DW; x++) { int sx = (int)(x0 + (x + 0.5f) / sc); xmap[x] = sx < SW ? sx : SW - 1; }
  for (int y = 0; y < DH; y++) { int sy = (int)((y + 0.5f) / sc); ymap[y] = sy < SH ? sy : SH - 1; }
}

void scaleFrame(const uint16_t* src) {
  for (int y = 0; y < DH; y++) {
    const uint16_t* srow = src + ymap[y] * SW; uint16_t* drow = fb + y * DW;
    if (y > 0 && ymap[y] == ymap[y - 1]) { memcpy(drow, drow - DW, DW * 2); continue; }
    for (int x = 0; x < DW; x++) drow[x] = srow[xmap[x]];
  }
}

// Overlay hook: draw logo/OSD into the 280x240 framebuffer before push. Placeholder.
// fb is native RGB565 (same as decoder output); swapBytes/BGR handled at push
void drawLogo(uint16_t* fb) {
  if (!cfgLogo) return;
  if (LOGO_X < 0 || LOGO_Y < 0 || LOGO_X > DW - LOGO_W || LOGO_Y > DH - LOGO_H) return;
  const int X0 = LOGO_X, Y0 = LOGO_Y;
  for (int y = 0; y < LOGO_H; y++) {
    uint16_t* d = fb + (Y0 + y) * DW + X0;
    for (int x = 0; x < LOGO_W; x++) {
      int i = y * LOGO_W + x; uint8_t a = logoA[i]; if (!a) continue;
      uint16_t c = logo565[i];
      if (a >= 250) { d[x] = c; continue; }
      uint16_t b = d[x];
      int r = (((c >> 11) * a) + ((b >> 11) * (255 - a))) / 255;
      int g = ((((c >> 5) & 63) * a) + (((b >> 5) & 63) * (255 - a))) / 255;
      int bl = (((c & 31) * a) + ((b & 31) * (255 - a))) / 255;
      d[x] = (r << 11) | (g << 5) | bl;
    }
  }
}

static volatile bool clearReq = false;
static volatile bool tempHave = false;
static volatile int tempTenths = 0;       // air temperature in tenths of a degree C (e.g. -12 = -1.2)

// 5x7 glyphs, bits 4..0 = columns left->right. indices 0-9, 10='-', 11=','
static const uint8_t FONT5x7[12][7] = {
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
  {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, // 2
  {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E}, // 3
  {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
  {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 5
  {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // 6
  {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
  {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // 9
  {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // -
  {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, // ,
};
static void fbPlot(uint16_t* fb, int x, int y, uint16_t c) {
  if ((unsigned)x < (unsigned)DW && (unsigned)y < (unsigned)DH) fb[y * DW + x] = c;
}
// Darken a rounded rectangle by blending toward black (op = 0..255). Inclusive x0..x1, y0..y1.
// Corner tests use the unclipped box so a plaque flush with the screen still has true quarter-circles.
// A 1 px antialiased rim keeps the curve visible at small radii (4–6 px).
static void fbBlendBlackRound(uint16_t* fb, int x0, int y0, int x1, int y1, int rad, int op) {
  if (op <= 0) return;
  int ox0 = x0, oy0 = y0, ox1 = x1, oy1 = y1;
  if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
  if (x1 >= DW) x1 = DW - 1; if (y1 >= DH) y1 = DH - 1;
  if (x0 > x1 || y0 > y1) return;
  int w = ox1 - ox0 + 1, h = oy1 - oy0 + 1;
  if (rad < 0) rad = 0;
  if (rad * 2 > w) rad = w / 2;
  if (rad * 2 > h) rad = h / 2;
  int r2 = rad * rad;
  int rOut2 = (rad + 1) * (rad + 1);
  int rBand = rOut2 - r2; if (rBand < 1) rBand = 1;
  for (int y = y0; y <= y1; y++) {
    uint16_t* row = fb + y * DW;
    for (int x = x0; x <= x1; x++) {
      int xl = x - ox0, yt = y - oy0, xr = ox1 - x, yb = oy1 - y;
      int thisOp = op;
      if (xl < rad && yt < rad) {
        int d2 = (rad - xl) * (rad - xl) + (rad - yt) * (rad - yt);
        if (d2 > rOut2) continue;
        if (d2 > r2) thisOp = op * (rOut2 - d2) / rBand;
      } else if (xr < rad && yt < rad) {
        int d2 = (rad - xr) * (rad - xr) + (rad - yt) * (rad - yt);
        if (d2 > rOut2) continue;
        if (d2 > r2) thisOp = op * (rOut2 - d2) / rBand;
      } else if (xl < rad && yb < rad) {
        int d2 = (rad - xl) * (rad - xl) + (rad - yb) * (rad - yb);
        if (d2 > rOut2) continue;
        if (d2 > r2) thisOp = op * (rOut2 - d2) / rBand;
      } else if (xr < rad && yb < rad) {
        int d2 = (rad - xr) * (rad - xr) + (rad - yb) * (rad - yb);
        if (d2 > rOut2) continue;
        if (d2 > r2) thisOp = op * (rOut2 - d2) / rBand;
      }
      int keep = 255 - thisOp;
      uint16_t b = row[x];
      int r = ((b >> 11) * keep) / 255;
      int g = (((b >> 5) & 63) * keep) / 255;
      int bl = ((b & 31) * keep) / 255;
      row[x] = (uint16_t)((r << 11) | (g << 5) | bl);
    }
  }
}
static void fbGlyph(uint16_t* fb, int x, int y, int gi, int sc, uint16_t fg, uint16_t ol) {
  if (gi < 0 || gi > 11) return;
  for (int pass = 0; pass < 2; pass++) {
    uint16_t col = pass ? fg : ol;
    for (int row = 0; row < 7; row++) {
      uint8_t bits = FONT5x7[gi][row];
      for (int colb = 0; colb < 5; colb++) if (bits & (0x10 >> colb)) {
        for (int dy = 0; dy < sc; dy++) for (int dx = 0; dx < sc; dx++) {
          int px = x + colb * sc + dx, py = y + row * sc + dy;
          if (pass) fbPlot(fb, px, py, col);
          else { int o = sc >= 4 ? 2 : 1; for (int oy = -o; oy <= o; oy++) for (int ox = -o; ox <= o; ox++) fbPlot(fb, px + ox, py + oy, col); }
        }
      }
    }
  }
}
static void fbDegree(uint16_t* fb, int x, int y, int sc, uint16_t fg, uint16_t ol) {
  // small superscript ring, ~3x3 at scale
  int r = sc + 1;
  int cx = x + r, cy = y + r;
  for (int pass = 0; pass < 2; pass++) {
    uint16_t col = pass ? fg : ol;
    for (int py = cy - r - 1; py <= cy + r + 1; py++)
      for (int px = cx - r - 1; px <= cx + r + 1; px++) {
        int dx = px - cx, dy = py - cy, d2 = dx * dx + dy * dy;
        int r2 = r * r, rin = (r - (sc > 2 ? 2 : 1));
        if (d2 <= r2 + r && d2 >= rin * rin) {
          if (pass) fbPlot(fb, px, py, col);
          else { int o = sc >= 4 ? 2 : 1; for (int oy = -o; oy <= o; oy++) for (int ox = -o; ox <= o; ox++) fbPlot(fb, px + ox, py + oy, col); }
        }
      }
  }
}
void drawTemp(uint16_t* fb) {
  if (!cfgTemp || !tempHave) return;
  int sc = cfgTempS; if (sc < 2) sc = 2; if (sc > 8) sc = 8;
  const int gap = sc >= 4 ? 3 : 2;
  const int ol = sc >= 4 ? 2 : 1;
  int t = tempTenths; bool neg = t < 0; if (neg) t = -t;
  char buf[10];
  snprintf(buf, sizeof buf, "%s%d,%d", neg ? "-" : "", t / 10, t % 10);  // «-3,4»
  int n = strlen(buf);
  int x = cfgTempX, y = cfgTempY;
  if (x < 0) x = 0; if (y < 0) y = 0;
  int step = 5 * sc + gap;
  int r = sc + 1;
  int degX = x + n * step + 2;
  int x0 = x - ol, y0 = y - ol;
  int x1 = (n ? x + (n - 1) * step + 5 * sc : x) + ol;
  int y1 = y + 7 * sc + ol;
  int degR = degX + 2 * r + 1 + ol;
  int degT = y - 1 - ol;
  int degB = y + 2 * r + 1 + ol;
  if (degR > x1) x1 = degR;
  if (degT < y0) y0 = degT;
  if (degB > y1) y1 = degB;
  if (cfgTempBg) {
    int op = cfgTempBgA; if (op < 0) op = 0; if (op > 100) op = 100;
    int pad = sc + 2;
    int rad = 2 + sc;                 // sc=2→4, 3→5, 4→6; grows with text size
    if (rad < 4) rad = 4;
    fbBlendBlackRound(fb, x0 - pad, y0 - pad, x1 + pad, y1 + pad, rad, op * 255 / 100);
  }
  int cx = x;
  for (int i = 0; i < n; i++) {
    int gi = (buf[i] == '-') ? 10 : (buf[i] == ',') ? 11 : (buf[i] >= '0' && buf[i] <= '9') ? buf[i] - '0' : -1;
    fbGlyph(fb, cx, y, gi, sc, 0xFFFF, 0x0000);
    cx += step;
  }
  fbDegree(fb, cx + 2, y, sc, 0xFFFF, 0x0000);
}

static bool parseFloatAfter(const String& s, int i, float& out) {
  while (i < (int)s.length() && (s[i] == ' ' || s[i] == '>' || s[i] == ':' || s[i] == '"' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
  String num;
  if (i < (int)s.length() && (s[i] == '-' || s[i] == '+' || (uint8_t)s[i] == 0xE2)) {
    // ASCII +/- or UTF-8 minus U+2212 (e2 88 92)
    if ((uint8_t)s[i] == 0xE2) { i += 3; num += '-'; }
    else num += s[i++];
  }
  bool any = false, dot = false;
  while (i < (int)s.length()) {
    char c = s[i];
    if (c >= '0' && c <= '9') { num += c; any = true; i++; }
    else if (c == '.' && !dot) { num += c; dot = true; i++; }
    else break;
  }
  if (!any) return false;
  out = num.toFloat();
  return out >= -80 && out <= 80;
}
// Do not search bare "w-temp": it matches CSS (.w-temp { ... }) first, then the next '>' is </style>.
static bool parseTempWidget(const String& s, float& out) {
  const char* keys[] = { "w-temp\">", "w-temp'>", "main-temp\">", "main-temp'>", "class=\"w-temp\"", "class='w-temp'", NULL };
  int i = -1;
  for (int k = 0; keys[k] && i < 0; k++) i = s.indexOf(keys[k]);
  if (i < 0) return false;
  i = s.indexOf('>', i);
  if (i < 0) return false;
  return parseFloatAfter(s, i + 1, out);
}
static const char* TEMP_URL = "https://metr12.ru/pogoda/widget.html";
static bool httpGetHttps(const char* url, String& body) {
  HTTPClient http;
  http.setConnectTimeout(4000);
  http.setTimeout(8000);
  http.useHTTP10(true);                 // avoid Transfer-Encoding: chunked (nginx)
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("MiniTV/1.0");
  Serial.printf("temp GET %s ...\n", url);
  WiFiClientSecure cli;
  cli.setInsecure();                    // no CA bundle; widget is public
  cli.setTimeout(8);
  cli.setHandshakeTimeout(8);
  if (!http.begin(cli, url)) { Serial.println("temp begin failed"); return false; }
  int code = http.GET();
  if (code == 200) {
    int len = http.getSize();
    body = http.getString();
    if (!body.length() && http.getStreamPtr()) {
      WiFiClient* st = http.getStreamPtr();
      uint32_t t0 = millis();
      while (millis() - t0 < 4000 && body.length() < 8192) {
        if (st->available()) { body += (char)st->read(); t0 = millis(); }
        else if (!st->connected()) break;
        else delay(1);
      }
    }
    Serial.printf("temp GET %s -> %d, %d bytes (hdr %d)\n", url, code, body.length(), len);
  } else {
    Serial.printf("temp GET %s -> %d\n", url, code);
  }
  http.end();
  return code == 200 && body.length() > 0;
}
static bool fetchTempOnce() {
  if (WiFi.status() != WL_CONNECTED) return false;
  String body;
  float t = 0;
  if (!httpGetHttps(TEMP_URL, body) || !parseTempWidget(body, t)) {
    Serial.printf("temp fetch failed (len %d)\n", body.length());
    return false;
  }
  int tenths = (int)(t * 10.0f + (t < 0 ? -0.5f : 0.5f));
  tempTenths = tenths;
  tempHave = true;
  int a = tenths < 0 ? -tenths : tenths;
  Serial.printf("temp %+.1f C -> %s%d,%d° (metr12 widget)\n", t, tenths < 0 ? "-" : "", a / 10, a % 10);
  return true;
}
void tempTask(void*) {
  delay(1500);                          // let stream/audio start first; do not block setup()
  for (;;) {
    bool ok = false;
    if (WiFi.status() == WL_CONNECTED) ok = fetchTempOnce();
    vTaskDelay(pdMS_TO_TICKS(ok ? 10 * 60 * 1000 : 90 * 1000));  // 10 min ok, 1.5 min on failure
  }
}


// Reliable non-DMA push: copy strips of fb to internal RAM, pushImage each (blocking SPI)
void pushFrame() {
  for (int y = 0, k = 0; y < DH; y += CH, k ^= 1) {
    int h = min(CH, DH - y);
    memcpy(dmaBuf[k], fb + y * DW, DW * h * 2);
    tft.pushImage(0, y, DW, h, dmaBuf[k]);
  }
}

// read a line terminated by \n from stream (strips \r)
String readLine(WiFiClient* s, uint32_t to = 5000) {
  String l; uint32_t t = millis();
  while (millis() - t < to) {
    if (s->available()) { char c = s->read(); if (c == '\n') return l; if (c != '\r') l += c; if (l.length() > 200) return l; }
    else if (!s->connected()) break; else delay(1);
  }
  return l;
}

// read exactly n bytes, large chunks, 3 s stall timeout
bool readN(WiFiClient* s, uint8_t* p, size_t n) {
  size_t got = 0; uint32_t t = millis();
  while (got < n) {
    int a = s->available();
    if (a > 0) {
      size_t want = min((size_t)a, n - got); if (want > 8192) want = 8192;
      int r = s->read(p + got, want);
      if (r > 0) { got += r; t = millis(); }
    } else {
      if (!s->connected()) return false;
      if (millis() - t > 3000) return false;
      delay(1);
    }
  }
  return true;
}

// ---------- splash screen (white, core 1 only) ----------
#define SPL_BG 0xFFFF
#define SPL_FG 0x10A6                    // dark navy
#define SPL_RED 0xD8A3
static uint16_t lineBuf[280];
void drawText(const TextImg& t, int y, uint16_t fg = SPL_FG, uint16_t bg = SPL_BG) {
  int x0 = (DW - t.w) / 2;
  int fr = fg >> 11, fgc = (fg >> 5) & 63, fb_ = fg & 31, br = bg >> 11, bgc = (bg >> 5) & 63, bb = bg & 31;
  for (int y2 = 0; y2 < t.h; y2++) {
    for (int x = 0; x < t.w; x++) {
      int a = pgm_read_byte(&t.a[y2 * t.w + x]);
      lineBuf[x] = ((fr * a + br * (255 - a)) / 255 << 11) | ((fgc * a + bgc * (255 - a)) / 255 << 5) | ((fb_ * a + bb * (255 - a)) / 255);
    }
    tft.pushImage(x0, y + y2, t.w, 1, lineBuf);
  }
}
void clearBand(int y, int h) { tft.fillRect(0, y, DW, h, SPL_BG); }
void splashBase() {
  tft.fillScreen(SPL_BG);
  tft.pushImage((DW - SPLASH_LOGO_W) / 2, 8, SPLASH_LOGO_W, SPLASH_LOGO_H, (const uint16_t*)splashLogo);
  drawText(T_TITLE, 110);
}
void splashStatus(const TextImg& t) { clearBand(150, 90); drawText(t, 152); }
void splashSmall(const String& s, int y) {      // Latin/digits via built-in font
  tft.setTextColor(SPL_FG, SPL_BG); tft.setTextDatum(TC_DATUM); tft.drawString(s, DW / 2, y, 2); tft.setTextDatum(TL_DATUM);
}
void splashProgress(int v, int max) {
  const int X = 40, Y = 205, W = 200, H = 10;
  tft.drawRect(X, Y, W, H, SPL_FG);
  int f = (W - 4) * v / max; tft.fillRect(X + 2, Y + 2, f, H - 4, SPL_RED); tft.fillRect(X + 2 + f, Y + 2, W - 4 - f, H - 4, SPL_BG);
}

// ---------- Wi-Fi credentials in NVS (up to 5, most recent first) ----------
Preferences prefs;
static bool fxOn = true;                 // retro TV effect (NVS tv/fx)
#define MAXNET 5
String netS[MAXNET], netP[MAXNET]; int netN = 0;
void loadNets() {
  prefs.begin("wifi", true); netN = prefs.getInt("n", 0);
  for (int i = 0; i < netN && i < MAXNET; i++) { netS[i] = prefs.getString(("s" + String(i)).c_str(), ""); netP[i] = prefs.getString(("p" + String(i)).c_str(), ""); }
  prefs.end();
  if (netN == 0) { netS[0] = WIFI_SSID; netP[0] = WIFI_PASS; netN = 1; }
}
void saveNet(const String& ss, const String& pw) {
  String S[MAXNET], P[MAXNET]; int n = 0; S[n] = ss; P[n++] = pw;
  for (int i = 0; i < netN && n < MAXNET; i++) if (netS[i] != ss) { S[n] = netS[i]; P[n++] = netP[i]; }
  prefs.begin("wifi", false); prefs.putInt("n", n);
  for (int i = 0; i < n; i++) { prefs.putString(("s" + String(i)).c_str(), S[i]); prefs.putString(("p" + String(i)).c_str(), P[i]); }
  prefs.end();
  for (int i = 0; i < n; i++) { netS[i] = S[i]; netP[i] = P[i]; } netN = n;
}
void saveCfg();
void loadCfg() {
  prefs.begin("tv", true);
  fxOn = prefs.getBool("fx", true); cfgSnow = prefs.getInt("snow", 3); cfgBand = prefs.getInt("band", 4);
  cfgScan = prefs.getBool("scan", true); cfgLogo = prefs.getBool("logo", true);
  cfgLogoX = prefs.getInt("lx", 226); cfgLogoY = prefs.getInt("ly", 24); cfgTargetS = prefs.getInt("tgt", 7);
  cfgTemp = prefs.getBool("tp", true);
  int yDef = DH - tempOverlayH(TEMP_S_DEF) - TEMP_PAD; if (yDef < 0) yDef = 0;
  cfgTempX = prefs.getInt("tx", TEMP_X_DEF); cfgTempY = prefs.getInt("ty", yDef); cfgTempS = prefs.getInt("ts", TEMP_S_DEF);
  cfgTempBg = prefs.getBool("tb", true); cfgTempBgA = prefs.getInt("ta", 55);
  int tmv = prefs.getInt("tmv", 0); int vmv = prefs.getInt("vmv", 0);
  cfgUrlMode = prefs.getInt("um", USE_EXTERNAL ? 1 : 0); cfgUrl = prefs.getString("url", ""); lastSsid = prefs.getString("ls", ""); cfgVolume = prefs.getInt("vol", 50); cfgMute = prefs.getBool("mute", false); cfgHiss = prefs.getBool("hiss", true); cfgAvOff = prefs.getInt("avo", 0); cfgHissVol = prefs.getInt("hv", 30);
  prefs.end();
  bool mig = false;
  // tmv<2: older firmware stored top-left + scale 5; move to bottom-left, half size, and write NVS
  if (tmv < 2) {
    cfgTempX = TEMP_X_DEF; cfgTempY = yDef; cfgTempS = TEMP_S_DEF;
    mig = true;
    Serial.printf("temp overlay default -> x=%d y=%d sc=%d (saved NVS)\n", cfgTempX, cfgTempY, cfgTempS);
  }
  // vmv<1: once, half the saved amplitude (quadratic slider: vol / sqrt(2) ≈ -6 dB)
  if (vmv < 1) {
    int oldv = cfgVolume;
    int nv = (int)(oldv / 1.41421356f + 0.5f);
    if (nv < 0) nv = 0; if (nv > 100) nv = 100;
    cfgVolume = nv;
    mig = true;
    Serial.printf("volume %d -> %d (half amplitude, saved NVS)\n", oldv, nv);
  }
  if (mig) saveCfg();
}
void saveCfg() {
  prefs.begin("tv", false);
  prefs.putBool("fx", fxOn); prefs.putInt("snow", cfgSnow); prefs.putInt("band", cfgBand);
  prefs.putBool("scan", cfgScan); prefs.putBool("logo", cfgLogo); prefs.putInt("lx", cfgLogoX); prefs.putInt("ly", cfgLogoY);
  prefs.putBool("tp", cfgTemp); prefs.putInt("tx", cfgTempX); prefs.putInt("ty", cfgTempY); prefs.putInt("ts", cfgTempS); prefs.putInt("tmv", 2);
  prefs.putBool("tb", cfgTempBg); prefs.putInt("ta", cfgTempBgA);
  prefs.putInt("tgt", cfgTargetS); prefs.putInt("um", cfgUrlMode); prefs.putString("url", cfgUrl); prefs.putInt("vol", cfgVolume); prefs.putBool("mute", cfgMute); prefs.putBool("hiss", cfgHiss); prefs.putInt("avo", cfgAvOff); prefs.putInt("hv", cfgHissVol); prefs.putInt("vmv", 1);
  prefs.end();
}
void rememberSsid() {
  String ss = WiFi.SSID();
  if (!ss.length()) return;
  lastSsid = ss;
  prefs.begin("tv", false); prefs.putString("ls", lastSsid); prefs.end();
}

void delNet(const String& ss) {
  String S[MAXNET], P[MAXNET]; int n = 0;
  for (int i = 0; i < netN; i++) if (netS[i] != ss) { S[n] = netS[i]; P[n++] = netP[i]; }
  prefs.begin("wifi", false); prefs.putInt("n", n);
  for (int i = 0; i < n; i++) { prefs.putString(("s" + String(i)).c_str(), S[i]); prefs.putString(("p" + String(i)).c_str(), P[i]); }
  prefs.end();
  for (int i = 0; i < n; i++) { netS[i] = S[i]; netP[i] = P[i]; } netN = n;
}
int scanNetworksRetry(int attempts = 3) {
  int n = 0;
  for (int a = 0; a < attempts; a++) {
    n = WiFi.scanNetworks();
    Serial.printf("scan try %d: %d\n", a + 1, n);
    if (n > 0) break;
    delay(300);
  }
  return n;
}
static int indexOfSsid(const String& s) {
  if (!s.length()) return -1;
  for (int i = 0; i < netN; i++) if (netS[i] == s) return i;
  return -1;
}
bool tryNet(int i, uint32_t per) {
  if (i < 0 || i >= netN) return false;
  Serial.printf("try '%s' (%u ms)\n", netS[i].c_str(), per);
  WiFi.begin(netS[i].c_str(), netP[i].c_str());
  uint32_t t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < per) delay(200);
  if (WiFi.status() == WL_CONNECTED) { rememberSsid(); return true; }
  return false;
}
// doScan=false: only the last successful network, no scan, no disconnect of others first
bool connectSaved(uint32_t budgetMs, bool doScan = true) {
  WiFi.mode(WIFI_STA); WiFi.setSleep(false);
  uint32_t t0 = millis();
  int pref = indexOfSsid(lastSsid);
  if (pref >= 0) {
    uint32_t slot = budgetMs > 12000 ? 12000 : budgetMs;
    if (tryNet(pref, slot)) return true;
    if (!doScan) return false;
  }
  if (!doScan) return false;
  WiFi.disconnect(false, false);
  delay(50);
  int n = scanNetworksRetry();
  Serial.printf("scan: %d networks, %d saved\n", n, netN);
  int order[MAXNET], k = 0;
  if (pref >= 0) order[k++] = pref;
  for (int i = 0; i < netN; i++) {
    if (i == pref) continue;
    bool vis = false;
    for (int j = 0; j < n; j++) if (WiFi.SSID(j) == netS[i]) { vis = true; break; }
    if (vis) order[k++] = i;
  }
  if (k == (pref >= 0 ? 1 : 0)) {
    for (int i = 0; i < netN; i++) {
      bool already = false;
      for (int q = 0; q < k; q++) if (order[q] == i) already = true;
      if (!already) order[k++] = i;
    }
  }
  for (int q = 0; q < k; q++) {
    if (pref >= 0 && order[q] == pref) continue;   // already tried last SSID
    uint32_t left = budgetMs - (millis() - t0); if ((int32_t)left < 8000) left = 8000;
    uint32_t per = left / (k - q);
    if (tryNet(order[q], per)) return true;
    WiFi.disconnect(false, false); delay(100);
    if (millis() - t0 > budgetMs) break;
  }
  return false;
}
static volatile uint32_t wifiDiscMs = 0;
void wifiEvent(WiFiEvent_t ev) {
  if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP || ev == ARDUINO_EVENT_WIFI_STA_CONNECTED) wifiDiscMs = 0;
  else if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    if (!wifiDiscMs) wifiDiscMs = millis();
    Serial.println("WiFi event: disconnected");
  }
}

// ---------- captive portal ----------
WebServer web(80); DNSServer dns;
String scanHtml;
String esc(const String& s) { String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;"; else o += c; } return o; }
void runPortal() {
  WiFi.mode(WIFI_STA); WiFi.setSleep(false);
  WiFi.disconnect(false, false);
  delay(100);
  int n = scanNetworksRetry();
  scanHtml = "";
  for (int i = 0; i < n; i++) scanHtml += "<option value=\"" + esc(WiFi.SSID(i)) + "\">" + esc(WiFi.SSID(i)) + " (" + WiFi.RSSI(i) + " dBm)</option>";
  WiFi.mode(WIFI_AP_STA);
  delay(100);
  WiFi.softAP(AP_SSID, AP_PASS);
  delay(200);
  IPAddress ip = WiFi.softAPIP();
  dns.start(53, "*", ip);
  Serial.printf("AP %s, IP %s, %d networks scanned\n", AP_SSID, ip.toString().c_str(), n);
  splashBase(); clearBand(150, 90);
  drawText(T_NOWIFI1, 148); drawText(T_NOWIFI2, 168); drawText(T_NOWIFI3, 188); drawText(T_NOWIFI4, 208);
  web.on("/", []() {
    String h = "<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width'><title>MiniTV</title>"
      "<style>body{font-family:sans-serif;margin:20px}select,input,button{font-size:18px;width:100%;margin:6px 0;padding:6px}</style></head><body>"
      "<h2>МЭТР ТВ: настройка Wi-Fi</h2><form method='POST' action='/save'>"
      "<label>Сеть</label><select name='s'>" + scanHtml + "</select>"
      "<label>или имя сети вручную</label><input name='m' placeholder='SSID'>"
      "<label>Пароль</label><input name='p' type='password'>"
      "<label style='display:block;margin:10px 0'><input type='checkbox' name='fx' value='1' style='width:auto'" + String(fxOn ? " checked" : "") + "> Эффект старого ТВ</label>"
      "<button type='submit'>Сохранить и перезагрузить</button></form><p>Сохранено сетей: " + String(netN) + " (макс. 5)</p></body></html>";
    web.send(200, "text/html; charset=utf-8", h);
  });
  web.on("/save", HTTP_POST, []() {
    String ss = web.arg("m"); ss.trim(); if (ss.length() == 0) ss = web.arg("s");
    String pw = web.arg("p");
    fxOn = web.hasArg("fx"); saveCfg();
    if (ss.length() == 0) { web.send(400, "text/plain; charset=utf-8", "Нет имени сети"); return; }
    saveNet(ss, pw);
    web.send(200, "text/html; charset=utf-8", "<meta charset='utf-8'><h2>Сохранено. Перезагрузка...</h2>");
    Serial.printf("saved '%s', rebooting\n", ss.c_str());
    splashStatus(T_SAVED);
    delay(1500); ESP.restart();
  });
  web.onNotFound([]() { web.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true); web.send(302, "text/plain", ""); });
  web.begin();
  for (;;) { dns.processNextRequest(); web.handleClient(); delay(2); }
}

// producer (core 0): copy validated JPEG into ring; returns false if no space
bool ringPush(const uint8_t* d, uint32_t len) {
  uint32_t off;
  portENTER_CRITICAL(&ringMux);
  int cnt = rCount; uint32_t tailOff = cnt ? rec[rTail].off : 0; uint32_t h = cnt ? wHead : 0;
  portEXIT_CRITICAL(&ringMux);
  if (cnt >= NREC) return false;
  if (cnt == 0) off = 0;
  else if (h >= tailOff) {                 // free: [h, ARENA) and [0, tailOff)
    if (ARENA_SZ - h >= len) off = h; else if (tailOff > len) off = 0; else return false;
  } else {                                 // free: [h, tailOff)
    if (tailOff - h > len) off = h; else return false;
  }
  memcpy(arena + off, d, len);             // region not visible to consumer yet
  portENTER_CRITICAL(&ringMux);
  rec[rHead] = { off, len, vStampNow }; rHead = (rHead + 1) % NREC; rCount++; rBytes += len; wHead = off + len;
  portEXIT_CRITICAL(&ringMux);
  return true;
}
// consumer (core 1): peek oldest, then pop after use
bool ringPeek(Rec& r) { bool ok; portENTER_CRITICAL(&ringMux); ok = rCount > 0; if (ok) r = rec[rTail]; portEXIT_CRITICAL(&ringMux); return ok; }
void ringPop() { portENTER_CRITICAL(&ringMux); if (rCount) { rBytes -= rec[rTail].len; rTail = (rTail + 1) % NREC; rCount--; } portEXIT_CRITICAL(&ringMux); }

// ---------- web UI in STA mode: http://minitv.local ----------
WebServer ui(80);
#include "ui_html.h"
#include "audio.h"

String jsonEsc(const String& s) { String o; for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((uint8_t)c >= 0x20) o += c; } return o; }
void uiTask(void*) {
  ui.on("/", []() { ui.send_P(200, "text/html; charset=utf-8", UI_HTML); });
  ui.on("/api/status", []() {
    char b[760];
    snprintf(b, sizeof b, "{\"ip\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,\"fps\":%.2f,\"buf\":%.2f,\"frames\":%d,\"rebuf\":%u,\"drops\":%u,\"bad\":%u,\"up\":%lu,\"psram\":%u,\"heap\":%u,\"aplay\":%d,\"abuf\":%.1f,\"arate\":%d,\"aund\":%u,\"aerr\":%u,\"askip\":%u,\"vlat\":%d,\"alat\":%d,\"averr\":%d,\"ratio\":%.3f,\"dmaund\":%u,\"hissms\":%u}",
      WiFi.localIP().toString().c_str(), jsonEsc(WiFi.SSID()).c_str(), WiFi.RSSI(), shownFps, bufSec, rCount, rebuffers, drops, badFrames,
      (unsigned long)(millis() / 1000), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (int)aPlaying, aBufSec(), aRate, aUnder, aErrs, aSkips, vLatMs, aLatMs, avErrMs, aRatio, aDmaUnder, aHissMs);
    ui.send(200, "application/json", b);
  });
  ui.on("/api/config", HTTP_GET, []() {
    String j = "{\"fx\":" + String(fxOn) + ",\"snow\":" + cfgSnow + ",\"band\":" + cfgBand + ",\"scan\":" + String(cfgScan) + ",\"logo\":" + String(cfgLogo) +
      ",\"lx\":" + cfgLogoX + ",\"ly\":" + cfgLogoY + ",\"tgt\":" + cfgTargetS + ",\"um\":" + cfgUrlMode + ",\"url\":\"" + jsonEsc(cfgUrl) + "\",\"vol\":" + cfgVolume + ",\"mute\":" + String(cfgMute) + ",\"hiss\":" + String(cfgHiss) + ",\"avo\":" + cfgAvOff + ",\"hv\":" + cfgHissVol +
      ",\"tp\":" + String(cfgTemp) + ",\"tx\":" + cfgTempX + ",\"ty\":" + cfgTempY + ",\"ts\":" + cfgTempS + ",\"tb\":" + String(cfgTempBg) + ",\"ta\":" + cfgTempBgA + ",\"nets\":[";
    for (int i = 0; i < netN; i++) { if (i) j += ","; j += "\"" + jsonEsc(netS[i]) + "\""; }
    ui.send(200, "application/json", j + "]}");
  });
  ui.on("/api/config", HTTP_POST, []() {
    auto gi = [](const char* k, int def, int lo, int hi) { if (!ui.hasArg(k)) return def; int v = ui.arg(k).toInt(); return v < lo ? lo : v > hi ? hi : v; };
    String oldUrl = streamUrl();
    fxOn = gi("fx", fxOn, 0, 1); cfgSnow = gi("snow", cfgSnow, 0, 10); cfgBand = gi("band", cfgBand, 0, 16); cfgScan = gi("scan", cfgScan, 0, 1);
    cfgLogo = gi("logo", cfgLogo, 0, 1); cfgLogoX = gi("lx", cfgLogoX, 0, DW - LOGO_W); cfgLogoY = gi("ly", cfgLogoY, 0, DH - LOGO_H);
    cfgTemp = gi("tp", cfgTemp, 0, 1); cfgTempS = gi("ts", cfgTempS, 2, 8);
    cfgTempX = gi("tx", cfgTempX, 0, DW - 8); cfgTempY = gi("ty", cfgTempY, 0, DH - 8);
    cfgTempBg = gi("tb", cfgTempBg, 0, 1); cfgTempBgA = gi("ta", cfgTempBgA, 0, 100);
    cfgTargetS = gi("tgt", cfgTargetS, 3, 9); cfgUrlMode = gi("um", cfgUrlMode, 0, 2); cfgVolume = gi("vol", cfgVolume, 0, 100); cfgMute = gi("mute", cfgMute, 0, 1); cfgHiss = gi("hiss", cfgHiss, 0, 1); cfgAvOff = gi("avo", cfgAvOff, -2000, 2000); cfgHissVol = gi("hv", cfgHissVol, 0, 100);
    if (ui.hasArg("url")) { cfgUrl = ui.arg("url"); cfgUrl.trim(); }
    saveCfg();
    if (streamUrl() != oldUrl) { reconnectReq = true; aReconnect = true; Serial.printf("stream URL -> %s\n", streamUrl().c_str()); }
    ui.send(200, "application/json", "{\"ok\":1}");
  });
  ui.on("/api/wifi/add", HTTP_POST, []() { String ss = ui.arg("s"); ss.trim(); if (ss.length()) saveNet(ss, ui.arg("p")); ui.send(200, "application/json", "{\"ok\":1}"); });
  ui.on("/api/wifi/del", HTTP_POST, []() { if (netN > 1 || true) delNet(ui.arg("s")); ui.send(200, "application/json", "{\"ok\":1}"); });
  ui.on("/api/reboot", HTTP_POST, []() { ui.send(200, "application/json", "{\"ok\":1}"); delay(300); ESP.restart(); });
  ui.onNotFound([]() { ui.send(404, "text/plain", "404"); });
  ui.begin();
  for (;;) { ui.handleClient(); delay(5); }
}

void setup() {
  Serial.setTxTimeoutMs(0);         // HWCDC: never block when no host is reading
  Serial.begin(115200);
  pinMode(0, INPUT_PULLUP);
  tft.init();
  tft.invertDisplay(true);
  tft.setRotation(1);              // landscape 280x240
  tft.setSwapBytes(true);
  splashBase();
  splashStatus(T_WIFI);
  // force setup mode: hold BOOT (GPIO0) ~2 s right after power-on/reset
  bool force = false;
  if (digitalRead(0) == LOW) { uint32_t t = millis(); while (digitalRead(0) == LOW && millis() - t < 2000) delay(10); force = millis() - t >= 2000; }
  loadNets();
  loadCfg();
  WiFi.onEvent(wifiEvent);
  WiFi.setSleep(false);
  if (force) { Serial.println("BOOT held: setup mode"); runPortal(); }
  if (!connectSaved(25000)) { Serial.println("WiFi failed -> portal"); runPortal(); }
  Serial.printf("WiFi OK '%s', IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  rememberSsid();
  splashSmall("IP " + WiFi.localIP().toString(), 178);
  delay(400);
  splashStatus(T_LOAD);
  splashSmall(WiFi.localIP().toString() + "   minitv.local", 178);

  jpgBuf = (uint8_t*)ps_malloc(JPG_MAX);
  fb = (uint16_t*)ps_malloc(DW * DH * 2);
  for (int i = 0; i < 2; i++) dmaBuf[i] = (uint16_t*)heap_caps_malloc(DW * CH * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  for (int i = 0; i < 3; i++) { srcBufs[i] = (uint16_t*)ps_malloc(SW * SH * 2); memset(srcBufs[i], 0, SW * SH * 2); }
  freeQ = xQueueCreate(3, sizeof(int)); readyQ = xQueueCreate(3, sizeof(int));
  for (int i = 0; i < 3; i++) xQueueSend(freeQ, &i, 0);
  arena = (uint8_t*)ps_malloc(ARENA_SZ);
  Serial.printf("ring %s %u KB, max %d frames; PSRAM total %u free %u, internal free %u\n", arena ? "OK" : "FAIL", ARENA_SZ / 1024, NREC,
    (unsigned)ESP.getPsramSize(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  buildMaps();
  TJpgDec.setJpgScale(1);
  TJpgDec.setSwapBytes(false);
  TJpgDec.setCallback(tftOutput);
  xTaskCreatePinnedToCore(netTask, "net", 12288, NULL, 2, NULL, 0);   // network receive on core 0
  xTaskCreatePinnedToCore(decTask, "dec", 8192, NULL, 2, NULL, 0);    // JPEG decode on core 0
  if (MDNS.begin("minitv")) MDNS.addService("http", "tcp", 80);
  audioBegin();
  xTaskCreatePinnedToCore(uiTask, "ui", 8192, NULL, 1, NULL, 0);      // web UI, lowest priority, core 0
  xTaskCreatePinnedToCore(tempTask, "temp", 32768, NULL, 1, NULL, 0); // weather, core 0, after stream starts
}

void netOnce() {
  int st = WiFi.status();
  if (st != WL_CONNECTED) {
    bool down = (st == WL_DISCONNECTED || st == WL_NO_SSID_AVAIL || st == WL_CONNECT_FAILED || st == WL_CONNECTION_LOST);
    uint32_t since = wifiDiscMs;
    if (down && !since) { wifiDiscMs = since = millis(); Serial.printf("WiFi lost status=%d\n", st); }
    if (!down) { delay(500); return; }          // transient status: do not scan
    uint32_t lost = millis() - since;
    if (lost < 30000) {
      if (lost >= 5000) { Serial.println("WiFi reconnect (no scan)..."); WiFi.reconnect(); }
      delay(2000);
      return;
    }
    Serial.println("WiFi down 30s, try last network (no scan)");
    if (connectSaved(12000, false) || connectSaved(20000, true)) {
      Serial.printf("WiFi recovered '%s', IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      wifiDiscMs = 0;
      return;
    }
    Serial.println("WiFi recover failed, restart");
    delay(300);
    ESP.restart();
    return;
  }
  wifiDiscMs = 0;
  HTTPClient http;
  http.setTimeout(10000);
  http.useHTTP10(true);             // no chunked transfer-encoding
  String url = streamUrl();
  http.begin(url);
  int code = http.GET();
  Serial.printf("GET %s -> %d\n", url.c_str(), code);
  if (code != 200) { http.end(); delay(3000); return; }
  WiFiClient* s = http.getStreamPtr();
  s->setNoDelay(true);
  uint32_t t0 = millis(), f0 = goodFrames;
  reconnectReq = false; vAnchor.reset(); vFrameIdx = 0;
  while (s->connected() && !reconnectReq) {
    String l = readLine(s);
    if (!l.startsWith("--")) { static uint32_t sk=0; if (++sk % 200 == 1) Serial.printf("skip line: %s\n", l.substring(0,60).c_str()); if (!s->connected()) break; continue; }
    int len = 0;
    for (;;) {                       // part headers
      l = readLine(s);
      if (l.length() == 0) break;
      if (l.startsWith("Content-Length:") || l.startsWith("content-length:")) len = l.substring(15).toInt();
      else { static bool seen = false; if (!seen && l.length() && !l.startsWith("Content-Type")) { seen = true; Serial.printf("part header: %s\n", l.c_str()); } }
    }
    if (len <= 0 || len > (int)JPG_MAX) { badFrames++; Serial.printf("bad len %d\n", len); continue; }
    if (!readN(s, jpgBuf, len)) { badFrames++; Serial.println("short read"); break; }
    if (jpgBuf[0] != 0xFF || jpgBuf[1] != 0xD8 || jpgBuf[len - 2] != 0xFF || jpgBuf[len - 1] != 0xD9) {
      badFrames++; if (badFrames % 20 == 1) Serial.printf("bad marker len %d %02X%02X..%02X%02X\n", len, jpgBuf[0], jpgBuf[1], jpgBuf[len-2], jpgBuf[len-1]); continue;
    }
    { static float vc = 0; if (vFrameIdx++ == 0) vc = 0; else vc += arrivalMs; int32_t c = (int32_t)vc;   // content clock at measured source rate
      vStampNow = (uint32_t)(c + vAnchor.update((int32_t)millis() - c, 1)); }
    while (!ringPush(jpgBuf, len)) { if (!s->connected()) break; delay(5); }   // full: back-pressure
    { static uint32_t la = 0; uint32_t n = millis(); if (la) { uint32_t d = n - la; if (d > 300) Serial.printf("[%lu] NET GAP %u ms (len %d)\n", (unsigned long)n, d, len);
      if (d > 30 && d < 400) arrivalMs = arrivalMs * 0.997f + d * 0.003f; } la = n; }   // ~30 s EMA at 10 fps
    goodFrames++;
    static uint32_t lastP = 0;
    if (millis() - lastP > 5000) { lastP = millis();
      Serial.printf("net fps %.1f good %u shown %u bad %u\n", (goodFrames - f0) * 1000.0 / (millis() - t0), goodFrames, shown, badFrames); }
  }
  http.end();                        // source dropped -> reconnect
  delay(1000);
}

void netTask(void*) { for (;;) netOnce(); }

static volatile uint32_t tDecAcc = 0, tDecN = 0, tDecMax = 0;
void decTask(void*) {                // core 0: ring (compressed) -> decoded buffers, ahead of display
  for (;;) {
    int idx; xQueueReceive(freeQ, &idx, portMAX_DELAY);
    for (;;) {
      while (dropReq > 0) { ringPop(); dropReq--; }
      Rec r;
      if (!ringPeek(r)) { delay(5); continue; }
      decDst = srcBufs[idx]; decT[idx] = r.t;
      uint32_t t0 = micros();
      JRESULT jr = TJpgDec.drawJpg(0, 0, arena + r.off, r.len);
      uint32_t dt = micros() - t0;
      ringPop();
      if (jr != JDR_OK) { badFrames++; continue; }
      tDecAcc += dt; tDecN++; if (dt > tDecMax) tDecMax = dt;
      xQueueSend(readyQ, &idx, portMAX_DELAY);
      break;
    }
  }
}

// ---- analog TV "snow": grey noise per strip (xorshift) + rolling bright/dark bands ----
static uint16_t grey565[256];
static uint32_t xs = 2463534242u;
static inline uint32_t xr() { xs ^= xs << 13; xs ^= xs >> 17; xs ^= xs << 5; return xs; }
void drawSnow() {
  static bool init = false; static uint32_t phase = 0;
  if (!init) { for (int g = 0; g < 256; g++) grey565[g] = ((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3); init = true; }
  phase += 7;
  int band1 = (phase) % (DH + 60) - 30, band2 = (phase * 3 / 2 + 120) % (DH + 60) - 30;
  for (int y = 0, k = 0; y < DH; y += CH, k ^= 1) {
    int h = min(CH, DH - y);
    uint16_t* d = dmaBuf[k];
    for (int r = 0; r < h; r++) {
      int yy = y + r;
      int bias = 0;
      int d1 = abs(yy - band1); if (d1 < 14) bias += (14 - d1) * 6;     // bright rolling band
      int d2 = abs(yy - band2); if (d2 < 8) bias -= (8 - d2) * 8;       // dark band
      if ((xr() & 31) == 0) bias += 60;                                  // occasional bright line
      for (int x = 0; x < DW; x += 4) {
        uint32_t v = xr();
        for (int q = 0; q < 4; q++) { int g = (int)((v >> (q * 8)) & 0xFF) * 3 / 4 + bias; g = g < 0 ? 0 : g > 255 ? 255 : g; d[r * DW + x + q] = grey565[g]; }
      }
    }
    tft.pushImage(0, y, DW, h, d);
  }
}

#define RETRO_SNOW cfgSnow     // on-video snow strength 0..10 (3 = ~6 speckles/row)
#define RETRO_BAND_H cfgBand   // rolling band height px
// ---- optional retro effect on video (BOOT short press toggles, saved in NVS "tv/fx") ----
void retroFx(uint16_t* f) {
  if (!grey565[255]) for (int g = 0; g < 256; g++) grey565[g] = ((g >> 3) << 11) | ((g >> 2) << 5) | (g >> 3);
  static uint32_t roll = 0; roll = (roll + 3) % DH;
  if (cfgScan) for (int y = 1; y < DH; y += 2) {      // faint scanlines: odd rows at ~75%
    uint16_t* r = f + y * DW;
    for (int x = 0; x < DW; x++) { uint16_t c = r[x]; r[x] = c - ((c >> 2) & 0x39E7); }
  }
  for (int y = 0; y < DH; y++) {                      // snow speckles: RETRO_SNOW*2 per row
    uint16_t* r = f + y * DW;
    for (int q = 0; q < RETRO_SNOW * 2; q++) {
      uint32_t v = xr(); int x = (v & 0xFFFF) % DW; int g = 120 + ((v >> 16) & 0x87);   // grey..white
      if ((v >> 24) < 40) g = 255;                                                      // sparkles
      r[x] = grey565[g];
      if ((v & 0x3000000) == 0 && x + 1 < DW) r[x + 1] = grey565[g * 3 / 4];             // some 2-px specks
    }
  }
  for (int b = 0; b < RETRO_BAND_H; b++) {            // rolling interference band, brightest in middle
    int y = (roll + b) % DH; uint16_t* r = f + y * DW;
    uint16_t add = (b == 0 || b == RETRO_BAND_H - 1) ? 0x1082 : 0x3186;
    for (int x = 0; x < DW; x++) r[x] |= add;
  }
  if ((xr() & 63) == 0) {                             // occasional horizontal jitter band
    int y0 = xr() % (DH - 8), sh = 2 + (xr() & 3);
    for (int y = y0; y < y0 + 8; y++) { uint16_t* r = f + y * DW; memmove(r + sh, r, (DW - sh) * 2); }
  }
}
void checkBootButton() {
  static uint32_t downT = 0; static bool was = false;
  bool now = digitalRead(0) == LOW;
  while (Serial.available()) { if (Serial.read() == 'f') { fxOn = !fxOn; Serial.printf("retro fx %s (serial)\n", fxOn ? "ON" : "OFF"); } }   // test toggle, not saved
  if (now && !was) downT = millis();
  if (!now && was && millis() - downT > 40 && millis() - downT < 1500) {
    fxOn = !fxOn; saveCfg();
    Serial.printf("retro fx %s\n", fxOn ? "ON" : "OFF");
  }
  was = now;
}

static uint32_t tDec = 0, tScale = 0, tPush = 0, tMax = 0, tN = 0;
void loop() {                        // core 1: paced decode + scale + logo + push
  static bool buffering = true, firstPlay = true;
  static uint32_t nextT = 0, lastP = 0, lastBar = 0;
  checkBootButton();
  { // A/V watchdog: runaway latency, stuck desync or no audio while video plays -> flush both, reconnect
    static uint32_t lastReset = 0, errSince = 0, muteSince = 0, lastChk = 0; uint32_t n = millis();
    if (n - lastChk >= 250) { lastChk = n;
      const char* why = NULL;
      if (videoPlaying) {
        if (abs(avErrMs) > 2000 && aLatMs > 0) { if (!errSince) errSince = n; } else errSince = 0;
        if (!aPlaying) { if (!muteSince) muteSince = n; } else muteSince = 0;
        if (vLatMs <= 1000) why = "video latency invalid (<= 1 s)";
        else if (vLatMs > 12000) why = "video latency > 12 s";
        else if (aLatMs > 12000 && aPlaying) why = "audio latency > 12 s";
        else if (errSince && n - errSince > 5000) why = "sync error > 2 s for 5 s";
        else if (muteSince && n - muteSince > 10000) why = "no audio for 10 s";
      } else { errSince = 0; muteSince = 0; }
      if (why && (!lastReset || n - lastReset > 20000)) {
        lastReset = n; errSince = muteSince = 0;
        Serial.printf("AV reset: %s (vlat %d alat %d err %d audio %d)\n", why, vLatMs, aLatMs, avErrMs, (int)aPlaying);
        while (rCount) ringPop();
        int ix; while (xQueueReceive(readyQ, &ix, 0) == pdTRUE) xQueueSend(freeQ, &ix, 0);
        aFlushReq = true; aReconnect = true; reconnectReq = true;
        buffering = true; videoPlaying = false; pDelay = 0; vLatMs = 0; aLatMs = 0; avErrMs = 0; rebuffers++;
        return;
      }
    }
  }
  float arr = arrivalMs;
  int cnt = rCount + (int)uxQueueMessagesWaiting(readyQ);
  uint32_t bufMs = (uint32_t)(cnt * arr);
  uint32_t needMs = rebuffers ? REFILL_MS : START_MS;
  bool full = cnt >= NREC - 2 || rBytes > ARENA_SZ - 64 * 1024;
  if (buffering) {
    if (firstPlay && millis() - lastBar > 200) { lastBar = millis(); splashProgress(min(bufMs, needMs), needMs); }
    if (!firstPlay) drawSnow();          // rebuffering / no stream: analog snow instead of frozen frame
    if (bufMs < needMs && !full) { if (firstPlay) delay(10); return; }
    buffering = false; videoPlaying = true; videoEverPlayed = true;
    if (firstPlay) { firstPlay = false; uint32_t t = millis(); while (millis() - t < 400) drawSnow(); }   // static flash
    nextT = millis();
    Serial.printf("play start: %d frames, %u ms buffered (rebuf %u)\n", cnt, bufMs, rebuffers);
  }
  if (cnt == 0) { buffering = true; videoPlaying = false; pDelay = 0; vLatMs = 0; rebuffers++; Serial.println("buffer empty -> rebuffer"); return; }
  // shared-clock playout: show frame at stamp + pDelay (audio uses the same delay)
  int idx;
  if (xQueuePeek(readyQ, &idx, pdMS_TO_TICKS(40)) != pdTRUE) return;    // decoder slightly late: retry
  uint32_t frT = decT[idx];
  if (pDelay == 0) pDelay = (int32_t)(millis() - frT);
  int32_t wait = (int32_t)(frT + pDelay - millis());
  if (wait > 0) { delay(wait > 50 ? 50 : wait); return; }
  if (wait < -250) { pDelay += -wait; clockShifts++; }                 // stall: shift clock, never fast-forward
  if (pDelay < 3000) pDelay = 3000; else if (pDelay > 11000) pDelay = 11000;   // keep delay sane (3..11 s)
  xQueueReceive(readyQ, &idx, 0);
  uint32_t t0 = micros(), t1 = t0;
  scaleFrame(srcBufs[idx]);
  xQueueSend(freeQ, &idx, 0);
  if (fxOn) retroFx(fb);
  drawLogo(fb);
  drawTemp(fb);
  uint32_t t2 = micros();
  pushFrame();
  uint32_t t3 = micros();
  shown++; vLatMs = pDelay + 30;     // frame visible ~30 ms after its slot (push)
  { static uint32_t lastShow = 0; uint32_t n = millis(); if (lastShow && n - lastShow > 250) Serial.printf("[%lu] PLAY GAP %u ms (work %u ms, buf %d)\n", (unsigned long)n, n - lastShow, (t3 - t0) / 1000, cnt); lastShow = n; }
  tDec += t1 - t0; tScale += t2 - t1; tPush += t3 - t2; tN++; if (t3 - t0 > tMax) tMax = t3 - t0;
  uint32_t iv = (uint32_t)arr;
  if (bufMs < TARGET_MS - 1500 && pDelay < 11000) pDelay += 1;   // underfill: slow down; overfill handled by dropping frames   // ~1.2 % speed trim toward target fill
  uint32_t now = millis();
  // overfill: silently drop one oldest frame, at most every 700 ms
  static uint32_t lastDrop = 0;
  if ((bufMs > TARGET_MS + 1000 || rCount > NREC - 4 || rBytes > ARENA_SZ - 96 * 1024) && now - lastDrop > 700) { dropReq++; drops++; lastDrop = now; }
  bufSec = bufMs / 1000.0f;
  { static uint32_t fs = 0, fn = 0; if (!fs) { fs = millis(); fn = shown; } if (millis() - fs > 2000) { shownFps = (shown - fn) * 1000.0f / (millis() - fs); fs = millis(); fn = shown; } }
  if (millis() - lastP > 5000) {
    lastP = millis();
    Serial.printf("play buf %d fr %.1f s %u KB | shown %u rebuf %u drop %u | pace %u arr %.1f | dec(core0) %u | scale+fx %u push %u avg ms, core1 max %u ms, fx %d | audio %d buf %.1f und %u err %u skip %u | shifts %u vlat %d alat %d err %d r %.3f dmaund %u hiss %u ms\n",
      cnt, bufMs / 1000.0, (unsigned)(rBytes / 1024), shown, rebuffers, drops, iv, arr,
      tDecN ? tDecAcc / tDecN / 1000 : 0, tScale / tN / 1000, tPush / tN / 1000, tMax / 1000, fxOn, (int)aPlaying, aBufSec(), aUnder, aErrs, aSkips, clockShifts, vLatMs, aLatMs, avErrMs, aRatio, aDmaUnder, aHissMs);
    tDec = tScale = tPush = tMax = tN = 0; tDecAcc = tDecN = 0;
  }
}
