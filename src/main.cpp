// CYD (ESP32-2432S028R) multi-screen info panel
// Screens: clock + weather, air-raid alert map, power outages, currency, settings
// Tap the right half of the screen for the next one, the left half to go back

#include <Arduino.h>
#include "app_data.h"
#include "config.h"
#include "network.h"
#include "screens.h"
#include "settings.h"
#include "touch.h"

TFT_eSPI tft;

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(1);   // landscape, 320x240
  startTouch();
  loadSettings();
  startNetwork();

  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
  drawStatus("Syncing time...");
  struct tm now;
  getLocalTime(&now, 10000);  // wait up to 10 s for the first sync
  startDataTask();
}

void loop() {
  static AppData data;
  static int screen = SCREEN_CLOCK;
  static bool full = true;

  Gesture g = readGesture();
  if (g == GESTURE_PREV || g == GESTURE_NEXT) {
    screen = (screen + (g == GESTURE_NEXT ? 1 : -1) + SCREEN_COUNT) % SCREEN_COUNT;
    full = true;
  } else if (g == GESTURE_HOLD && screen == SCREEN_SETTINGS) {
    runWifiSetup(true);
    full = true;
  }
  handleNetwork();

  struct tm now;
  if (getLocalTime(&now, 0)) {
    copyData(data);
    drawScreen((Screen)screen, data, getNetInfo(), now, full);
    full = false;
  }
  if (screen == SCREEN_SETTINGS) drawHoldProgress(holdPercent());
  delay(20);
}
