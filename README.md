# ShoddyPup (AlbertMicro Fork) 🤖

A tiny, kid-proof ESP32 quadruped robot dog (forked from [AlbertMicro](https://github.com/thinking0things/AlbertMicro)) with a personality. It walks on four
servo legs, shows expressive **RoboEyes** on an OLED display, and can flip into
an **info screen** that shows the time and live weather. You drive it with a
**Bluetooth gamepad** (like an 8BitDo Micro or 8BitDo 64 via Bluepad32) or the
USB Serial Monitor.

| Assembled robot | 3D-printed parts |
|---|---|
| ![Assembled AlbertMicro robot](robot-assembled.png) | ![3D printable body parts](printed-parts.jpg) |

---

## Features

- 🦿 **4-servo walking gait** — forward, backward, strafe left/right, spin in place
- 😀 **Animated eyes** (FluxGarage RoboEyes) with moods: happy, angry, tired, curious
- 🤸 **Trick poses** — push-ups, swing, gallop, sit, stand, lie down
- 🕒 **Info screen** — clock (NTP), live weather icon + temperature (Open-Meteo, no API key needed)
- 🎮 **Bluetooth gamepad control** (Bluepad32 — supports 8BitDo Micro, 8BitDo 64, Switch, Xbox, PS4/PS5) + USB Serial CLI & telemetry (`STATUS`, `HELP`)

---

## Hardware

| Part | Notes |
|---|---|
| **AITRIP ESP-WROOM-32** (`B08D5ZD528`) | 38-pin classic ESP32 DevKit (Bluetooth Classic + BLE + WiFi) |
| **4× Smraza SG90 9G** (`B07L2SF3R4`) | Metal-gear micro servos (`4.8–6.0V`, `500–2500 µs` PWM) on GPIO `13, 14, 26, 27` |
| **Hosyond 1.3" SH1106** (`B0C3L7N917`) | 128×64 I²C OLED (`0x3C`, `3–5V`), SDA = GPIO `21`, SCL = GPIO `22` |
| **YELUFT 3.7V 2000mAh 1S LiPo** (`B0FPCWFFYB`) | JST 1.25mm plug, built-in protection PCB |
| **Teyleten Robot Type-C USB 5V 2A Step-Up Charger+Boost** (`B0GCWKHQH3`, `4.2V/4.35V`, `25 × 20 × 5 mm`) | Rear-right **`21.3 × 25.8 mm` braced cradle** (upright from behind; left in upside-down rear slicer view), dead-centered on the rear USB-C cutout. Supports simultaneous charge + 5V 2A output (*or* pair with the MT3608 if auto-sleep triggers in `REST`). |
| **EC Buying MT3608 2A Boost** (`B0GD7FG983`) | Boosts 1S LiPo to `5.0–5.1V` for ESP32 `VIN` & servos (`UpperDeck` front-left bay, `18.0 × 38.5 mm`) |
| **HUAREW KCD1-101 Rocker Switch** (`B0B1J2PMNM`) | 2-pin SPST (`20A @ 12V DC`), mounts **vertically** (`13.4 × 19.5 mm`) in the rear-left canopy cutout upright from behind (right in upside-down rear slicer view; `ON` = up, `OFF` = down) |
| **ALLECIN Electrolytic Cap** (`B0C1VBXCQM`) | `470 µF 16V` (`Ø8 × 12 mm`) or `1000 µF 16V` (`Ø10 × 17 mm`) across `5V/GND` (`LowerTray` front-left cradle) |
| **LONELY BINARY DuPont Jumpers & GELRHONR 1-to-3 Splitters** | `20 cm` M-M / M-F / F-F jumpers for wiring (with `15 mm` overhead clearance above ESP32) + 3-pin female splitters for `5V`/`GND` bus distribution |
| **8BitDo Micro** (`B0CDG2HKBF`) & **8BitDo 64** (`B0DKX7JZQD`) | Bluetooth gamepads locked 1-to-1 via `LOCKPAD` or `CONTROLLER_MAC` |
| **3D-printed body, legs, feet, trays & OLED bumper** | Kid-proof reinforced 6-file set below (original stock plate kept in [`stl_files/AlbertMicro.stl`](stl_files/AlbertMicro.stl)) |

> ℹ️ **Parts note:** If you also received the **WWZMDiB TB6612FNG** (`B0F43L7LLD`) dual DC motor driver board in your haul, **you do not need it for ShoddyPup** — the Smraza SG90 servos are 3-wire RC servos with built-in driver electronics (power `5V/GND` straight from the `B0GCWKHQH3`/MT3608 + `470–1000 µF` cap via your GELRHONR 1-to-3 splitters, and wire signal straight to GPIO `13, 14, 26, 27`).

### 3D Printing (Kid-Proof Reinforced Parts)

Print these **6 files at 100% scale** (recommended: **PETG** or **PLA+**, **4–5 wall loops**, **30–40% gyroid infill**; optional **TPU** for the 4 feet for grip & drop cushion). *If you already printed `Baseplate` and `Legs`, they did not change — no need to reprint them!*

- [`stl_files/AlbertMicro_TallBody.stl`](stl_files/AlbertMicro_TallBody.stl) — `56.4 mm` tall reinforced canopy (`57.8 × 74.0 × 56.4 mm`, **`2.4 mm` thick walls/roof**) with **`15 mm` DuPont jumper headroom**, side-by-side rear cutouts (**`13.0 × 7.8 mm` USB-C charging port** + **`13.4 × 19.5 mm` vertical KCD1-101 switch** separated by an `11.55 mm` solid bridge), a centered **`13.6 × 10.0 mm` front OLED 4-pin header pass-through window** (old upper forehead slit sealed solid), **4 built-in `3.0 mm` front OLED mounting standoffs** (`31.0 × 29.2 mm` pitch, `X = 13.4 / 44.4 mm`, `H = 6.0 / 35.2 mm`, `Ø2.0 mm` through-bores for `5–6 mm` M2 or spare SG90 screws), and two widened vertical front snap-on clip rails (**`39.4 mm` inner gap** clearing the full `35.5 mm` OLED PCB, print flat on roof, no supports).
- [`stl_files/AlbertMicro_OLEDBumper.stl`](stl_files/AlbertMicro_OLEDBumper.stl) — redesigned clip-on bezel (`51.6 × 39.6 × 11.2 mm`) for the Hosyond 1.3" SH1106 OLED (`35.5 × 33.7 mm` PCB + rear SMDs) with a **smooth widened & deepened `37.0 × 35.0 × 5.2 mm` slip-in pocket** (no internal blocking ridges), a `31.4 × 18.6 mm` viewing window aligned to the active glass area, `2.4 mm` recessed glass protection, a `16.0 mm` top wire notch, and **top rail end-stop bars** matching the widened `45.4/46.6 mm` rails so the rear 4-pin header lines up dead-center with the front canopy window (a dab of hot glue or CA glue is still optional for drop-proofing; print flat on its face, no supports).
- [`stl_files/AlbertMicro_LowerTray.stl`](stl_files/AlbertMicro_LowerTray.stl) — support-free internal floor tray (`52.2 × 65.2 × 13.5 mm`) resting on the baseplate top deck. Holds the **YELUFT 103450 LiPo** (right side upright from behind; low CG, zip-tie/velcro side notches, rear JST exit) and **470/1000 µF capacitor** (front-left, notched lead exits), with a rear servo-cable pass-through hole, left-mid wire slack chase, complete **KCD1-101 switch keep-out**, and **3 locating tabs** for the upper deck (print flat, zero supports).
- [`stl_files/AlbertMicro_UpperDeck.stl`](stl_files/AlbertMicro_UpperDeck.stl) — support-free internal mid-deck (`52.2 × 65.2 × 12.5 mm`) that drops onto the `LowerTray` tabs. Holds the **Teyleten Robot `B0GCWKHQH3` USB-C charger/boost** (rear-right upright from behind, widened & braced **`21.3 × 25.8 mm` cradle** aligned dead-center with the rear USB-C cutout), **MT3608 boost** (front-left, directly above the cap bay), and **4 elevated corner L-towers** suspending the **AITRIP 38-pin ESP-WROOM-32** **pins-UP** with clear wire-riser slots and full `KCD1-101` switch clearance (print flat, zero supports).
- [`stl_files/AlbertMicro_Reinforced_Baseplate.stl`](stl_files/AlbertMicro_Reinforced_Baseplate.stl) — servo baseplate with a **`4.0 mm` thick floor** (doubled from `2.0 mm`) while keeping all 8 servo mounts identical. *(Unchanged — reuse if already printed.)*
- [`stl_files/AlbertMicro_Reinforced_Legs.stl`](stl_files/AlbertMicro_Reinforced_Legs.stl) — 4 legs + 4 feet thickened to **`6.2 mm`** (up from `4.6 mm`) with exact `2.0 mm` SG90 horn pockets. *(Unchanged — reuse if already printed.)*

### Internal Layout & Wire Routing (3-Tier Stack)

```
TOP (ceiling at 54.0 mm inside — left/right as viewed upright from behind)
  Layer 3: AITRIP ESP-WROOM-32 (pins UP, USB at rear, antenna at front, right side)
           - 4 corner L-towers hold PCB at H = 25.0..29.5 mm
           - 15 mm headroom above pins for LONELY BINARY DuPont plugs
  Layer 2: UpperDeck (H = 16.0..17.5 mm)
           - Rear-right: USB-C Charger/Boost (aligned with rear 13.0×7.8 mm cutout)
           - Front-left: MT3608 Boost (above Cap bay; trimpot accessible!)
           - Rear-left:  Vertical KCD1-101 switch (cut out on BOTH trays)
  Layer 1: LowerTray (H = 4.0..16.0 mm)
           - Right:      YELUFT 3.7V 2000 mAh LiPo (103450, lowest CG)
           - Front-left: 470 µF / 1000 µF Electrolytic Cap (leads notched up to MT3608)
BOTTOM:    4.0 mm Reinforced Baseplate + 4× Smraza SG90 servos underneath
```

**Assembly & Wire Routing Order:**
1. Mount the 4 SG90 servos under `AlbertMicro_Reinforced_Baseplate.stl` and feed their 4 leads up through the central baseplate opening.
2. Drop `AlbertMicro_LowerTray.stl` on top, pulling the 4 servo leads up through the **rear servo pass-through slot** (`X = 21..34 mm`). Seat the **LiPo** (JST exiting rear) and **capacitor** (leads facing forward/up through the front-left slot).
3. Snap the **KCD1-101 rocker switch** vertically into the rear-left canopy cutout (upright from behind; `ON` = up, `OFF` = down) with wires soldered/crimped first.
4. Populate `AlbertMicro_UpperDeck.stl`: place the **USB-C charger/boost** in the rear-right bay (USB-C flush with the rear edge), **MT3608** in the front-left bay (dialed to `5.0–5.1V`!), and drop the deck onto the 3 `LowerTray` locating tabs while routing servo + LiPo leads up through the center and rear-left wire-riser slots.
5. Seat the **ESP-WROOM-32** **pins-UP** onto the 4 corner L-towers, connect your DuPont jumpers and 1-to-3 splitters (`5V`/`GND`), bolt the **Hosyond 1.3" OLED** onto the 4 front **`3.0 mm` standoffs** using **`5–6 mm` M2 (or spare Smraza SG90) screws** so the pre-soldered 4-pin header passes straight through the front window without poking into the tray, plug `VCC/GND/SDA/SCL` onto the ESP32 headers, and clip [AlbertMicro_OLEDBumper.stl](stl_files/AlbertMicro_OLEDBumper.stl) over the top rails.

### Wiring summary

```
OLED  SDA  -> GPIO 21
OLED  SCL  -> GPIO 22
OLED  VCC  -> Switched 5V bus (after KCD1-101 switch; 3V3 also works — SH1106 has an onboard 3.3V regulator)
OLED  GND  -> common GND

Servo 0 -> GPIO 13   (front-left)
Servo 1 -> GPIO 14   (front-right)
Servo 2 -> GPIO 26   (back-left)
Servo 3 -> GPIO 27   (back-right)
Servo VCC -> Switched 5V bus (from B0GCWKHQH3 5V OUT or MT3608)
Servo GND -> common GND with ESP32
```

### Power wiring (1S LiPo + B0GCWKHQH3 USB-C 5V 2A Charger+Boost)

```
YELUFT LiPo (+/-) -> B0GCWKHQH3 (B+ / B-)   [USB-C charges battery here]
B0GCWKHQH3 5V OUT+ -> KCD1-101 Power Switch -> Switched 5V Bus (+ 470–1000 µF cap across 5V / GND)
                                                  ├─> ESP32 VIN / 5V
                                                  ├─> 4× SG90 Servo VCC (via GELRHONR 1-to-3 splitters)
                                                  └─> OLED VCC (Hosyond 1.3" SH1106, 3–5V safe)
```

> *(Backup path if `B0GCWKHQH3` auto-sleep ever cuts out during low-power `REST`: wire `B0GCWKHQH3 B+` / `OUT+` → `KCD1-101 Switch` → `MT3608 VIN+` (dialed to `5.0–5.1V`) → Switched `5V` bus.)*

> ⚠️ **Important power notes:**
> - **Always wire OLED `VCC` *after* the KCD1-101 switch** (never straight to `B+`) so flipping the switch OFF cuts power to the screen too.
> - **If using the backup MT3608 path, set `VOUT` to `5.0–5.1V` with a multimeter BEFORE connecting the ESP32, OLED, or servos** (fresh boards often arrive set to 12–28V and can take 10–15 turns to drop; dab hot glue or nail polish on the brass screw once tuned).
> - **Observe capacitor polarity:** connect the striped side (shorter leg) of the `470–1000 µF` cap to `GND` and the longer leg to Switched `5V`.
> - **Check JST 1.25mm polarity** on the YELUFT LiPo before soldering to `B+/B-`.
> - **Use a 5V boost converter** (do not feed raw 3.7V directly into ESP32 `VIN` or the 4.8–6.0V Smraza SG90s, or the ESP32 will brown out under load).
> - **Flip the power switch OFF while charging** if using a plain TP4056 (no load sharing); the `B0GCWKHQH3` supports simultaneous charge + 5V output.
> - The firmware automatically enters `REST` (detaching servos and dimming the OLED) after **3 minutes idle**. Optionally wire two `100 kΩ` resistors from `BAT+` to `GPIO 34` and `GND` and set `BATTERY_ADC_PIN 34` in `AlbertMicro.ino` for low-battery auto-`REST` at `3.30V`.

> ⚠️ On a classic ESP-WROOM-32, **do not** use GPIO `8/9` (internal flash) or `1/3` (USB Serial).

> The exact leg-to-servo mapping depends on how you assemble the body. If a
> command makes it walk backwards or crab sideways, swap the servo connectors
> or tweak the `GAIT_*[]` scale arrays near the top of `AlbertMicro.ino`.

---

## Software setup

### 1. Install the Arduino IDE + ESP32 Bluepad32 board support
- Install the **Arduino IDE** (2.x recommended).
- In *File → Preferences → Additional Boards Manager URLs*, add both URLs (comma-separated):
  - `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
  - `https://raw.githubusercontent.com/ricardoquesada/esp32-arduino-lib-builder/master/bluepad32_files/package_esp32_bluepad32_index.json`
- In *Boards Manager*, install **esp32** and **esp32_bluepad32**.
- Select **ESP32 Dev Module** under *Tools → Board → esp32_bluepad32*.
- Set *Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)*.

### 2. Install the required libraries
Use *Library Manager* (Sketch → Include Library → Manage Libraries) to install:

- **ESP32Servo**
- **ArduinoJson** (v7+)
- **Adafruit GFX Library**
- **Adafruit SH110X**
- **FluxGarage RoboEyes**

(Bluepad32, WiFi, WiFiClientSecure, HTTPClient, Preferences, Wire, and time ship with the `esp32_bluepad32` board package.)

### 3. Configure your secrets
Copy [`secrets.h.example`](secrets.h.example) to `secrets.h` (which is git-ignored)
in the sketch folder and fill in your WiFi credentials (and optional controller lock):

```cpp
#define WIFI_SSID      "YOUR_WIFI_SSID"
#define WIFI_PASSWORD  "YOUR_WIFI_PASSWORD"
#define CONTROLLER_MAC ""    // e.g. "AA:BB:CC:DD:EE:FF" to lock 1-to-1
#define WEATHER_LAT    NAN   // or e.g. 41.9028f
#define WEATHER_LON    NAN   // or e.g. 12.4964f
```

- Leave `CONTROLLER_MAC` as `""` to pair any controller on first boot, read its MAC in the Serial Monitor (or via `STATUS`), then paste it into `CONTROLLER_MAC` so multiple robots in the same room stay locked 1-to-1 to their own controller.
- Leave `WEATHER_LAT` and `WEATHER_LON` as `NAN` to auto-detect your location and timezone from your WiFi IP (no API key or GPS module needed).

> ⚠️ **Never commit `secrets.h`.** It is listed in `.gitignore` so your WiFi
> credentials stay local.

You can also adjust the timezone here:

```cpp
#define GMT_OFFSET_SEC    3600   // base UTC offset in seconds (3600 = UTC+1)
#define DAYLIGHT_SEC      3600   // daylight-saving offset in seconds
```

### 4. Upload
Connect the board over USB, pick the correct port under *Tools → Port*, and
click **Upload**. Open the Serial Monitor at **115200 baud** to watch the logs.

---

## Location & Weather (keyless)

Weather is fetched from **Open-Meteo** (`api.open-meteo.com`), which is free and
requires **no API key**.

- **Automatic mode (default):** With `WEATHER_LAT` and `WEATHER_LON` set to `NAN`
  in `secrets.h`, the robot queries `ip-api.com` once after WiFi connects to
  resolve approximate coordinates and your UTC timezone offset for NTP.
- **Manual mode:** Set `WEATHER_LAT` and `WEATHER_LON` in `secrets.h` if you
  prefer exact coordinates (and adjust `GMT_OFFSET_SEC` / `DAYLIGHT_SEC` in
  `AlbertMicro.ino`).

---

## Controlling the robot

### Connect a Bluetooth gamepad (8BitDo Micro / 8BitDo 64)

1. Put your controller in **S** (Switch) or **D** (Android) mode and hold its Pair button until the LED flashes rapidly.
2. Power on the robot — it automatically connects and smiles when paired.
3. **Locking 3 robots 1-to-1 (easiest way):** Flash the same sketch to all 3 robots, pair one controller at a time, and type **`LOCKPAD`** in the Serial Monitor. It saves that controller's MAC to NVS flash so other kids' remotes are ignored (`UNLOCKPAD` clears it; or hardcode `CONTROLLER_MAC` in `secrets.h`).

| Input | 8BitDo Micro / 8BitDo 64 Action |
|---|---|
| D-Pad / Left Stick | Walk forward / back / strafe left / right (release to stop) |
| `L1` / `R1` | Spin left / right (release to stop) |
| `A` / `B` / `X` | `PUSHUPS` / `SWING` / `GALLOP` |
| `Y` | `UP` (stand level) |
| `L2` / `ZL` / Select | `INFO` (clock + weather screen) |
| `R2` / `ZR` / Start | `REST` (lie down & detach servos) |
| C-Buttons / Right Stick *(8BitDo 64)* | `C-Up`=`UP`, `C-Down`=`DOWN`, `C-Left`=`GALLOP`, `C-Right`=`INFO` |

You can also send any of the text commands below from the **Arduino Serial Monitor** (115200 baud, newline ending):

### Command reference

| Command | Action |
|---|---|
| `WALK`    | Walk forward |
| `BACK`    | Walk backward |
| `LEFT`    | Strafe / turn left |
| `RIGHT`   | Strafe / turn right |
| `SL`      | Spin left in place |
| `SR`      | Spin right in place |
| `STOP`    | Stop moving (idle) |
| `UP`      | Stand up (legs centered) |
| `DOWN`    | Lie down |
| `REST`    | Rest pose, servos detached, sleepy eyes |
| `INFO`    | Sit + show clock / weather info screen |
| `PUSHUPS` | Do push-ups (angry eyes) |
| `SWING`   | Swing dance |
| `GALLOP`  | Gallop animation |
| `STATUS`  | Print mode, tuning, servo positions, WiFi/RSSI, time, weather, heap, uptime |
| `HELP`    | List all available commands |
| `TRIM`    | Show or set per-servo center trim (`TRIM <0-3> <-30..30>`) |
| `SPEED`   | Show or set gait speed multiplier (`SPEED <0.3-2.0>`) |
| `AMP`     | Show or set gait stride amplitude in degrees (`AMP <10-45>`) |
| `SAVE`    | Save current `TRIM`, `SPEED`, and `AMP` to NVS flash |
| `RESETCFG`| Reset `TRIM`, `SPEED`, and `AMP` to defaults and clear NVS |
| `LOCKPAD` | Lock robot 1-to-1 to the currently connected gamepad (saved to NVS) |
| `UNLOCKPAD`| Clear NVS gamepad lock and re-open pairing |
| `PADDEBUG`| Toggle live gamepad button/axis debug logging in Serial Monitor |

Commands are case-insensitive. On boot the robot starts in **REST**, and trick sequences (`PUSHUPS`, `SWING`, `GALLOP`) can be interrupted mid-move by sending any new command (such as `STOP`).

---

## Info screen layout

When you send `INFO`, the OLED shows:

```
12:34        ☀       <- time (NTP) + weather icon
21C                  <- temperature
Clear                <- condition
```

Weather icons are drawn for: **clear, clouds, rain/drizzle, snow,
thunderstorm** (anything else falls back to a cloud).

---

## Tuning notes

- **Live calibration** — send `UP` to stand, adjust each leg with `TRIM <0-3> <deg>` until level, tune `SPEED <0.3-2.0>` and `AMP <10-45>` while walking, then `SAVE` to persist in flash (`RESETCFG` restores defaults).
- **Smooth gait transitions** — gait amplitude ramps in over `GAIT_RAMP_MS` (400 ms), direction changes blend smoothly over `GAIT_DIR_BLEND_MS` (150 ms), and `STOP` glides legs back to `CENTER`.
- **Gait feel** — tweak `FREQUENCY`, `AMPLITUDE`, `off_set_walk[]`, and the
  `GAIT_*[]` scale arrays.
- **Smoothness of poses** — `MOVE_STEPS`, `SPEED_FACTOR`, `MAX_STEP`, `DELAY_TIME`.
- **Servo limits** — `SERVOMIN` / `SERVOMAX` clamp every write (after `servoTrim[]` is applied) to keep servos safe.
- **Update interval** — `WEATHER_INTERVAL` (10 min).

---

## Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| Blank OLED | Check I²C wiring and address (`0x3C`), and SDA/SCL pins (21/22) |
| `WiFi stays offline` in `STATUS` | Wrong SSID/password, or 5 GHz-only network (ESP32 needs 2.4 GHz) |
| Weather stays `pending` / `--C` | Check WiFi internet access, or set `WEATHER_LAT`/`WEATHER_LON` manually in `secrets.h` |
| Servos jitter / browns out | Confirm MT3608 `VOUT` is `5.0–5.1V` and `470–1000 µF` cap is across `VOUT+/VOUT-` |
| Robot walks wrong direction | Swap servo connectors or invert the relevant `GAIT_*[]` signs |
| Gamepad won't pair / button mismatch | Set controller to `S` or `D` mode, check `STATUS` / `UNLOCKPAD`, or toggle `PADDEBUG` in Serial Monitor |

---

## Credits

- Eyes animation: **FluxGarage RoboEyes** library
- Gamepad Bluetooth host: **Bluepad32**
- Weather & geolocation: **Open-Meteo** & **ip-api.com**

---

## License

ShoddyPup additions and modifications are released under the [MIT License](LICENSE). Forked from [thinking0things/AlbertMicro](https://github.com/thinking0things/AlbertMicro).
