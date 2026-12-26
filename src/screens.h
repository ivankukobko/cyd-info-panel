#pragma once
#include <TFT_eSPI.h>
#include <time.h>
#include "app_data.h"
#include "network.h"

extern TFT_eSPI tft;

enum Screen { SCREEN_CLOCK, SCREEN_ALERTS, SCREEN_OUTAGE, SCREEN_RATES, SCREEN_SETTINGS, SCREEN_COUNT };

void drawStatus(const char* msg);
void drawWifiSetup(const char* ap, const char* pass, const char* ip, int savedCount);
void drawHoldProgress(int percent);   // on the Settings screen
// Call often; redraws only what changed. full = the screen was just opened.
void drawScreen(Screen s, const AppData& d, const NetInfo& net, const struct tm& now, bool full);
