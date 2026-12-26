#include "settings_ui.h"
#include "app_data.h"
#include "colours.h"
#include "network.h"
#include "screens.h"
#include "settings.h"

enum Page { PAGE_NONE, PAGE_WIFI, PAGE_NETWORK, PAGE_KEYBOARD, PAGE_CONNECT, PAGE_OUTAGE };
static Page page = PAGE_NONE;

static NetworkItem items[MAX_ITEMS];
static int  itemCount, firstItem;      // itemCount -1 = scanning
static NetworkItem chosen;
static bool forgetAsked;
static char text[64];                  // password or outage group being typed
static bool replaceText;               // the next key replaces the old group
static int  provider;
static enum { KEYS_LOWER, KEYS_UPPER, KEYS_SYMBOLS } keys;
static ConnectResult shownResult;
static uint32_t resultSince;

// ---- Parts ------------------------------------------------------------------
static void button(int x, int y, int w, int h, const char* label, int font = 4, uint16_t colour = COL_TEMP) {
  tft.fillRect(x + 1, y + 1, w - 2, h - 2, COL_KEY);
  tft.setTextColor(colour, COL_KEY);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(label, x + w / 2, y + h / 2 + 1, font);
}

static bool inside(int px, int py, int x, int y, int w, int h) {
  return px >= x && px < x + w && py >= y && py < y + h;
}

static void fit(char* s, int width, int font) {        // cut the end to fit
  while (s[0] && tft.textWidth(s, font) > width) s[strlen(s) - 1] = 0;
}

static void title(const char* label) {                 // with a back button
  tft.fillScreen(COL_BG);
  button(0, 0, 46, 32, "<", 4, COL_ACCENT);
  char buf[48];
  strlcpy(buf, label, sizeof(buf));
  int font = tft.textWidth(buf, 4) <= 262 ? 4 : 2;
  fit(buf, 262, font);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(buf, 54, 17, font);
}

static void message(const char* s, int y, uint16_t colour) {
  tft.setTextColor(colour, COL_BG);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(s, 160, y, 2);
}

static void typeChar(char c, size_t limit) {
  size_t n = strlen(text);
  if (n < limit) { text[n] = c; text[n + 1] = 0; }
}

static void deleteChar() {
  if (text[0]) text[strlen(text) - 1] = 0;
}

// ---- Wi-Fi list -------------------------------------------------------------
static const int LIST_Y = 36, LIST_ROW = 32, LIST_ROWS = 5, FOOT_Y = 202, FOOT_H = 38;

static void drawWifi() {
  title("Wi-Fi");
  if (itemCount < 0) message("Looking for networks...", 110, COL_DIM);
  if (itemCount == 0) message("No networks found", 110, COL_DIM);
  NetInfo net = getNetInfo();
  for (int i = 0; i < LIST_ROWS && firstItem + i < itemCount; i++) {
    const NetworkItem& item = items[firstItem + i];
    int y = LIST_Y + i * LIST_ROW, mid = y + LIST_ROW / 2;
    tft.fillRect(4, y + 1, 312, LIST_ROW - 2, COL_KEY);
    char name[33];
    strlcpy(name, item.ssid, sizeof(name));
    fit(name, 190, 2);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(COL_TEMP, COL_KEY);
    tft.drawString(name, 12, mid, 2);
    bool current = net.connected && !strcmp(net.ssid, item.ssid);
    const char* note = current ? "connected" : item.saved && !item.rssi ? "saved, away"
                     : item.saved ? "saved" : item.open ? "open" : "";
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(current ? COL_ON : COL_ACCENT, COL_KEY);
    tft.drawString(note, 280, mid, 2);
    int bars = !item.rssi ? 0 : item.rssi > -60 ? 4 : item.rssi > -70 ? 3 : item.rssi > -80 ? 2 : 1;
    for (int b = 0; b < 4; b++)
      tft.fillRect(290 + b * 5, mid + 4 - b * 3, 3, 4 + b * 3, b < bars ? COL_TEMP : COL_DIM);
  }
  if (firstItem > 0) button(0, FOOT_Y, 60, FOOT_H, "<");
  button(64, FOOT_Y, 94, FOOT_H, "Rescan", 2);
  button(162, FOOT_Y, 94, FOOT_H, "Use phone", 2);
  if (firstItem + LIST_ROWS < itemCount) button(260, FOOT_Y, 60, FOOT_H, ">");
}

static void openWifi() {
  page = PAGE_WIFI;
  itemCount = -1;
  firstItem = 0;
  startNetworkList();
  drawWifi();
}

static void close() {
  page = PAGE_NONE;
  endNetworkList();
  memset(text, 0, sizeof(text));
}

