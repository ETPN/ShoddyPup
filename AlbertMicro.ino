#include <ESP32Servo.h>
#include <Preferences.h>
#include <math.h>
#include <ctype.h>
#include <string.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <Bluepad32.h>
#if __has_include(<bt/uni_bt_allowlist.h>)
  #include <bt/uni_bt_allowlist.h>
  #define HAS_BP32_ALLOWLIST 1
#endif
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#include <FluxGarage_RoboEyes.h>
#undef N
#undef E
#undef S
#undef W
#undef NE
#undef NW
#undef SE
#undef SW

// =====================================================
// DISPLAY (400 kHz I2C)
// =====================================================
#define I2C_SDA       21
#define I2C_SCL       22
#define i2c_Address   0x3c
#define SCREEN_WIDTH         128
#define SCREEN_HEIGHT        64
#define OLED_RESET           -1
#define OLED_CONTRAST_ACTIVE 255
#define OLED_CONTRAST_DIM    24

Adafruit_SH1106G display = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET, 400000, 400000);
RoboEyes<Adafruit_SH1106G> roboEyes(display);

// =====================================================
// WIFI + TIME + KEYLESS WEATHER (OPEN-METEO)
// -----------------------------------------------------
// Copy secrets.h.example to secrets.h and set your WiFi
// credentials (secrets.h is git-ignored).
// =====================================================
#if __has_include("secrets.h")
  #include "secrets.h"
#endif

#ifndef WIFI_SSID
  #define WIFI_SSID     "YOUR_WIFI_SSID"
#endif
#ifndef WIFI_PASSWORD
  #define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#endif
#ifndef WEATHER_LAT
  #define WEATHER_LAT   NAN
#endif
#ifndef WEATHER_LON
  #define WEATHER_LON    NAN
#endif
#ifndef CONTROLLER_MAC
  #define CONTROLLER_MAC ""
#endif

#define NTP_SERVER        "pool.ntp.org"
#define GMT_OFFSET_SEC    3600
#define DAYLIGHT_SEC      3600

const unsigned long WEATHER_INTERVAL       = 600000;
const unsigned long WEATHER_RETRY_INTERVAL = 60000;
const unsigned long INFO_CHECK_INTERVAL    = 1000;

float  geoLat                    = NAN;
float  geoLon                    = NAN;
bool   geoResolved               = false;

float  weatherTemp               = 0.0f;
int    weatherCode               = -1;
char   weatherDesc[24]           = "";
bool   weatherValid              = false;
bool   weatherDirty              = false;
volatile bool weatherTaskRunning = false;
portMUX_TYPE weatherMux          = portMUX_INITIALIZER_UNLOCKED;

char   currentTime[6]            = "--:--";
char   lastDisplayedTime[6]      = "";
bool   wifiConnected             = false;
unsigned long lastWeatherUpdate  = 0;

#define NUM_SERVOS 4

enum Mode {
  MODE_REST,
  MODE_INFO,
  MODE_IDLE,
  MODE_WALK_FORWARD,
  MODE_WALK_BACKWARD,
  MODE_WALK_LEFT,
  MODE_WALK_RIGHT,
  MODE_SPIN_LEFT,
  MODE_SPIN_RIGHT
};
Mode currentMode = MODE_REST;

const char* wmoCodeToDesc(int code) {
  if (code == 0)                                     return "Clear";
  if (code == 1 || code == 2)                        return "Partly Cloudy";
  if (code == 3)                                     return "Cloudy";
  if (code == 45 || code == 48)                      return "Fog";
  if (code >= 51 && code <= 57)                      return "Drizzle";
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "Rain";
  if ((code >= 71 && code <= 77) || code == 85 || code == 86)   return "Snow";
  if (code >= 95 && code <= 99)                      return "Thunderstorm";
  return "Cloudy";
}

void weatherTask(void* param) {
  // 1. Resolve coordinates once (manual override or IP geolocation)
  if (!geoResolved) {
    const float cfgLat = WEATHER_LAT;
    const float cfgLon = WEATHER_LON;
    if (!isnan(cfgLat) && !isnan(cfgLon)) {
      geoLat      = cfgLat;
      geoLon      = cfgLon;
      geoResolved = true;
      Serial.printf("Location (manual): %.4f, %.4f\n", geoLat, geoLon);
    } else {
      HTTPClient geoHttp;
      geoHttp.useHTTP10(true);
      geoHttp.setConnectTimeout(4000);
      geoHttp.setTimeout(5000);

      if (geoHttp.begin("http://ip-api.com/json/?fields=status,lat,lon,offset")) {
        int code = geoHttp.GET();
        if (code == 200) {
          JsonDocument filter;
          filter["status"] = true;
          filter["lat"]    = true;
          filter["lon"]    = true;
          filter["offset"] = true;

          JsonDocument doc;
          DeserializationError err = deserializeJson(
            doc, geoHttp.getStream(), DeserializationOption::Filter(filter));

          const char* status = doc["status"].as<const char*>();
          if (!err && status != nullptr && strcmp(status, "success") == 0 &&
              doc["lat"].is<float>() && doc["lon"].is<float>()) {
            geoLat      = doc["lat"].as<float>();
            geoLon      = doc["lon"].as<float>();
            geoResolved = true;
            if (doc["offset"].is<int>()) {
              long tzOffset = doc["offset"].as<long>();
              configTime(tzOffset, 0, NTP_SERVER);
            }
            Serial.printf("Location (IP): %.4f, %.4f\n", geoLat, geoLon);
          } else {
            Serial.println("IP geolocation parse error");
          }
        } else {
          Serial.printf("IP geolocation HTTP error: %d\n", code);
        }
        geoHttp.end();
      } else {
        Serial.println("IP geolocation begin failed");
      }
    }
  }

  // 2. Fetch Open-Meteo current weather (keyless HTTPS)
  if (geoResolved) {
    char url[180];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,weather_code",
             geoLat, geoLon);

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    http.useHTTP10(true);
    http.setConnectTimeout(5000);
    http.setTimeout(6000);

    if (http.begin(client, url)) {
      int code = http.GET();
      if (code == 200) {
        JsonDocument filter;
        filter["current"]["temperature_2m"] = true;
        filter["current"]["weather_code"]   = true;

        JsonDocument doc;
        DeserializationError err = deserializeJson(
          doc, http.getStream(), DeserializationOption::Filter(filter));

        if (!err && doc["current"]["temperature_2m"].is<float>() &&
            doc["current"]["weather_code"].is<int>()) {
          float temp       = doc["current"]["temperature_2m"].as<float>();
          int   wmo        = doc["current"]["weather_code"].as<int>();
          const char* desc = wmoCodeToDesc(wmo);

          portENTER_CRITICAL(&weatherMux);
          weatherTemp  = temp;
          weatherCode  = wmo;
          strncpy(weatherDesc, desc, sizeof(weatherDesc) - 1);
          weatherDesc[sizeof(weatherDesc) - 1] = '\0';
          weatherValid = true;
          weatherDirty = true;
          portEXIT_CRITICAL(&weatherMux);

          Serial.printf("Weather: %s (WMO %d) %.1fC\n", desc, wmo, temp);
        } else {
          Serial.println("Weather JSON parse error");
        }
      } else {
        Serial.printf("Weather HTTP error: %d\n", code);
      }
      http.end();
    } else {
      Serial.println("Weather HTTP begin failed");
    }
  }

  portENTER_CRITICAL(&weatherMux);
  weatherTaskRunning = false;
  portEXIT_CRITICAL(&weatherMux);
  vTaskDelete(nullptr);
}

