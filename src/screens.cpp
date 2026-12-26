#include "screens.h"
#include "config.h"

#include "colours.h"
#include "settings.h"

static const int BODY_Y = 27;    // below the header

// ---- Shared parts -----------------------------------------------------------
void drawStatus(const char* msg) {
  tft.fillScreen(COL_BG);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(msg, 160, 120, 4);
}

static void drawDots(Screen active) {
  for (int i = 0; i < SCREEN_COUNT; i++) {
    int x = 160 + (i * 2 - (SCREEN_COUNT - 1)) * 6;
    tft.fillCircle(x, 235, 2, i == active ? TFT_WHITE : COL_NODATA);
  }
}

static void drawHeader(const char* title, uint16_t colour) {
  tft.setTextColor(colour, COL_BG);
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(240);
  tft.drawString(title, 6, 2, 4);
  tft.setTextPadding(0);
}

// "--:--" until the clock is synced
static void timeText(char (&buf)[6], const struct tm& t, bool timeSet) {
  if (timeSet) strftime(buf, sizeof(buf), "%H:%M", &t);
  else         strcpy(buf, "--:--");
}

static void drawHeaderTime(const struct tm& t, bool timeSet) {
  char buf[6];
  timeText(buf, t, timeSet);
  tft.setTextColor(COL_TIME, COL_BG);
  tft.setTextDatum(TR_DATUM);
  tft.setTextPadding(68);
  tft.drawString(buf, 314, 2, 4);
  tft.setTextPadding(0);
}

static void drawUpdated(const char* hhmm) {
  char buf[12];
  snprintf(buf, sizeof(buf), "upd %s", hhmm);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.setTextDatum(BR_DATUM);
  tft.drawString(buf, 316, 238, 1);
}

static const char* loadingText = "";       // why there is no data yet

static void drawLoading() {
  tft.setTextColor(COL_DIM, COL_BG);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(loadingText, 160, 120, 4);
}

// ---- Clock + weather --------------------------------------------------------
static const char* weatherText(int code) {
  switch (code) {
    case 0:  return "Clear sky";
    case 1:  return "Mainly clear";
    case 2:  return "Partly cloudy";
    case 3:  return "Overcast";
    case 45: case 48: return "Fog";
    case 51: case 53: case 55: return "Drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: case 67: return "Freezing rain";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: case 81: case 82: return "Rain showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Thunderstorm, hail";
    default: return "Unknown";
  }
}

static void drawTime(const struct tm& t, bool timeSet) {
  char buf[6];
  timeText(buf, t, timeSet);
  tft.setTextColor(COL_TIME, COL_BG);
  tft.setTextDatum(TC_DATUM);
  tft.setTextSize(2);                                  // 7-segment font, doubled
  tft.setTextPadding(tft.textWidth("88:88", 7));       // overwrite old digits
  tft.drawString(buf, 160, 4, 7);
  tft.setTextPadding(0);
  tft.setTextSize(1);
}

static void drawDate(const struct tm& t, bool timeSet) {
  char wday[12], month[12], buf[40];
  strftime(wday, sizeof(wday), "%A", &t);
  strftime(month, sizeof(month), "%B", &t);
  snprintf(buf, sizeof(buf), "%s, %d %s", wday, t.tm_mday, month);
  if (!timeSet) strcpy(buf, "Waiting for time...");

  tft.fillRect(0, 104, 320, 28, COL_BG);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextDatum(TC_DATUM);
  if (tft.textWidth(buf, 4) <= 316) tft.drawString(buf, 160, 106, 4);
  else                              tft.drawString(buf, 160, 112, 2);
  tft.drawFastHLine(10, 134, 300, COL_DIM);
}

