#pragma once
// ---- audio: MP3 48 kbps mono -> libhelix -> resampler (A/V sync) -> IDF I2S (big DMA) -> MAX98357A ----
// Sync: every MP3 chunk and every JPEG frame is stamped with millis() at arrival; both are played with
// the same delay from arrival (video delay + cfgAvOff). Small error -> +-3% resampling; big -> skip / hiss.
#include <AudioGeneratorMP3.h>   // pulls ESP8266Audio into the build (libhelix)
#include "libhelix-mp3/mp3dec.h"
#include <driver/i2s_std.h>
#define A_BCLK 4
#define A_LRC 5
#define A_DIN 6
#define ARING_SZ (96 * 1024)             // ~16 s at 48 kbps (PSRAM is 2 MB)
#define DMA_DESC 8
#define DMA_FRAMES 1000                  // 8 x 1000 frames = ~180 ms of output queue at 44.1 kHz
static uint8_t* aring; static volatile uint32_t aW = 0, aR = 0;   // free-running counters
static volatile float aBitrate = 6000.0f;  // bytes/s (EMA)
static volatile bool aPlaying = false, aReconnect = false, aFlushReq = false;
static volatile uint32_t aUnder = 0, aErrs = 0, aSkips = 0, aDmaUnder = 0, aHissMs = 0; static volatile int aRate = 0;
static volatile int aLatMs = 0, avErrMs = 0;
static volatile float aRatio = 1.0f;
#define ATS_N 512                        // arrival stamps of MP3 chunks: byte position (end) + millis
static uint32_t atsPos[ATS_N], atsT[ATS_N]; static volatile uint32_t atsW = 0;
static i2s_chan_handle_t tx;
static inline uint32_t aFill() { return aW - aR; }
static inline float aBufSec() { return aFill() / aBitrate; }
String audioUrl() { String u = streamUrl(); int i = u.indexOf("metr.mjpg"); if (i >= 0) u = u.substring(0, i) + "metr.mp3" + u.substring(i + 9); return u; }
// arrival time of the byte at stream position p
uint32_t arrivalOf(uint32_t p) {
  uint32_t w = atsW, n = w < ATS_N ? w : ATS_N;
  for (uint32_t k = n; k > 0; k--) {          // newest -> oldest, find oldest chunk whose end > p
    uint32_t i = (w - k) % ATS_N;
    if ((int32_t)(atsPos[i] - p) > 0) return atsT[i];
  }
  return millis();
}

void aNetTask(void*) {
  static uint8_t buf[2048];
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) { delay(2000); continue; }
    HTTPClient http; http.setTimeout(10000); http.useHTTP10(true);
    String url = audioUrl(); http.begin(url); int code = http.GET();
    Serial.printf("AUDIO GET %s -> %d\n", url.c_str(), code);
    if (code != 200) { http.end(); delay(3000); continue; }
    WiFiClient* s = http.getStreamPtr(); s->setNoDelay(true); aReconnect = false;
    static Anchor an; an.reset(); uint32_t base = aW;
    uint32_t t = millis(), tb = millis(), nb = 0;
    while (s->connected() && !aReconnect) {
      int a = s->available();
      if (a <= 0) { if (millis() - t > 5000) break; delay(3); continue; }
      int r = s->read(buf, a > (int)sizeof buf ? sizeof buf : a); if (r <= 0) continue;
      t = millis(); nb += r;
      if (aFill() + r > ARING_SZ) { aR += r + 4096; aSkips++; }        // overflow: drop oldest
      for (int i = 0; i < r; i++) aring[(aW + i) % ARING_SZ] = buf[i];
      aW += r;
      int32_t c = (int32_t)((uint64_t)(aW - base) * 1000 / 6000);    // CBR 48 kbps = 6000 B/s
      atsPos[atsW % ATS_N] = aW; atsT[atsW % ATS_N] = (uint32_t)(c + an.update((int32_t)t - c, 2)); atsW++;
      if (millis() - tb > 10000) { float br = nb * 1000.0f / (millis() - tb); if (br > 2000 && br < 40000) aBitrate = aBitrate * 0.7f + br * 0.3f; nb = 0; tb = millis(); }
    }
    http.end(); delay(500);
  }
}