void requestWeatherUpdate() {
  if (WiFi.status() != WL_CONNECTED) return;

  portENTER_CRITICAL(&weatherMux);
  bool alreadyRunning = weatherTaskRunning;
  if (!alreadyRunning) weatherTaskRunning = true;
  portEXIT_CRITICAL(&weatherMux);

  if (alreadyRunning) return;

  if (xTaskCreatePinnedToCore(weatherTask, "weather", 10240, nullptr, 1, nullptr, 0) != pdPASS) {
    portENTER_CRITICAL(&weatherMux);
    weatherTaskRunning = false;
    portEXIT_CRITICAL(&weatherMux);
  }
}

void startWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("WiFi connecting in background...");
}

void pollWiFi() {
  bool nowConnected = (WiFi.status() == WL_CONNECTED);
  if (nowConnected && !wifiConnected) {
    wifiConnected = true;
    Serial.print("WiFi connected: ");
    Serial.println(WiFi.localIP());
    configTime(GMT_OFFSET_SEC, DAYLIGHT_SEC, NTP_SERVER);
    lastWeatherUpdate = millis();
    requestWeatherUpdate();
  } else if (!nowConnected && wifiConnected) {
    wifiConnected = false;
    Serial.println("WiFi disconnected");
  }
}

bool updateTime() {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 0)) {
    strftime(currentTime, sizeof(currentTime), "%H:%M", &timeinfo);
    return true;
  }
  return false;
}

// =====================================================
// WEATHER ICONS
// =====================================================
void drawSun(int cx, int cy, int r) {
  static const float COS45[8] = {
    1.0f, 0.70710678f, 0.0f, -0.70710678f,
    -1.0f, -0.70710678f, 0.0f, 0.70710678f
  };
  static const float SIN45[8] = {
    0.0f, 0.70710678f, 1.0f, 0.70710678f,
    0.0f, -0.70710678f, -1.0f, -0.70710678f
  };

  display.drawCircle(cx, cy, r, SH110X_WHITE);
  for (int i = 0; i < 8; i++) {
    int x1 = cx + (int)lroundf((r + 3) * COS45[i]);
    int y1 = cy + (int)lroundf((r + 3) * SIN45[i]);
    int x2 = cx + (int)lroundf((r + 7) * COS45[i]);
    int y2 = cy + (int)lroundf((r + 7) * SIN45[i]);
    display.drawLine(x1, y1, x2, y2, SH110X_WHITE);
  }
}

void drawCloud(int cx, int cy) {
  display.fillCircle(cx,      cy,     9, SH110X_WHITE);
  display.fillCircle(cx + 10, cy - 3, 7, SH110X_WHITE);
  display.fillCircle(cx - 9,  cy + 2, 6, SH110X_WHITE);
  display.fillRect(cx - 15, cy, 32, 10, SH110X_WHITE);
}

void drawRain(int cx, int cy) {
  drawCloud(cx, cy);
  for (int i = 0; i < 5; i++)
    display.drawLine(cx - 10 + i * 6, cy + 12, cx - 13 + i * 6, cy + 19, SH110X_WHITE);
}

void drawSnow(int cx, int cy) {
  drawCloud(cx, cy);
  for (int i = 0; i < 4; i++) {
    int sx = cx - 9 + i * 7, sy = cy + 14;
    display.drawPixel(sx,     sy,     SH110X_WHITE);
    display.drawPixel(sx - 2, sy,     SH110X_WHITE);
    display.drawPixel(sx + 2, sy,     SH110X_WHITE);
    display.drawPixel(sx,     sy - 2, SH110X_WHITE);
    display.drawPixel(sx,     sy + 2, SH110X_WHITE);
  }
}

void drawThunder(int cx, int cy) {
  drawCloud(cx, cy);
  display.drawLine(cx + 2, cy + 11, cx - 4, cy + 18, SH110X_WHITE);
  display.drawLine(cx - 4, cy + 18, cx + 2, cy + 18, SH110X_WHITE);
  display.drawLine(cx + 2, cy + 18, cx - 5, cy + 26, SH110X_WHITE);
}

void drawWeatherIcon(int cx, int cy, int code) {
  if      (code == 0)                                                     drawSun(cx, cy, 10);
  else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82))      drawRain(cx, cy);
  else if ((code >= 71 && code <= 77) || code == 85 || code == 86)        drawSnow(cx, cy);
  else if (code >= 95 && code <= 99)                                      drawThunder(cx, cy);
  else                                                                    drawCloud(cx, cy);
}

// =====================================================
// INFO SCREEN
// =====================================================
void showInfoScreen() {
  float temp = 0.0f;
  int   code = -1;
  char  desc[24];
  bool  valid = false;

  portENTER_CRITICAL(&weatherMux);
  temp         = weatherTemp;
  code         = weatherCode;
  valid        = weatherValid;
  weatherDirty = false;
  strncpy(desc, weatherDesc, sizeof(desc) - 1);
  desc[sizeof(desc) - 1] = '\0';
  portEXIT_CRITICAL(&weatherMux);

  updateTime();
  strncpy(lastDisplayedTime, currentTime, sizeof(lastDisplayedTime) - 1);
  lastDisplayedTime[sizeof(lastDisplayedTime) - 1] = '\0';

  display.clearDisplay();
  display.setTextColor(SH110X_WHITE);

  // time — top left, large (5 chars @ size 3 = ~87x21 px)
  display.setTextSize(3);
  display.setCursor(0, 4);
  display.print(currentTime);

  // weather icon — right side, vertically centered
  drawWeatherIcon(108, 28, code);

  // temperature — middle left
  char tempBuf[12];
  if (valid) snprintf(tempBuf, sizeof(tempBuf), "%ldC", lroundf(temp));
  else       snprintf(tempBuf, sizeof(tempBuf), "--C");

  display.setTextSize(2);
  display.setCursor(0, 34);
  display.print(tempBuf);

  // weather condition — bottom left
  display.setTextSize(1);
  display.setCursor(0, 54);
  display.print(desc);

  display.display();
}

