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
static bool   setupDone = false;   // the phone page saved a network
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
         "<p>To change Wi-Fi, use the Settings screen on the device.</p>";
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
  sendPage(200, "<p>Saved. The device joins the network now. Its Settings screen "
                "shows whether that worked.</p>");
  setupDone = true;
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
static volatile bool gotIp = false;    // set by the Wi-Fi event, so an old connection never counts
static bool paused = false;            // the Wi-Fi settings page is in charge
static ConnectResult result = CONNECT_FAILED;
static bool userTry = false;           // trying what the user just entered

static void tryCandidate() {
  Serial.printf("Joining %s\n", candidates[candidateNow].ssid);
  WiFi.disconnect();
  gotIp = false;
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
    if (gotIp && WiFi.status() == WL_CONNECTED) {
      joinState = JOIN_IDLE;
      if (userTry) {
        saveWifi(candidates[0].ssid, candidates[0].pass);
        result = CONNECT_OK;
        userTry = false;
      }
    } else if (millis() - tryStart > 12000) {
      if (++candidateNow < candidateCount) { tryCandidate(); return; }
      WiFi.disconnect();
      joinState = JOIN_IDLE;
      if (userTry) { result = CONNECT_FAILED; userTry = false; }
    }
  }
}

static void startHomeServices() {
  configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
  MDNS.end();
  MDNS.begin(HOSTNAME);
  startServer();
  Serial.printf("Wi-Fi connected, IP %s\n", WiFi.localIP().toString().c_str());
}

void startNetwork() {
  WiFi.persistent(false);          // we keep the credentials ourselves
  WiFi.setAutoReconnect(false);    // and choose the network ourselves
  WiFi.setHostname(HOSTNAME);
  WiFi.onEvent([](arduino_event_id_t) { gotIp = true; }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  WiFi.mode(WIFI_STA);
  startJoining();
}

void handleNetwork() {
  static bool wasConnected = false;
  static uint32_t idleSince = 0;
  stepJoining();
  bool connected = joinState == JOIN_IDLE && WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) startHomeServices();
  if (!connected && wasConnected) Serial.println("Wi-Fi lost");
  wasConnected = connected;
  if (connected) server.handleClient();
  if (connected || paused || joinState != JOIN_IDLE) idleSince = millis();
  else if (millis() - idleSince > 5000) { idleSince = millis(); startJoining(); }
}

NetInfo getNetInfo() {
  NetInfo n = {};
  n.saved = getSettings().netCount > 0;
  n.connected = joinState != JOIN_TRYING && WiFi.status() == WL_CONNECTED;
  if (n.connected) {
    n.rssi = WiFi.RSSI();
    strlcpy(n.ssid, WiFi.SSID().c_str(), sizeof(n.ssid));
    strlcpy(n.ip, WiFi.localIP().toString().c_str(), sizeof(n.ip));
  }
  return n;
}

// ---- Wi-Fi settings page ----------------------------------------------------
void startNetworkList() {
  paused = true;
  if (joinState != JOIN_IDLE) stopJoining();   // keeps a working connection
  WiFi.scanDelete();
  WiFi.scanNetworks(true);
}

int readNetworkList(NetworkItem* items) {
  int found = WiFi.scanComplete();
  if (found == WIFI_SCAN_RUNNING) return -1;
  Settings s = getSettings();
  int n = 0;
  // The driver sorts by signal, so the first copy of a name is the strongest
  for (int i = 0; i < found && n < MAX_ITEMS - MAX_NETWORKS; i++) {
    String name = WiFi.SSID(i);
    bool skip = name.isEmpty();
    for (int k = 0; k < n; k++) skip |= name == items[k].ssid;
    if (skip) continue;
    NetworkItem& item = items[n++];
    strlcpy(item.ssid, name.c_str(), sizeof(item.ssid));
    item.rssi = WiFi.RSSI(i);
    item.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    item.saved = false;
  }
  WiFi.scanDelete();
  for (int i = 0; i < s.netCount; i++) {
    int k = 0;
    while (k < n && strcmp(items[k].ssid, s.nets[i].ssid)) k++;
    if (k == n) {
      n++;
      strlcpy(items[k].ssid, s.nets[i].ssid, sizeof(items[k].ssid));
      items[k].rssi = 0;
      items[k].open = false;
    }
    items[k].saved = true;
  }
  return n;
}

void endNetworkList() {
  paused = false;
  if (joinState == JOIN_IDLE) WiFi.scanDelete();
}

void connectTo(const char* ssid, const char* pass) {
  stopJoining();
  candidates[0] = {};
  strlcpy(candidates[0].ssid, ssid, sizeof(candidates[0].ssid));
  strlcpy(candidates[0].pass, pass, sizeof(candidates[0].pass));
  candidateCount = 1;
  candidateNow = 0;
  userTry = true;
  result = CONNECT_BUSY;
  tryCandidate();
}

ConnectResult connectResult() { return result; }

// ---- Phone setup ------------------------------------------------------------
void runPhoneSetup() {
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
  setupDone = false;
  startServer();
  drawPhoneSetup(SETUP_AP, pass, WiFi.softAPIP().toString().c_str());
  Serial.println("Phone setup open");

  uint32_t last = millis();
  int x, y;
  while (!setupDone && !readTap(x, y) && millis() - last < 5 * 60 * 1000) {
    dns.processNextRequest();
    server.handleClient();
    if (WiFi.softAPgetStationNum() > 0) last = millis();
    delay(5);
  }
  if (setupDone) delay(1000);      // let the page reach the phone

  dns.stop();
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  setupMode = false;
  startJoining();
}
