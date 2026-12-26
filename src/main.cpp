// CYD (ESP32-2432S028R) multi-screen info panel
// Screens: clock + weather, air-raid alert map, power outages, currency, settings
// Tap the right half of the screen for the next one, the left half to go back

#include <Arduino.h>
#include "app_data.h"
#include "network.h"
#include "screens.h"
#include "settings.h"
#include "settings_ui.h"
#include "touch.h"

TFT_eSPI tft;

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(1);   // landscape, 320x240
  startTouch();
  loadSettings();
  startDataTask();
  startNetwork();
}

void loop() {
  static AppData data;
  static int screen = SCREEN_CLOCK;
  static bool full = true;

  int x, y;
  bool pageWasOpen = settingsPageOpen();
  if (readTap(x, y)) {
    if (pageWasOpen) {
      settingsPageTap(x, y);
    } else if (screen != SCREEN_SETTINGS || !openSettingsPage(x, y)) {
      screen = (screen + (x < 160 ? -1 : 1) + SCREEN_COUNT) % SCREEN_COUNT;
      full = true;
    }
  }
  handleNetwork();

  if (settingsPageOpen()) updateSettingsPage();
  if (settingsPageOpen()) {
    full = true;        // redraw the Settings screen once the page closes
  } else {
    time_t t = time(nullptr);
    struct tm now;
    localtime_r(&t, &now);
    bool timeSet = now.tm_year > 120;   // starts in 1970 until the first sync
    copyData(data);
    drawScreen((Screen)screen, data, getNetInfo(), now, timeSet, full);
    full = false;
  }
  delay(settingsPageOpen() ? 5 : 20);
}
