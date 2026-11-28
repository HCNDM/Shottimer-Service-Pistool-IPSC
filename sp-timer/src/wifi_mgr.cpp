#include "wifi_mgr.h"
#include "web.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <time.h>

#define SETUP_AP "ShotTimer-Setup"

enum Cmd : uint8_t { C_OFF, C_HOME, C_HOTSPOT, C_PORTAL, C_PORTAL_STOP };

static QueueHandle_t q;
static SemaphoreHandle_t mtx;
static WifiStatus st = {WifiMode::Off, "", ""};
static WebServer* portal = nullptr;
static DNSServer* dns = nullptr;
static String scanOptions;
static bool services = false;
static volatile bool otaActive = false;
static uint8_t wantMode = 0;

static void setStatus(WifiMode m, const char* ssid, const char* ip) {
  xSemaphoreTake(mtx, portMAX_DELAY);
  st.mode = m;
  strncpy(st.ssid, ssid ? ssid : "", sizeof(st.ssid) - 1);
  strncpy(st.ip, ip ? ip : "", sizeof(st.ip) - 1);
  xSemaphoreGive(mtx);
}

WifiStatus wifiGetStatus() {
  xSemaphoreTake(mtx, portMAX_DELAY);
  WifiStatus s = st;
  xSemaphoreGive(mtx);
  return s;
}

bool wifiOtaActive() { return otaActive; }
void wifiMarkOta(bool on) { otaActive = on; }

// ---- web server, mDNS and OTA run in both home-network and hotspot mode
static void startServices() {
  if (services) return;
  webBegin();
  MDNS.begin(HOSTNAME);
  MDNS.addService("http", "tcp", 80);
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.onStart([]() { otaActive = true; });
  ArduinoOTA.onEnd([]() { otaActive = false; });
  ArduinoOTA.onError([](ota_error_t) { otaActive = false; });
  ArduinoOTA.begin();
  services = true;
}

static void stopAll() {
  if (services) { ArduinoOTA.end(); MDNS.end(); webEnd(); services = false; }
  if (portal) { portal->stop(); delete portal; portal = nullptr; }
  if (dns) { dns->stop(); delete dns; dns = nullptr; }
  WiFi.disconnect(true);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
}

static void connectHome() {
  Preferences p; p.begin("wifi", true);
  String ssid = p.getString("ssid", ""), pass = p.getString("pass", "");
  p.end();
  if (ssid.isEmpty()) { setStatus(WifiMode::Failed, "geen netwerk", ""); return; }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pass.c_str());
  setStatus(WifiMode::Connecting, ssid.c_str(), "");
  for (int i = 0; i < 150 && WiFi.status() != WL_CONNECTED; i++) vTaskDelay(pdMS_TO_TICKS(100));
  if (WiFi.status() == WL_CONNECTED) {
    setStatus(WifiMode::Connected, ssid.c_str(), WiFi.localIP().toString().c_str());
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
    startServices();
  } else setStatus(WifiMode::Failed, ssid.c_str(), "");
}

static void startHotspot() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(HOTSPOT_SSID, HOTSPOT_PASS);
  setStatus(WifiMode::Hotspot, HOTSPOT_SSID, WiFi.softAPIP().toString().c_str());
  startServices();
}

static const char PAGE_HEAD[] PROGMEM =
  "<!doctype html><html><head><meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>Shot timer WiFi</title><style>body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 12px}"
  "select,input,button{width:100%;font-size:18px;padding:10px;margin:6px 0;box-sizing:border-box}</style></head><body>"
  "<h2>Shot timer - WiFi</h2>";

static void startPortal() {
  stopAll();
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  scanOptions = "";
  for (int i = 0; i < n; i++) { String s = WiFi.SSID(i); s.replace("<", "&lt;"); scanOptions += "<option>" + s + "</option>"; }
  WiFi.mode(WIFI_AP);
  WiFi.softAP(SETUP_AP);
  dns = new DNSServer();
  dns->start(53, "*", WiFi.softAPIP());
  portal = new WebServer(80);
  portal->on("/", HTTP_GET, []() {
    String h = FPSTR(PAGE_HEAD);
    h += "<form method=post action=/save><label>Netwerk</label><select name=s>" + scanOptions +
         "</select><label>Of typ netwerknaam</label><input name=s2>"
         "<label>Wachtwoord</label><input name=p type=password><button>Opslaan</button></form></body></html>";
    portal->send(200, "text/html", h);
  });
  portal->on("/save", HTTP_POST, []() {
    String s = portal->arg("s2").length() ? portal->arg("s2") : portal->arg("s");
    Preferences p; p.begin("wifi", false); p.putString("ssid", s); p.putString("pass", portal->arg("p")); p.end();
    portal->send(200, "text/html", String(FPSTR(PAGE_HEAD)) + "<p>Opgeslagen. Het apparaat verbindt nu met " + s + ".</p></body></html>");
    delay(500);
    Cmd c = C_HOME; xQueueSend(q, &c, 0);
  });
  portal->onNotFound([]() { portal->sendHeader("Location", "http://192.168.4.1/"); portal->send(302, "text/plain", ""); });
  portal->begin();
  setStatus(WifiMode::Portal, SETUP_AP, WiFi.softAPIP().toString().c_str());
}

static void wifiTask(void*) {
  for (;;) {
    Cmd c;
    TickType_t wait = (portal || services) ? pdMS_TO_TICKS(2) : pdMS_TO_TICKS(500);
    if (xQueueReceive(q, &c, wait) == pdTRUE) {
      switch (c) {
        case C_OFF:         stopAll(); setStatus(WifiMode::Off, "", ""); break;
        case C_HOME:        stopAll(); connectHome(); break;
        case C_HOTSPOT:     stopAll(); startHotspot(); break;
        case C_PORTAL:      startPortal(); break;
        case C_PORTAL_STOP: stopAll(); setStatus(WifiMode::Off, "", "");
                            if (wantMode) { Cmd r = wantMode == 2 ? C_HOTSPOT : C_HOME; xQueueSend(q, &r, 0); }
                            break;
      }
    }
    if (portal) { dns->processNextRequest(); portal->handleClient(); continue; }
    if (services) { webHandle(); ArduinoOTA.handle(); }
    if (st.mode == WifiMode::Connected && WiFi.status() != WL_CONNECTED)
      setStatus(WifiMode::Connecting, st.ssid, "");
    else if (st.mode == WifiMode::Connecting && WiFi.status() == WL_CONNECTED) {
      setStatus(WifiMode::Connected, st.ssid, WiFi.localIP().toString().c_str());
      startServices();
    }
  }
}

void wifiBegin(uint8_t mode) {
  mtx = xSemaphoreCreateMutex();
  q = xQueueCreate(4, sizeof(Cmd));
  WiFi.persistent(false);
  xTaskCreatePinnedToCore(wifiTask, "wifi", 12288, nullptr, 1, nullptr, 0);
  wifiSetMode(mode);
}

void wifiSetMode(uint8_t mode) {
  wantMode = mode;
  Cmd c = mode == 1 ? C_HOME : (mode == 2 ? C_HOTSPOT : C_OFF);
  xQueueSend(q, &c, 0);
}
void wifiStartPortal() { Cmd c = C_PORTAL; xQueueSend(q, &c, 0); }
void wifiStopPortal()  { Cmd c = C_PORTAL_STOP; xQueueSend(q, &c, 0); }
