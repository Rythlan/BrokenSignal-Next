#include "UI.h"
#include "Player.h"
#include "Radio.h"
#include "UsbMsc.h"
#include "Utils.h"

static int textW(const char *s, uint8_t font) {
  const lgfx::v1::IFont *f = (font == 2)
                                 ? (const lgfx::v1::IFont *)&fonts::Font2
                                 : (const lgfx::v1::IFont *)&fonts::Font0;
  return M5Cardputer.Display.textWidth(s, f);
}
static int textW(const String &s, uint8_t font) {
  return textW(s.c_str(), font);
}

static String fitText(const String &s, uint8_t font, int maxW) {
  if (maxW <= 0)
    return String();
  if (textW(s, font) <= maxW)
    return s;
  String t = s;
  while (t.length() > 0) {
    String cand = t + ">";
    if (textW(cand, font) <= maxW)
      return cand;
    t.remove(t.length() - 1, 1);
  }
  return String(">");
}

static String prettyTitle(String s) {
  String orig = s;
  int dot = s.lastIndexOf('.');
  if (dot > 0)
    s = s.substring(0, dot);
  int i = 0;
  while (i < (int)s.length() && s[i] >= '0' && s[i] <= '9')
    i++;
  if (i > 0) {
    int j = i;
    while (j < (int)s.length() && (s[j] == '_' || s[j] == '-' || s[j] == ' '))
      j++;
    if (j > i)
      s = s.substring(j);
  }
  s.replace('_', ' ');
  s.trim();
  if (s.length() == 0)
    s = orig;
  return s;
}

template <typename G>
static void boxRect(G &g, int x, int y, int w, int h, uint16_t col) {
  g.fillRect(x, y, w, 1, col);
  g.fillRect(x, y + h - 1, w, 1, col);
  g.fillRect(x, y + 1, 1, h - 2, col);
  g.fillRect(x + w - 1, y + 1, 1, h - 2, col);
}

template <typename G>
static int drawTagBox(G &g, int x, int y, const char *label, uint16_t bg,
                      uint16_t fg, int h = 12) {
  int w = textW(label, 1) + 10;
  g.fillRect(x, y, w, h, bg);
  g.setTextDatum(middle_center);
  g.setTextColor(fg);
  g.drawString(label, x + w / 2, y + h / 2, 1);
  return w;
}

template <typename G>
static int drawOutlineTag(G &g, int x, int y, const char *label,
                          uint16_t border, uint16_t fg) {
  int w = textW(label, 1) + 10;
  boxRect(g, x, y, w, 12, border);
  g.setTextDatum(middle_center);
  g.setTextColor(fg);
  g.drawString(label, x + w / 2, y + 6, 1);
  return w;
}

template <typename G>
static void drawProgressBar(G &g, int x, int y, int w, int h, float prog) {
  g.fillRect(x, y, w, h, T->barBg);
  int fw = (int)(w * prog + 0.5f);
  if (fw > w)
    fw = w;
  if (fw > 0) {
    g.fillRect(x, y, fw, h, T->accent1);
    if (fw >= 2)
      g.fillRect(x + fw - 2, y, 2, h, T->accent2);
  }
}

static int wrapTitle(const String &text, int maxW, String lines[2]) {
  lines[0] = "";
  lines[1] = "";
  int len = (int)text.length();
  int pos = 0;
  while (pos < len) {
    while (pos < len && text[pos] == ' ')
      pos++;
    int start = pos;
    while (pos < len && text[pos] != ' ')
      pos++;
    if (pos == start)
      break;
    String word = text.substring(start, pos);
    if (lines[0].length() == 0) {
      lines[0] = word;
    } else if (textW(lines[0] + " " + word, 2) <= maxW) {
      lines[0] += " ";
      lines[0] += word;
    } else if (lines[1].length() == 0) {
      lines[1] = word;
    } else {
      lines[1] += " ";
      lines[1] += word;
    }
  }
  if (lines[0].length() == 0)
    return 0;
  lines[0] = fitText(lines[0], 2, maxW);
  if (lines[1].length() > 0) {
    lines[1] = fitText(lines[1], 2, maxW);
    return 2;
  }
  return 1;
}

static int fullTrackIndex() {
  int n = (int)items.size();
  if (currentTrack >= 0 && currentTrack < n && !items[currentTrack].isFolder)
    return currentTrack;
  if (selectedItem >= 0 && selectedItem < n && !items[selectedItem].isFolder)
    return selectedItem;
  return -1;
}

static int countTracks() {
  int n = 0;
  for (int i = 0; i < (int)items.size(); i++)
    if (!items[i].isFolder)
      n++;
  return n;
}

static int trackOrdinal(int idx) {
  int n = 0;
  for (int i = 0; i <= idx && i < (int)items.size(); i++)
    if (!items[i].isFolder)
      n++;
  return n;
}

static int listRowH(const BrowserItem &it) { return it.isFolder ? 11 : 14; }