// =====================================================
// BLUEPAD32 GAMEPAD + SERIAL COMMAND INPUT
// =====================================================
Preferences   prefs;
ControllerPtr activeController = nullptr;
uint8_t allowedMac[6]          = {0};
bool    useControllerAllowlist = false;
bool    hasNvsPadMac           = false;
uint8_t nvsPadMac[6]           = {0};
char    lockedMacStr[18]       = "";
char    connectedPadName[32]   = "";
char    connectedPadMac[18]    = "";
bool    gamepadJustConnected    = false;
bool    gamepadJustDisconnected = false;
bool    gamepadDriving          = false;
bool    padDebug                = false;
char    gamepadCmdBuf[16]       = "";
bool    gamepadCmdReady         = false;

bool prevA      = false;
bool prevB      = false;
bool prevX      = false;
bool prevY      = false;
bool prevInfo   = false;
bool prevRest   = false;
bool prevCUp    = false;
bool prevCDown  = false;
bool prevCLeft  = false;
bool prevCRight = false;
char lastDriveCmd[8] = "";

uint8_t  dbgPrevDpad = 0;
uint16_t dbgPrevBtn  = 0;
uint8_t  dbgPrevMisc = 0;
int32_t  dbgPrevAx   = 0, dbgPrevAy = 0, dbgPrevRx = 0, dbgPrevRy = 0;
int32_t  dbgPrevBrk  = 0, dbgPrevThr = 0;

char   serialCmdBuf[32] = "";
size_t serialCmdLen     = 0;
bool   serialCmdReady   = false;

void resetGamepadEdges() {
  prevA = prevB = prevX = prevY = prevInfo = prevRest = false;
  prevCUp = prevCDown = prevCLeft = prevCRight = false;
  lastDriveCmd[0] = '\0';
  gamepadDriving  = false;
}

bool parseMac(const char* str, uint8_t out[6]) {
  if (str == nullptr || strlen(str) != 17) return false;
  return sscanf(str, "%2hhx:%2hhx:%2hhx:%2hhx:%2hhx:%2hhx",
                &out[0], &out[1], &out[2], &out[3], &out[4], &out[5]) == 6;
}

void formatMac(const uint8_t mac[6], char* out, size_t outLen) {
  snprintf(out, outLen, "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void applyAllowlist() {
  uint8_t cfgMac[6];
  if (parseMac(CONTROLLER_MAC, cfgMac)) {
    memcpy(allowedMac, cfgMac, 6);
    useControllerAllowlist = true;
  } else if (hasNvsPadMac) {
    memcpy(allowedMac, nvsPadMac, 6);
    useControllerAllowlist = true;
  } else {
    useControllerAllowlist = false;
  }

  if (useControllerAllowlist) {
    formatMac(allowedMac, lockedMacStr, sizeof(lockedMacStr));
    Serial.printf("Controller allowlist locked to: %s\n", lockedMacStr);
#ifdef HAS_BP32_ALLOWLIST
    uni_bt_allowlist_remove_all();
    uni_bt_allowlist_add_addr(allowedMac);
    uni_bt_allowlist_set_enabled(true);
#endif
  } else {
    lockedMacStr[0] = '\0';
    Serial.println("Controller pairing: open (send LOCKPAD once paired, or set CONTROLLER_MAC)");
#ifdef HAS_BP32_ALLOWLIST
    uni_bt_allowlist_set_enabled(false);
#endif
  }
}

void replyLine(const char* line) {
  Serial.println(line);
}

void lockCurrentPad() {
  if (activeController == nullptr || !activeController->isConnected()) {
    replyLine("No gamepad connected to lock");
    return;
  }
  ControllerProperties props = activeController->getProperties();
  memcpy(nvsPadMac, props.btaddr, 6);
  hasNvsPadMac = true;

  if (prefs.begin("albert", false)) {
    prefs.putBytes("padmac", nvsPadMac, 6);
    prefs.end();
  }
  applyAllowlist();

  char msg[64];
  snprintf(msg, sizeof(msg), "Locked to %s (saved to flash)", lockedMacStr);
  replyLine(msg);
}

void unlockPad() {
  hasNvsPadMac = false;
  memset(nvsPadMac, 0, sizeof(nvsPadMac));
  if (prefs.begin("albert", false)) {
    prefs.remove("padmac");
    prefs.end();
  }
  applyAllowlist();
  BP32.enableNewBluetoothConnections(true);

  if (useControllerAllowlist) {
    replyLine("Cleared NVS lock (CONTROLLER_MAC in secrets.h still active)");
  } else {
    replyLine("Controller lock cleared (open pairing)");
  }
}

void onConnectedController(ControllerPtr ctl) {
  ControllerProperties props = ctl->getProperties();
  char macStr[18];
  formatMac(props.btaddr, macStr, sizeof(macStr));

  Serial.printf("Gamepad connected: %s [%s]\n", ctl->getModelName().c_str(), macStr);

  if (useControllerAllowlist && memcmp(props.btaddr, allowedMac, 6) != 0) {
    Serial.println("Gamepad rejected (MAC not in allowlist)");
    return;
  }

  if (activeController == nullptr) {
    activeController = ctl;
    strncpy(connectedPadName, ctl->getModelName().c_str(), sizeof(connectedPadName) - 1);
    connectedPadName[sizeof(connectedPadName) - 1] = '\0';
    strncpy(connectedPadMac, macStr, sizeof(connectedPadMac));
    resetGamepadEdges();
    gamepadJustConnected = true;
    BP32.enableNewBluetoothConnections(false);
  }
}

void onDisconnectedController(ControllerPtr ctl) {
  if (ctl == activeController) {
    Serial.printf("Gamepad disconnected: %s\n", connectedPadMac);
    activeController        = nullptr;
    connectedPadName[0]     = '\0';
    connectedPadMac[0]      = '\0';
    resetGamepadEdges();
    gamepadJustDisconnected = true;
    BP32.enableNewBluetoothConnections(true);
  }
}

void initGamepad() {
  BP32.setup(&onConnectedController, &onDisconnectedController);
  BP32.enableVirtualDevice(false);
  applyAllowlist();
}

void queueGamepadCmd(const char* cmd) {
  strncpy(gamepadCmdBuf, cmd, sizeof(gamepadCmdBuf) - 1);
  gamepadCmdBuf[sizeof(gamepadCmdBuf) - 1] = '\0';
  gamepadCmdReady = true;
}

void pollGamepad() {
  BP32.update();
  if (activeController == nullptr || !activeController->isConnected() || !activeController->isGamepad()) {
    return;
  }

  uint8_t  dpad = activeController->dpad();
  uint16_t btn  = activeController->buttons();
  uint8_t  misc = activeController->miscButtons();
  int32_t  ax   = activeController->axisX();
  int32_t  ay   = activeController->axisY();
  int32_t  rx   = activeController->axisRX();
  int32_t  ry   = activeController->axisRY();
  int32_t  brk  = activeController->brake();
  int32_t  thr  = activeController->throttle();

  if (padDebug) {
    if (dpad != dbgPrevDpad || btn != dbgPrevBtn || misc != dbgPrevMisc ||
        (ax / 64) != dbgPrevAx || (ay / 64) != dbgPrevAy ||
        (rx / 64) != dbgPrevRx || (ry / 64) != dbgPrevRy ||
        (brk / 64) != dbgPrevBrk || (thr / 64) != dbgPrevThr) {
      dbgPrevDpad = dpad; dbgPrevBtn = btn; dbgPrevMisc = misc;
      dbgPrevAx = ax / 64; dbgPrevAy = ay / 64;
      dbgPrevRx = rx / 64; dbgPrevRy = ry / 64;
      dbgPrevBrk = brk / 64; dbgPrevThr = thr / 64;
      Serial.printf("PAD dpad=0x%02X btn=0x%04X misc=0x%02X L=(%ld,%ld) R=(%ld,%ld) T=(%ld,%ld)\n",
                    dpad, btn, misc, (long)ax, (long)ay, (long)rx, (long)ry, (long)brk, (long)thr);
    }
  }

  const int32_t DEADZONE    = 200;
  const int32_t TRIG_THRESH = 200;

  bool a       = activeController->a();
  bool b       = activeController->b();
  bool x       = activeController->x();
  bool y       = activeController->y();
  bool infoBtn = activeController->l2() || (brk > TRIG_THRESH) || (misc & 0x02);
  bool restBtn = activeController->r2() || (thr > TRIG_THRESH) || (misc & 0x04);

  // Right stick / 8BitDo 64 yellow C-buttons
  bool cUp    = (ry < -DEADZONE) && (abs(ry) >= abs(rx));
  bool cDown  = (ry >  DEADZONE) && (abs(ry) >= abs(rx));
  bool cLeft  = (rx < -DEADZONE) && (abs(rx) >  abs(ry));
  bool cRight = (rx >  DEADZONE) && (abs(rx) >  abs(ry));

  bool actionQueued = false;
  if      (a && !prevA)             { queueGamepadCmd("PUSHUPS"); actionQueued = true; }
  else if (b && !prevB)             { queueGamepadCmd("SWING");   actionQueued = true; }
  else if (x && !prevX)             { queueGamepadCmd("GALLOP");  actionQueued = true; }
  else if (y && !prevY)             { queueGamepadCmd("UP");      actionQueued = true; }
  else if (infoBtn && !prevInfo)    { queueGamepadCmd("INFO");    actionQueued = true; }
  else if (restBtn && !prevRest)    { queueGamepadCmd("REST");    actionQueued = true; }
  else if (cUp && !prevCUp)         { queueGamepadCmd("UP");      actionQueued = true; }
  else if (cDown && !prevCDown)     { queueGamepadCmd("DOWN");    actionQueued = true; }
  else if (cLeft && !prevCLeft)     { queueGamepadCmd("GALLOP");  actionQueued = true; }
  else if (cRight && !prevCRight)   { queueGamepadCmd("INFO");    actionQueued = true; }

  prevA = a; prevB = b; prevX = x; prevY = y;
  prevInfo = infoBtn; prevRest = restBtn;
  prevCUp = cUp; prevCDown = cDown; prevCLeft = cLeft; prevCRight = cRight;

  if (actionQueued) {
    lastDriveCmd[0] = '\0';
    gamepadDriving  = false;
    return;
  }

  const char* driveCmd = "";
  if      (activeController->l1())  driveCmd = "SL";
  else if (activeController->r1())  driveCmd = "SR";
  else if (dpad & DPAD_UP)          driveCmd = "WALK";
  else if (dpad & DPAD_DOWN)        driveCmd = "BACK";
  else if (dpad & DPAD_LEFT)        driveCmd = "LEFT";
  else if (dpad & DPAD_RIGHT)       driveCmd = "RIGHT";
  else if (abs(ay) >= abs(ax) && abs(ay) > DEADZONE) {
    driveCmd = (ay < 0) ? "WALK" : "BACK";
  } else if (abs(ax) > DEADZONE) {
    driveCmd = (ax < 0) ? "LEFT" : "RIGHT";
  }

  if (driveCmd[0] != '\0') {
    if (strcmp(driveCmd, lastDriveCmd) != 0) {
      strncpy(lastDriveCmd, driveCmd, sizeof(lastDriveCmd) - 1);
      lastDriveCmd[sizeof(lastDriveCmd) - 1] = '\0';
      gamepadDriving = true;
      queueGamepadCmd(driveCmd);
    }
  } else if (gamepadDriving) {
    lastDriveCmd[0] = '\0';
    gamepadDriving  = false;
    queueGamepadCmd("STOP");
  }
}

void pollSerial() {
  if (serialCmdReady) return;
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      serialCmdBuf[serialCmdLen] = '\0';
      if (serialCmdLen > 0) {
        serialCmdReady = true;
        serialCmdLen   = 0;
        return;
      }
      serialCmdLen = 0;
    } else if (serialCmdLen < sizeof(serialCmdBuf) - 1) {
      serialCmdBuf[serialCmdLen++] = c;
    }
  }
}

