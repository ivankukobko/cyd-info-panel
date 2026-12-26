#pragma once
// Everything the screens show, and the background task that downloads it.
#include <Arduino.h>
#include <time.h>
#include "ukraine_map.h"

enum Source { SRC_WEATHER, SRC_ALERTS, SRC_RATES, SRC_OUTAGE, SRC_COUNT };

struct Weather {
  float temp, feels, wind, tMin, tMax;
  int   humidity, code;
};

enum RegionState : uint8_t { REGION_UNKNOWN, REGION_CLEAR, REGION_ALERT };

struct Alerts {
  RegionState region[REGION_COUNT];
  time_t      sourceTime;   // when the API itself last refreshed
};

struct Rate {
  float nbu, nbuPrev;       // official rate and the last different one before it
  float buy, sell;          // Monobank card rate
};
struct Rates { Rate usd, eur; };

#define MAX_SLOTS 24
struct OutageDay {
  char     date[11];        // "2026-12-26"
  char     status[24];      // "ScheduleApplies", "EmergencyShutdowns", ...
  uint8_t  count;
  struct { uint16_t start, end; bool off; } slots[MAX_SLOTS];  // minutes of the day
};
struct Outage {
  char      group[8];       // group this data is for, "" = not set by the user
  bool      found;          // false = the provider has no such group
  OutageDay day[2];
};

struct AppData {
  Weather  weather;
  Alerts   alerts;
  Rates    rates;
  Outage   outage;
  uint32_t version[SRC_COUNT];     // 0 = never loaded, grows with every update
  char     updated[SRC_COUNT][6];  // "HH:MM" of the last good download
};

void startDataTask();
void refreshOutage();          // call after the outage settings change
void copyData(AppData& out);   // safe snapshot for the UI