static bool IRAM_ATTR onQOvf(i2s_chan_handle_t, i2s_event_data_t*, void*) { aDmaUnder++; return false; }
static void i2sStart(int rate) {
  if (tx) { i2s_channel_disable(tx); i2s_del_channel(tx); tx = NULL; }
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = DMA_DESC; cc.dma_frame_num = DMA_FRAMES; cc.auto_clear = true;
  i2s_new_channel(&cc, &tx, NULL);
  i2s_std_config_t sc = { .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(rate),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = (gpio_num_t)A_BCLK, .ws = (gpio_num_t)A_LRC, .dout = (gpio_num_t)A_DIN, .din = I2S_GPIO_UNUSED,
                  .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false } } };
  i2s_channel_init_std_mode(tx, &sc);
  i2s_event_callbacks_t cb = {}; cb.on_send_q_ovf = onQOvf; i2s_channel_register_event_callback(tx, &cb, NULL);
  i2s_channel_enable(tx);
}

// ---- output stage: music/hiss crossfade with ~20 ms ramps, volume, stereo dup ----
enum { M_SILENT, M_MUSIC, M_HISS };
static int32_t envM = 0, envN = 0;       // Q15 envelopes
static uint32_t nx = 22222u; static int32_t nlp = 0;
static int16_t obuf[1200 * 2];
static int outRate = 44100;
void emit(const int16_t* mono, int n, int mode) {
  int rampStep = 32768 / (outRate / 50);  // 20 ms
  int tM = mode == M_MUSIC ? 32768 : 0, tN = (mode == M_HISS && cfgHiss && cfgHissVol > 0) ? 32768 : 0; int hv = cfgHissVol;
  int v = cfgMute ? 0 : cfgVolume; int32_t g = v * v * 65536 / 10000;   // quadratic volume
  if (mode == M_HISS) aHissMs += n * 1000 / outRate;
  while (n > 0) {
    int m = n > 1200 ? 1200 : n;
    for (int i = 0; i < m; i++) {
      envM += envM < tM ? rampStep : (envM > tM ? -rampStep : 0); if (envM < 0) envM = 0; if (envM > 32768) envM = 32768;
      envN += envN < tN ? rampStep : (envN > tN ? -rampStep : 0); if (envN < 0) envN = 0; if (envN > 32768) envN = 32768;
      int32_t s = mono ? ((int32_t)mono[i] * envM) >> 15 : 0;
      if (envN) {                         // soft hiss: white noise, slight low-pass, ~ -20 dBFS
        nx ^= nx << 13; nx ^= nx >> 17; nx ^= nx << 5;
        int32_t w = (int16_t)(nx & 0xFFFF); nlp += (w - nlp) >> 1;
        s += ((nlp * hv / 300) * envN) >> 15;   // hv 30 -> ~ -20 dBFS, relative to main volume
      }
      s = (s * g) >> 16; if (s > 32767) s = 32767; if (s < -32768) s = -32768;
      obuf[2 * i] = obuf[2 * i + 1] = (int16_t)s;
    }
    size_t wr; i2s_channel_write(tx, obuf, m * 4, &wr, portMAX_DELAY);   // blocks -> paces playback
    if (mono) mono += m; n -= m;
  }
}