static void drawWeather(const AppData& d) {
  tft.fillRect(0, 137, 320, 93, COL_BG);
  tft.setTextDatum(TL_DATUM);

  if (!d.version[SRC_WEATHER]) {
    tft.setTextColor(COL_DIM, COL_BG);
    tft.drawString(loadingText, 12, 175, 4);
    return;
  }
  const Weather& weather = d.weather;
  char buf[32];

  // Big temperature on the left
  snprintf(buf, sizeof(buf), "%ld", lroundf(weather.temp));
  tft.setTextColor(COL_TEMP, COL_BG);
  int w = tft.drawString(buf, 12, 142, 6);             // font 6: 48 px digits
  int x = 12 + w + 4;
  tft.drawCircle(x + 4, 148, 4, COL_TEMP);              // degree sign
  tft.drawCircle(x + 4, 148, 3, COL_TEMP);
  tft.drawString("C", x + 12, 142, 4);

  // Details on the right
  const int rx = 182;
  tft.setTextColor(COL_DATE, COL_BG);
  snprintf(buf, sizeof(buf), "Feels like %ldC", lroundf(weather.feels));
  tft.drawString(buf, rx, 142, 2);
  snprintf(buf, sizeof(buf), "Humidity %d%%", weather.humidity);
  tft.drawString(buf, rx, 160, 2);
  snprintf(buf, sizeof(buf), "Wind %ld km/h", lroundf(weather.wind));
  tft.drawString(buf, rx, 178, 2);
  snprintf(buf, sizeof(buf), "Lo %ld / Hi %ldC", lroundf(weather.tMin), lroundf(weather.tMax));
  tft.drawString(buf, rx, 196, 2);

  // Description under the temperature
  tft.setTextColor(COL_ACCENT, COL_BG);
  tft.drawString(weatherText(weather.code), 12, 204, 4);
  drawUpdated(d.updated[SRC_WEATHER]);
}

static void clockScreen(const AppData& d, const struct tm& now, bool timeSet, bool full, bool newMinute) {
  static uint32_t shown;
  static int lastDay;
  if (full || newMinute) drawTime(now, timeSet);
  if (full || now.tm_yday != lastDay) { lastDay = now.tm_yday; drawDate(now, timeSet); }
  if (full || d.version[SRC_WEATHER] != shown) { shown = d.version[SRC_WEATHER]; drawWeather(d); }
}

// ---- Air-raid alert map -----------------------------------------------------
static void drawMap(const Alerts& a, bool fresh) {
  const int left = (320 - MAP_W) / 2;
  tft.startWrite();
  int x = 0, y = 0;
  for (size_t i = 0; i < sizeof(MAP_RUNS); i += 2) {
    uint8_t len = pgm_read_byte(&MAP_RUNS[i]), id = pgm_read_byte(&MAP_RUNS[i + 1]);
    if (id != MAP_OUTSIDE) {
      uint16_t c = COL_NODATA;
      if (id == MAP_BORDER)                        c = COL_BG;
      else if (fresh && a.region[id] == REGION_ALERT) c = COL_ALERT;
      else if (fresh && a.region[id] == REGION_CLEAR) c = COL_CLEAR;
      tft.drawFastHLine(left + x, BODY_Y + y, len, c);
    }
    x += len;
    if (x >= MAP_W) { x = 0; y++; }
  }
  tft.endWrite();
}

static void alertScreen(const AppData& d, bool full) {
  static uint32_t shown;
  static bool shownFresh;
  // Old data must never look like "all clear", so it turns the map grey
  bool fresh = d.version[SRC_ALERTS] && time(nullptr) - d.alerts.sourceTime < 120;
  if (!full && shown == d.version[SRC_ALERTS] && shownFresh == fresh) return;
  shown = d.version[SRC_ALERTS];
  shownFresh = fresh;

  RegionState kyiv = fresh ? d.alerts.region[REGION_KYIV] : REGION_UNKNOWN;
  if (!shown)                     drawHeader(loadingText, COL_DIM);
  else if (!fresh)                drawHeader("No fresh data", TFT_ORANGE);
  else if (kyiv == REGION_ALERT)  drawHeader("Kyiv: ALERT", TFT_RED);
  else if (kyiv == REGION_CLEAR)  drawHeader("Kyiv: no alert", COL_ON);
  else                            drawHeader("Kyiv: unknown", TFT_ORANGE);
  drawMap(d.alerts, fresh);

  char buf[16] = "";
  if (fresh) {
    int n = 0;
    for (RegionState r : d.alerts.region) n += r == REGION_ALERT;
    snprintf(buf, sizeof(buf), "Alerts: %d", n);
  }
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextDatum(BL_DATUM);
  tft.setTextPadding(76);
  tft.drawString(buf, 6, 226, 2);
  tft.setTextPadding(0);
  if (shown) drawUpdated(d.updated[SRC_ALERTS]);
}

