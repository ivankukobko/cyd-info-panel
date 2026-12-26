#include "app_data.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "settings.h"

static AppData data;               // guarded by dataLock
static SemaphoreHandle_t dataLock;

void copyData(AppData& out) {
  xSemaphoreTake(dataLock, portMAX_DELAY);
  out = data;
  xSemaphoreGive(dataLock);
}

template <typename T>
static void publish(Source src, T& target, const T& value) {
  struct tm now;
  bool haveTime = getLocalTime(&now, 10);
  xSemaphoreTake(dataLock, portMAX_DELAY);
  target = value;
  data.version[src]++;
  if (haveTime) strftime(data.updated[src], sizeof(data.updated[src]), "%H:%M", &now);
  xSemaphoreGive(dataLock);
}

static bool getJson(const char* url, JsonDocument& doc, const JsonDocument* filter = nullptr) {
  WiFiClientSecure client;
  client.setInsecure();            // no certificate check
  HTTPClient http;
  if (!http.begin(client, url)) return false;
  http.setTimeout(10000);

  int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.printf("HTTP %d: %s\n", status, url);
    http.end();
    return false;
  }
  String payload = http.getString();
  http.end();

  DeserializationError err = filter
      ? deserializeJson(doc, payload, DeserializationOption::Filter(*filter))
      : deserializeJson(doc, payload);
  if (err) Serial.printf("JSON %s: %s\n", err.c_str(), url);
  return !err;
}

// ---- Weather (Open-Meteo) ---------------------------------------------------
static bool fetchWeather() {
  char url[400];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
           "weather_code,wind_speed_10m"
           "&daily=temperature_2m_max,temperature_2m_min"
           "&timezone=auto&forecast_days=1",
           LATITUDE, LONGITUDE);
  JsonDocument doc;
  if (!getJson(url, doc)) return false;
  JsonObject cur = doc["current"];
  if (cur.isNull()) return false;

  Weather w;
  w.temp     = cur["temperature_2m"] | 0.0f;
  w.feels    = cur["apparent_temperature"] | 0.0f;
  w.humidity = cur["relative_humidity_2m"] | 0;
  w.wind     = cur["wind_speed_10m"] | 0.0f;
  w.code     = cur["weather_code"] | 0;
  w.tMax     = doc["daily"]["temperature_2m_max"][0] | 0.0f;
  w.tMin     = doc["daily"]["temperature_2m_min"][0] | 0.0f;
  publish(SRC_WEATHER, data.weather, w);
  return true;
}