// ---- One saved network ------------------------------------------------------
static void drawNetwork() {
  title(chosen.ssid);
  button(20, 50, 280, 44, "Connect");
  button(20, 104, 280, 44, "New password");
  button(20, 158, 280, 44, forgetAsked ? "Tap again to forget" : "Forget", 4, COL_ALERT);
}

// ---- Keyboard ---------------------------------------------------------------
static const int KEY_W = 32, KEY_H = 32, KEYS_Y = 80;
static const char* const LAYOUT[3][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"},
  {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
  {"!@#$%^&*()", "-_=+[]{}\\|", ";:'\",.<>/", "?`~"},
};
static const int ROW_X[4] = {0, 0, 16, 48};

static void drawTyped() {
  const char* tail = text;                             // the end matters most
  while (tft.textWidth(tail, 4) > 290) tail++;
  tft.fillRect(4, 38, 312, 36, COL_BG);
  tft.drawRect(4, 38, 312, 36, COL_DIM);
  tft.setTextColor(COL_TEMP, COL_BG);
  tft.setTextDatum(ML_DATUM);
  int w = tft.drawString(tail, 12, 57, 4);
  tft.fillRect(14 + w, 44, 2, 24, COL_ACCENT);
}

static void drawKeys() {
  tft.fillRect(0, KEYS_Y, 320, 160, COL_BG);
  for (int r = 0; r < 4; r++) {
    const char* row = LAYOUT[keys][r];
    for (int i = 0; row[i]; i++) {
      char label[2] = {row[i], 0};
      button(ROW_X[r] + i * KEY_W, KEYS_Y + r * KEY_H, KEY_W, KEY_H, label, row[i] == '`' ? 2 : 4);   // font 4 has no backtick
    }
  }
  int y = KEYS_Y + 3 * KEY_H;
  if (keys != KEYS_SYMBOLS) button(0, y, 48, KEY_H, "Shift", 2, keys == KEYS_UPPER ? COL_ACCENT : COL_TEMP);
  button(272, y, 48, KEY_H, "Del", 2);
  y += KEY_H;
  button(0, y, 72, KEY_H, keys == KEYS_SYMBOLS ? "abc" : "#+=", 2);
  button(72, y, 160, KEY_H, "space", 2);
  button(232, y, 88, KEY_H, "Join", 4, COL_ON);
}

static void openKeyboard(bool keepText) {
  page = PAGE_KEYBOARD;
  if (!keepText) { text[0] = 0; keys = KEYS_LOWER; }
  title(chosen.ssid);
  drawTyped();
  drawKeys();
}

static void openConnect(const char* pass) {
  connectTo(chosen.ssid, pass);
  page = PAGE_CONNECT;
  shownResult = CONNECT_BUSY;
  title(chosen.ssid);
  message("Connecting...", 110, COL_DATE);
}

static void keyboardTap(int x, int y) {
  int r = (y - KEYS_Y) / KEY_H;
  if (y < KEYS_Y) return;
  if (r == 4) {
    if (x < 72) { keys = keys == KEYS_SYMBOLS ? KEYS_LOWER : KEYS_SYMBOLS; drawKeys(); return; }
    if (x >= 232) {
      if (strlen(text) >= 8) { openConnect(text); return; }
      tft.fillRect(5, 39, 310, 34, COL_BG);
      message("Passwords have at least 8 characters", 56, TFT_ORANGE);
      return;
    }
    typeChar(' ', 63);
  } else if (r == 3 && x < 48) {
    if (keys == KEYS_SYMBOLS) return;
    keys = keys == KEYS_UPPER ? KEYS_LOWER : KEYS_UPPER;
    drawKeys();
    return;
  } else if (r == 3 && x >= 272) {
    deleteChar();
  } else {
    int i = (x - ROW_X[r]) / KEY_W;
    if (x < ROW_X[r] || i >= (int)strlen(LAYOUT[keys][r])) return;
    typeChar(LAYOUT[keys][r][i], 63);
  }
  drawTyped();
}

// ---- Outage group -----------------------------------------------------------
static const char* const PAD[3][4] = {{"1", "2", "3", "Del"}, {"4", "5", "6", "."}, {"7", "8", "9", "0"}};
static const int PAD_Y = 104, PAD_H = 33;

static void drawGroup() {
  tft.fillRect(0, 72, 320, 32, COL_BG);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.setTextDatum(ML_DATUM);
  tft.drawString("Group", 12, 88, 2);
  tft.setTextColor(COL_TEMP, COL_BG);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(text[0] ? text : "_", 160, 89, 4);
}

static void drawProvider() {
  button(0, 36, 320, 34, PROVIDERS[provider].name);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(COL_ACCENT, COL_KEY);
  tft.drawString("change", 310, 53, 2);
}

static void openOutage() {
  page = PAGE_OUTAGE;
  Settings s = getSettings();
  provider = s.provider;
  strlcpy(text, s.group, sizeof(text));
  replaceText = true;
  title("Outage group");
  drawProvider();
  drawGroup();
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 4; c++) button(c * 80, PAD_Y + r * PAD_H, 80, PAD_H, PAD[r][c]);
  button(0, 206, 320, 34, "Save", 4, COL_ON);
}