// ---- Power outages ----------------------------------------------------------
static const OutageDay* findDay(const Outage& o, time_t when) {
  struct tm t;
  char date[11];
  strftime(date, sizeof(date), "%Y-%m-%d", localtime_r(&when, &t));
  for (const OutageDay& day : o.day)
    if (!strcmp(day.date, date)) return &day;
  return nullptr;
}

static bool applies(const OutageDay* d) {
  return d && !strcmp(d->status, "ScheduleApplies");
}

static bool isOff(const OutageDay& d, int minute) {
  for (int i = 0; i < d.count; i++)
    if (d.slots[i].off && minute >= d.slots[i].start && minute < d.slots[i].end) return true;
  return false;
}

static void drawTimeline(const OutageDay& day, int minute) {
  const int x0 = 16, y = 172, w = 288, h = 26;         // 5 minutes per pixel
  tft.fillRect(0, y - 8, 320, h + 28, COL_BG);
  for (int i = 0; i < w; i++)
    tft.drawFastVLine(x0 + i, y, h, isOff(day, i * 5) ? COL_ALERT : COL_ON);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.setTextDatum(TC_DATUM);
  for (int hour = 0; hour <= 24; hour += 4) tft.drawNumber(hour, x0 + hour * 12, y + h + 3, 2);
  int nx = x0 + minute / 5;
  tft.fillTriangle(nx - 5, y - 8, nx + 5, y - 8, nx, y - 1, TFT_WHITE);
  tft.drawFastVLine(nx, y, h, TFT_WHITE);
}

static void outageScreen(const AppData& d, const struct tm& now, bool timeSet, bool full, bool newMinute) {
  static uint32_t shown;
  static int target;            // minutes from today's midnight, -1 = no switch known
  bool changed = full || shown != d.version[SRC_OUTAGE];
  int minute = now.tm_hour * 60 + now.tm_min;
  if (changed || newMinute) {
    shown = d.version[SRC_OUTAGE];
    target = -1;
    tft.fillRect(0, BODY_Y, 320, 203, COL_BG);
    if (!shown || !timeSet) { drawHeader("Power", COL_DATE); drawLoading(); return; }
    if (!d.outage.group[0] || !d.outage.found) {
      char msg[40] = "Outage group is not set";
      if (d.outage.group[0]) snprintf(msg, sizeof(msg), "Group %s not found", d.outage.group);
      drawHeader("Power", COL_DATE);
      tft.setTextDatum(TC_DATUM);
      tft.setTextColor(TFT_ORANGE, COL_BG);
      tft.drawString(msg, 160, 95, 4);
      tft.setTextColor(COL_DATE, COL_BG);
      tft.drawString("Set it on the Settings screen", 160, 130, 2);
      return;
    }
    char title[24];
    snprintf(title, sizeof(title), "Power, group %s", d.outage.group);
    drawHeader(title, COL_DATE);
    drawUpdated(d.updated[SRC_OUTAGE]);

    struct tm noon = now;       // noon, so a DST change cannot shift the date
    noon.tm_hour = 12;
    noon.tm_isdst = -1;
    time_t base = mktime(&noon);
    const OutageDay* today = findDay(d.outage, base);
    const OutageDay* tomorrow = findDay(d.outage, base + 86400);

    tft.setTextDatum(TC_DATUM);
    if (!applies(today)) {
      const char* line1 = "No schedule for today";
      const char* line2 = today ? today->status : "Waiting for new data";
      if (today && !strcmp(today->status, "EmergencyShutdowns")) {
        line1 = "Emergency shutdowns";
        line2 = "The schedule is not in force";
      } else if (today && !strcmp(today->status, "WaitingForSchedule")) {
        line2 = "Not published yet";
      }
      tft.setTextColor(TFT_ORANGE, COL_BG);
      tft.drawString(line1, 160, 95, 4);
      tft.setTextColor(COL_DATE, COL_BG);
      tft.drawString(line2, 160, 130, 2);
      return;
    }

    bool off = isOff(*today, minute);
    int end = applies(tomorrow) ? 2880 : 1440;
    for (int m = minute + 1; m < end; m++) {
      bool o = m < 1440 ? isOff(*today, m) : isOff(*tomorrow, m - 1440);
      if (o != off) { target = m; break; }
    }

    tft.setTextColor(off ? COL_ALERT : COL_ON, COL_BG);
    tft.drawString(off ? "Power is OFF" : "Power is ON", 160, 36, 4);
    char buf[40];
    if (target >= 0)
      snprintf(buf, sizeof(buf), "%s at %02d:%02d%s, in", off ? "Back on" : "Switches off",
               target / 60 % 24, target % 60, target >= 1440 ? " tomorrow" : "");
    else
      snprintf(buf, sizeof(buf), "No more switches %s", end > 1440 ? "until tomorrow night" : "today");
    tft.setTextColor(COL_DATE, COL_BG);
    tft.drawString(buf, 160, 68, 2);
    drawTimeline(*today, minute);
  }

  if (target >= 0) {            // countdown, every second
    int left = max(0, target * 60 - (minute * 60 + now.tm_sec));
    char buf[12];
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d", left / 3600, left / 60 % 60, left % 60);
    tft.setTextColor(TFT_WHITE, COL_BG);
    tft.setTextDatum(TC_DATUM);
    tft.drawString(buf, 160, 94, 7);
  }
}