bool hasPendingCommand() {
  pollSerial();
  pollGamepad();
  return serialCmdReady || gamepadCmdReady;
}

// =====================================================
// SERVO CONFIGURATION
// =====================================================
#define CENTER       90
#define SERVOMIN     0
#define SERVOMAX     180
#define SERVO_HZ     50
#define SERVO_MIN_US 500
#define SERVO_MAX_US 2500
#define DELAY_TIME   5
#define SPEED_FACTOR 0.5f
#define MAX_STEP     3
#define MOVE_STEPS   35
#define MAX_TRIM     30

const unsigned long IDLE_SLEEP_MS = 180000UL;
#define BATTERY_ADC_PIN -1
const float BATTERY_LOW_V = 3.30f;

const int SERVO_PINS[NUM_SERVOS] = {13, 14, 26, 27};

const float FREQUENCY                = 0.005f;
const float AMPLITUDE                = 30.0f;
const float MIN_SPEED                = 0.3f;
const float MAX_SPEED                = 2.0f;
const float MIN_AMP                  = 10.0f;
const float MAX_AMP                  = 45.0f;
const unsigned long GAIT_RAMP_MS      = 400;
const unsigned long GAIT_DIR_BLEND_MS = 150;

const float gPhase[NUM_SERVOS]       = { 0, 0, PI - PI / 2, PI - PI / 2 };
const float off_set_walk[NUM_SERVOS] = { -10, 10, 40, -40 };

const float GAIT_FORWARD[NUM_SERVOS]  = {  1.0f,  1.0f,  1.0f,  1.0f };
const float GAIT_BACKWARD[NUM_SERVOS] = { -1.0f, -1.0f, -1.0f, -1.0f };
const float GAIT_LEFT[NUM_SERVOS]     = {  0.3f,  0.3f,  1.5f,  1.5f };
const float GAIT_RIGHT[NUM_SERVOS]    = {  1.5f,  1.5f,  0.3f,  0.3f };
const float GAIT_SPIN_L[NUM_SERVOS]   = {  1.2f, -1.2f,  1.2f, -1.2f };
const float GAIT_SPIN_R[NUM_SERVOS]   = { -1.2f,  1.2f, -1.2f,  1.2f };

