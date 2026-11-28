#include "settings.h"
#include <Preferences.h>

Settings G;
static const uint32_t SETTINGS_VER = 2;

void settingsLoad() {
  Preferences p;
  p.begin("cfg", true);
  G = Settings{};
  size_t len = p.getBytesLength("s");
  if (p.getUInt("ver", 0) == SETTINGS_VER && len > 0 && len <= sizeof(Settings))
    p.getBytes("s", &G, len);       // older (shorter) blobs keep defaults for new fields
  p.end();
}

void settingsSave() {
  Preferences p;
  p.begin("cfg", false);
  p.putUInt("ver", SETTINGS_VER);
  p.putBytes("s", &G, sizeof(Settings));
  p.end();
}
