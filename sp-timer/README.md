# Shot timer – LilyGO T-Embed (v3.2)

Firmware that turns a plain **LilyGO T-Embed (ESP32-S3)** into:

- a **shot timer** (shot detection via the built-in microphones, par times, drills, listen mode,
  dry-fire trainer, statistics, history),
- a **KNSA Service Pistol** match timer (SWR deel VI, art. 6.11),
- a timer for **your own disciplines** (built on the web page),
- an **IPSC exam** timer (Examen Dynamisch Pistool/Revolver, 7 stages, late-shot detection),
- with **WiFi**: phone/tablet web page, live big screen, CSV export and firmware updates over WiFi.

---

## Contents
1. [PlatformIO basics](#1-platformio-basics)
2. [First install (USB)](#2-first-install-usb)
3. [Updating the firmware](#3-updating-the-firmware)
4. [Controls and on/off](#4-controls-and-onoff)
5. [Menu overview](#5-menu-overview)
6. [Shot timer](#6-shot-timer)
7. [Service Pistol](#7-service-pistol)
8. [Eigen disciplines](#8-eigen-disciplines)
8a. [IPSC – Examen Dynamisch Pistool/Revolver](#8a-ipsc--examen-dynamisch-pistoolrevolver)
9. [WiFi and the web page](#9-wifi-and-the-web-page)
10. [Battery indicator](#10-battery-indicator)
11. [External siren (loud signal)](#11-external-siren-loud-signal)
12. [Troubleshooting](#12-troubleshooting)
13. [Tuning constants and project files](#13-tuning-constants-and-project-files)

---

## 1. PlatformIO basics

PlatformIO is an extension for **VS Code** that downloads the compiler, the ESP32 libraries and
the display library for you, builds the firmware and puts it on the device.

### Install
1. Install **VS Code** (code.visualstudio.com).
2. In VS Code: Extensions (left bar, four squares) → search **PlatformIO IDE** → Install.
   Restart VS Code when asked.
3. **File → Open Folder** → choose the project folder (the one that contains `platformio.ini`).
   The first time, PlatformIO downloads a few hundred MB (bottom-right shows progress). Wait for it.

### The project folder
```
sp-timer/
├── platformio.ini   <- project settings (board, libraries, upload method, COM port)
├── README.md        <- this file
└── src/             <- all source code
```
When updating to a new version: **replace the whole `src` folder** (delete the old one first, so
no leftover files remain) and keep your own `platformio.ini`.

### The buttons (blue status bar at the bottom)
| Icon | Name | What it does |
|---|---|---|
| ✓ | Build | Compile only. Nothing goes to the device. |
| → | Upload | Compile **and** put it on the device. |
| 🗑 | Clean | Delete build files. Use it if something behaves oddly after changes. |
| 🔌 | Serial Monitor | Show messages from the device over USB. |
| `env:...` | Environment | Choose **t-embed** (USB) or **t-embed-ota** (WiFi). |

The same actions are in the PlatformIO sidebar (ant/alien icon on the left):
**Project Tasks → t-embed → General → Build / Upload / Clean**, and the same under **t-embed-ota**.

### Environments in `platformio.ini`
- **`t-embed`** – upload over USB. This is the default (`default_envs = t-embed`), so the
  Upload button uses USB.
- **`t-embed-ota`** – upload over WiFi. Run it from the sidebar: **t-embed-ota → General → Upload**.

Without `default_envs`, Upload runs *both* environments; the WiFi one then fails with
"Host shottimer.local Not Found". That's harmless, but annoying. Keep this at the top of the file:
```ini
[platformio]
default_envs = t-embed
```

### Your COM port (Windows)
If PlatformIO picks the wrong port, add to the `[env:t-embed]` section (use your number):
```ini
upload_port  = COM5
monitor_port = COM5
upload_speed = 460800
```
Find the number in **Device Manager → Ports (COM & LPT)**: it's the entry that disappears
when you unplug the T-Embed.

### Where the firmware file ends up
After a build: `.pio\build\t-embed\firmware.bin`. You need this file for the browser update.

### Important build setting
`-DUSE_HSPI_PORT=1` in `build_flags` must stay. Without it the display library crashes on the
ESP32-S3 (reboot loop with "Guru Meditation Error: StoreProhibited").

---

## 2. First install (USB)

1. Connect the T-Embed with a USB-C **data** cable (not a charge-only cable), directly to the PC.
2. Check that the environment is **t-embed**, then click **Upload (→)**.
3. Wait for **SUCCESS** at the end of the output. Only then is the new firmware on the device.
4. The device restarts: splash screen, then the main menu showing **SHOT TIMER v3.2**.

**Upload won't connect?** Put the board in download mode:
hold the knob pressed → tap **RST** (side) → release the knob → Upload → tap **RST** afterwards.

**Is the new version really on it?** The version is shown top-left on the main menu and under
Instellingen → Info.

---

## 3. Updating the firmware

Three ways. The first install must be over USB; after that, WiFi works too.

| Method | How |
|---|---|
| USB | Environment **t-embed** → Upload (→). |
| WiFi from VS Code | Device on WiFi (see §9). Sidebar → **t-embed-ota → General → Upload**. |
| WiFi from the browser | Build (✓), open the device's web page → **Update** tab → choose `.pio\build\t-embed\firmware.bin` → Uploaden. |

For WiFi from VS Code, Windows often can't find `shottimer.local`. Then put the device's IP address
(Instellingen → WiFi → Adres) in `platformio.ini`:
```ini
[env:t-embed-ota]
extends = env:t-embed
upload_protocol = espota
upload_port = 192.168.1.57
```
During a WiFi update the device shows **UPDATE** – don't switch it off. It restarts by itself.

Settings, history, match results and disciplines are kept during updates.

---

## 4. Controls and on/off

| Action | Result |
|---|---|
| Rotate | Move through a list / change a value |
| Short press | Select, start, stop, confirm; on a value: start/stop editing |
| Long press (1 s) | Back one level; during a timer: abort |
| Hold 3 s on the main menu | Switch off |
| Hold 1 s while off | Switch on (a short bump does nothing) |

- **Uitschakelen** is also in Instellingen.
- **Automatisch uit** (Instellingen): after 5/10/15/30/60 minutes without use, or never.
  It never switches off while a timer, mic test, WiFi setup or firmware update is running.
- "Off" is deep sleep; the battery still charges over USB. For storage of months, unplug the battery.
- Destructive items (**Alles wissen**, **kalibreer**, **KNSA standaard herstellen**) need
  **two presses within 3 s** – the row shows "zeker? druk nogmaals" after the first.

---

## 5. Menu overview

- **Shot timer**
  - Start · Drill · Luistermodus · Droogtraining · Statistiek · Historie · Instellingen
  - *Instellingen*: Starttype · Vertraging min/max · Eigen par · Herhalingen · Rust tussen sets ·
    Auto-stop · Comstock score · Droog: par min/max · Droog: herhalingen · Droog: rust
- **Service Pistol**
  - Volledige wedstrijd · Serie 1–4 · Uitslagen · Instellingen
  - *Instellingen*: Laadtijd · Attentie · Herstel tussen vensters · Attentietoon ·
    Score invoeren · KNSA standaard herstellen
- **Eigen disciplines** – your own disciplines, each with the same menu as Service Pistol
- **IPSC**
  - Volledig examen · Stage 1–7 · Uitslagen · Instellingen
  - *Instellingen*: Startvertraging min/max · Pauze stage 2 en 6 · Schoten opnemen (mic) · Score invoeren
- **Instellingen** (general, for everything)
  - Volume · LED helderheid · Externe zoemer · Zoemer pin · Test geluid ·
    Gevoeligheid mic · Echofilter · Mic test · Automatisch uit · WiFi ·
    Batterij: kalibreer vol · Uitschakelen · Info

The microphone settings are general because both the shot timer and IPSC use the microphone.

Top-right on every screen: battery status and a WiFi dot
(green = home network, cyan = hotspot, yellow = setup).

---

## 6. Shot timer

### Start types
**Direct** (beep immediately), **Vast** (fixed delay = "Vertraging min"), **Willekeurig**
(random between min and max; default 2–4 s).

### Drills
| Drill | Par |
|---|---|
| Vrij | none – ends after Auto-stop seconds without shots, or on a press |
| Eigen par | 1–4 of your own par times (Instellingen → Eigen par) |
| Bill drill | 3.00 s |
| El Presidente | 10.00 s |
| Draw 1 schot | 1.50 s |
| Reload 1-R-1 | 3.00 s |
| F.A.S.T. | 5.00 s |
| Mozambique | 2.50 s |

With a par, the string ends 1 s after the last par beep. Par times are measured from the start beep.

### Review screen
Total, first shot, average split, and all splits with **bars** (slowest split in red).
Rotate to scroll. Press = go again (same mode). Long press = back.

### Herhalingen (repeat sets)
Runs N strings automatically with "Rust tussen sets" in between. Press during the rest to skip it.

### Comstock score
When on: after a string, enter the points with the knob (fast rotation = steps of 5) →
hit factor = points / time.

### Luistermodus (listen mode)
No start beep. Timing starts at the **first detected shot**; you get splits and total
(first-shot time doesn't exist here). Useful when a range officer gives the start signal, or to
time someone else. Saved in the history as "Luisteren".

### Droogtraining (dry-fire trainer)
Start beep → par beep at a **random** time between "Droog: par min" and "Droog: par max" →
rest → repeat, for the set number of repetitions. Nothing to press. The microphone is not used;
nothing is saved. The end screen lists the par times used.

### Statistiek
Per drill: number of strings, best, average, average first shot, average split and a trend graph of
the last 20 totals (best in green). Rotate = other drill, press = back.

### Historie
The last 100 strings (oldest are overwritten). Press a row to see it again.
**Alles wissen** at the bottom (press twice). Single strings: delete on the web page.
Dates appear once the device has had WiFi (clock set via internet).

### Shot detection – tuning with Mic test
Instellingen (general) → **Mic test**. The bar is the live sound level, the yellow line the
threshold, "Treffers" counts detections.
- Your own shots should turn the bar red; background noise and other lanes should stay below the line.
- Indoor live fire: start with **Gevoeligheid 3–4**, **Echofilter 80–120 ms**.
- Dry fire (trigger click): **Gevoeligheid 9–10**.
- Too many double detections → raise Echofilter. Missed fast doubles → lower it.
- The microphone ignores sound during the timer's own beeps (+80 ms), so beeps and the siren are
  never counted as shots. Shots fired *during* a par beep are therefore not counted.
- On a busy range, other shooters' shots can be detected too – that is true for every shot timer.

---

## 7. Service Pistol

KNSA SWR deel VI, art. 6.11: 4 series of 6 shots.

| Serie | Distance | Targets | Time |
|---|---|---|---|
| 1 | 25 m | left, 6 shots | 15 s |
| 2 | 20 m | 3 left + 3 right | 10 s |
| 3 | 15 m | right, 3 × 2 shots | 3 × 3 s, 3 s recovery between |
| 4 | 10 m | 3 left + 3 right | 6 s |

**Sequence per series:** WAPENS LADEN (60 s, amber, 2 low beeps) → ATTENTIE (3 s, red, low tone)
→ short high **start beep** (green) → long **stop tone** exactly at the end of the time (red).
The LED ring shows green = fire, red = don't fire (allowed by art. 6.11.5).

**Controls during a series:**
- During loading: press = shooters ready, skip the rest of the load time.
- During ATTENTIE: press = **NIET GEREED** → 15 s wait, then ATTENTIE again.
- During fire/recovery: press = **STOP** (stop tone, series aborted; press again to redo it).
- Long press = back to the menu.

**Volledige wedstrijd** runs series 1–4; after each series press to continue to the next distance.

**Score invoeren** (Instellingen): after each series in a full match you enter the score with the
knob. At the end the match total is shown and saved under **Uitslagen**.

**Club variants:** some clubs use 2 s recovery in series 3 – change "Herstel tussen vensters".
**KNSA standaard herstellen** (press twice) resets the timings to the rulebook.

The rules may change; check the series table against your club's current reglement.

---

## 8. Eigen disciplines

Create them on the web page (**Disciplines** tab); they then appear under **Eigen disciplines**
on the device. Up to 7 own disciplines, 8 series each.

Per discipline: name, load time, attention time, recovery between windows, attention tone on/off,
score entry on/off, and the series – **one line per series**:
```
distance | info | windows | fire time (s)
```
Example:
```
25 m | Linker schijf - 5 schoten | 1 | 150
25 m | 5 schoten | 1 | 20
15 m | Rechter schijf - 2 schoten | 3 | 3
```
"windows" = number of fire windows in that series (like Service Pistol series 3), with the
recovery time between them. Load time, attention and score entry can also be changed on the
device (discipline → Instellingen); the series themselves only via the web page.

---

## 8a. IPSC – Examen Dynamisch Pistool/Revolver

| Stage | Procedure | Shots | Max time |
|---|---|---|---|
| 1 | 6 hits on T1 | 6 | 15 s |
| 2 | 1 hit on T1, 6 times | 6 | 6 × 2.5 s, 8 s pause between |
| 3 | T1, T2, T3 – reload – T1, T2, T3 | 6 | 12 s incl. reload |
| 4 | 2× T1+T2 – move – 2× T3+T4 (Pos 1: 15 m, Pos 2: 10 m) | 8 | 15 s incl. move/reload |
| 5 | T1, T2, T3 – reload – T1, T2, T3 | 6 | 9 s incl. reload |
| 6 | 2 hits on T1, 4 times | 8 | 4 × 2 s, 8 s pause between |
| 7 | 2× T1–T3 – reload – 2× T1–T3 | 12 | 11 s incl. reload |

Scoring: A = 5, C = 3, D = 1. Shots outside the time: the highest score per shot on that target
counts against you (per the exam rules); misses/unfired shots are not penalised.

**Sequence:** press → **STAND BY** (random 2–4 s, start position hands at shoulder height) →
start beep (green) → **short stop beep exactly at the max time** (red). Stage 2 and 6: after each
window an 8 s **PAUZE** countdown (amber), then the next start beep automatically.

**Late shots:** with "Schoten opnemen" on, the microphone records every shot. The review shows
each shot's time from the start of its window; shots after the max time are marked **laat** in red.
Shots up to 1.5 s after the last stop beep are still caught. The stop beep is short (0.3 s) so the
microphone is only deaf for ~0.4 s around it.

**Volledig examen** runs stages 1–7; after each review press for the next stage (gives you time to
walk to position). The end screen shows shots and late shots per stage. With **Score invoeren** on
you enter the points per stage with the knob; the total is saved under **Uitslagen**.

**Single stage:** press after the review = same stage again. Short press during the stage = stop.

## 9. WiFi and the web page

### Modes (Instellingen → WiFi → Modus)
| Mode | Use |
|---|---|
| Uit | Default. Best timing, longest battery life. |
| Thuisnetwerk | Device joins your home WiFi. For updates, history, settings at home. |
| Hotspot | Device makes its own network **ShotTimer**, password **shottimer**. For the range (no internet needed). |

### Setting up the home network (once)
Instellingen → WiFi → **Thuisnetwerk instellen**. The device opens a setup network
**ShotTimer-Setup**. Join it with your phone; a page opens (otherwise browse to 192.168.4.1).
Pick your network, enter the password, Opslaan. The device then connects.

### Opening the web page
- Home network: the IP under Instellingen → WiFi → **Adres (browser)**, or `http://shottimer.local`
  (works on iPhone/Mac; Windows often needs the IP).
- Hotspot: join **ShotTimer** and open `http://192.168.4.1`.

### Tabs
| Tab | What |
|---|---|
| Live | Big-screen copy of the running timer (shot timer, Service Pistol, own disciplines, IPSC), in colour. Put a tablet on the firing line. It lags a few tenths of a second over WiFi; the device's beeps/siren are the official signals. |
| Historie | All strings with splits, **Download CSV**, delete single strings (x) or everything. |
| Statistiek | Charts per drill: totals (blue) and first shot (green), plus averages. |
| Uitslagen | Match results per series + total, **Download CSV**, delete. |
| Disciplines | The discipline builder (§8). |
| Instellingen | All settings (incl. IPSC). Applied as soon as no timer is running. |
| Update | Version, battery voltage, and firmware upload (§3). |

CSV files use semicolons and decimal commas, so they open directly in Dutch Excel.

Tip: keep WiFi **off** during matches unless you use the tablet screen – WiFi shares the
processor core with the audio.

---

## 10. Battery indicator

Top-right:
| Shows | Meaning |
|---|---|
| `85%` | On battery. In 5 % steps; only goes **down** while on battery. |
| `LADEN` (yellow) | Charging over USB. A percentage can't be measured while charging. |
| `VOL` (yellow) | Charged and still on USB. |
| `USB` | No battery connected. |

Background:
- The board has no charge-status signal, so charging is recognised from the voltage (a jump when
  plugging in, or a steady rise). Switched on while already on USB: `LADEN` can take up to a minute.
- The board's voltage measurement reads a few percent **low** (a full battery showed ~85 %).
  The firmware corrects this by **calibration**:
  - **Automatic:** after a complete charge seen by the device (voltage flat for 10 minutes), the
    reading is taken as 4.20 V.
  - **Manual (quickest):** charge fully on USB, then Instellingen → **Batterij: kalibreer vol** →
    press twice. The value on the right jumps to 4.20 V. Only needed once; it is saved.
- After unplugging, the value can read slightly high for a minute, then settles.
- The indicator is only for the T-Embed's own battery, not for the siren's battery pack.

---

## 11. External siren (loud signal)

The built-in amplifier is limited to about 1–3 W. For a signal that cuts through ear protection,
connect a piezo siren via the **Grove port** (white 4-pin connector on the back).
Bluetooth speakers are not possible: the ESP32-S3 has no Bluetooth Classic audio, and Bluetooth
audio would add 100–300 ms of delay.

### Parts
| Part | Where / search term |
|---|---|
| Seeed **Grove – Optocoupler Relay (M281)** – plugs straight into the Grove port | Kiwi Electronics (search "M281") |
| **12 V piezo siren**, continuous tone, 100–110 dB (e.g. Digisound B/CP 28-100 at RS Online) | Amazon: "piëzo sirene 12V"; 95 dB types work but are noticeably quieter |
| 12 V supply: **8 × AA holder with switch and loose wires**, or a **12 V 18650 pack with charger** | Amazon: "batterijhouder 8x AA 12V schakelaar draad" / "12V 18650 accu pack oplaadbaar met lader" |

Avoid "IRF520 MOSFET modules" (don't switch at 3.3 V) and battery holders with only a DC plug.
A power bank with a 12 V USB-C trigger cable may switch itself off when idle.

### Wiring (power switch off)
- battery **+** → siren **red**
- siren **black** → relay terminal 1
- relay terminal 2 → battery **−**
- Grove cable: relay → T-Embed Grove port

### Setup
Instellingen → **Externe zoemer = Aan** → **Test geluid** (short blast, pause, long blast).
No sound? Switch **Zoemer pin** between IO8 and IO18 and test again.
Only start, par and stop signals use the siren (not the loading/attention tones).
**Unplug the siren before flashing firmware over USB.**

---

## 12. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `A serial exception error occurred: Write timeout` | Wrong COM port (often a Bluetooth port) or board not in download mode. Find the right port in Device Manager, set `upload_port`, use download mode (§2). |
| Reboot loop, `Guru Meditation Error ... StoreProhibited` | `-DUSE_HSPI_PORT=1` missing in `build_flags`. Add it, Clean, Upload. |
| Build errors in `engine.cpp` / `'Settings' does not name a type` | Old files left in `src`. Delete the old `src` completely and use the new one. |
| `Host shottimer.local Not Found` | The OTA environment ran. Set `default_envs = t-embed`, or use the IP address in `upload_port` (§3). |
| Screen still shows the old version | The upload didn't finish (no SUCCESS), or the old `src` was built. Check line 4 of `src/config.h`. |
| Knob moves two items per click / wrong direction | `ENC_STEPS_PER_DETENT` = 2 / `ENC_REVERSE` = 1 in `config.h`. |
| Screen upside down | `UI_ROTATION` 1 ↔ 3 in `config.h`. |
| Battery stuck at ~85 % when full | Calibrate once (§10). |
| Shots not detected / too many | Mic test + Gevoeligheid / Echofilter (§6). |
| Siren silent | Externe zoemer = Aan, try the other Zoemer pin, check the siren battery and wiring. |
| Siren chirps at power-on | Tell the developer – the Grove pins are shared with the microphone setup. |

---

## 13. Tuning constants and project files

### `src/config.h`
| Constant | Default | Meaning |
|---|---|---|
| `ENC_STEPS_PER_DETENT` | 4 | 2 if one click moves two items |
| `ENC_REVERSE` | 0 | 1 to reverse the knob |
| `UI_ROTATION` | 3 | 1 or 3 to flip the screen |
| `LONG_PRESS_MS` | 1000 | long press |
| `POWER_OFF_MS` / `POWER_ON_MS` | 3000 / 800 | hold time to switch off / on |
| `SPLASH_MS` | 2500 | splash screen time |
| `MIC_THRESHOLD` | 12000 | shot detection threshold (after gain) |
| `MUTE_GUARD_MS` | 80 | mic ignored this long after own beeps |

Tones (pitch/length) are at the top of `src/audio.cpp`; the preset drills in `src/app.cpp` (`DRILLS[]`).

### Source files
| File | Purpose |
|---|---|
| `main.cpp` | Start-up order |
| `app.cpp/.h` | All menus and timer logic (runs every 1 ms, independent of the screen) |
| `menus.cpp/.h` | Menu texts |
| `ui.cpp/.h` | Screen drawing |
| `audio.cpp/.h` | Tones, exact timing, external siren |
| `mic.cpp/.h`, `es7210.*`, `audio_hal.h` | Microphones and shot detection |
| `history.*`, `matches.*` | Saved strings and match results |
| `disciplines.*` | Service Pistol + own disciplines |
| `settings.*` | Settings (stored on the device) |
| `battery.*` | Battery indicator and calibration |
| `wifi_mgr.*`, `web.*`, `webpage.h` | WiFi, web page, updates over WiFi |
| `power.*` | On/off (deep sleep) |
| `input.*`, `leds.*` | Knob and LED ring |
| `splash_img.h` | Boot logo (320×170) |

### Timing accuracy
The timer logic runs in its own 1 ms task; tones are streamed with a constant ~12 ms latency and
all times are measured from when a beep is actually heard, so intervals are exact to a few
milliseconds. Verify by recording the device with a phone and measuring start → stop in Audacity.