// ---- Currency ---------------------------------------------------------------
static void drawRate(const char* name, const Rate& r, int y) {
  char buf[32];
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COL_ACCENT, COL_BG);
  tft.drawString(name, 12, y + 4, 4);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.drawString("NBU", 12, y + 30, 2);

  snprintf(buf, sizeof(buf), "%.2f", r.nbu);
  tft.setTextColor(TFT_WHITE, COL_BG);
  tft.drawString(buf, 80, y + 4, 6);

  float diff = r.nbu - r.nbuPrev;
  if (fabsf(diff) >= 0.005f) {
    int x = 232, ty = y + 14;
    if (diff > 0) tft.fillTriangle(x, ty + 10, x + 12, ty + 10, x + 6, ty, COL_TIME);
    else          tft.fillTriangle(x, ty, x + 12, ty, x + 6, ty + 10, COL_TIME);
    snprintf(buf, sizeof(buf), "%.2f", fabsf(diff));
    tft.setTextColor(COL_TIME, COL_BG);
    tft.drawString(buf, x + 18, y + 10, 4);
  }

  if (r.buy > 0 && r.sell > 0) {
    tft.setTextColor(COL_DIM, COL_BG);
    tft.drawString("Mono buy / sell", 12, y + 62, 2);
    snprintf(buf, sizeof(buf), "%.2f / %.2f", r.buy, r.sell);
    tft.setTextColor(COL_DATE, COL_BG);
    tft.drawString(buf, 130, y + 58, 4);
  }
}

static void ratesScreen(const AppData& d, bool full) {
  static uint32_t shown;
  if (!full && shown == d.version[SRC_RATES]) return;
  shown = d.version[SRC_RATES];
  if (full) drawHeader("Rates, UAH", COL_DATE);
  tft.fillRect(0, BODY_Y, 320, 203, COL_BG);
  if (!shown) { drawLoading(); return; }
  drawRate("USD", d.rates.usd, 34);
  tft.drawFastHLine(10, 128, 300, COL_NODATA);
  drawRate("EUR", d.rates.eur, 134);
  drawUpdated(d.updated[SRC_RATES]);
}

// ---- Settings ---------------------------------------------------------------
static void drawSettingsRow(const char* label, const char* value, int y) {
  tft.fillRect(8, y, 304, ROW_H, COL_KEY);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(COL_TEMP, COL_KEY);
  int x = 18 + tft.drawString(label, 18, y + ROW_H / 2 + 1, 4) + 12;
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(COL_ACCENT, COL_KEY);
  tft.drawString(">", 304, y + ROW_H / 2 + 1, 4);
  char buf[40];
  strlcpy(buf, value, sizeof(buf));
  while (buf[0] && tft.textWidth(buf, 2) > 284 - x) buf[strlen(buf) - 1] = 0;
  tft.drawString(buf, 284, y + ROW_H / 2, 2);
}

