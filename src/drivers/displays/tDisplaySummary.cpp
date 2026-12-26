#include "displayDriver.h"

#ifdef T_DISPLAY

#include <OpenFontRender.h>
#include "tDisplaySummary.h"
#include "media/myFonts.h"
#include "monitor.h"
#include "version.h"

#define RGB565(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

static const uint16_t BG = RGB565(10, 12, 18);
static const uint16_t CARD = RGB565(24, 29, 40);
static const uint16_t TRACK = RGB565(46, 54, 70);
static const uint16_t GRAY = RGB565(142, 153, 172);
static const uint16_t WHITE = RGB565(244, 246, 250);
static const uint16_t ACCENT = RGB565(255, 176, 32);
static const uint16_t GREEN = RGB565(72, 214, 132);
static const uint16_t RED = RGB565(255, 88, 80);

static const int SCREEN_W = 320;
static const int SCREEN_H = 170;
static const int CARD_R = 9;

static TFT_eSPI *lcd;
static TFT_eSprite *canvas;
static OpenFontRender textFont;

struct Area { int x, y, w, h; };

static const Area AREA_TIME = {8, 2, 64, 24};
static const Area AREA_TEMP = {84, 2, 70, 24};
static const Area AREA_WIFI = {256, 2, 26, 24};
static const Area AREA_POOL = {288, 2, 26, 24};
static const Area CARD_HASH = {8, 28, 184, 86};
static const Area AREA_HASH = {16, 31, 170, 52};
static const Area AREA_BAR = {18, 101, 164, 6};
static const Area CARD_BTC = {200, 28, 112, 40};
static const Area CARD_BLOCKS = {200, 74, 112, 40};
static const Area CARD_STATS = {8, 120, 304, 46};

static const int STAT_W = 76;

static void push(const Area &a)
{
  canvas->pushSprite(a.x, a.y, a.x, a.y, a.w, a.h);
}

static int text(const char *value, int x, int y, int size, uint16_t color, uint16_t bg)
{
  textFont.setFontSize(size);
  textFont.drawString(value, x, y, color, bg);
  return x + textFont.getTextWidth("%s", value);
}

static void centered(const char *value, int x, int y, int size, uint16_t color, uint16_t bg)
{
  textFont.setFontSize(size);
  textFont.cdrawString(value, x, y, color, bg);
}

static void card(const Area &a)
{
  canvas->fillSmoothRoundRect(a.x, a.y, a.w, a.h, CARD_R, CARD, BG);
}

// Draws the text only when it differs from what is on screen.
static bool changed(String &shown, const String &value, bool force)
{
  if (!force && shown == value) return false;
  shown = value;
  return true;
}

static void slash(const Area &a)
{
  canvas->drawWideLine(a.x + 4, a.y + 4, a.x + a.w - 5, a.y + a.h - 4, 8, BG, BG);
  canvas->drawWideLine(a.x + 4, a.y + 4, a.x + a.w - 5, a.y + a.h - 4, 3, RED, BG);
}

// level: 0 = disconnected, 1 to 3 = signal strength
static void drawWifiIcon(int level)
{
  const Area &a = AREA_WIFI;
  const int cx = a.x + a.w / 2;
  const int cy = a.y + 19;
  canvas->fillRect(a.x, a.y, a.w, a.h, BG);
  for (int i = 1; i <= 3; ++i)
  {
    const int r = i * 5 + 1;
    const uint16_t color = level == 0 ? GRAY : i <= level ? WHITE : TRACK;
    canvas->drawSmoothArc(cx, cy, r, r - 2, 135, 225, color, BG);
  }
  canvas->fillSmoothCircle(cx, cy - 1, 2, level == 0 ? GRAY : WHITE, BG);
  if (level == 0) slash(a);
}

static void drawPoolIcon(bool connected)
{
  const Area &a = AREA_POOL;
  const uint16_t color = connected ? WHITE : GRAY;
  canvas->fillRect(a.x, a.y, a.w, a.h, BG);
  for (int i = 0; i < 2; ++i)
  {
    const int y = a.y + 4 + i * 9;
    canvas->fillSmoothRoundRect(a.x + 4, y, 18, 7, 2, color, BG);
    canvas->fillRect(a.x + 7, y + 3, 2, 2, BG);
    canvas->fillRect(a.x + 11, y + 3, 8, 1, BG);
  }
  if (!connected) slash(a);
}