unsigned long currentMillis      = 0;
unsigned long lastServoStepMs    = 0;
unsigned long lastActivityMs     = 0;
unsigned long lastBatteryCheckMs = 0;
float         batteryVolts       = 0.0f;
float currentPos[NUM_SERVOS], targetPos[NUM_SERVOS];
int   lastPulse[NUM_SERVOS];
int   lastWrittenDeg[NUM_SERVOS] = { -1, -1, -1, -1 };
bool  servosAttached             = false;

int8_t servoTrim[NUM_SERVOS]     = { 0, 0, 0, 0 };
float  gaitSpeed                 = 1.0f;
float  gaitAmplitude             = AMPLITUDE;
float  gaitPhase                 = 0.0f;
float  gaitEnvelope              = 1.0f;
float  gaitBlendStart[NUM_SERVOS] = { CENTER, CENTER, CENTER, CENTER };
float  activeAmpScale[NUM_SERVOS] = { 0.0f, 0.0f, 0.0f, 0.0f };

Servo servos[NUM_SERVOS];

const char* modeName(Mode m) {
  switch (m) {
    case MODE_REST:          return "REST";
    case MODE_INFO:          return "INFO";
    case MODE_IDLE:          return "IDLE";
    case MODE_WALK_FORWARD:  return "WALK";
    case MODE_WALK_BACKWARD: return "BACK";
    case MODE_WALK_LEFT:     return "LEFT";
    case MODE_WALK_RIGHT:    return "RIGHT";
    case MODE_SPIN_LEFT:     return "SL";
    case MODE_SPIN_RIGHT:    return "SR";
    default:                 return "UNKNOWN";
  }
}

bool isGaitMode(Mode m) {
  return m >= MODE_WALK_FORWARD && m <= MODE_SPIN_RIGHT;
}

void startGaitTransition(const float targetScale[NUM_SERVOS]) {
  currentMillis   = millis();
  lastServoStepMs = 0;
  gaitEnvelope    = 0.0f;
  for (int i = 0; i < NUM_SERVOS; i++) {
    gaitBlendStart[i] = (float)lastPulse[i];
    activeAmpScale[i] = targetScale[i];
  }
}

void writeServo(int i, float deg) {
  int clamped = constrain((int)lroundf(deg + servoTrim[i]), SERVOMIN, SERVOMAX);
  if (clamped == lastWrittenDeg[i]) return;
  lastWrittenDeg[i] = clamped;
  servos[i].write(clamped);
}

void loadTuning() {
  if (!prefs.begin("albert", true)) return;
  for (int i = 0; i < NUM_SERVOS; i++) {
    char key[8];
    snprintf(key, sizeof(key), "trim%d", i);
    int8_t t = prefs.getChar(key, 0);
    servoTrim[i] = (int8_t)constrain((int)t, -MAX_TRIM, MAX_TRIM);
  }
  float spd = prefs.getFloat("speed", 1.0f);
  float amp = prefs.getFloat("amp", AMPLITUDE);
  gaitSpeed     = isnan(spd) ? 1.0f      : constrain(spd, MIN_SPEED, MAX_SPEED);
  gaitAmplitude = isnan(amp) ? AMPLITUDE : constrain(amp, MIN_AMP, MAX_AMP);
  hasNvsPadMac  = (prefs.getBytes("padmac", nvsPadMac, 6) == 6);
  prefs.end();
}

void saveTuning() {
  if (!prefs.begin("albert", false)) {
    replyLine("Save failed");
    return;
  }
  for (int i = 0; i < NUM_SERVOS; i++) {
    char key[8];
    snprintf(key, sizeof(key), "trim%d", i);
    prefs.putChar(key, servoTrim[i]);
  }
  prefs.putFloat("speed", gaitSpeed);
  prefs.putFloat("amp", gaitAmplitude);
  prefs.end();
  replyLine("Tuning saved");
}

void resetTuning() {
  for (int i = 0; i < NUM_SERVOS; i++) {
    servoTrim[i] = 0;
    if (servosAttached) {
      lastWrittenDeg[i] = -1;
      writeServo(i, currentPos[i]);
    }
  }
  gaitSpeed     = 1.0f;
  gaitAmplitude = AMPLITUDE;

  if (prefs.begin("albert", false)) {
    for (int i = 0; i < NUM_SERVOS; i++) {
      char key[8];
      snprintf(key, sizeof(key), "trim%d", i);
      prefs.remove(key);
    }
    prefs.remove("speed");
    prefs.remove("amp");
    prefs.end();
  }
  replyLine("Tuning reset to defaults");
}

void attachServos() {
  if (servosAttached) return;
  for (int i = 0; i < NUM_SERVOS; i++) {
    servos[i].setPeriodHertz(SERVO_HZ);
    servos[i].attach(SERVO_PINS[i], SERVO_MIN_US, SERVO_MAX_US);
    lastWrittenDeg[i] = -1;
    writeServo(i, (float)lastPulse[i]);
    delay(20);
  }
  servosAttached = true;
}

float readBatteryVolts() {
  if (BATTERY_ADC_PIN < 0) return 0.0f;
  uint32_t sumMv = 0;
  for (int i = 0; i < 4; i++) sumMv += analogReadMilliVolts(BATTERY_ADC_PIN);
  return ((float)sumMv / 4.0f) * 2.0f / 1000.0f;
}

void detachServos() {
  if (!servosAttached) return;
  for (int i = 0; i < NUM_SERVOS; i++) {
    servos[i].detach();
    lastWrittenDeg[i] = -1;
  }
  servosAttached = false;
}

bool waitInterruptible(unsigned long ms) {
  unsigned long start = millis();
  while (millis() - start < ms) {
    if (hasPendingCommand()) return true;
    roboEyes.update();
    delay(1);
  }
  return false;
}

bool moveUntilReachedAll(bool interruptible = true) {
  attachServos();
  float startPos[NUM_SERVOS];
  for (int i = 0; i < NUM_SERVOS; i++) startPos[i] = currentPos[i];

  int step = 1;
  unsigned long lastStep = millis() - DELAY_TIME;
  while (step <= MOVE_STEPS) {
    if (interruptible && hasPendingCommand()) return false;
    unsigned long now = millis();
    if (now - lastStep >= DELAY_TIME) {
      lastStep = now;
      float t = (float)step / (float)MOVE_STEPS;
      for (int i = 0; i < NUM_SERVOS; i++) {
        currentPos[i] = startPos[i] + t * (targetPos[i] - startPos[i]);
        lastPulse[i]  = (int)currentPos[i];
        writeServo(i, currentPos[i]);
      }
      step++;
    }
    roboEyes.update();
    delay(1);
  }
  return true;
}