static uint8_t ain[MAINBUF_SIZE * 2]; static int ainN = 0;
static void aRefill() {
  int want = sizeof ain - ainN; int have = aFill(); if (want > have) want = have;
  for (int i = 0; i < want; i++) ain[ainN + i] = aring[(aR + i) % ARING_SZ];
  aR += want; ainN += want;
}
void aPlayTask(void*) {
  HMP3Decoder dec = MP3InitDecoder();
  static int16_t pcm[1152 * 2], mono[1152], rs[1300];
  i2sStart(44100);
  bool synced = false; float phase = 0, latS = 0; int16_t prev = 0; bool inGap = false, everSynced = false;
  for (;;) {
    if (aFlushReq) { aR = aW; ainN = 0; synced = false; latS = 0; phase = 0; inGap = false; aPlaying = false; aFlushReq = false; }
    if (!videoPlaying || vLatMs == 0) { synced = false; aPlaying = false; emit(NULL, 441, videoEverPlayed ? M_HISS : M_SILENT); continue; }  // splash: silent; video rebuffer (snow): hiss
    int dmaMs = DMA_DESC * DMA_FRAMES * 1000 / outRate;
    int target = vLatMs + cfgAvOff;                       // desired audio latency from arrival
    if (aFill() + ainN < 600) { if (!inGap) { aUnder++; inGap = true; } aPlaying = false; emit(NULL, 441, M_HISS); continue; }
    int lat = (int)(millis() - arrivalOf(aR - ainN)) + dmaMs;
    latS = synced ? latS + (lat - latS) / 64.0f : lat;     // ~2 s average
    int e = (int)latS - target; aLatMs = (int)latS; avErrMs = e;
    if (e < (synced ? -1000 : -30)) {                      // audio too early: wait (silence at start, hiss later)
      aPlaying = false; emit(NULL, 441, everSynced ? M_HISS : M_SILENT); continue;
    }
    if (e > (synced ? 1000 : 150)) {                                        // audio far behind: jump forward
      uint32_t skip = (uint32_t)((e - 50) * aBitrate / 1000); if (skip > aFill()) skip = aFill();
      aR += skip; ainN = 0; aSkips++; emit(NULL, 441, synced ? M_HISS : M_SILENT); synced = false; continue;
    }
    if (!synced) { synced = true; everSynced = true; Serial.printf("audio synced: lat %d ms, video %d ms, err %d\n", lat, vLatMs, e); }
    aRefill();
    int off = MP3FindSyncWord(ain, ainN);
    if (off < 0) { ainN = 0; continue; }
    unsigned char* p = ain + off; int left = ainN - off;
    int err = MP3Decode(dec, &p, &left, pcm, 0);
    if (err) {
      if (err == ERR_MP3_INDATA_UNDERFLOW || err == ERR_MP3_MAINDATA_UNDERFLOW) { memmove(ain, p, left); ainN = left; if (aFill() == 0) emit(NULL, 441, M_HISS); continue; }
      aErrs++; emit(NULL, 600, M_HISS);                   // corrupt frame: mask with hiss
      int k = (ainN - off > 1) ? 1 : 0; memmove(ain, ain + off + k, ainN - off - k); ainN -= off + k; continue;
    }
    memmove(ain, p, left); ainN = left; inGap = false;
    MP3FrameInfo fi; MP3GetLastFrameInfo(dec, &fi);
    if (fi.samprate > 0 && fi.samprate != outRate) { i2sStart(fi.samprate); outRate = fi.samprate; }
    aRate = fi.samprate; aPlaying = true;
    int ch = fi.nChans < 1 ? 1 : fi.nChans, n = fi.outputSamps / ch;
    for (int i = 0; i < n; i++) mono[i] = ch == 2 ? ((int32_t)pcm[2 * i] + pcm[2 * i + 1]) / 2 : pcm[i];
    // fine sync: e>0 (audio late) -> play faster; +-2 % max, 100 ms error -> 0.7 %
    int ee = e > 30 ? e - 30 : (e < -30 ? e + 30 : 0);   // 30 ms deadband
    float r = 1.0f + ee / 10000.0f; if (r > 1.02f) r = 1.02f; if (r < 0.98f) r = 0.98f; aRatio = r;
    int o = 0; float pos = phase;                         // linear-interp resampler, x[-1] = prev
    while (pos < n - 1 && o < 1300) { int k = (int)floorf(pos); float f = pos - k; int16_t a = k < 0 ? prev : mono[k], b = mono[k + 1]; rs[o++] = a + (int16_t)((b - a) * f); pos += r; }
    phase = pos - n; prev = mono[n - 1];
    emit(rs, o, M_MUSIC);
  }
}
void audioBegin() {
  aring = (uint8_t*)ps_malloc(ARING_SZ);
  if (!aring) { Serial.println("audio ring alloc FAILED"); return; }
  xTaskCreatePinnedToCore(aNetTask, "anet", 6144, NULL, 2, NULL, 0);
  xTaskCreatePinnedToCore(aPlayTask, "aplay", 12288, NULL, 3, NULL, 1);   // core 1, preempts video loop briefly
}
