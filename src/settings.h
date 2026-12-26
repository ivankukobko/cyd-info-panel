#pragma once
// Settings kept in flash, so they survive restarts and reflashing.
#include <Arduino.h>

struct Provider { const char* name; int region, dso; };   // Yasno ids
static const Provider PROVIDERS[] = {
  {"Kyiv (DTEK)", 25, 902},
  {"Dnipro (DnEM)", 3, 301},
  {"Dnipro (CEK)", 3, 303},
};
static const int PROVIDER_COUNT = sizeof(PROVIDERS) / sizeof(PROVIDERS[0]);

struct SavedNetwork { char ssid[33], pass[65]; };
static const int MAX_NETWORKS = 5;

struct Settings {
  SavedNetwork nets[MAX_NETWORKS];   // last added first
  int  netCount;
  char group[8];      // outage group such as "12.1", "" = not set yet
  int  provider;      // index into PROVIDERS
};

void     loadSettings();
Settings getSettings();                                  // safe from any task
// Adds or updates a network; the oldest one goes when the list is full.
bool     saveWifi(const char* ssid, const char* pass);   // false = invalid input
void     forgetWifi(const char* ssid);
bool     saveOutage(const char* group, int provider);