void updateAllServos() {
  unsigned long now = millis();
  if (now - lastServoStepMs < DELAY_TIME) return;
  lastServoStepMs = now;

  for (int i = 0; i < NUM_SERVOS; i++) {
    float diff = targetPos[i] - currentPos[i];
    if (fabsf(diff) > 0.5f) {
      currentPos[i] += constrain(diff * SPEED_FACTOR, -(float)MAX_STEP, (float)MAX_STEP);
      lastPulse[i]   = (int)currentPos[i];
      writeServo(i, currentPos[i]);
    }
  }
}

void syncCurrentPos() {
  for (int i = 0; i < NUM_SERVOS; i++) {
    currentPos[i] = (float)lastPulse[i];
    targetPos[i]  = (float)lastPulse[i];
  }
}

// =====================================================
// POSES
// =====================================================
bool runUpSequence(bool interruptible = true) {
  for (int i = 0; i < NUM_SERVOS; i++) targetPos[i] = CENTER;
  return moveUntilReachedAll(interruptible);
}

bool runDownSequence(bool interruptible = true) {
  targetPos[0] = CENTER + 90;
  targetPos[1] = CENTER - 90;
  targetPos[2] = CENTER + 90;
  targetPos[3] = CENTER - 90;
  return moveUntilReachedAll(interruptible);
}

bool runSitSequence(bool interruptible = true) {
  targetPos[0] = CENTER;
  targetPos[1] = CENTER;
  targetPos[2] = CENTER - 40;
  targetPos[3] = CENTER + 40;
  return moveUntilReachedAll(interruptible);
}

void runPushupsSequence() {
  roboEyes.setMood(ANGRY);
  for (int r = 0; r < 6; r++) {
    targetPos[0] = CENTER + 30; targetPos[1] = CENTER - 30;
    targetPos[2] = CENTER - 30; targetPos[3] = CENTER + 30;
    if (!moveUntilReachedAll() || waitInterruptible(150)) return;
    targetPos[0] = CENTER; targetPos[1] = CENTER;
    targetPos[2] = CENTER; targetPos[3] = CENTER;
    if (!moveUntilReachedAll() || waitInterruptible(150)) return;
  }
  if (!runUpSequence()) return;
  roboEyes.setMood(DEFAULT);
}

void runSwingSequence() {
  roboEyes.setMood(HAPPY);
  for (int i = 0; i < 4; i++) {
    targetPos[0] = CENTER + 35; targetPos[1] = CENTER - 0;
    targetPos[2] = CENTER + 0;  targetPos[3] = CENTER - 35;
    if (!moveUntilReachedAll() || waitInterruptible(150)) return;
    targetPos[0] = CENTER - 0;  targetPos[1] = CENTER - 35;
    targetPos[2] = CENTER + 35; targetPos[3] = CENTER + 0;
    if (!moveUntilReachedAll() || waitInterruptible(150)) return;
  }
  if (!runUpSequence()) return;
  roboEyes.setMood(DEFAULT);
}

void runGallopSequence() {
  roboEyes.setMood(HAPPY);
  for (int i = 0; i < 8; i++) {
    targetPos[0] = CENTER + 40; targetPos[1] = CENTER - 40;
    targetPos[2] = CENTER - 40; targetPos[3] = CENTER + 40;
    if (!moveUntilReachedAll() || waitInterruptible(80)) return;
    targetPos[0] = CENTER - 40; targetPos[1] = CENTER + 40;
    targetPos[2] = CENTER + 40; targetPos[3] = CENTER - 40;
    if (!moveUntilReachedAll() || waitInterruptible(80)) return;
  }
  if (!runUpSequence()) return;
  roboEyes.setMood(DEFAULT);
}

// =====================================================
// GAIT ENGINE
// ampScale[4]: per-servo amplitude multiplier
// forward:  { 1.0,  1.0,  1.0,  1.0}
// backward: {-1.0, -1.0, -1.0, -1.0}  <- inverted
// left:     { 0.3,  0.3,  1.5,  1.5}  <- right side drives harder
// right:    { 1.5,  1.5,  0.3,  0.3}  <- left side drives harder
// spin L:   { 1.2, -1.2,  1.2, -1.2}
// spin R:   {-1.2,  1.2, -1.2,  1.2}
// =====================================================
void runGait(const float targetScale[NUM_SERVOS]) {
  unsigned long now = millis();
  if (now - lastServoStepMs < DELAY_TIME) return;
  lastServoStepMs = now;

  unsigned long dt = now - currentMillis;
  currentMillis = now;
  if (dt > 50) dt = 50;

  gaitPhase += FREQUENCY * gaitSpeed * (float)dt;
  if (gaitPhase >= 2.0f * PI) gaitPhase -= 2.0f * PI;

  gaitEnvelope = fminf(1.0f, gaitEnvelope + (float)dt / (float)GAIT_RAMP_MS);
  float blend  = fminf(1.0f, (float)dt / (float)GAIT_DIR_BLEND_MS);

  attachServos();
  for (int s = 0; s < NUM_SERVOS; s++) {
    activeAmpScale[s] += (targetScale[s] - activeAmpScale[s]) * blend;
    float gaitDeg = CENTER + off_set_walk[s] + activeAmpScale[s] * gaitAmplitude * cosf(gaitPhase + gPhase[s]);
    float deg     = gaitBlendStart[s] + gaitEnvelope * (gaitDeg - gaitBlendStart[s]);
    deg = constrain(deg, SERVOMIN, SERVOMAX);
    currentPos[s] = deg;
    lastPulse[s]  = (int)lroundf(deg);
    writeServo(s, deg);
  }
}

// =====================================================
// REST & INFO
// =====================================================
void enterRest(bool interruptible = true) {
  syncCurrentPos();
  if (!runDownSequence(interruptible)) return;
  detachServos();
  display.clearDisplay();
  display.display();
  display.setContrast(OLED_CONTRAST_DIM);
  roboEyes.setIdleMode(OFF, 0, 0);
  roboEyes.setAutoblinker(ON, 4, 1);
  roboEyes.setMood(TIRED);
}

unsigned long infoRefreshTimer = 0;

void enterInfo() {
  syncCurrentPos();
  if (!runSitSequence()) return;
  display.setContrast(OLED_CONTRAST_ACTIVE);
  showInfoScreen();
  infoRefreshTimer = millis();
}

void updateInfo() {
  unsigned long now = millis();
  if (now - infoRefreshTimer < INFO_CHECK_INTERVAL) return;
  infoRefreshTimer = now;

  updateTime();

  portENTER_CRITICAL(&weatherMux);
  bool dirty = weatherDirty;
  portEXIT_CRITICAL(&weatherMux);

  if (dirty || strcmp(currentTime, lastDisplayedTime) != 0) {
    showInfoScreen();
  }
}

// helper: restore eyes for motion modes
void wakeEyes() {
  display.setContrast(OLED_CONTRAST_ACTIVE);
  roboEyes.setIdleMode(ON, 2, 2);
  roboEyes.setAutoblinker(ON, 3, 2);
  roboEyes.setMood(DEFAULT);
}