void drawSplash(const char *statusLine) {
  auto &D = M5Cardputer.Display;
  const uint16_t bg = rgb(8, 5, 20);
  const uint16_t ink = rgb(8, 4, 18);
  const uint16_t pink = rgb(255, 45, 130);
  const uint16_t cyan = rgb(0, 226, 255);
  const uint16_t violet = rgb(125, 72, 255);
  const uint16_t ice = rgb(242, 240, 255);
  const uint16_t skyTop = rgb(15, 8, 34);
  const uint16_t skyMid = rgb(24, 10, 48);
  const uint16_t skyLow = rgb(43, 13, 66);
  const uint16_t halo = rgb(68, 22, 100);
  const uint16_t floorBg = rgb(7, 4, 17);
  const uint16_t grid = rgb(70, 28, 96);

  D.fillScreen(bg);

  // top rail: brand tag + tiny fork credit
  drawTagBox(D, 8, 3, "BS-NEXT", pink, ink, 11);
  D.setTextDatum(middle_right);
  D.setTextColor(rgb(122, 197, 224));
  D.drawString("// RYTHLAN FORK", SCREEN_W - 8, 9, 1);
  D.fillRect(0, 17, SCREEN_W, 1, rgb(42, 24, 80));
  D.fillRect(8, 17, 54, 1, pink);
  D.fillRect(SCREEN_W - 80, 17, 72, 1, cyan);

  // night sky: blocky bands + pixel stars
  D.fillRect(0, 18, SCREEN_W, 22, skyTop);
  D.fillRect(0, 40, SCREEN_W, 24, skyMid);
  D.fillRect(0, 64, SCREEN_W, 30, skyLow);
  D.fillRect(20, 23, 1, 1, rgb(90, 76, 140));
  D.fillRect(61, 21, 2, 1, rgb(168, 72, 140));
  D.fillRect(94, 26, 1, 1, rgb(90, 170, 200));
  D.fillRect(139, 22, 1, 1, rgb(90, 76, 140));
  D.fillRect(226, 24, 1, 1, rgb(90, 170, 200));
  D.fillRect(222, 43, 2, 1, rgb(168, 72, 140));
  D.fillRect(228, 64, 1, 1, rgb(90, 76, 140));
  D.fillRect(224, 74, 1, 1, rgb(90, 170, 200));

  // blocky synthwave sun
  const int sunX = 188, sunY = 54;
  for (int dy = -27; dy <= 27; dy++) {
    int hw = 0;
    while ((hw + 1) * (hw + 1) + dy * dy <= 27 * 27)
      hw++;
    hw &= ~1;
    D.fillRect(sunX - hw, sunY + dy, hw * 2 + 1, 1, halo);
  }
  for (int dy = -24; dy <= 24; dy++) {
    int hw = 0;
    while ((hw + 1) * (hw + 1) + dy * dy <= 24 * 24)
      hw++;
    hw &= ~1;
    if (dy >= 2) {
      int slit = (dy - 2) % 6;
      if (slit == 0 || slit == 1)
        continue;
    }
    uint16_t col;
    if (dy < -10)
      col = rgb(255, 72, 172);
    else if (dy < 0)
      col = rgb(255, 98, 152);
    else if (dy < 8)
      col = rgb(255, 132, 136);
    else if (dy < 15)
      col = rgb(255, 166, 118);
    else
      col = rgb(255, 205, 118);
    D.fillRect(sunX - hw, sunY + dy, hw * 2 + 1, 1, col);
  }

  // two-line pixel wordmark with cyan/magenta split
  D.setTextSize(2, 2);
  D.setTextDatum(middle_left);
  const char *titleLines[2] = {"BROKEN", "SIGNAL"};
  const int titleY[2] = {42, 70};
  for (int i = 0; i < 2; i++) {
    D.setTextColor(pink);
    D.drawString(titleLines[i], 18, titleY[i] + 2, 2);
    D.setTextColor(cyan);
    D.drawString(titleLines[i], 14, titleY[i] - 2, 2);
    D.setTextColor(ice);
    D.drawString(titleLines[i], 16, titleY[i], 2);
  }
  D.setTextSize(1, 1);

  // title underline + NEXT badge
  D.fillRect(16, 86, 56, 2, pink);
  D.fillRect(76, 86, 24, 2, cyan);
  D.fillRect(104, 86, 16, 2, violet);
  int nextW = textW("NEXT", 1) + 10;
  drawTagBox(D, sunX - nextW / 2, 82, "NEXT", cyan, ink, 11);

  // neon horizon + perspective grid floor
  D.fillRect(0, 94, SCREEN_W, 1, cyan);
  D.fillRect(0, 95, SCREEN_W, 1, pink);
  D.fillRect(0, 96, SCREEN_W, 24, floorBg);
  D.fillRect(0, 99, SCREEN_W, 1, rgb(124, 38, 116));
  D.fillRect(0, 103, SCREEN_W, 1, rgb(96, 32, 106));
  D.fillRect(0, 108, SCREEN_W, 1, grid);
  D.fillRect(0, 114, SCREEN_W, 1, rgb(52, 24, 82));
  for (int i = 0; i <= 8; i++)
    D.drawLine(120, 96, i * 30, 119, i == 4 ? rgb(104, 36, 116) : grid);

  // status bar
  D.fillRect(0, 120, SCREEN_W, 15, bg);
  D.fillRect(0, 120, SCREEN_W, 1, rgb(70, 28, 102));
  D.fillRect(8, 120, 32, 1, pink);
  D.fillRect(SCREEN_W - 40, 120, 32, 1, cyan);
  D.setTextDatum(middle_center);
  D.setTextColor(rgb(208, 230, 250));
  D.drawString(statusLine, SCREEN_W / 2, 128, 1);
}
void drawAll() {
  if (usbMode) {
    drawUsbAll();
    return;
  }
  if (webRadioMode) {
    drawRadioAll();
    return;
  }
  if (fullPlayerMode) {
    drawFullPlayer();
    pumpAudio();
    return;
  }
  drawHeader();
  pumpAudio();
  drawTrackList();
  pumpAudio();
  drawStatus();
}

void showHdrMsg(const char *msg) {
  strncpy(hdrMsg, msg, sizeof(hdrMsg) - 1);
  hdrMsg[sizeof(hdrMsg) - 1] = '\0';
  hdrMsgEnd = millis() + 1000;
  if (webRadioMode)
    drawRadioHeader();
  else if (fullPlayerMode)
    drawFullPlayer();
  else
    drawHeader();
}

void showToast() {
  int tw = SCREEN_W - 40, th = 18, tx = 20, ty = (SCREEN_H - th) / 2;
  M5Cardputer.Display.fillRect(tx, ty, tw, th, T->accent1);
  M5Cardputer.Display.setTextColor(T->bg);
  M5Cardputer.Display.setTextDatum(middle_center);
  M5Cardputer.Display.drawString(T->name, SCREEN_W / 2, ty + th / 2, 1);
  toastActive = true;
  toastEnd = millis() + 750;
}

void cycleRepeat() {
  repeatMode = (repeatMode + 1) % 3;
  settingsDirty = true;
  settingsDirtyMs = millis();
  const char *labels[] = {"REPEAT OFF", "REPEAT ONE", "REPEAT ALL"};
  showHdrMsg(labels[repeatMode]);
}

void toggleShuffle() {
  shuffleOn = !shuffleOn;
  settingsDirty = true;
  settingsDirtyMs = millis();
  showHdrMsg(shuffleOn ? "SHUFFLE ON" : "SHUFFLE OFF");
}

void setTheme(uint8_t idx) {
  if (idx >= THEME_COUNT)
    return;
  themeIdx = idx;
  T = THEMES[idx];
  settingsDirty = true;
  settingsDirtyMs = millis();
  drawAll();
  showToast();
}

void toggleScreen() {
  screenOn = !screenOn;
  M5Cardputer.Display.setBrightness(screenOn ? screenBrightness : 0);
  if (screenOn) {
    lastActivityMs = millis();
    drawAll();
  }
}

void wakeScreen() {
  screenOn = true;
  M5Cardputer.Display.setBrightness(screenBrightness);
  lastActivityMs = millis();
  drawAll();
}

void drawHeader() {
#define D headerCanvas
  D.fillRect(0, 0, SCREEN_W, HEADER_H, T->bg);

  bool hasTrack = (currentTrack >= 0 && currentTrack < (int)items.size() &&
                   !items[currentTrack].isFolder);
  const char *tag;
  uint16_t tagBg;
  if (isPlaying) {
    tag = "PLAYING";
    tagBg = T->accent1;
  } else if (isPaused) {
    tag = "PAUSED";
    tagBg = T->textMid;
  } else {
    tag = "STOPPED";
    tagBg = T->textMid;
  }
  drawTagBox(D, 8, 3, tag, tagBg, T->bg, 10);

  int trackCount = 0, trackPos = 0;
  for (int i = 0; i < (int)items.size(); i++) {
    if (!items[i].isFolder) {
      trackCount++;
      if (i == currentTrack)
        trackPos = trackCount;
    }
  }
  if (trackCount > 0) {
    char countStr[12];
    snprintf(countStr, sizeof(countStr), "%d/%d", trackPos, trackCount);
    D.setTextDatum(middle_right);
    D.setTextColor(T->textDim);
    D.drawString(countStr, SCREEN_W - 8, 10, 1);
  }

  String title;
  if (hasTrack)
    title = prettyTitle(items[currentTrack].label);
  else if (isRecentView || viewFolder == "__RECENT__")
    title = "RECENT";
  else
    title = folderName(viewFolder, 32);
  title = fitText(title, 2, SCREEN_W - 16);
  D.setTextDatum(middle_left);
  D.setTextColor(T->textBright);
  D.drawString(title, 8, 22, 2);

  if (hdrMsgEnd > 0 && millis() < hdrMsgEnd) {
    int mw = textW(hdrMsg, 1) + 6;
    D.fillRect(SCREEN_W - mw - 2, 15, mw + 2, 14, T->bg);
    D.setTextDatum(middle_right);
    D.setTextColor(T->accent2);
    D.drawString(hdrMsg, SCREEN_W - 6, 22, 1);
  }

  D.fillRect(0, HEADER_H - 1, SCREEN_W, 1, T->barBg);
  headerCanvas.pushSprite(0, 0);
#undef D
}