static void outageTap(int x, int y) {
  if (y < 36) return;
  if (y < 72) { provider = (provider + 1) % PROVIDER_COUNT; drawProvider(); return; }
  if (y >= 206) {
    if (saveOutage(text, provider)) { refreshOutage(); close(); return; }
    tft.fillRect(0, 72, 320, 32, COL_BG);
    message("Use a group like 12.1", 88, TFT_ORANGE);
    return;
  }
  if (y < PAD_Y || y >= PAD_Y + 3 * PAD_H) return;
  const char* key = PAD[(y - PAD_Y) / PAD_H][x / 80];
  if (key[1]) deleteChar();
  else {
    if (replaceText) text[0] = 0;
    typeChar(key[0], 4);
  }
  replaceText = false;
  drawGroup();
}

// ---- Entry points -----------------------------------------------------------
bool settingsPageOpen() { return page != PAGE_NONE; }

bool openSettingsPage(int x, int y) {
  if (inside(x, y, 0, WIFI_ROW_Y, 320, ROW_H))   { openWifi();   return true; }
  if (inside(x, y, 0, OUTAGE_ROW_Y, 320, ROW_H)) { openOutage(); return true; }
  return false;
}

static void wifiTap(int x, int y) {
  if (y >= FOOT_Y) {
    if (x < 62) { if (firstItem > 0) { firstItem -= LIST_ROWS; drawWifi(); } }
    else if (x < 160) openWifi();
    else if (x < 258) { runPhoneSetup(); close(); }
    else if (firstItem + LIST_ROWS < itemCount) { firstItem += LIST_ROWS; drawWifi(); }
    return;
  }
  int i = firstItem + (y - LIST_Y) / LIST_ROW;
  if (y < LIST_Y || y >= LIST_Y + LIST_ROWS * LIST_ROW || i >= itemCount) return;
  chosen = items[i];
  if (chosen.saved)     { page = PAGE_NETWORK; forgetAsked = false; drawNetwork(); }
  else if (chosen.open) { text[0] = 0; openConnect(""); }
  else                  openKeyboard(false);
}

static void networkTap(int x, int y) {
  if (inside(x, y, 20, 50, 280, 44)) {
    Settings s = getSettings();
    for (int i = 0; i < s.netCount; i++)
      if (!strcmp(s.nets[i].ssid, chosen.ssid)) strlcpy(text, s.nets[i].pass, sizeof(text));
    char pass[64];
    strlcpy(pass, text, sizeof(pass));
    text[0] = 0;                                       // never show a saved password
    openConnect(pass);
  } else if (inside(x, y, 20, 104, 280, 44)) {
    openKeyboard(false);
  } else if (inside(x, y, 20, 158, 280, 44)) {
    if (!forgetAsked) { forgetAsked = true; drawNetwork(); return; }
    forgetWifi(chosen.ssid);
    openWifi();
  }
}

void settingsPageTap(int x, int y) {
  if (x < 60 && y < 36) {                              // back
    if (page == PAGE_NETWORK || page == PAGE_KEYBOARD) openWifi();
    else close();
    return;
  }
  switch (page) {
    case PAGE_WIFI:     wifiTap(x, y); break;
    case PAGE_NETWORK:  networkTap(x, y); break;
    case PAGE_KEYBOARD: keyboardTap(x, y); break;
    case PAGE_OUTAGE:   outageTap(x, y); break;
    case PAGE_CONNECT:
      if (shownResult == CONNECT_OK) close();
      else if (shownResult == CONNECT_FAILED && inside(x, y, 20, 150, 280, 44)) openKeyboard(true);
      break;
    default: break;
  }
}

void updateSettingsPage() {
  if (page == PAGE_WIFI && itemCount < 0) {
    itemCount = readNetworkList(items);
    if (itemCount >= 0) drawWifi();
  } else if (page == PAGE_CONNECT) {
    ConnectResult r = connectResult();
    if (r != shownResult) {
      shownResult = r;
      resultSince = millis();
      title(chosen.ssid);
      if (r == CONNECT_OK) message("Connected and saved", 110, COL_ON);
      if (r == CONNECT_FAILED) {
        message("Could not connect. Check the password.", 100, TFT_ORANGE);
        button(20, 150, 280, 44, "Enter password");
      }
    }
    if (r == CONNECT_OK && millis() - resultSince > 2000) close();
  }
}
