#pragma once
// Wi-Fi connection, setup network and the settings web page.
#include <Arduino.h>

struct NetInfo {
  bool connected;
  int  rssi;
  char ssid[33];
  char ip[16];
};

void    startNetwork();       // joins the saved Wi-Fi, or opens setup until that works
void    runWifiSetup(bool userAsked);
void    handleNetwork();      // call often from loop()
NetInfo getNetInfo();