static void drawListRow(int idx, int y, int h, int tNum) {
  auto &D = M5Cardputer.Display;
  const BrowserItem &it = items[idx];
  bool sel = (idx == selectedItem);
  bool play = (!it.isFolder && idx == currentTrack);
  bool pag = (it.path == "__PREV__" || it.path == "__MORE__");
  D.fillRect(0, y, SCREEN_W, h, sel ? T->selRow : T->bg);
  if (play)
    D.fillRect(0, y, 3, h, T->accent1);
  else if (sel)
    D.fillRect(0, y, 3, h, T->accent2);
  int mid = y + h / 2;
  if (pag) {
    D.setTextDatum(middle_center);
    D.setTextColor(sel ? T->accent2 : T->textMid);
    D.drawString(it.label, SCREEN_W / 2, mid, 1);
    return;
  }
  if (it.isFolder) {
    D.setTextDatum(middle_left);
    D.setTextColor(sel ? T->accent2 : T->accent3);
    D.drawString("/", 10, mid, 1);
    String lbl = fitText(it.label, 1, SCREEN_W - 28);
    D.setTextColor(T->accent3);
    D.drawString(lbl, 20, mid, 1);
  } else {
    D.setTextDatum(middle_left);
    char num[4];
    snprintf(num, sizeof(num), "%02d", tNum);
    D.setTextColor(play ? T->accent1 : T->textDim);
    D.drawString(num, 10, mid, 1);
    String lbl = fitText(it.label, 1, SCREEN_W - 34);
    D.setTextColor(play ? T->accent1 : (sel ? T->textBright : T->textMid));
    D.drawString(lbl, 28, mid, 1);
  }
}

void drawTrackList(bool clear) {
  auto &D = M5Cardputer.Display;
  const int areaY = LIST_Y;
  const int areaH = STATUS_Y - areaY;
  int n = (int)items.size();
  if (n == 0) {
    D.fillRect(0, HEADER_H, SCREEN_W, STATUS_Y - HEADER_H, T->bg);
    return;
  }
  if (clear)
    D.fillRect(0, HEADER_H, SCREEN_W, STATUS_Y - HEADER_H, T->bg);

  int totalH = 0;
  for (int i = 0; i < n; i++)
    totalH += listRowH(items[i]);

  int sel = selectedItem;
  if (sel < 0)
    sel = 0;
  if (sel >= n)
    sel = n - 1;

  int top = 0;
  if (totalH > areaH) {
    int selY = 0;
    for (int i = 0; i < sel; i++)
      selY += listRowH(items[i]);
    int selH = listRowH(items[sel]);
    top = selY - (areaH - selH) / 2;
    int maxTop = totalH - areaH;
    if (top < 0)
      top = 0;
    if (top > maxTop)
      top = maxTop;
    int k = 0, kY = 0, yy = 0;
    for (int i = 0; i < n; i++) {
      if (yy <= top) {
        k = i;
        kY = yy;
      } else {
        break;
      }
      yy += listRowH(items[i]);
    }
    while (k < n - 1 && selY + selH - kY > areaH) {
      kY += listRowH(items[k]);
      k++;
    }
    top = kY;
  }

  int tNum = 0;
  int startIdx = 0;
  int rowY = 0;
  if (totalH > areaH) {
    for (int i = 0; i < n; i++) {
      int h = listRowH(items[i]);
      if (rowY + h > top) {
        startIdx = i;
        break;
      }
      if (!items[i].isFolder)
        tNum++;
      rowY += h;
    }
  }

  D.setClipRect(0, areaY, SCREEN_W, areaH);
  int y = areaY + (rowY - top);
  for (int i = startIdx; i < n; i++) {
    int h = listRowH(items[i]);
    if (y >= STATUS_Y)
      break;
    if (!items[i].isFolder)
      tNum++;
    drawListRow(i, y, h, tNum);
    y += h;
  }
  if (y < STATUS_Y)
    D.fillRect(0, y, SCREEN_W, STATUS_Y - y, T->bg);
  D.clearClipRect();

  if (totalH > areaH) {
    int thH = max(10, areaH * areaH / totalH);
    if (thH > areaH)
      thH = areaH;
    int thY = areaY + (areaH - thH) * top / max(1, totalH - areaH);
    D.fillRect(SCREEN_W - 3, areaY, 3, areaH, T->barBg);
    D.fillRect(SCREEN_W - 3, thY, 3, thH, T->textMid);
  }
}

static void fullPlayerProgress(int idx, unsigned long &dur, unsigned long &el,
                               float &prog) {
  dur = 0;
  el = 0;
  if (idx == currentTrack && (isPlaying || isPaused)) {
    dur = trackDurationMs;
    el = pausedElapsedMs + (isPlaying ? millis() - trackStartMs : 0UL);
  } else if (idx >= 0) {
    dur = estimateDuration(idx);
  }
  if (el > dur && dur > 0)
    el = dur;
  prog = (dur > 0) ? min(1.0f, (float)el / (float)dur) : 0.0f;
}

static void fullPlayerFooterText(char *buf, size_t n) {
  int volPct = (volume * 100) / 255;
  if (batteryLevel >= 0)
    snprintf(buf, n, "VOL %d  BAT %d%%", volPct, batteryLevel);
  else
    snprintf(buf, n, "VOL %d  BAT --", volPct);
}

