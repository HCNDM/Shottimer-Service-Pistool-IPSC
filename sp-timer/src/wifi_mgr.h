#pragma once
#include <Arduino.h>

enum class WifiMode : uint8_t { Off, Connecting, Connected, Failed, Portal, Hotspot };

struct WifiStatus {
  WifiMode mode;
  char ssid[33];
  char ip[16];
};

#define HOTSPOT_SSID "ShotTimer"
#define HOTSPOT_PASS "shottimer"
#define HOSTNAME     "shottimer"

void       wifiBegin(uint8_t mode);     // 0 off, 1 home network, 2 hotspot
void       wifiSetMode(uint8_t mode);
void       wifiStartPortal();           // setup page to enter home network credentials
void       wifiStopPortal();
WifiStatus wifiGetStatus();
bool       wifiOtaActive();