static void drawBar(float progress, bool connected, bool highlight)
{
  const Area &a = AREA_BAR;
  canvas->fillRect(a.x, a.y, a.w, a.h, CARD);
  canvas->fillSmoothRoundRect(a.x, a.y, a.w, a.h, 3, connected ? TRACK : RGB565(34, 40, 53), CARD);
  if (highlight) progress = 1.0f;
  const int w = connected ? (int)(a.w * constrain(progress, 0.0f, 1.0f)) : 0;
  if (w >= a.h) canvas->fillSmoothRoundRect(a.x, a.y, w, a.h, 3, highlight ? GREEN : ACCENT, TRACK);
}

static void drawStat(int index, const char *label, const String &value, uint16_t color, String &shown, bool force)
{
  if (!changed(shown, value, force)) return;
  const Area a = {CARD_STATS.x + index * STAT_W + 2, CARD_STATS.y + 4, STAT_W - 4, 38};
  canvas->fillRect(a.x, a.y, a.w, a.h, CARD);
  int size = 18;
  textFont.setFontSize(size);
  while (size > 11 && textFont.getTextWidth("%s", value.c_str()) > (uint32_t)a.w - 4)
    textFont.setFontSize(--size);
  centered(value.c_str(), a.x + a.w / 2, a.y + (18 - size), size, color, CARD);
  centered(label, a.x + a.w / 2, a.y + 23, 11, GRAY, CARD);
  if (!force) push(a);
}

static void drawSummary(const summary_data &data, bool force)
{
  static String shownTime, shownTemp, shownHash, shownBlocks, shownWifi, shownPool;
  static String shownStats[4];

  if (force)
  {
    canvas->fillSprite(BG);
    card(CARD_HASH);
    card(CARD_BTC);
    card(CARD_BLOCKS);
    card(CARD_STATS);
    text("próxima share", AREA_BAR.x, 84, 11, GRAY, CARD);
    drawBar(data.shareProgress, data.poolConnected, false);
  }

  if (changed(shownTime, data.currentTime, force))
  {
    canvas->fillRect(AREA_TIME.x, AREA_TIME.y, AREA_TIME.w, AREA_TIME.h, BG);
    text(shownTime.c_str(), AREA_TIME.x + 4, AREA_TIME.y, 18, WHITE, BG);
    if (!force) push(AREA_TIME);
  }

  if (changed(shownTemp, String(data.temperature), force))
  {
    canvas->fillRect(AREA_TEMP.x, AREA_TEMP.y, AREA_TEMP.w, AREA_TEMP.h, BG);
    // The font has no degree sign
    int x = text(shownTemp.c_str(), AREA_TEMP.x, AREA_TEMP.y, 18, GRAY, BG);
    canvas->drawSmoothCircle(x + 4, AREA_TEMP.y + 7, 2, GRAY, BG);
    text("C", x + 9, AREA_TEMP.y, 18, GRAY, BG);
    if (!force) push(AREA_TEMP);
  }

  const int wifiLevel = !data.wifiConnected ? 0 : data.wifiRssi >= -60 ? 3 : data.wifiRssi >= -72 ? 2 : 1;
  if (changed(shownWifi, String(wifiLevel), force))
  {
    drawWifiIcon(wifiLevel);
    if (!force) push(AREA_WIFI);
  }

  if (changed(shownPool, String(data.poolConnected), force))
  {
    drawPoolIcon(data.poolConnected);
    if (!force) push(AREA_POOL);
  }

  if (changed(shownHash, data.hashRate, force))
  {
    canvas->fillRect(AREA_HASH.x, AREA_HASH.y, AREA_HASH.w, AREA_HASH.h, CARD);
    int x = text(shownHash.c_str(), AREA_HASH.x, AREA_HASH.y - 17, 58, ACCENT, CARD);
    text("KH/s", x + 8, AREA_HASH.y + 25, 18, GRAY, CARD);
    if (!force) push(AREA_HASH);
  }

  if (changed(shownBlocks, String(data.blocks), force))
  {
    const uint16_t color = data.blocks ? GREEN : WHITE;
    card(CARD_BTC);
    card(CARD_BLOCKS);
    // The reward amount is unknown to the device, so it never shows an estimate
    if (data.blocks == 0)
      text("0 BTC", CARD_BTC.x + 12, CARD_BTC.y + 3, 26, WHITE, CARD);
    else
      text("ver carteira", CARD_BTC.x + 10, CARD_BTC.y + 9, 16, GREEN, CARD);
    int x = text(shownBlocks.c_str(), CARD_BLOCKS.x + 12, CARD_BLOCKS.y + 3, 26, color, CARD);
    text(data.blocks == 1 ? "bloco" : "blocos", x + 8, CARD_BLOCKS.y + 13, 14, GRAY, CARD);
    if (!force) { push(CARD_BTC); push(CARD_BLOCKS); }
  }

  drawStat(0, "aceitas", String(data.accepted), GREEN, shownStats[0], force);
  drawStat(1, "recusadas", String(data.rejected), data.rejected ? RED : WHITE, shownStats[1], force);
  drawStat(2, "melhor", data.bestDiff, WHITE, shownStats[2], force);
  drawStat(3, "ligado", data.uptime, WHITE, shownStats[3], force);

  if (force) canvas->pushSprite(0, 0);
}