void drawStatus() {
  unsigned long elapsed =
      pausedElapsedMs + (isPlaying ? millis() - trackStartMs : 0UL);
  if (elapsed > trackDurationMs && trackDurationMs > 0)
    elapsed = trackDurationMs;
  float prog = (trackDurationMs > 0)
                   ? min(1.0f, (float)elapsed / (float)trackDurationMs)
                   : 0.0f;
  int volPct = (volume * 100) / 255;

  auto &S = statusCanvas;
  S.fillSprite(T->bg);
  S.fillRect(0, 0, SCREEN_W, 1, T->barBg);
  drawProgressBar(S, 8, 3, SCREEN_W - 16, 4, prog);

  S.setTextDatum(middle_left);
  S.setTextColor(T->accent2);
  S.drawString(formatTime(elapsed), 8, 12, 1);

  char midBuf[24];
  if (batteryLevel >= 0)
    snprintf(midBuf, sizeof(midBuf), "VOL %d  BAT %d%%", volPct, batteryLevel);
  else
    snprintf(midBuf, sizeof(midBuf), "VOL %d  BAT --", volPct);
  S.setTextDatum(middle_center);
  S.setTextColor(T->textDim);
  S.drawString(midBuf, SCREEN_W / 2, 12, 1);

  S.setTextDatum(middle_right);
  S.setTextColor(T->textDim);
  S.drawString(formatTime(trackDurationMs), SCREEN_W - 8, 12, 1);
  S.pushSprite(0, STATUS_Y);
}

void drawFullPlayer() {
  auto &D = M5Cardputer.Display;
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, T->bg);

  const char *tag =
      isPlaying ? "NOW PLAYING" : (isPaused ? "PAUSED" : "STOPPED");
  uint16_t tagBg = isPlaying ? T->accent1 : T->textMid;
  drawTagBox(D, 8, 5, tag, tagBg, T->bg);

  int idx = fullTrackIndex();

  if (idx < 0) {
    int totalTracks = countTracks();
    if (totalTracks > 0) {
      char cs[12];
      snprintf(cs, sizeof(cs), "0/%d", totalTracks);
      D.setTextDatum(middle_right);
      D.setTextColor(T->textDim);
      D.drawString(cs, SCREEN_W - 8, 11, 1);
    }
    String msg = "NO TRACK SELECTED";
    msg = fitText(msg, 2, SCREEN_W - 24);
    D.setTextDatum(middle_center);
    D.setTextColor(T->textBright);
    D.drawString(msg, SCREEN_W / 2, 64, 2);
    D.setTextColor(T->textDim);
    D.drawString("SELECT A TRACK IN LIST", SCREEN_W / 2, 92, 1);
    char fl[24];
    fullPlayerFooterText(fl, sizeof(fl));
    D.setTextDatum(middle_left);
    D.setTextColor(T->textDim);
    D.drawString(fl, 8, 128, 1);
    D.setTextDatum(middle_right);
    D.drawString(";/. TRACK  F: EXIT", SCREEN_W - 8, 128, 1);
    if (hdrMsgEnd > 0 && millis() < hdrMsgEnd) {
      D.fillRect(0, 120, SCREEN_W, 15, T->bg);
      D.setTextDatum(middle_center);
      D.setTextColor(T->accent2);
      D.drawString(hdrMsg, SCREEN_W / 2, 128, 1);
    }
    return;
  }

  int tracks = countTracks();
  int ord = trackOrdinal(idx);
  char cs[12];
  snprintf(cs, sizeof(cs), "%d/%d", ord, tracks);
  D.setTextDatum(middle_right);
  D.setTextColor(T->textDim);
  D.drawString(cs, SCREEN_W - 8, 11, 1);

  String title = prettyTitle(items[idx].label);
  String lines[2];
  int nlines = wrapTitle(title, SCREEN_W - 44, lines);
  int baseY = (nlines <= 1) ? 46 : 40;
  D.setTextDatum(middle_center);
  D.setTextColor(T->textBright);
  for (int i = 0; i < nlines && i < 2; i++)
    D.drawString(lines[i], SCREEN_W / 2, baseY + i * 16, 2);

  unsigned long dur = 0;
  unsigned long el = 0;
  float prog = 0.0f;
  fullPlayerProgress(idx, dur, el, prog);

  drawProgressBar(D, 24, 80, SCREEN_W - 48, 4, prog);
  D.setTextDatum(middle_left);
  D.setTextColor(T->accent2);
  D.drawString(formatTime(el), 24, 93, 1);
  D.setTextDatum(middle_right);
  D.setTextColor(T->textDim);
  D.drawString(formatTime(dur), SCREEN_W - 24, 93, 1);

  static const char *repLabels[] = {"REPEAT OFF", "REPEAT ONE", "REPEAT ALL"};
  const char *rep = repLabels[repeatMode % 3];
  bool repOn = (repeatMode != 0);
  const char *shuf = shuffleOn ? "SHUF ON" : "SHUF OFF";
  int w1 = textW(rep, 1) + 10;
  int w2 = textW(shuf, 1) + 10;
  int gap = 6;
  int x = (SCREEN_W - (w1 + w2 + gap)) / 2;
  drawOutlineTag(D, x, 106, rep, repOn ? T->textMid : T->textDim,
                 repOn ? T->accent2 : T->textDim);
  x += w1 + gap;
  drawOutlineTag(D, x, 106, shuf, shuffleOn ? T->textMid : T->textDim,
                 shuffleOn ? T->accent2 : T->textDim);

  char footL[24];
  fullPlayerFooterText(footL, sizeof(footL));
  D.setTextDatum(middle_left);
  D.setTextColor(T->textDim);
  D.drawString(footL, 8, 128, 1);
  D.setTextDatum(middle_right);
  D.setTextColor(T->textDim);
  D.drawString(";/. TRACK  F: EXIT", SCREEN_W - 8, 128, 1);

  if (hdrMsgEnd > 0 && millis() < hdrMsgEnd) {
    D.fillRect(0, 120, SCREEN_W, 15, T->bg);
    D.setTextDatum(middle_center);
    D.setTextColor(T->accent2);
    D.drawString(hdrMsg, SCREEN_W / 2, 128, 1);
  }
}

void drawFullPlayerTag() {
  auto &D = M5Cardputer.Display;
  const char *tag =
      isPlaying ? "NOW PLAYING" : (isPaused ? "PAUSED" : "STOPPED");
  uint16_t tagBg = isPlaying ? T->accent1 : T->textMid;
  D.fillRect(8, 3, 100, 15, T->bg);
  drawTagBox(D, 8, 5, tag, tagBg, T->bg);
}

void drawFullPlayerProgress() {
  auto &D = M5Cardputer.Display;
  int idx = fullTrackIndex();
  if (idx < 0)
    return;
  unsigned long dur = 0, el = 0;
  float prog = 0.0f;
  fullPlayerProgress(idx, dur, el, prog);

  drawProgressBar(D, 24, 80, SCREEN_W - 48, 4, prog);
  D.fillRect(20, 87, 48, 13, T->bg);
  D.fillRect(SCREEN_W - 68, 87, 48, 13, T->bg);
  D.setTextDatum(middle_left);
  D.setTextColor(T->accent2);
  D.drawString(formatTime(el), 24, 93, 1);
  D.setTextDatum(middle_right);
  D.setTextColor(T->textDim);
  D.drawString(formatTime(dur), SCREEN_W - 24, 93, 1);
}

void drawFullPlayerFooter() {
  if (hdrMsgEnd > 0 && millis() < hdrMsgEnd)
    return;
  auto &D = M5Cardputer.Display;
  char fl[24];
  fullPlayerFooterText(fl, sizeof(fl));
  D.fillRect(0, 120, SCREEN_W, 15, T->bg);
  D.setTextDatum(middle_left);
  D.setTextColor(T->textDim);
  D.drawString(fl, 8, 128, 1);
  D.setTextDatum(middle_right);
  D.drawString(";/. TRACK  F: EXIT", SCREEN_W - 8, 128, 1);
}

