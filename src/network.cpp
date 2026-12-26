#include "network.h"
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include "app_data.h"
#include "config.h"
#include "screens.h"
#include "settings.h"
#include "touch.h"

static WebServer server(80);
static bool   setupMode = false;   // true while the board runs its own network
static String networkOptions;      // <option> list from the last scan

// ---- Web page ---------------------------------------------------------------
static String escapeHtml(const String& in) {   // network names come from strangers
  String out;
  for (char c : in) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

static void sendPage(int status, const String& body) {
  String html = F("<!DOCTYPE html><html lang=en><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'><title>CYD settings</title>"
    "<style>body{font:17px system-ui;max-width:26em;margin:2em auto;padding:0 1em}"
    "label{display:block;margin:1em 0 .3em}input,select,button{font:inherit;width:100%;"
    "box-sizing:border-box;padding:.6em}button{margin-top:1.4em}</style><h1>CYD settings</h1>");
  server.sendHeader("Cache-Control", "no-store");
  server.send(status, "text/html", html + body);
}

static void handleRoot() {
  Settings s = getSettings();
  String b;
  if (setupMode) {
    b = "<form method=post action=/wifi><label for=s>Wi-Fi network (2.4 GHz)</label>"
        "<input id=s name=ssid list=nets maxlength=32 required>"
        "<datalist id=nets>" + networkOptions + "</datalist>"
        "<label for=p>Password</label><input id=p name=pass type=password maxlength=63>"
        "<p>Leave the password empty to keep the saved one, or for an open network.</p>"
        "<button>Save and connect</button></form>";
    if (s.netCount) b += "<h2>Saved networks</h2><p>The last one added is tried first. The board keeps " +
                         String(MAX_NETWORKS) + ".</p>";
    for (int i = 0; i < s.netCount; i++) {
      String name = escapeHtml(s.nets[i].ssid);
      b += "<form method=post action=/forget><input type=hidden name=ssid value=\"" + name +
           "\"><button>Forget " + name + "</button></form>";
    }
  } else {
    b = "<form method=post action=/outage><label for=v>Electricity provider</label>"
        "<select id=v name=provider>";
    for (int i = 0; i < PROVIDER_COUNT; i++)
      b += "<option value=" + String(i) + (i == s.provider ? " selected>" : ">") + PROVIDERS[i].name + "</option>";
    b += "</select><label for=g>Outage group, for example 12.1</label>"
         "<input id=g name=group required inputmode=decimal pattern='[0-9]{1,2}[.][0-9]' value=\"" +
         escapeHtml(s.group) + "\"><button>Save</button></form>"
         "<p>To change Wi-Fi, open the Settings screen on the device and hold it for 2 seconds.</p>";
  }
  sendPage(200, b);
}

static void handleOutage() {
  if (setupMode) { server.send(404, "text/plain", "Not found"); return; }
  String group = server.arg("group"), provider = server.arg("provider");
  group.trim();
  bool number = provider.length() == 1 && isdigit((unsigned char)provider[0]);
  if (!number || !saveOutage(group.c_str(), provider.toInt())) {
    sendPage(400, "<p>That group does not look right. It should be like 12.1.</p><p><a href=/>Back</a></p>");
    return;
  }
  refreshOutage();
  sendPage(200, "<p>Saved. The Power screen updates in a few seconds.</p><p><a href=/>Back</a></p>");
}

static void handleWifi() {
  // Only over the setup network, so nobody on the home network can move the board
  if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
  Settings s = getSettings();
  String ssid = server.arg("ssid"), pass = server.arg("pass");
  if (pass.isEmpty())
    for (int i = 0; i < s.netCount; i++)
      if (ssid == s.nets[i].ssid) pass = s.nets[i].pass;
  if (!saveWifi(ssid.c_str(), pass.c_str())) {
    sendPage(400, "<p>Check the name and password. Passwords have 8 to 63 characters.</p><p><a href=/>Back</a></p>");
    return;
  }
  sendPage(200, "<p>Saved. The device restarts and joins the network now. "
                "If that fails, " SETUP_AP " opens again.</p>");
  delay(1000);                     // let the page reach the phone
  ESP.restart();
}

static void handleForget() {
  if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
  forgetWifi(server.arg("ssid").c_str());
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

static void startServer() {
  static bool routes = false;
  if (!routes) {
    routes = true;
    server.on("/", HTTP_GET, handleRoot);
    server.on("/outage", HTTP_POST, handleOutage);
    server.on("/wifi", HTTP_POST, handleWifi);
    server.on("/forget", HTTP_POST, handleForget);
    server.onNotFound([] {
      if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
      server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
      server.send(302, "text/plain", "");    // makes phones open the page by themselves
    });
  }
  server.begin();
}

// ---- Wi-Fi ------------------------------------------------------------------
// Joins the first saved network that works, without blocking. Networks seen in a scan
// come first, the others after them because they may be hidden.
enum JoinState { JOIN_IDLE, JOIN_SCANNING, JOIN_TRYING };
static JoinState joinState = JOIN_IDLE;
static SavedNetwork candidates[MAX_NETWORKS];
static int candidateCount, candidateNow;
static uint32_t tryStart;

static void tryCandidate() {
  Serial.printf("Joining %s\n", candidates[candidateNow].ssid);
  WiFi.disconnect();
  WiFi.begin(candidates[candidateNow].ssid, candidates[candidateNow].pass);
  tryStart = millis();
  joinState = JOIN_TRYING;
}

static void startJoining() {
  if (!getSettings().netCount) return;
  WiFi.disconnect();
  WiFi.scanDelete();
  WiFi.scanNetworks(true);         // in the background
  joinState = JOIN_SCANNING;
}

static void stopJoining() {
  joinState = JOIN_IDLE;
  WiFi.scanDelete();
  WiFi.disconnect();
}

static void stepJoining() {        // back to JOIN_IDLE when connected or out of candidates
  if (joinState == JOIN_SCANNING) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    Settings s = getSettings();
    bool seen[MAX_NETWORKS] = {};
    for (int i = 0; i < s.netCount; i++)
      for (int k = 0; k < n; k++) seen[i] |= WiFi.SSID(k) == s.nets[i].ssid;
    WiFi.scanDelete();
    candidateCount = candidateNow = 0;
    for (bool want : {true, false})
      for (int i = 0; i < s.netCount; i++)
        if (seen[i] == want) candidates[candidateCount++] = s.nets[i];
    if (candidateCount) tryCandidate();
    else                joinState = JOIN_IDLE;
  } else if (joinState == JOIN_TRYING) {
    if (WiFi.status() == WL_CONNECTED) joinState = JOIN_IDLE;
    else if (millis() - tryStart > 12000) {
      if (++candidateNow < candidateCount) tryCandidate();
      else { WiFi.disconnect(); joinState = JOIN_IDLE; }
    }
  }
}

static void startHomeServices() {
  MDNS.end();
  MDNS.begin(HOSTNAME);
  startServer();
  Serial.printf("Wi-Fi connected, IP %s\n", WiFi.localIP().toString().c_str());
}

void runWifiSetup(bool userAsked) {
  static char pass[9] = "";        // new for every boot, shown only on the display
  if (!pass[0]) snprintf(pass, sizeof(pass), "%08u", (unsigned)(esp_random() % 100000000));

  drawStatus("Looking for Wi-Fi...");
  stopJoining();
  int n = WiFi.scanNetworks();
  networkOptions = "";
  for (int i = 0; i < n && i < 20; i++)
    networkOptions += "<option value=\"" + escapeHtml(WiFi.SSID(i)) + "\">";
  WiFi.scanDelete();

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(SETUP_AP, pass);
  DNSServer dns;
  dns.start(53, "*", WiFi.softAPIP());
  setupMode = true;
  startServer();
  drawWifiSetup(SETUP_AP, pass, WiFi.softAPIP().toString().c_str(), getSettings().netCount);
  Serial.println("Wi-Fi setup open");

  // Keep trying the saved networks too: after a blackout the router starts slower than
  // we do. Joining disturbs the setup network, so only while no phone is using it.
  uint32_t waitMs = userAsked ? 5 * 60 * 1000 : 20 * 1000, last = millis();
  for (;;) {
    dns.processNextRequest();
    server.handleClient();
    stepJoining();
    if (WiFi.status() == WL_CONNECTED) break;
    Gesture g = readGesture();
    if (g == GESTURE_PREV || g == GESTURE_NEXT) ESP.restart();   // tap = cancel
    if (WiFi.softAPgetStationNum() > 0) {
      if (joinState != JOIN_IDLE) stopJoining();
      last = millis();
    } else if (joinState != JOIN_IDLE) {
      last = millis();
    } else if (millis() - last > waitMs) {
      waitMs = 20 * 1000;
      startJoining();
    }
    delay(5);
  }
  joinState = JOIN_IDLE;

  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  setupMode = false;
  startHomeServices();
}

void startNetwork() {
  WiFi.persistent(false);          // we keep the credentials ourselves
  WiFi.setAutoReconnect(false);    // and choose the network ourselves
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  drawStatus("Connecting to Wi-Fi...");
  startJoining();
  while (joinState != JOIN_IDLE) { stepJoining(); delay(20); }
  if (WiFi.status() == WL_CONNECTED) startHomeServices();
  else                               runWifiSetup(false);
}

void handleNetwork() {
  static bool wasConnected = true;
  static uint32_t lastTry = 0;
  server.handleClient();
  stepJoining();
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) startHomeServices();
  if (!connected && wasConnected) { Serial.println("Wi-Fi lost"); lastTry = millis() - 12000; }
  wasConnected = connected;
  if (connected || joinState != JOIN_IDLE) {
    if (!connected) lastTry = millis();
  } else if (millis() - lastTry > 15000) {
    startJoining();
  }
}

NetInfo getNetInfo() {
  NetInfo n = {};
  n.connected = WiFi.status() == WL_CONNECTED;
  if (n.connected) {
    n.rssi = WiFi.RSSI();
    strlcpy(n.ssid, WiFi.SSID().c_str(), sizeof(n.ssid));
    strlcpy(n.ip, WiFi.localIP().toString().c_str(), sizeof(n.ip));
  }
  return n;
}