// ---- Air-raid alerts (Ubilling, no key, limit 2 requests/s) -----------------
static bool fetchAlerts() {
  JsonDocument doc;
  if (!getJson("https://ubilling.net.ua/aerialalerts/", doc)) return false;
  JsonObject states = doc["states"];
  if (states.isNull()) return false;

  Alerts a = {};
  for (int i = 0; i < REGION_COUNT; i++) {
    JsonVariant now = states[REGION_NAMES[i]]["alertnow"];
    // A region missing from the answer stays "unknown", never "clear"
    if (now.is<bool>()) a.region[i] = now.as<bool>() ? REGION_ALERT : REGION_CLEAR;
  }

  struct tm t = {};
  const char* cached = doc["cachedat"] | "";   // Kyiv time
  if (sscanf(cached, "%d-%d-%d %d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday,
             &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return false;
  t.tm_year -= 1900;
  t.tm_mon  -= 1;
  t.tm_isdst = -1;
  a.sourceTime = mktime(&t);
  publish(SRC_ALERTS, data.alerts, a);
  return true;
}

// ---- Currency (NBU official + Monobank card) --------------------------------
static bool fetchNbu(const char* code, Rate& r) {
  time_t now = time(nullptr), from = now - 10 * 86400;   // spans weekends and holidays
  struct tm t;
  char start[9], end[9], url[200];
  strftime(start, sizeof(start), "%Y%m%d", localtime_r(&from, &t));
  strftime(end, sizeof(end), "%Y%m%d", localtime_r(&now, &t));
  snprintf(url, sizeof(url),
           "https://bank.gov.ua/NBU_Exchange/exchange_site?valcode=%s"
           "&sort=exchangedate&order=desc&json&start=%s&end=%s", code, start, end);
  JsonDocument doc;
  if (!getJson(url, doc)) return false;

  r.nbu = doc[0]["rate_per_unit"] | 0.0f;
  r.nbuPrev = r.nbu;
  for (JsonObject day : doc.as<JsonArray>()) {
    float v = day["rate_per_unit"] | r.nbu;
    if (v != r.nbu) { r.nbuPrev = v; break; }
  }
  return r.nbu > 0;
}

static bool fetchRates() {
  Rates r = {};
  if (!fetchNbu("usd", r.usd) || !fetchNbu("eur", r.eur)) return false;

  JsonDocument filter, doc;
  for (const char* key : {"currencyCodeA", "currencyCodeB", "rateBuy", "rateSell"})
    filter[0][key] = true;
  if (!getJson("https://api.monobank.ua/bank/currency", doc, &filter)) return false;
  for (JsonObject o : doc.as<JsonArray>()) {
    if ((o["currencyCodeB"] | 0) != 980) continue;       // 980 = UAH
    int a = o["currencyCodeA"] | 0;
    Rate* dst = a == 840 ? &r.usd : a == 978 ? &r.eur : nullptr;
    if (!dst) continue;
    dst->buy  = o["rateBuy"] | 0.0f;
    dst->sell = o["rateSell"] | 0.0f;
  }
  publish(SRC_RATES, data.rates, r);
  return true;
}

// ---- Power outages (Yasno) --------------------------------------------------
static void readDay(JsonObject src, OutageDay& d) {
  strlcpy(d.date, src["date"] | "", sizeof(d.date));     // keeps the YYYY-MM-DD part
  strlcpy(d.status, src["status"] | "", sizeof(d.status));
  for (JsonObject s : src["slots"].as<JsonArray>()) {
    if (d.count == MAX_SLOTS) break;
    auto& slot = d.slots[d.count++];
    slot.start = s["start"] | 0;
    slot.end   = s["end"] | 0;
    slot.off   = strcmp(s["type"] | "", "NotPlanned") != 0;
  }
}

static bool fetchOutage() {
  Settings cfg = getSettings();
  Outage o = {};
  strlcpy(o.group, cfg.group, sizeof(o.group));
  if (cfg.group[0]) {
    char url[160];
    const Provider& p = PROVIDERS[cfg.provider];
    snprintf(url, sizeof(url),
             "https://app.yasno.ua/api/blackout-service/public/shutdowns"
             "/regions/%d/dsos/%d/planned-outages", p.region, p.dso);
    JsonDocument filter, doc;
    filter[cfg.group] = true;      // the answer has every group; keep only ours
    if (!getJson(url, doc, &filter)) return false;
    JsonObject group = doc[cfg.group];
    o.found = !group.isNull();
    if (o.found) {
      readDay(group["today"], o.day[0]);
      readDay(group["tomorrow"], o.day[1]);
    }
  }
  publish(SRC_OUTAGE, data.outage, o);
  return true;
}

// ---- Background task --------------------------------------------------------
struct Job {
  const char* name;
  bool (*fetch)();
  uint32_t intervalMs, retryMs;
  uint32_t last, wait;             // wait 0 = due now
};

static Job jobs[] = {
  {"alerts",  fetchAlerts,  20 * 1000,      10 * 1000, 0, 0},
  {"weather", fetchWeather, 15 * 60 * 1000, 60 * 1000, 0, 0},
  {"outage",  fetchOutage,  10 * 60 * 1000, 60 * 1000, 0, 0},
  {"rates",   fetchRates,   30 * 60 * 1000, 5 * 60 * 1000, 0, 0},  // Monobank limits requests
};

static volatile bool outageChanged = false;
void refreshOutage() { outageChanged = true; }

static void dataTask(void*) {
  for (;;) {
    if (outageChanged) {
      outageChanged = false;
      for (Job& j : jobs) if (j.fetch == fetchOutage) j.wait = 0;
    }
    struct tm now;
    if (WiFi.status() == WL_CONNECTED && getLocalTime(&now, 10)) {
      for (Job& j : jobs) {
        if (millis() - j.last < j.wait) continue;
        bool ok = j.fetch();
        j.last = millis();
        j.wait = ok ? j.intervalMs : j.retryMs;
        Serial.printf("%s: %s, free heap %u, stack left %u\n", j.name, ok ? "ok" : "FAILED",
                      ESP.getFreeHeap(), uxTaskGetStackHighWaterMark(nullptr));
        // Alerts matter most: go back to the top so they never wait for the whole list
        break;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void startDataTask() {
  dataLock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(dataTask, "data", 12288, nullptr, 1, nullptr, 0);
}