void toggleFullPlayer() {
  fullPlayerMode = !fullPlayerMode;
  drawAll();
}

void stepFullTrack(int dir) {
  int n = (int)items.size();
  if (n == 0)
    return;
  int cur = fullTrackIndex();
  int idx = (cur >= 0) ? cur : (dir > 0 ? -1 : 0);
  for (int step = 0; step < n; step++) {
    idx = (idx + dir + n) % n;
    if (!items[idx].isFolder && items[idx].path != "__PREV__" &&
        items[idx].path != "__MORE__") {
      if (isPlaying || isPaused) {
        startTrack(idx);
      } else {
        selectedItem = idx;
        currentTrack = idx;
        drawAll();
      }
      return;
    }
  }
}

void toggleHelp() {
  helpVisible = !helpVisible;
  if (helpVisible)
    drawHelp();
  else
    drawAll();
}

void drawHelp() {
  auto &D = M5Cardputer.Display;
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, T->bg);

  struct Row {
    const char *key;
    const char *desc;
  };

  if (webRadioMode) {
    static const Row rows[] = {
        {"ENTER/SPC", "Play / Stop stream"},
        {"; / .", "Cursor up / down"},
        {"A", "Add radio station"},
        {"X", "Remove station"},
        {"R", "Reconnect stream"},
        {"W / DEL", "Back to music player"},
        {"U", "USB disk mode (SD share)"},
        {"+ / -", "Volume up / down"},
        {"1-6", "Switch theme"},
        {"O", "Screen on / off"},
        {"M", "Settings menu"},
        {"D", "Debug overlay"},
        {"I", "Force AAC codec"},
        {"H", "Close / Open help"},
    };
    const int rows_n = sizeof(rows) / sizeof(rows[0]);
    const int startY = 8;
    const int rowH = (SCREEN_H - startY * 2) / rows_n;
    for (int i = 0; i < rows_n; i++) {
      int y = startY + i * rowH;
      if (i % 2 == 0)
        D.fillRect(0, y, SCREEN_W, rowH, T->selRow);
      int cy = y + rowH / 2;
      D.setTextDatum(middle_left);
      D.setTextColor(T->accent2);
      D.drawString(rows[i].key, 8, cy, 1);
      D.setTextColor(T->textMid);
      D.drawString(rows[i].desc, 72, cy, 1);
    }
  } else {
    static const Row rows[] = {
        {"ENTER", "Open folder / Play track"},
        {"DEL", "Back to parent folder"},
        {"SPACE", "Pause / Resume"},
        {"; / .", "Cursor up / down"},
        {", / /", "Rewind back / forward"},
        {"+ / -", "Volume up / down"},
        {"F", "Fullscreen player"},
        {"W", "Switch to Web Radio"},
        {"U", "USB disk mode (SD share)"},
        {"R / S", "Repeat / Shuffle"},
        {"1-6", "Switch theme"},
        {"O", "Screen on / off"},
        {"M", "Settings menu"},
        {"D", "Debug overlay"},
        {"H", "Close / Open help"},
    };
    const int rows_n = sizeof(rows) / sizeof(rows[0]);
    const int startY = 6;
    const int rowH = (SCREEN_H - startY * 2) / rows_n;
    for (int i = 0; i < rows_n; i++) {
      int y = startY + i * rowH;
      if (i % 2 == 0)
        D.fillRect(0, y, SCREEN_W, rowH, T->selRow);
      int cy = y + rowH / 2;
      D.setTextDatum(middle_left);
      D.setTextColor(T->accent2);
      D.drawString(rows[i].key, 8, cy, 1);
      D.setTextColor(T->textMid);
      D.drawString(rows[i].desc, 68, cy, 1);
    }
  }
}

void drawRadioAll() {
  drawRadioHeader();
  drawRadioList();
  drawRadioStatus();
}

void drawRadioHeader() {
#define D headerCanvas
  D.fillRect(0, 0, SCREEN_W, HEADER_H, T->bg);

  bool live = radioIsPlaying;
  const char *tag = live ? "ON AIR" : "RADIO";
  int tagW =
      drawTagBox(D, 8, 3, tag, live ? T->accent1 : T->textMid, T->bg, 10);

  String wifi = wifiConnected ? wifiSSID : String("NOT CONNECTED");
  int maxW = SCREEN_W - 8 - (8 + tagW + 8);
  wifi = fitText(wifi, 1, maxW);
  D.setTextDatum(middle_right);
  D.setTextColor(wifiConnected ? T->accent3 : T->accent1);
  D.drawString(wifi, SCREEN_W - 8, 10, 1);

  String station = "-- SELECT STATION --";
  if (radioIsPlaying && radioPlaying >= 0 && radioPlaying < radioCount)
    station = radioList[radioPlaying].name;
  station = fitText(station, 2, SCREEN_W - 16);
  D.setTextDatum(middle_left);
  D.setTextColor(T->textBright);
  D.drawString(station, 8, 22, 2);

  if (hdrMsgEnd > 0 && millis() < hdrMsgEnd) {
    int mw = textW(hdrMsg, 1) + 6;
    D.fillRect(SCREEN_W - mw - 2, 15, mw + 2, 14, T->bg);
    D.setTextDatum(middle_right);
    D.setTextColor(T->accent2);
    D.drawString(hdrMsg, SCREEN_W - 6, 22, 1);
  }

  D.fillRect(0, HEADER_H - 1, SCREEN_W, 1, T->barBg);
  headerCanvas.pushSprite(0, 0);
#undef D
}

void drawRadioRow(int idx) {
  if (idx < radioScrollTop || idx >= radioScrollTop + VISIBLE_TRACKS)
    return;
  if (idx < 0 || idx >= radioCount)
    return;

  auto &D = M5Cardputer.Display;
  const int rowW = SCREEN_W - 3;
  int i = idx - radioScrollTop;
  int y = LIST_Y + i * LIST_ITEM_H;
  int midY = y + LIST_ITEM_H / 2;
  bool sel = (idx == radioSelected);
  bool play = (idx == radioPlaying && radioIsPlaying);

  D.fillRect(0, y, rowW, LIST_ITEM_H, sel ? T->selRow : T->bg);
  if (play)
    D.fillRect(0, y, 3, LIST_ITEM_H, T->accent1);
  else if (sel)
    D.fillRect(0, y, 3, LIST_ITEM_H, T->accent2);

  char numBuf[4];
  snprintf(numBuf, sizeof(numBuf), "%02d", idx + 1);
  D.setTextDatum(middle_left);
  D.setTextColor(play ? T->accent1 : T->textDim);
  D.drawString(numBuf, 10, midY, 1);

  String lbl = fitText(radioList[idx].name, 1, rowW - 34);
  D.setTextColor(play ? T->accent1 : (sel ? T->textBright : T->textMid));
  D.drawString(lbl, 28, midY, 1);
}

