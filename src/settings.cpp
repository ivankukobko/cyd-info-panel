#include "settings.h"
#include <Preferences.h>
#if __has_include("secrets.h")
#include "secrets.h"             // optional first-boot Wi-Fi credentials
#endif

static Settings current;
static SemaphoreHandle_t lock;

void loadSettings() {
  lock = xSemaphoreCreateMutex();
  Preferences p;
  p.begin("cyd", false);
  if (p.isKey("nets")) {
    p.getBytes("nets", current.nets, sizeof(current.nets));
    current.netCount = constrain(p.getInt("netCount", 0), 0, MAX_NETWORKS);
  }
#ifdef WIFI_SSID
  else {
    strlcpy(current.nets[0].ssid, WIFI_SSID, sizeof(current.nets[0].ssid));
    strlcpy(current.nets[0].pass, WIFI_PASS, sizeof(current.nets[0].pass));
    current.netCount = 1;
  }
#endif
  if (p.isKey("group")) p.getString("group", current.group, sizeof(current.group));
  current.provider = constrain(p.getInt("provider", 0), 0, PROVIDER_COUNT - 1);
  p.end();
}

Settings getSettings() {
  xSemaphoreTake(lock, portMAX_DELAY);
  Settings s = current;
  xSemaphoreGive(lock);
  return s;
}

static void store(const Settings& s) {
  xSemaphoreTake(lock, portMAX_DELAY);
  current = s;
  xSemaphoreGive(lock);
  Preferences p;
  p.begin("cyd", false);
  // Always the full array plus a count, because an empty blob cannot be stored
  p.putBytes("nets", s.nets, sizeof(s.nets));
  p.putInt("netCount", s.netCount);
  p.putString("group", s.group);
  p.putInt("provider", s.provider);
  p.end();
}

static void removeNetwork(Settings& s, const char* ssid) {
  int kept = 0;
  for (int i = 0; i < s.netCount; i++)
    if (strcmp(s.nets[i].ssid, ssid)) s.nets[kept++] = s.nets[i];
  for (int i = kept; i < MAX_NETWORKS; i++) s.nets[i] = {};   // wipe old passwords
  s.netCount = kept;
}

bool saveWifi(const char* ssid, const char* pass) {
  size_t n = strlen(ssid), m = strlen(pass);
  if (n < 1 || n > 32 || (m != 0 && (m < 8 || m > 63))) return false;   // WPA limits
  Settings s = getSettings();
  SavedNetwork added = {};
  strlcpy(added.ssid, ssid, sizeof(added.ssid));
  strlcpy(added.pass, pass, sizeof(added.pass));
  removeNetwork(s, ssid);
  if (s.netCount == MAX_NETWORKS) s.netCount--;
  for (int i = s.netCount; i > 0; i--) s.nets[i] = s.nets[i - 1];
  s.nets[0] = added;
  s.netCount++;
  store(s);
  return true;
}

void forgetWifi(const char* ssid) {
  Settings s = getSettings();
  removeNetwork(s, ssid);
  store(s);
}

// Accepts "N.N" or "NN.N"
static bool validGroup(const char* g) {
  int digits = 0;
  while (isdigit((unsigned char)*g)) { g++; digits++; }
  return digits >= 1 && digits <= 2 && g[0] == '.' && isdigit((unsigned char)g[1]) && !g[2];
}

bool saveOutage(const char* group, int provider) {
  if (!validGroup(group) || provider < 0 || provider >= PROVIDER_COUNT) return false;
  Settings s = getSettings();
  strlcpy(s.group, group, sizeof(s.group));
  s.provider = provider;
  store(s);
  return true;
}
