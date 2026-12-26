#pragma once
#include <TFT_eSPI.h>
#include <time.h>
#include "app_data.h"
#include "network.h"

extern TFT_eSPI tft;

enum Screen { SCREEN_CLOCK, SCREEN_ALERTS, SCREEN_OUTAGE, SCREEN_RATES, SCREEN_SETTINGS, SCREEN_COUNT };

void drawStatus(const char* msg);
void drawPhoneSetup(const char* ap, const char* pass, const char* ip);
// Rows on the Settings screen, y positions in pixels
static const int WIFI_ROW_Y = 36, OUTAGE_ROW_Y = 84, ROW_H = 42;
// Call often; redraws only what changed. full = the screen was just opened.
// timeSet = false until the clock is synced; now is meaningless then.
void drawScreen(Screen s, const AppData& d, const NetInfo& net, const struct tm& now, bool timeSet, bool full);