void drawRadioList() {
  auto &D = M5Cardputer.Display;
  D.fillRect(0, HEADER_H, SCREEN_W, STATUS_Y - HEADER_H, T->bg);

  if (radioCount == 0) {
    D.setTextDatum(middle_center);
    D.setTextColor(T->textDim);
    D.drawString("NO STATIONS SAVED", SCREEN_W / 2, LIST_Y + 30, 1);
    D.drawString("PRESS A TO ADD ONE", SCREEN_W / 2, LIST_Y + 46, 1);
    return;
  }

  int visCount = min(VISIBLE_TRACKS, radioCount - radioScrollTop);
  for (int i = 0; i < visCount; i++)
    drawRadioRow(radioScrollTop + i);

  if (radioCount > VISIBLE_TRACKS) {
    const int areaY = LIST_Y;
    const int areaH = STATUS_Y - areaY;
    int thH = max(10, areaH * VISIBLE_TRACKS / radioCount);
    if (thH > areaH)
      thH = areaH;
    int thY = areaY + (areaH - thH) * radioScrollTop /
                          max(1, radioCount - VISIBLE_TRACKS);
    D.fillRect(SCREEN_W - 3, areaY, 3, areaH, T->barBg);
    D.fillRect(SCREEN_W - 3, thY, 3, thH, T->textMid);
  }
}

void drawRadioStatus() {
  int volPct = (volume * 100) / 255;
  auto &S = statusCanvas;
  S.fillSprite(T->bg);
  S.fillRect(0, 0, SCREEN_W, 1, T->barBg);

  S.setTextDatum(middle_left);
  S.setTextColor(T->accent2);
  S.drawString("A", 8, 9, 1);
  S.setTextColor(T->textDim);
  S.drawString(":ADD", 14, 9, 1);
  S.setTextColor(T->accent2);
  S.drawString("X", 42, 9, 1);
  S.setTextColor(T->textDim);
  S.drawString(":RMV", 48, 9, 1);

  // Park LIVE/IDLE left of the widest VOL/BAT text (no jitter/touch).
  int zoneX = SCREEN_W - 8 - textW("VOL 100  BAT 100%", 1) - 6;

  if (radioIsPlaying) {
    int w = textW("LIVE", 1) + 10;
    int x = min((SCREEN_W - w) / 2, zoneX - w);
    S.fillRect(x, 2, w, 12, T->accent1);
    S.setTextDatum(middle_center);
    S.setTextColor(T->bg);
    S.drawString("LIVE", x + w / 2, 8, 1);
  } else {
    int iw = textW("IDLE", 1);
    int cx = min(SCREEN_W / 2, zoneX - iw / 2);
    S.setTextDatum(middle_center);
    S.setTextColor(T->textDim);
    S.drawString("IDLE", cx, 9, 1);
  }

  char right[24];
  if (batteryLevel >= 0)
    snprintf(right, sizeof(right), "VOL %d  BAT %d%%", volPct, batteryLevel);
  else
    snprintf(right, sizeof(right), "VOL %d  BAT --", volPct);
  S.setTextDatum(middle_right);
  S.setTextColor(T->textDim);
  S.drawString(right, SCREEN_W - 8, 9, 1);
  S.pushSprite(0, STATUS_Y);
}

// USB mode screen
void drawUsbAll() {
  auto &D = M5Cardputer.Display;
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, T->bg);

  headerCanvas.fillSprite(T->bg);
  drawTagBox(headerCanvas, 8, 4, "USB MODE", T->accent1, T->bg);

  uint64_t bytes = (uint64_t)usbSdSectors * usbSdSectorSize;
  char sbuf[20];
  if (bytes >= 1000000000ULL)
    snprintf(sbuf, sizeof(sbuf), "SD %.1fG", (double)bytes / 1e9);
  else
    snprintf(sbuf, sizeof(sbuf), "SD %lluM",
             (unsigned long long)(bytes / 1000000ULL));
  headerCanvas.setTextColor(T->accent3);
  headerCanvas.setTextDatum(middle_right);
  headerCanvas.drawString(sbuf, SCREEN_W - 8, 10, 1);
  headerCanvas.fillRect(0, HEADER_H - 1, SCREEN_W, 1, T->barBg);
  headerCanvas.pushSprite(0, 0);

  bool conn = usbMscHostConnected();
  D.setTextDatum(middle_center);
  if (!conn) {
    D.setTextColor(T->textMid);
    D.drawString("WAITING FOR PC...", SCREEN_W / 2, 58, 2);
    D.setTextColor(T->textDim);
    D.drawString("PLUG USB-C CABLE INTO PC", SCREEN_W / 2, 84, 1);
  } else if (usbEjectedByPc) {
    D.setTextColor(T->accent3);
    D.drawString("SAFE TO EXIT", SCREEN_W / 2, 58, 2);
    D.setTextColor(T->textMid);
    D.drawString("DISK EJECTED FROM PC", SCREEN_W / 2, 84, 1);
  } else {
    D.setTextColor(T->accent2);
    D.drawString("DISK READY", SCREEN_W / 2, 58, 2);
    D.setTextColor(T->textMid);
    D.drawString("COPY MUSIC TO /MUSIC", SCREEN_W / 2, 84, 1);
  }
  D.setTextColor(T->textDim);
  D.drawString("EJECT ON PC, THEN DEL/U = EXIT", SCREEN_W / 2, 108, 1);

  statusCanvas.fillSprite(T->bg);
  statusCanvas.fillRect(0, 0, SCREEN_W, 1, T->barBg);
  statusCanvas.setTextDatum(middle_left);
  statusCanvas.setTextColor(conn ? T->accent2 : T->textDim);
  statusCanvas.drawString(conn ? "USB: CONNECTED" : "USB: IDLE", 8, 9, 1);
  if (batteryLevel >= 0) {
    char bbuf[10];
    snprintf(bbuf, sizeof(bbuf), "BAT %d%%", batteryLevel);
    statusCanvas.setTextColor(T->textDim);
    statusCanvas.setTextDatum(middle_right);
    statusCanvas.drawString(bbuf, SCREEN_W - 8, 9, 1);
  }
  statusCanvas.pushSprite(0, STATUS_Y);
}

void drawOverlayFrame(const char *title) {
  auto &D = M5Cardputer.Display;
  D.fillRect(0, 0, SCREEN_W, SCREEN_H, T->bg);
  drawTagBox(D, 8, 4, title, T->accent1, T->bg);
  D.fillRect(0, 21, SCREEN_W, 1, T->barBg);
}