// =====================================================
// TELEMETRY & COMMAND HANDLER
// =====================================================
void sendStatus() {
  char line[96];

  snprintf(line, sizeof(line), "Mode: %s | Servos: %s [%d,%d,%d,%d]",
           modeName(currentMode),
           servosAttached ? "on" : "off",
           lastPulse[0], lastPulse[1], lastPulse[2], lastPulse[3]);
  replyLine(line);

  snprintf(line, sizeof(line), "Tune: trim[%d,%d,%d,%d] spd=%.2fx amp=%.0f",
           servoTrim[0], servoTrim[1], servoTrim[2], servoTrim[3],
           gaitSpeed, gaitAmplitude);
  replyLine(line);

  if (activeController != nullptr && activeController->isConnected()) {
    snprintf(line, sizeof(line), "Pad: %s [%s] (lock: %s)",
             connectedPadName, connectedPadMac,
             useControllerAllowlist ? lockedMacStr : "open");
  } else {
    snprintf(line, sizeof(line), "Pad: none (allowlist: %s)",
             useControllerAllowlist ? lockedMacStr : "open");
  }
  replyLine(line);

  if (wifiConnected) {
    IPAddress ip = WiFi.localIP();
    snprintf(line, sizeof(line), "WiFi: %d.%d.%d.%d (%d dBm)",
             ip[0], ip[1], ip[2], ip[3], WiFi.RSSI());
  } else {
    snprintf(line, sizeof(line), "WiFi: offline");
  }
  replyLine(line);

  float temp = 0.0f;
  char  desc[24];
  bool  valid = false;
  portENTER_CRITICAL(&weatherMux);
  temp  = weatherTemp;
  valid = weatherValid;
  strncpy(desc, weatherDesc, sizeof(desc) - 1);
  desc[sizeof(desc) - 1] = '\0';
  portEXIT_CRITICAL(&weatherMux);

  updateTime();
  if (valid) {
    snprintf(line, sizeof(line), "Time: %s | Weather: %ldC %s",
             currentTime, lroundf(temp), desc);
  } else {
    snprintf(line, sizeof(line), "Time: %s | Weather: pending", currentTime);
  }
  replyLine(line);

  snprintf(line, sizeof(line), "Heap: %luB | Up: %lus",
           (unsigned long)ESP.getFreeHeap(), millis() / 1000UL);
  replyLine(line);

  if (BATTERY_ADC_PIN >= 0) {
    float v = readBatteryVolts();
    int pct = constrain((int)lroundf((v - 3.30f) / (4.20f - 3.30f) * 100.0f), 0, 100);
    snprintf(line, sizeof(line), "Bat: %.2fV (%d%%)", v, pct);
    replyLine(line);
  }
}

void sendHelp() {
  replyLine("Move: WALK BACK LEFT RIGHT SL SR STOP");
  replyLine("Pose: UP DOWN REST INFO PUSHUPS SWING GALLOP");
  replyLine("Tune: TRIM <0-3> <deg> | SPEED <0.3-2> | AMP <10-45> | SAVE | RESETCFG");
  replyLine("Pad:  LOCKPAD | UNLOCKPAD | PADDEBUG");
  replyLine("Sys:  STATUS HELP");
}

void handleCommand(char* input) {
  // trim leading/trailing whitespace & uppercase in-place
  while (*input && isspace((unsigned char)*input)) input++;
  size_t len = strlen(input);
  while (len > 0 && isspace((unsigned char)input[len - 1])) {
    input[--len] = '\0';
  }
  for (size_t i = 0; i < len; i++) {
    input[i] = (char)toupper((unsigned char)input[i]);
  }
  if (len == 0) return;

  Serial.println(input);
  lastActivityMs = millis();

  Mode prevMode = currentMode;

  if      (strcmp(input, "REST") == 0)    { currentMode = MODE_REST;          enterRest(); }
  else if (strcmp(input, "INFO") == 0)    { currentMode = MODE_INFO;          enterInfo(); }
  else if (strcmp(input, "WALK") == 0)    {
    currentMode = MODE_WALK_FORWARD; wakeEyes();
    if (!isGaitMode(prevMode)) { syncCurrentPos(); if (runUpSequence()) startGaitTransition(GAIT_FORWARD); }
  }
  else if (strcmp(input, "BACK") == 0)    {
    currentMode = MODE_WALK_BACKWARD; wakeEyes();
    if (!isGaitMode(prevMode)) { syncCurrentPos(); if (runUpSequence()) startGaitTransition(GAIT_BACKWARD); }
  }
  else if (strcmp(input, "LEFT") == 0)    { currentMode = MODE_WALK_LEFT;     wakeEyes(); if (!isGaitMode(prevMode)) startGaitTransition(GAIT_LEFT); }
  else if (strcmp(input, "RIGHT") == 0)   { currentMode = MODE_WALK_RIGHT;    wakeEyes(); if (!isGaitMode(prevMode)) startGaitTransition(GAIT_RIGHT); }
  else if (strcmp(input, "SL") == 0)      { currentMode = MODE_SPIN_LEFT;     wakeEyes(); if (!isGaitMode(prevMode)) startGaitTransition(GAIT_SPIN_L); }
  else if (strcmp(input, "SR") == 0)      { currentMode = MODE_SPIN_RIGHT;    wakeEyes(); if (!isGaitMode(prevMode)) startGaitTransition(GAIT_SPIN_R); }
  else if (strcmp(input, "STOP") == 0)    {
    currentMode = MODE_IDLE; syncCurrentPos();
    if (isGaitMode(prevMode)) { for (int i = 0; i < NUM_SERVOS; i++) targetPos[i] = CENTER; }
    roboEyes.setMood(DEFAULT);
  }
  else if (strcmp(input, "PUSHUPS") == 0) { currentMode = MODE_IDLE;          syncCurrentPos(); runPushupsSequence(); }
  else if (strcmp(input, "SWING") == 0)   { currentMode = MODE_IDLE;          syncCurrentPos(); runSwingSequence(); }
  else if (strcmp(input, "GALLOP") == 0)  { currentMode = MODE_IDLE;          syncCurrentPos(); runGallopSequence(); }
  else if (strcmp(input, "UP") == 0)      { currentMode = MODE_IDLE;          syncCurrentPos(); runUpSequence(); }
  else if (strcmp(input, "DOWN") == 0)    { currentMode = MODE_IDLE;          syncCurrentPos(); runDownSequence(); }
  else if (strcmp(input, "STATUS") == 0)  { sendStatus(); }
  else if (strcmp(input, "HELP") == 0)    { sendHelp(); }
  else if (strcmp(input, "TRIM") == 0)    {
    char line[48];
    snprintf(line, sizeof(line), "Trim: [%d,%d,%d,%d]", servoTrim[0], servoTrim[1], servoTrim[2], servoTrim[3]);
    replyLine(line);
  }
  else if (strncmp(input, "TRIM ", 5) == 0) {
    int idx = -1, val = 0;
    if (sscanf(input + 5, "%d %d", &idx, &val) == 2 && idx >= 0 && idx < NUM_SERVOS) {
      servoTrim[idx] = (int8_t)constrain(val, -MAX_TRIM, MAX_TRIM);
      if (servosAttached) {
        lastWrittenDeg[idx] = -1;
        writeServo(idx, currentPos[idx]);
      }
      char line[32];
      snprintf(line, sizeof(line), "Trim[%d] = %d", idx, servoTrim[idx]);
      replyLine(line);
    } else {
      replyLine("Usage: TRIM <0-3> <-30..30>");
    }
  }
  else if (strcmp(input, "SPEED") == 0)   {
    char line[32];
    snprintf(line, sizeof(line), "Speed: %.2fx", gaitSpeed);
    replyLine(line);
  }
  else if (strncmp(input, "SPEED ", 6) == 0) {
    float val = 0.0f;
    if (sscanf(input + 6, "%f", &val) == 1) {
      gaitSpeed = constrain(val, MIN_SPEED, MAX_SPEED);
      char line[32];
      snprintf(line, sizeof(line), "Speed: %.2fx", gaitSpeed);
      replyLine(line);
    } else {
      replyLine("Usage: SPEED <0.3-2.0>");
    }
  }
  else if (strcmp(input, "AMP") == 0)     {
    char line[32];
    snprintf(line, sizeof(line), "Amp: %.0f deg", gaitAmplitude);
    replyLine(line);
  }
  else if (strncmp(input, "AMP ", 4) == 0) {
    float val = 0.0f;
    if (sscanf(input + 4, "%f", &val) == 1) {
      gaitAmplitude = constrain(val, MIN_AMP, MAX_AMP);
      char line[32];
      snprintf(line, sizeof(line), "Amp: %.0f deg", gaitAmplitude);
      replyLine(line);
    } else {
      replyLine("Usage: AMP <10-45>");
    }
  }
  else if (strcmp(input, "SAVE") == 0)      { saveTuning(); }
  else if (strcmp(input, "RESETCFG") == 0)  { resetTuning(); }
  else if (strcmp(input, "LOCKPAD") == 0)   { lockCurrentPad(); }
  else if (strcmp(input, "UNLOCKPAD") == 0) { unlockPad(); }
  else if (strcmp(input, "PADDEBUG") == 0)  {
    padDebug = !padDebug;
    replyLine(padDebug ? "Pad debug: ON" : "Pad debug: OFF");
  }
  else { Serial.print("Unknown: "); Serial.println(input); }
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);
#endif

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(400000);
  delay(250);
  display.begin(i2c_Address, true);
  display.setContrast(OLED_CONTRAST_ACTIVE);
  roboEyes.begin(SCREEN_WIDTH, SCREEN_HEIGHT, 100);
  roboEyes.setAutoblinker(ON, 3, 2);
  roboEyes.setIdleMode(ON, 2, 2);
  roboEyes.setCuriosity(ON);

  loadTuning();
  initGamepad();

  for (int t = 0; t < NUM_SERVOS; t++) ESP32PWM::allocateTimer(t);
  for (int i = 0; i < NUM_SERVOS; i++) {
    servos[i].setPeriodHertz(SERVO_HZ);
    servos[i].attach(SERVO_PINS[i], SERVO_MIN_US, SERVO_MAX_US);
    currentPos[i] = targetPos[i] = lastPulse[i] = CENTER;
    writeServo(i, CENTER);
    delay(100);
  }
  servosAttached = true;

  enterRest(false);
  startWiFi();
  lastActivityMs = millis();

  Serial.println("Ready!");
}