static void settingsScreen(const NetInfo& net, bool full, bool newMinute) {
  static bool connected;
  if (!full && !newMinute && connected == net.connected) return;
  connected = net.connected;
  if (full) drawHeader("Settings", COL_DATE);

  Settings s = getSettings();
  char buf[48];
  drawSettingsRow("Wi-Fi", net.connected ? net.ssid : net.saved ? "Not connected" : "Not set", WIFI_ROW_Y);
  if (s.group[0]) snprintf(buf, sizeof(buf), "%s %s", PROVIDERS[s.provider].name, s.group);
  else            strcpy(buf, "Not set");
  drawSettingsRow("Outages", buf, OUTAGE_ROW_Y);

  tft.fillRect(0, 134, 320, 40, COL_BG);
  if (net.connected) {
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(COL_DIM, COL_BG);
    snprintf(buf, sizeof(buf), "Address %s, signal %d dBm", net.ip, net.rssi);
    tft.drawString(buf, 160, 136, 2);
    tft.drawString("Outage group also at http://" HOSTNAME ".local", 160, 154, 2);
  }
  tft.setTextColor(COL_DATE, COL_BG);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("< Previous", 18, 194, 4);
  tft.setTextDatum(TR_DATUM);
  tft.drawString("Next >", 302, 194, 4);
}

void drawPhoneSetup(const char* ap, const char* pass, const char* ip) {
  tft.fillScreen(COL_BG);
  drawHeader("Phone setup", COL_TIME);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COL_DATE, COL_BG);
  tft.drawString("1. Join this Wi-Fi on your phone:", 12, 38, 2);
  tft.drawString("Password:", 12, 88, 2);
  tft.drawString("2. If no page opens, go to:", 12, 126, 2);
  tft.setTextColor(COL_ACCENT, COL_BG);
  tft.drawString(ap, 12, 56, 4);
  tft.drawString(pass, 90, 84, 4);
  char buf[32];
  snprintf(buf, sizeof(buf), "http://%s", ip);
  tft.drawString(buf, 12, 144, 4);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.drawString("Tap to cancel", 12, 210, 2);
}

// ---- Dispatcher -------------------------------------------------------------
void drawScreen(Screen s, const AppData& d, const NetInfo& net, const struct tm& now, bool timeSet, bool full) {
  static int lastMinute = -1;
  static bool lastTimeSet = false, lastConnected = false;
  static const char* lastLoading = "";
  bool newMinute = timeSet && now.tm_min != lastMinute;
  if (timeSet) lastMinute = now.tm_min;

  loadingText = !net.saved     ? "Set up Wi-Fi in Settings"
              : !net.connected ? "Waiting for Wi-Fi..."
                               : "Loading...";
  // Screens still without data show the new reason
  static const int SOURCE[SCREEN_COUNT] = {SRC_WEATHER, SRC_ALERTS, SRC_OUTAGE, SRC_RATES, -1};
  if (loadingText != lastLoading && SOURCE[s] >= 0 && !d.version[SOURCE[s]]) full = true;
  if (timeSet != lastTimeSet) full = true;
  lastLoading = loadingText;
  lastTimeSet = timeSet;

  if (full) { tft.fillScreen(COL_BG); drawDots(s); }
  if (full || net.connected != lastConnected) {
    lastConnected = net.connected;
    tft.setTextColor(TFT_ORANGE, COL_BG);
    tft.setTextDatum(BL_DATUM);
    tft.setTextPadding(60);
    tft.drawString(net.connected ? "" : "no Wi-Fi", 4, 239, 1);
    tft.setTextPadding(0);
  }
  if (s != SCREEN_CLOCK && (full || newMinute)) drawHeaderTime(now, timeSet);
  switch (s) {
    case SCREEN_CLOCK:    clockScreen(d, now, timeSet, full, newMinute); break;
    case SCREEN_ALERTS:   alertScreen(d, full); break;
    case SCREEN_OUTAGE:   outageScreen(d, now, timeSet, full, newMinute); break;
    case SCREEN_RATES:    ratesScreen(d, full); break;
    case SCREEN_SETTINGS: settingsScreen(net, full, newMinute); break;
    default: break;
  }
}