void drawWifiOverlay() {
  auto &D = M5Cardputer.Display;
  drawOverlayFrame("SELECT WIFI");

  D.setTextDatum(middle_right);
  D.setTextColor(T->textDim);
  D.drawString("S=SCAN  DEL=CANCEL", SCREEN_W - 8, 10, 1);

  const int LIST_START = 24;
  const int ROW_H = 14;
  const int ROWS_VIS = 6;
  const int FOOTER_Y = 123;
  const int rowW = SCREEN_W - 3;

  if (wifiNetCount == 0) {
    D.setTextDatum(middle_center);
    D.setTextColor(T->textDim);
    D.drawString("NO NETWORKS FOUND", SCREEN_W / 2, 64, 1);
    D.drawString("PRESS S TO RESCAN", SCREEN_W / 2, 80, 1);
  } else {
    for (int i = 0; i < ROWS_VIS; i++) {
      int idx = wifiNetScroll + i;
      if (idx >= wifiNetCount)
        break;
      int y = LIST_START + i * ROW_H;
      bool sel = (idx == wifiNetSel);
      D.fillRect(0, y, rowW, ROW_H, sel ? T->selRow : T->bg);
      if (sel)
        D.fillRect(0, y, 3, ROW_H, T->accent2);

      String ssid = fitText(wifiNets[idx].ssid, 1, rowW - 26);
      D.setTextDatum(middle_left);
      D.setTextColor(sel ? T->textBright : T->textMid);
      D.drawString(ssid, 10, y + ROW_H / 2, 1);

      if (wifiNets[idx].encrypted) {
        D.setTextDatum(middle_right);
        D.setTextColor(sel ? T->accent3 : T->textDim);
        D.drawString("*", rowW - 6, y + ROW_H / 2, 1);
      }
    }
    if (wifiNetCount > ROWS_VIS) {
      int sbH = ROWS_VIS * ROW_H;
      int thH = max(10, sbH * ROWS_VIS / wifiNetCount);
      if (thH > sbH)
        thH = sbH;
      int thY = LIST_START +
                (sbH - thH) * wifiNetScroll / max(1, wifiNetCount - ROWS_VIS);
      D.fillRect(SCREEN_W - 3, LIST_START, 3, sbH, T->barBg);
      D.fillRect(SCREEN_W - 3, thY, 3, thH, T->textMid);
    }
  }
  D.setTextDatum(middle_center);
  D.setTextColor(T->textDim);
  D.drawString("ENTER=CONNECT", SCREEN_W / 2, FOOTER_Y, 1);
}

void drawWifiPassOverlay(bool inputOnly) {
  auto &D = M5Cardputer.Display;
  if (!inputOnly) {
    drawOverlayFrame("WIFI PASSWORD");
    D.setTextDatum(middle_left);
    D.setTextColor(T->textMid);
    String ssidLine = fitText("Net: " + inputSaved, 1, SCREEN_W - 16);
    D.drawString(ssidLine, 8, 36, 1);
    D.setTextColor(T->textDim);
    D.setTextDatum(middle_center);
    D.drawString("ENTER=CONNECT   DEL=BACK", SCREEN_W / 2, 104, 1);
    D.fillRect(6, 52, SCREEN_W - 12, 18, T->barBg);
    boxRect(D, 6, 52, SCREEN_W - 12, 18, T->accent2);
  }
  String disp = String(inputBuf) + "_";
  if ((int)disp.length() > 30)
    disp = disp.substring((int)disp.length() - 30);
  while ((int)disp.length() < 30)
    disp += ' ';
  D.setTextDatum(middle_left);
  D.setTextColor(T->textBright, T->barBg);
  D.drawString(disp, 10, 61, 1);
  D.setTextColor(T->textBright);
}

void drawAddUrlOverlay(bool inputOnly) {
  auto &D = M5Cardputer.Display;
  if (!inputOnly) {
    drawOverlayFrame("ADD RADIO STATION");
    D.setTextDatum(middle_left);
    D.setTextColor(T->textMid);
    D.drawString("Enter stream URL:", 8, 36, 1);
    D.setTextColor(T->textDim);
    D.setTextDatum(middle_center);
    D.drawString("TIP: HTTP:// STREAM URL", SCREEN_W / 2, 84, 1);
    D.drawString("ENTER=NEXT  DEL=BACKSPACE", SCREEN_W / 2, 104, 1);
    D.drawString("DEL ON EMPTY = CANCEL", SCREEN_W / 2, 118, 1);
    D.fillRect(6, 44, SCREEN_W - 12, 18, T->barBg);
    boxRect(D, 6, 44, SCREEN_W - 12, 18, T->accent2);
  }
  String disp = String(inputBuf) + "_";
  if ((int)disp.length() > 30)
    disp = disp.substring((int)disp.length() - 30);
  while ((int)disp.length() < 30)
    disp += ' ';
  D.setTextDatum(middle_left);
  D.setTextColor(T->textBright, T->barBg);
  D.drawString(disp, 10, 53, 1);
  D.setTextColor(T->textBright);
}

void drawAddNameOverlay(bool inputOnly) {
  auto &D = M5Cardputer.Display;
  if (!inputOnly) {
    drawOverlayFrame("STATION NAME");
    D.setTextDatum(middle_left);
    D.setTextColor(T->textMid);
    D.drawString("Name (or ENTER to accept):", 8, 36, 1);
    D.setTextColor(T->textDim);
    D.setTextDatum(middle_center);
    D.drawString("ENTER=ADD STATION  DEL=BACKSPACE", SCREEN_W / 2, 104, 1);
    D.fillRect(6, 44, SCREEN_W - 12, 18, T->barBg);
    boxRect(D, 6, 44, SCREEN_W - 12, 18, T->accent2);
  }
  String disp = String(inputBuf) + "_";
  if ((int)disp.length() > 30)
    disp = disp.substring((int)disp.length() - 30);
  while ((int)disp.length() < 30)
    disp += ' ';
  D.setTextDatum(middle_left);
  D.setTextColor(T->textBright, T->barBg);
  D.drawString(disp, 10, 53, 1);
  D.setTextColor(T->textBright);
}

void drawRemoveConfirm() {
  auto &D = M5Cardputer.Display;
  drawOverlayFrame("REMOVE STATION?");

  String name = (radioCount > 0 && radioSelected < radioCount)
                    ? radioList[radioSelected].name
                    : "?";
  name = fitText(name, 2, SCREEN_W - 24);
  D.setTextDatum(middle_center);
  D.setTextColor(T->textBright);
  D.drawString(name, SCREEN_W / 2, 58, 2);
  D.setTextColor(T->textDim);
  D.drawString("THIS WILL BE DELETED.", SCREEN_W / 2, 86, 1);
  D.setTextColor(T->accent1);
  D.drawString("ENTER=REMOVE", SCREEN_W / 2, 104, 1);
  D.setTextColor(T->textMid);
  D.drawString("DEL=CANCEL", SCREEN_W / 2, 118, 1);
}

// Settings menu ('m' in music/radio)
static void adjustSetting(int sel, int dir) {
  if (sel == 0) {
    static const uint8_t opts[] = {5, 10, 15, 20, 30, 45, 60};
    const int n = sizeof(opts) / sizeof(opts[0]);
    int idx = 0;
    for (int i = 0; i < n; i++)
      if (opts[i] == seekSeconds) {
        idx = i;
        break;
      }
    idx = (idx + dir + n) % n;
    seekSeconds = opts[idx];
  } else if (sel == 1) {
    wifiPowerSave = !wifiPowerSave;
    applyWifiPowerSave();
  } else if (sel == 2) {
    static const uint8_t opts[] = {16, 64, 128, 200, 255};
    const int n = sizeof(opts) / sizeof(opts[0]);
    int idx = 0;
    for (int i = 0; i < n; i++)
      if (opts[i] == screenBrightness) {
        idx = i;
        break;
      }
    idx = (idx + dir + n) % n;
    screenBrightness = opts[idx];
    if (screenOn)
      M5Cardputer.Display.setBrightness(screenBrightness);
  } else if (sel == 3) {
    static const uint16_t opts[] = {0, 15, 30, 60, 120};
    const int n = sizeof(opts) / sizeof(opts[0]);
    int idx = 0;
    for (int i = 0; i < n; i++)
      if (opts[i] == autoScreenOffSec) {
        idx = i;
        break;
      }
    idx = (idx + dir + n) % n;
    autoScreenOffSec = opts[idx];
  }
  settingsDirty = true;
  settingsDirtyMs = millis();
}