// =====================================================
// LOOP
// =====================================================
void loop() {
  pollSerial();
  if (serialCmdReady) {
    char cmd[32];
    strncpy(cmd, serialCmdBuf, sizeof(cmd));
    cmd[sizeof(cmd) - 1] = '\0';
    serialCmdReady = false;
    handleCommand(cmd);
  }

  pollGamepad();
  if (gamepadCmdReady) {
    char cmd[16];
    strncpy(cmd, gamepadCmdBuf, sizeof(cmd));
    cmd[sizeof(cmd) - 1] = '\0';
    gamepadCmdReady = false;
    handleCommand(cmd);
  }

  if (gamepadJustConnected) {
    gamepadJustConnected = false;
    roboEyes.setMood(HAPPY);
  }

  if (gamepadJustDisconnected) {
    gamepadJustDisconnected = false;
    lastDriveCmd[0] = '\0';
    gamepadDriving  = false;
    if (isGaitMode(currentMode)) {
      currentMode = MODE_IDLE;
      syncCurrentPos();
      for (int i = 0; i < NUM_SERVOS; i++) targetPos[i] = CENTER;
    }
    roboEyes.setMood(TIRED);
  }

  pollWiFi();
  if (wifiConnected) {
    portENTER_CRITICAL(&weatherMux);
    bool haveWeather = weatherValid;
    portEXIT_CRITICAL(&weatherMux);

    unsigned long interval = haveWeather ? WEATHER_INTERVAL : WEATHER_RETRY_INTERVAL;
    if (millis() - lastWeatherUpdate > interval) {
      lastWeatherUpdate = millis();
      requestWeatherUpdate();
    }
  }

  if (isGaitMode(currentMode)) {
    lastActivityMs = millis();
  } else if (currentMode == MODE_IDLE && (millis() - lastActivityMs >= IDLE_SLEEP_MS)) {
    Serial.println("Idle timeout -> REST");
    currentMode = MODE_REST;
    enterRest();
  }

  if (BATTERY_ADC_PIN >= 0 && millis() - lastBatteryCheckMs >= 10000UL) {
    lastBatteryCheckMs = millis();
    batteryVolts = readBatteryVolts();
    if (batteryVolts > 2.0f && batteryVolts < BATTERY_LOW_V && currentMode != MODE_REST) {
      Serial.printf("Low battery (%.2fV) -> REST\n", batteryVolts);
      currentMode = MODE_REST;
      enterRest();
    }
  }

  switch (currentMode) {
    case MODE_REST:          roboEyes.update(); break;
    case MODE_INFO:          updateInfo();      break;
    case MODE_WALK_FORWARD:  runGait(GAIT_FORWARD);  roboEyes.update(); break;
    case MODE_WALK_BACKWARD: runGait(GAIT_BACKWARD); roboEyes.update(); break;
    case MODE_WALK_LEFT:     runGait(GAIT_LEFT);     roboEyes.update(); break;
    case MODE_WALK_RIGHT:    runGait(GAIT_RIGHT);    roboEyes.update(); break;
    case MODE_SPIN_LEFT:     runGait(GAIT_SPIN_L);   roboEyes.update(); break;
    case MODE_SPIN_RIGHT:    runGait(GAIT_SPIN_R);   roboEyes.update(); break;
    default: updateAllServos(); roboEyes.update(); break;
  }
}
