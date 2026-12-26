#pragma once
// Wi-Fi connection, phone setup network and the settings web page.
#include <Arduino.h>

struct NetInfo {
  bool saved;          // at least one network is saved
  bool connected;
  int  rssi;
  char ssid[33];
  char ip[16];
};

struct NetworkItem {
  char ssid[33];
  int  rssi;           // 0 = saved, but not in range
  bool open, saved;
};
static const int MAX_ITEMS = 25;

enum ConnectResult { CONNECT_BUSY, CONNECT_OK, CONNECT_FAILED };

void    startNetwork();       // returns at once, joins saved networks in the background
void    handleNetwork();      // call often from loop()
NetInfo getNetInfo();

// For the Wi-Fi settings page. Automatic joining pauses between start and end.
void startNetworkList();
int  readNetworkList(NetworkItem* items);   // -1 = still scanning, else the count
void endNetworkList();
void connectTo(const char* ssid, const char* pass);   // saved only if it works
ConnectResult connectResult();

void runPhoneSetup();         // blocks until saved, cancelled by a tap, or 5 min idle