void drawSettingsMenu() {
  auto &D = M5Cardputer.Display;
  drawOverlayFrame("SETTINGS");

  D.setTextDatum(middle_right);
  D.setTextColor(T->textDim);
  D.drawString("DEL=exit  ;/.=sel  +/-=chg", SCREEN_W - 8, 10, 1);

  const int NROWS = 4;
  const char *labels[NROWS] = {"Seek step", "WiFi power save", "Brightness",
                               "Auto screen off"};
  String values[NROWS];
  values[0] = String(seekSeconds) + "s";
  values[1] = wifiPowerSave ? "ON" : "OFF";
  values[2] = String(screenBrightness);
  values[3] = (autoScreenOffSec == 0) ? String("OFF")
                                      : (String(autoScreenOffSec) + "s");

  const int listY = 30;
  const int rowH = 20;
  for (int i = 0; i < NROWS; i++) {
    int y = listY + i * rowH;
    bool sel = (i == settingsSel);
    if (sel) {
      D.fillRect(0, y, SCREEN_W, rowH, T->selRow);
      D.fillRect(0, y, 3, rowH, T->accent2);
    }
    D.setTextDatum(middle_left);
    D.setTextColor(sel ? T->textBright : T->textMid);
    D.drawString(labels[i], 12, y + rowH / 2, 1);
    D.setTextDatum(middle_right);
    D.setTextColor(sel ? T->accent1 : T->textBright);
    D.drawString(values[i], SCREEN_W - 12, y + rowH / 2, 1);
  }

  D.setTextDatum(middle_center);
  D.setTextColor(T->textDim);
  D.drawString("ENTER=TOGGLE  M/DEL=CLOSE", SCREEN_W / 2, SCREEN_H - 8, 1);
}

void enterSettingsMenu() {
  settingsMenuVisible = true;
  settingsSel = 0;
  drawSettingsMenu();
}

void exitSettingsMenu() {
  settingsMenuVisible = false;
  saveSettings();
  settingsDirty = false;
  if (webRadioMode)
    drawRadioAll();
  else
    drawAll();
}

void handleSettingsInput(Keyboard_Class::KeysState &ks) {
  const int NSETTINGS = 4;
  if (ks.del) {
    exitSettingsMenu();
    return;
  }
  bool changed = false;
  for (auto c : ks.word) {
    switch (c) {
    case 'm':
    case 'M':
      exitSettingsMenu();
      return;
    case ';':
      settingsSel = (settingsSel - 1 + NSETTINGS) % NSETTINGS;
      changed = true;
      break;
    case '.':
      settingsSel = (settingsSel + 1) % NSETTINGS;
      changed = true;
      break;
    case '+':
    case '=':
      adjustSetting(settingsSel, +1);
      changed = true;
      break;
    case '-':
      adjustSetting(settingsSel, -1);
      changed = true;
      break;
    }
  }
  if (ks.enter) {
    if (settingsSel == 1) {
      wifiPowerSave = !wifiPowerSave;
      applyWifiPowerSave();
      settingsDirty = true;
      settingsDirtyMs = millis();
    }
    changed = true;
  }
  if (changed)
    drawSettingsMenu();
}

// Debug overlay ('d'; refreshed every 500ms while open)
void drawDebug() {
  auto &D = M5Cardputer.Display;
  drawOverlayFrame("DEBUG");

  const int y0 = 29;
  const int rowH = 12;
  auto row = [&](int i, const char *label, const String &val) {
    int y = y0 + i * rowH;
    D.setTextDatum(middle_left);
    D.setTextColor(T->textDim);
    D.drawString(label, 10, y, 1);
    D.setTextColor(T->accent2);
    D.setTextDatum(middle_right);
    D.drawString(val, SCREEN_W - 10, y, 1);
  };

  String mode = webRadioMode ? "RADIO" : "MUSIC";
  row(0, "MODE",
      mode + " T" + String(themeIdx) + " " + String(getCpuFrequencyMhz()) +
          "M");

  uint32_t freeH = ESP.getFreeHeap();
  uint32_t minH = ESP.getMinFreeHeap();
  row(1, "HEAP FREE", String(freeH / 1024) + "K");
  row(2, "HEAP MIN", String(minH / 1024) + "K");

  if (webRadioMode) {
    String codec = radioMp3 ? "MP3" : (aac ? "AAC" : "--");
    row(3, "CODEC", codec);
    if (radioBuf) {
      uint32_t fill = radioBuf->getFillLevel();
      int pct = (int)(fill * 100 / RADIO_HTTP_BUF);
      char b[20];
      snprintf(b, sizeof(b), "%luK/%dK %d%%", (unsigned long)(fill / 1024),
               (int)(RADIO_HTTP_BUF / 1024), pct);
      row(4, "NET BUFFER", String(b));
    } else {
      row(4, "NET BUFFER", "--");
    }
    if (wifiConnected) {
      int rssi = WiFi.RSSI();
      char r[16];
      snprintf(r, sizeof(r), "%d dBm", rssi);
      row(5, "RSSI", String(r));
    } else {
      row(5, "WIFI", "OFFLINE");
    }
  } else {
    row(3, "CODEC", mp3       ? "MP3"
                       : aac     ? "AAC/M4A"
                       : flacGen ? "FLAC"
                       : opusGen ? "OPUS"
                       : wavGen  ? "WAV"
                                 : "--");
    String st = isPlaying ? "PLAY" : (isPaused ? "PAUSE" : "STOP");
    row(4, "STATE", st);
    int n = (int)items.size();
    row(5, "ITEMS", String(n));
  }

  unsigned long up = millis() / 1000;
  char upStr[12];
  snprintf(upStr, sizeof(upStr), "%02lu:%02lu:%02lu", up / 3600, (up / 60) % 60,
           up % 60);
  row(6, "UPTIME", String(upStr));

  String bat = (batteryLevel >= 0) ? (String(batteryLevel) + "%") : "--";
  row(7, "BATTERY", bat);

  D.setTextDatum(middle_center);
  D.setTextColor(T->textDim);
  D.drawString("D=CLOSE", SCREEN_W / 2, SCREEN_H - 8, 1);
}

void toggleDebug() {
  debugOverlayVisible = !debugOverlayVisible;
  if (debugOverlayVisible)
    drawDebug();
  else if (webRadioMode)
    drawRadioAll();
  else
    drawAll();
}