void summaryInit(TFT_eSPI &tft, TFT_eSprite &sprite)
{
  lcd = &tft;
  canvas = &sprite;
  textFont.setDrawer(sprite);
  if (textFont.loadFont(NotoSans_Bold, sizeof(NotoSans_Bold)))
    Serial.println("Summary font error");
}

#ifdef SCREEN_DUMP
static void dumpCanvas(const char *name);
#endif

void summaryDraw(unsigned long mElapsed, bool fullRedraw)
{
  static uint8_t shownRotation = 0xFF;
  summary_data data = getSummaryData(mElapsed);

  Serial.printf(">>> Accepted %u, rejected %u, blocks %u, %s Khashes, avg. hashrate %s KH/s\n",
                data.accepted, data.rejected, data.blocks, data.totalKHashes.c_str(), data.hashRate.c_str());

  const bool rotated = shownRotation != lcd->getRotation();
  shownRotation = lcd->getRotation();
  drawSummary(data, fullRedraw || rotated);

#ifdef SCREEN_DUMP
  static int draws = 0;
  if (++draws == 30) dumpCanvas("ao-vivo");
#endif
}

// Refreshes only the progress bar, twice a second. The monitor loop runs every 100 ms.
void summaryAnimate(unsigned long frame)
{
  static uint32_t lastAccepted = 0;
  static int highlightTicks = 0;
  static int shownState = -1;

  if (frame % 5 != 0) return;

  const uint32_t accepted = getAcceptedShares();
  if (accepted != lastAccepted)
  {
    if (accepted > lastAccepted) highlightTicks = 2;
    lastAccepted = accepted;
  }
  const bool highlight = highlightTicks > 0;
  if (highlight) highlightTicks--;

  const bool connected = isPoolOnline();
  const float progress = getShareProgress();
  const int state = !connected ? -2 : highlight ? 1000 : (int)(AREA_BAR.w * constrain(progress, 0.0f, 1.0f));
  if (state == shownState) return;
  shownState = state;
  drawBar(progress, connected, highlight);
  push(AREA_BAR);
}

void startupDraw(const char *status)
{
  canvas->fillSprite(BG);
  centered(MINER_NAME, SCREEN_W / 2, 36, 44, WHITE, BG);
  canvas->fillSmoothRoundRect(SCREEN_W / 2 - 28, 96, 56, 4, 2, ACCENT, BG);
  centered(status, SCREEN_W / 2, 110, 17, GRAY, BG);
  centered(CURRENT_VERSION, SCREEN_W / 2, 146, 11, TRACK, BG);
  canvas->pushSprite(0, 0);
}

#ifdef SCREEN_DUMP
static void dumpCanvas(const char *name)
{
  Serial.printf("@SCREEN %s\n", name);
  for (int y = 0; y < SCREEN_H; ++y)
  {
    uint16_t color = canvas->readPixel(0, y);
    int run = 0;
    for (int x = 0; x <= SCREEN_W; ++x)
    {
      const uint16_t c = x < SCREEN_W ? canvas->readPixel(x, y) : (uint16_t)~color;
      if (x < SCREEN_W && c == color) { run++; continue; }
      Serial.printf("%04x%03x", color, run);
      color = c;
      run = 1;
    }
    Serial.println();
    delay(4);
  }
  Serial.println("@END");
}

void dumpScreens()
{
  startupDraw("Conectando ao Wi-Fi");
  dumpCanvas("abertura");

  summary_data d = {"363", "0", "0.342", "04:12", "14:32", 67, 128, 0, 0, true, -55, true, 0.62f};
  drawSummary(d, true);
  dumpCanvas("normal");

  // Partial redraw over the previous state
  d.hashRate = "7"; d.currentTime = "--:--"; d.accepted = 129; d.wifiConnected = false; d.poolConnected = false; d.rejected = 2;
  drawSummary(d, false);
  drawBar(0.5f, false, false);
  dumpCanvas("sem-conexao");

  summary_data big = {"999", "0", "888.8K", "365d 23h", "23:58", 105, 99999, 99999, 88, true, -90, true, 1.0f};
  drawSummary(big, true);
  dumpCanvas("extremos");

  big.blocks = 0; big.wifiRssi = -65;
  drawSummary(big, true);
  drawBar(0, true, true);
  dumpCanvas("share-aceita");
}
#endif

#endif // T_DISPLAY
