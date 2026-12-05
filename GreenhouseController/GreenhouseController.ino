/*
  Greenhouse Controller
  ---------------------
  Runs on an ESP32-WROOM-32 DevKit. It reads temperature, humidity, soil
  moisture, and optional light and water-level sensors, then turns equipment
  on and off to keep the greenhouse in range.

  Edit config.h before you upload this program. The README explains wiring,
  setup, and how to use the phone dashboard and alerts.

  You do not need to change this file for a normal installation.
*/

#include "config.h"
#include "dashboard.h"

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <time.h>
#include <esp_task_wdt.h>

#if TEMP_SENSOR_TYPE == TEMP_SHT31
#include <Adafruit_SHT31.h>
Adafruit_SHT31 sht31 = Adafruit_SHT31();
#elif TEMP_SENSOR_TYPE == TEMP_BME280
#include <Adafruit_BME280.h>
Adafruit_BME280 bme;
#else
#error "Set TEMP_SENSOR_TYPE to TEMP_SHT31 or TEMP_BME280 in config.h"
#endif

WebServer server(80);
Preferences prefs;

enum Mode : uint8_t { MODE_AUTO = 0, MODE_ON = 1, MODE_OFF = 2 };
enum VentPos : uint8_t { VENT_CLOSED = 0, VENT_OPENING = 1, VENT_OPEN = 2, VENT_CLOSING = 3 };
enum AlertId : uint8_t {
  ALERT_HOT = 0,
  ALERT_COLD,
  ALERT_DRY,
  ALERT_HUMID,
  ALERT_SENSOR,
  ALERT_WATER,
  ALERT_COUNT
};

struct Settings {
  float heatOnF;
  float heatOffF;
  float fanOnF;
  float fanOffF;
  float ventOpenF;
  float ventCloseF;
  float soilOn;
  float soilOff;
  uint16_t lightOnMin;
  uint16_t lightOffMin;
};

struct Outputs {
  bool fan;
  bool heater;
  bool pump;
  bool lights;
};

Settings settings;
Outputs outputs = {false, false, false, false};
Mode modes[5] = {MODE_AUTO, MODE_AUTO, MODE_AUTO, MODE_AUTO, MODE_AUTO};
unsigned long modeUntilMs[5] = {0, 0, 0, 0, 0};

bool wifiReady = false;
bool ntpReady = false;
bool sensorOk = false;
bool tempEverOk = false;
uint8_t sensorFailStreak = 0;

float tempF = NAN;
float humidity = NAN;
float soil1Pct = NAN;
float soil2Pct = NAN;
int soil1Raw = -1;
int soil2Raw = -1;
float lux = NAN;
bool lightSensorOk = false;
bool waterOk = true;

VentPos ventPos = VENT_CLOSED;
unsigned long ventMoveStartMs = 0;
bool ventOpenRelay = false;
bool ventCloseRelay = false;

unsigned long heaterOnStartMs = 0;
unsigned long heaterLockoutUntilMs = 0;
unsigned long pumpOnStartMs = 0;
unsigned long pumpCooldownUntilMs = 0;
unsigned long lastAlertMs[ALERT_COUNT] = {0, 0, 0, 0, 0, 0};

unsigned long lastControlMs = 0;
unsigned long lastStatusPrintMs = 0;
unsigned long lastWifiAttemptMs = 0;

static const char *DEVICE_NAMES[5] = {"fan", "heater", "pump", "lights", "vent"};

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
void feedWatchdog() { esp_task_wdt_reset(); }

int minutesNow() {
  time_t now = time(nullptr);
  struct tm local;
  if (now < 1600000000 || !localtime_r(&now, &local)) return -1;
  return local.tm_hour * 60 + local.tm_min;
}

String timeNowString() {
  time_t now = time(nullptr);
  struct tm local;
  if (now < 1600000000 || !localtime_r(&now, &local)) return String("--:--");
  char buf[20];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d",
           local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
           local.tm_hour, local.tm_min);
  return String(buf);
}

bool lightsShouldBeOn() {
  int nowMin = minutesNow();
  if (nowMin < 0) return false;  // clock not set: leave lights off
  uint16_t onM = settings.lightOnMin;
  uint16_t offM = settings.lightOffMin;
  if (onM == offM) return false;
  if (onM < offM) return nowMin >= onM && nowMin < offM;
  return nowMin >= onM || nowMin < offM;  // schedule crosses midnight
}

float mapMoisture(int raw, int dryRaw, int wetRaw) {
  if (dryRaw == wetRaw) return NAN;
  float pct = 100.0f * (float)(dryRaw - raw) / (float)(dryRaw - wetRaw);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

bool soilLooksBroken(int raw) {
  return raw <= 50 || raw >= 4090;
}

bool authenticateRequest() {
  if (strlen(DASHBOARD_PASSWORD) == 0) return true;
  if (server.authenticate("greenhouse", DASHBOARD_PASSWORD)) return true;
  server.requestAuthentication();
  return false;
}

// -----------------------------------------------------------------------------
// Relays and vent
// -----------------------------------------------------------------------------
void writeRelay(int pin, bool activeLow, bool on) {
  digitalWrite(pin, (on ^ activeLow) ? HIGH : LOW);
}

void applyMainsRelay(int pin, bool on) {
  writeRelay(pin, MAINS_RELAY_ACTIVE_LOW, on);
}

void applyLvRelay(int pin, bool on) {
  writeRelay(pin, LV_RELAY_ACTIVE_LOW, on);
}

void writeAllRelays() {
  applyMainsRelay(PIN_RELAY_FAN, outputs.fan);
  applyMainsRelay(PIN_RELAY_HEATER, outputs.heater);
  applyMainsRelay(PIN_RELAY_LIGHTS, outputs.lights);
  applyLvRelay(PIN_RELAY_PUMP, outputs.pump);
  applyLvRelay(PIN_RELAY_VENT_OPEN, ventOpenRelay);
  applyLvRelay(PIN_RELAY_VENT_CLOSE, ventCloseRelay);
}

void allOff() {
  outputs.fan = false;
  outputs.heater = false;
  outputs.pump = false;
  outputs.lights = false;
  ventOpenRelay = false;
  ventCloseRelay = false;
  writeAllRelays();
}

void setServoPulse(int microseconds) {
  const int freq = SERVO_FREQUENCY;
  const int bits = 16;
  uint32_t duty = (uint32_t)((uint64_t)microseconds * ((1UL << bits) - 1) * freq / 1000000UL);
  ledcWrite(PIN_VENT_SERVO, duty);
}

void commandVent(bool open) {
  if (VENT_USE_SERVO) {
    setServoPulse(open ? SERVO_OPEN_US : SERVO_CLOSED_US);
    ventPos = open ? VENT_OPEN : VENT_CLOSED;
    ventOpenRelay = false;
    ventCloseRelay = false;
    return;
  }
  if (open) {
    if (ventPos == VENT_OPEN || ventPos == VENT_OPENING) return;
    ventCloseRelay = false;
    ventOpenRelay = true;
    ventPos = VENT_OPENING;
  } else {
    if (ventPos == VENT_CLOSED || ventPos == VENT_CLOSING) return;
    ventOpenRelay = false;
    ventCloseRelay = true;
    ventPos = VENT_CLOSING;
  }
  ventMoveStartMs = millis();
  writeAllRelays();
}

void serviceVent() {
  if (VENT_USE_SERVO) return;
  if (ventPos != VENT_OPENING && ventPos != VENT_CLOSING) return;
  if (millis() - ventMoveStartMs < (unsigned long)VENT_MOVE_MILLISECONDS) return;
  ventOpenRelay = false;
  ventCloseRelay = false;
  ventPos = (ventPos == VENT_OPENING) ? VENT_OPEN : VENT_CLOSED;
  writeAllRelays();
}

bool effectiveOn(int deviceIndex, bool autoValue) {
  if (millis() > 0 && modeUntilMs[deviceIndex] != 0 && (long)(millis() - modeUntilMs[deviceIndex]) >= 0) {
    modes[deviceIndex] = MODE_AUTO;
    modeUntilMs[deviceIndex] = 0;
  }
  if (modes[deviceIndex] == MODE_ON) return true;
  if (modes[deviceIndex] == MODE_OFF) return false;
  return autoValue;
}

const char *modeName(Mode m) {
  if (m == MODE_ON) return "on";
  if (m == MODE_OFF) return "off";
  return "auto";
}

const char *ventName(VentPos p) {
  if (p == VENT_OPENING) return "opening";
  if (p == VENT_OPEN) return "open";
  if (p == VENT_CLOSING) return "closing";
  return "closed";
}

// -----------------------------------------------------------------------------
// Settings storage
// -----------------------------------------------------------------------------
void loadDefaultSettings() {
  settings.heatOnF = HEAT_ON_F;
  settings.heatOffF = HEAT_OFF_F;
  settings.fanOnF = FAN_ON_F;
  settings.fanOffF = FAN_OFF_F;
  settings.ventOpenF = VENT_OPEN_F;
  settings.ventCloseF = VENT_CLOSE_F;
  settings.soilOn = SOIL_WATER_BELOW;
  settings.soilOff = SOIL_STOP_ABOVE;
  settings.lightOnMin = (uint16_t)(LIGHT_ON_HOUR * 60 + LIGHT_ON_MINUTE);
  settings.lightOffMin = (uint16_t)(LIGHT_OFF_HOUR * 60 + LIGHT_OFF_MINUTE);
}

void saveSettings() {
  prefs.putFloat("heatOnF", settings.heatOnF);
  prefs.putFloat("heatOffF", settings.heatOffF);
  prefs.putFloat("fanOnF", settings.fanOnF);
  prefs.putFloat("fanOffF", settings.fanOffF);
  prefs.putFloat("ventOpenF", settings.ventOpenF);
  prefs.putFloat("ventCloseF", settings.ventCloseF);
  prefs.putFloat("soilOn", settings.soilOn);
  prefs.putFloat("soilOff", settings.soilOff);
  prefs.putUShort("lightOnMin", settings.lightOnMin);
  prefs.putUShort("lightOffMin", settings.lightOffMin);
  prefs.putBool("saved", true);
}

void loadSettings() {
  loadDefaultSettings();
  if (!prefs.getBool("saved", false)) return;
  settings.heatOnF = prefs.getFloat("heatOnF", settings.heatOnF);
  settings.heatOffF = prefs.getFloat("heatOffF", settings.heatOffF);
  settings.fanOnF = prefs.getFloat("fanOnF", settings.fanOnF);
  settings.fanOffF = prefs.getFloat("fanOffF", settings.fanOffF);
  settings.ventOpenF = prefs.getFloat("ventOpenF", settings.ventOpenF);
  settings.ventCloseF = prefs.getFloat("ventCloseF", settings.ventCloseF);
  settings.soilOn = prefs.getFloat("soilOn", settings.soilOn);
  settings.soilOff = prefs.getFloat("soilOff", settings.soilOff);
  settings.lightOnMin = prefs.getUShort("lightOnMin", settings.lightOnMin);
  settings.lightOffMin = prefs.getUShort("lightOffMin", settings.lightOffMin);
}

bool sanitizeSettings(Settings &s, String &error) {
  if (s.heatOnF >= s.heatOffF) { error = "Heater-on temperature must be lower than heater-off."; return false; }
  if (s.fanOffF >= s.fanOnF) { error = "Fan-off temperature must be lower than fan-on."; return false; }
  if (s.ventCloseF >= s.ventOpenF) { error = "Vent-close temperature must be lower than vent-open."; return false; }
  if (s.soilOn >= s.soilOff) { error = "The 'water below' number must be lower than 'stop watering at'."; return false; }
  if (s.heatOnF < 20 || s.fanOnF > 120) { error = "Temperature setpoints are out of range."; return false; }
  if (s.soilOn < 0 || s.soilOff > 100) { error = "Soil setpoints must be between 0 and 100."; return false; }
  if (s.lightOnMin > 1439 || s.lightOffMin > 1439) { error = "Light times are invalid."; return false; }
  return true;
}

// -----------------------------------------------------------------------------
// Sensors
// -----------------------------------------------------------------------------
bool beginTempSensor() {
#if TEMP_SENSOR_TYPE == TEMP_SHT31
  if (!sht31.begin(0x44) && !sht31.begin(0x45)) return false;
  return true;
#else
  if (bme.begin(0x76) || bme.begin(0x77)) return true;
  return false;
#endif
}

bool readTempHumidity() {
  float tC = NAN, h = NAN;
#if TEMP_SENSOR_TYPE == TEMP_SHT31
  tC = sht31.readTemperature();
  h = sht31.readHumidity();
#else
  tC = bme.readTemperature();
  h = bme.readHumidity();
#endif
  if (isnan(tC) || isnan(h) || tC < -30 || tC > 80 || h < 0 || h > 100) return false;
  tempF = tC * 9.0f / 5.0f + 32.0f;
  humidity = h;
  return true;
}

bool beginLightSensor() {
  Wire.beginTransmission(0x23);
  Wire.write(0x10);  // continuous high-resolution mode
  if (Wire.endTransmission() == 0) return true;
  Wire.beginTransmission(0x5C);
  Wire.write(0x10);
  return Wire.endTransmission() == 0;
}

uint8_t lightAddr = 0x23;

bool readLightSensor(float *outLux) {
  if (Wire.requestFrom((int)lightAddr, 2) != 2) {
    if (lightAddr == 0x23) lightAddr = 0x5C;
    else lightAddr = 0x23;
    if (Wire.requestFrom((int)lightAddr, 2) != 2) return false;
  }
  uint16_t raw = ((uint16_t)Wire.read() << 8) | Wire.read();
  *outLux = raw / 1.2f;
  return true;
}

void readSoils() {
  soil1Raw = -1;
  soil2Raw = -1;
  soil1Pct = NAN;
  soil2Pct = NAN;
  if (ENABLE_SOIL_SENSOR_1) {
    soil1Raw = analogRead(PIN_SOIL_1);
    if (!soilLooksBroken(soil1Raw)) soil1Pct = mapMoisture(soil1Raw, SOIL_1_DRY_RAW, SOIL_1_WET_RAW);
  }
  if (ENABLE_SOIL_SENSOR_2) {
    soil2Raw = analogRead(PIN_SOIL_2);
    if (!soilLooksBroken(soil2Raw)) soil2Pct = mapMoisture(soil2Raw, SOIL_2_DRY_RAW, SOIL_2_WET_RAW);
  }
}

void readFloatSwitch() {
  if (!ENABLE_FLOAT_SWITCH) {
    waterOk = true;
    return;
  }
  int level = digitalRead(PIN_FLOAT_SWITCH);
  bool low = (level == LOW);
  waterOk = FLOAT_LOW_MEANS_EMPTY ? !low : low;
}

void readAllSensors() {
  bool ok = readTempHumidity();
  if (ok) {
    sensorFailStreak = 0;
    sensorOk = true;
    tempEverOk = true;
  } else {
    if (sensorFailStreak < 250) sensorFailStreak++;
    if (sensorFailStreak >= SENSOR_FAIL_STREAK) {
      sensorOk = false;
      tempF = NAN;
      humidity = NAN;
    }
  }
  readSoils();
  if (ENABLE_LIGHT_SENSOR && lightSensorOk) {
    float value = NAN;
    if (readLightSensor(&value)) lux = value;
  }
  readFloatSwitch();
}

// -----------------------------------------------------------------------------
// Alerts
// -----------------------------------------------------------------------------
void sendAlert(AlertId id, const char *title, const String &body) {
  if (strlen(NTFY_TOPIC) == 0) return;
  if (!wifiReady) return;
  unsigned long now = millis();
  if (lastAlertMs[id] != 0 && (now - lastAlertMs[id]) < (unsigned long)ALERT_COOLDOWN_SECONDS * 1000UL) return;
  lastAlertMs[id] = now;

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  String url = String(NTFY_SERVER) + "/" + NTFY_TOPIC;
  if (!http.begin(client, url)) {
    Serial.println("Alert: could not start HTTP");
    return;
  }
  http.addHeader("Content-Type", "text/plain; charset=utf-8");
  http.addHeader("Title", title);
  http.addHeader("Priority", (id == ALERT_SENSOR || id == ALERT_HOT) ? "high" : "default");
  http.addHeader("Tags", "warning");
  int code = http.POST(body);
  http.end();
  Serial.printf("Alert '%s' posted, HTTP %d\n", title, code);
}

void checkAlerts() {
  if (!sensorOk) {
    sendAlert(ALERT_SENSOR, "Greenhouse sensor failed",
              "The temperature sensor is not responding. The heater and watering pump have been turned off.");
    return;
  }
  if (tempF >= ALERT_TOO_HOT_F) {
    sendAlert(ALERT_HOT, "Greenhouse is too hot",
              "Temperature is " + String(tempF, 1) + " F.");
  }
  if (tempF <= ALERT_TOO_COLD_F) {
    sendAlert(ALERT_COLD, "Greenhouse is too cold",
              "Temperature is " + String(tempF, 1) + " F.");
  }
  if (humidity >= ALERT_HIGH_HUMIDITY) {
    sendAlert(ALERT_HUMID, "Greenhouse humidity is high",
              "Humidity is " + String(humidity, 0) + "%.");
  }
  bool dry = false;
  if (!isnan(soil1Pct) && soil1Pct <= ALERT_TOO_DRY_PCT) dry = true;
  if (!isnan(soil2Pct) && soil2Pct <= ALERT_TOO_DRY_PCT) dry = true;
  if (dry) {
    sendAlert(ALERT_DRY, "Greenhouse soil is very dry",
              "Soil moisture is low. Check the pump, reservoir, and sensors.");
  }
  if (ENABLE_FLOAT_SWITCH && !waterOk) {
    sendAlert(ALERT_WATER, "Greenhouse water is low",
              "The reservoir float switch says the water is low. The pump will stay off until it is refilled.");
  }
}

// -----------------------------------------------------------------------------
// Control logic
// -----------------------------------------------------------------------------
float driestSoil() {
  if (!isnan(soil1Pct) && !isnan(soil2Pct)) return min(soil1Pct, soil2Pct);
  if (!isnan(soil1Pct)) return soil1Pct;
  if (!isnan(soil2Pct)) return soil2Pct;
  return NAN;
}

float averageSoil() {
  if (!isnan(soil1Pct) && !isnan(soil2Pct)) return (soil1Pct + soil2Pct) / 2.0f;
  return driestSoil();
}

float soilForWatering() { return WATER_ON_DRIEST ? driestSoil() : averageSoil(); }

void startPumpCycle() {
  if (ENABLE_FLOAT_SWITCH && !waterOk) return;
  if (!sensorOk) return;
  outputs.pump = true;
  pumpOnStartMs = millis();
}

void controlLoop() {
  serviceVent();

  bool wantFan = false;
  bool wantHeater = false;
  bool wantPump = outputs.pump;
  bool wantLights = lightsShouldBeOn();
  bool wantVentOpen = (ventPos == VENT_OPEN || ventPos == VENT_OPENING);

  if (!sensorOk) {
    wantHeater = false;
    wantPump = false;
    wantFan = false;
    wantVentOpen = false;
  } else {
    if (tempF <= settings.heatOnF) wantHeater = true;
    else if (tempF >= settings.heatOffF) wantHeater = false;
    else wantHeater = outputs.heater;

    if (tempF >= settings.fanOnF) wantFan = true;
    else if (tempF <= settings.fanOffF) wantFan = false;
    else wantFan = outputs.fan;

    if (humidity >= HUMIDITY_FAN_ON && tempF >= FAN_HUMIDITY_MIN_F) wantFan = true;
    if (humidity <= HUMIDITY_FAN_OFF && tempF < settings.fanOnF && wantFan == outputs.fan && tempF <= settings.fanOffF) {
      // leave fan decision to temperature hysteresis already applied
    }

    if (tempF >= settings.ventOpenF) wantVentOpen = true;
    else if (tempF <= settings.ventCloseF) wantVentOpen = false;

    // Heater and fan should not run at the same time.
    if (wantHeater) wantFan = false;
  }

  // Heater max-on-time fail-safe
  if (heaterLockoutUntilMs != 0 && (long)(millis() - heaterLockoutUntilMs) < 0) {
    wantHeater = false;
  } else {
    heaterLockoutUntilMs = 0;
  }

  // Apply manual overrides (except heater lockout always wins for heater on)
  bool fan = effectiveOn(0, wantFan);
  bool heater = effectiveOn(1, wantHeater);
  if (heaterLockoutUntilMs != 0 && (long)(millis() - heaterLockoutUntilMs) < 0) heater = false;
  if (heater && fan) fan = false;

  if (heater) {
    if (heaterOnStartMs == 0) heaterOnStartMs = millis();
    if (millis() - heaterOnStartMs >= (unsigned long)HEATER_MAX_ON_SECONDS * 1000UL) {
      heater = false;
      heaterOnStartMs = 0;
      heaterLockoutUntilMs = millis() + (unsigned long)HEATER_REST_SECONDS * 1000UL;
      Serial.println("Heater max on-time reached; starting mandatory rest.");
    }
  } else {
    heaterOnStartMs = 0;
  }

  // Pump automatic start / stop
  if (sensorOk && modes[2] == MODE_AUTO) {
    float soil = soilForWatering();
    bool coolingDown = pumpCooldownUntilMs != 0 && (long)(millis() - pumpCooldownUntilMs) < 0;
    if (!coolingDown) pumpCooldownUntilMs = 0;

    if (outputs.pump) {
      bool longEnough = millis() - pumpOnStartMs >= (unsigned long)PUMP_MAX_ON_SECONDS * 1000UL;
      bool wetEnough = !isnan(soil) && soil >= settings.soilOff;
      bool empty = ENABLE_FLOAT_SWITCH && !waterOk;
      if (longEnough || wetEnough || empty) {
        wantPump = false;
        pumpCooldownUntilMs = millis() + (unsigned long)PUMP_COOLDOWN_SECONDS * 1000UL;
      } else {
        wantPump = true;
      }
    } else if (!coolingDown && !isnan(soil) && soil <= settings.soilOn && !(ENABLE_FLOAT_SWITCH && !waterOk)) {
      wantPump = true;
      pumpOnStartMs = millis();
    } else {
      wantPump = false;
    }
  }
  bool pump = effectiveOn(2, wantPump);
  if (ENABLE_FLOAT_SWITCH && !waterOk) pump = false;
  if (!sensorOk && modes[2] != MODE_ON) pump = false;
  if (pump && !outputs.pump) pumpOnStartMs = millis();
  if (pump && modes[2] != MODE_AUTO) {
    if (millis() - pumpOnStartMs >= (unsigned long)PUMP_MAX_ON_SECONDS * 1000UL) {
      pump = false;
      modes[2] = MODE_AUTO;
      modeUntilMs[2] = 0;
      pumpCooldownUntilMs = millis() + (unsigned long)PUMP_COOLDOWN_SECONDS * 1000UL;
    }
  }

  bool lights = effectiveOn(3, wantLights);

  // Vent override: mode on = open, mode off = close
  bool ventOpenCmd = wantVentOpen;
  if (modes[4] == MODE_ON) ventOpenCmd = true;
  if (modes[4] == MODE_OFF) ventOpenCmd = false;
  if (millis() > 0 && modeUntilMs[4] != 0 && (long)(millis() - modeUntilMs[4]) >= 0) {
    modes[4] = MODE_AUTO;
    modeUntilMs[4] = 0;
  }

  outputs.fan = fan;
  outputs.heater = heater;
  outputs.pump = pump;
  outputs.lights = lights;
  if (ventOpenCmd) commandVent(true);
  else commandVent(false);
  writeAllRelays();
}

// -----------------------------------------------------------------------------
// Web interface
// -----------------------------------------------------------------------------
String jsonNumberOrNull(float value, int decimals, bool ok) {
  if (!ok || isnan(value)) return "null";
  return String(value, decimals);
}

String jsonIntOrNull(int value, bool ok) {
  if (!ok) return "null";
  return String(value);
}

String jsonStatus() {
  bool heaterLock = heaterLockoutUntilMs != 0 && (long)(millis() - heaterLockoutUntilMs) < 0;
  bool pumpCool = pumpCooldownUntilMs != 0 && (long)(millis() - pumpCooldownUntilMs) < 0;
  String ip = WiFi.isConnected() ? WiFi.localIP().toString() : "";
  String out;
  out.reserve(900);
  out += "{";
  out += "\"tempF\":" + jsonNumberOrNull(tempF, 1, sensorOk) + ",";
  out += "\"humidity\":" + jsonNumberOrNull(humidity, 1, sensorOk) + ",";
  out += "\"soil1\":" + jsonNumberOrNull(soil1Pct, 0, !isnan(soil1Pct)) + ",";
  out += "\"soil2\":" + jsonNumberOrNull(soil2Pct, 0, !isnan(soil2Pct)) + ",";
  out += "\"soil1Raw\":" + jsonIntOrNull(soil1Raw, soil1Raw >= 0) + ",";
  out += "\"soil2Raw\":" + jsonIntOrNull(soil2Raw, soil2Raw >= 0) + ",";
  out += "\"lux\":" + jsonNumberOrNull(lux, 0, ENABLE_LIGHT_SENSOR && lightSensorOk && !isnan(lux)) + ",";
  out += "\"floatEnabled\":"; out += ENABLE_FLOAT_SWITCH ? "true" : "false"; out += ",";
  out += "\"waterOk\":"; out += waterOk ? "true" : "false"; out += ",";
  out += "\"sensorOk\":"; out += sensorOk ? "true" : "false"; out += ",";
  out += "\"wifi\":"; out += (wifiReady && WiFi.status() == WL_CONNECTED) ? "true" : "false"; out += ",";
  out += "\"ntp\":"; out += ntpReady ? "true" : "false"; out += ",";
  out += "\"ip\":\"" + ip + "\",";
  out += "\"time\":\"" + timeNowString() + "\",";
  out += "\"heaterLockout\":"; out += heaterLock ? "true" : "false"; out += ",";
  out += "\"pumpCooldown\":"; out += pumpCool ? "true" : "false"; out += ",";
  out += "\"devices\":{";
  out += "\"fan\":{\"state\":"; out += outputs.fan ? "true" : "false"; out += ",\"mode\":\""; out += modeName(modes[0]); out += "\"},";
  out += "\"heater\":{\"state\":"; out += outputs.heater ? "true" : "false"; out += ",\"mode\":\""; out += modeName(modes[1]); out += "\"},";
  out += "\"pump\":{\"state\":"; out += outputs.pump ? "true" : "false"; out += ",\"mode\":\""; out += modeName(modes[2]); out += "\"},";
  out += "\"lights\":{\"state\":"; out += outputs.lights ? "true" : "false"; out += ",\"mode\":\""; out += modeName(modes[3]); out += "\"},";
  out += "\"vent\":{\"state\":\""; out += ventName(ventPos); out += "\",\"mode\":\""; out += modeName(modes[4]); out += "\"}},";
  out += "\"settings\":{";
  out += "\"heatOnF\":" + String(settings.heatOnF, 1) + ",";
  out += "\"heatOffF\":" + String(settings.heatOffF, 1) + ",";
  out += "\"fanOnF\":" + String(settings.fanOnF, 1) + ",";
  out += "\"fanOffF\":" + String(settings.fanOffF, 1) + ",";
  out += "\"ventOpenF\":" + String(settings.ventOpenF, 1) + ",";
  out += "\"ventCloseF\":" + String(settings.ventCloseF, 1) + ",";
  out += "\"soilOn\":" + String(settings.soilOn, 1) + ",";
  out += "\"soilOff\":" + String(settings.soilOff, 1) + ",";
  out += "\"lightOnMin\":" + String(settings.lightOnMin) + ",";
  out += "\"lightOffMin\":" + String(settings.lightOffMin);
  out += "}}";
  return out;
}

String jsonStringField(const String &body, const char *key) {
  String pat = String("\"") + key + "\":";
  int i = body.indexOf(pat);
  if (i < 0) return "";
  i += pat.length();
  while (i < (int)body.length() && (body[i] == ' ' || body[i] == '\t')) i++;
  if (i < (int)body.length() && body[i] == '"') {
    int j = body.indexOf('"', i + 1);
    if (j < 0) return "";
    return body.substring(i + 1, j);
  }
  int j = i;
  while (j < (int)body.length() && String("-+0123456789.eE").indexOf(body[j]) >= 0) j++;
  return body.substring(i, j);
}

bool jsonHasField(const String &body, const char *key) {
  String pat = String("\"") + key + "\":";
  return body.indexOf(pat) >= 0;
}

int deviceIndexFromName(const String &id) {
  for (int i = 0; i < 5; i++) if (id == DEVICE_NAMES[i]) return i;
  return -1;
}

void handleRoot() {
  if (!authenticateRequest()) return;
  server.send_P(200, "text/html", DASHBOARD_HTML);
}

void handleStatus() {
  if (!authenticateRequest()) return;
  server.send(200, "application/json", jsonStatus());
}

void handleMode() {
  if (!authenticateRequest()) return;
  String body = server.arg("plain");
  int idx = deviceIndexFromName(jsonStringField(body, "id"));
  String mode = jsonStringField(body, "mode");
  if (idx < 0 || (mode != "auto" && mode != "on" && mode != "off")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Unknown device or mode\"}");
    return;
  }
  modes[idx] = (mode == "on") ? MODE_ON : (mode == "off") ? MODE_OFF : MODE_AUTO;
  modeUntilMs[idx] = (modes[idx] == MODE_AUTO) ? 0 : (millis() + (unsigned long)MANUAL_OVERRIDE_SECONDS * 1000UL);
  if (idx == 2 && modes[idx] == MODE_ON) pumpOnStartMs = millis();
  controlLoop();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleAction() {
  if (!authenticateRequest()) return;
  String action = jsonStringField(server.arg("plain"), "action");
  if (action == "water_now") {
    if (ENABLE_FLOAT_SWITCH && !waterOk) {
      server.send(200, "application/json", "{\"ok\":false,\"error\":\"Reservoir is low\"}");
      return;
    }
    startPumpCycle();
    modes[2] = MODE_ON;
    modeUntilMs[2] = millis() + (unsigned long)PUMP_MAX_ON_SECONDS * 1000UL;
  } else if (action == "open_vent") {
    modes[4] = MODE_ON;
    modeUntilMs[4] = millis() + (unsigned long)MANUAL_OVERRIDE_SECONDS * 1000UL;
    commandVent(true);
  } else if (action == "close_vent") {
    modes[4] = MODE_OFF;
    modeUntilMs[4] = millis() + (unsigned long)MANUAL_OVERRIDE_SECONDS * 1000UL;
    commandVent(false);
  } else {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Unknown action\"}");
    return;
  }
  writeAllRelays();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleSettings() {
  if (!authenticateRequest()) return;
  String body = server.arg("plain");
  Settings next = settings;
  if (jsonHasField(body, "heatOnF")) next.heatOnF = jsonStringField(body, "heatOnF").toFloat();
  if (jsonHasField(body, "heatOffF")) next.heatOffF = jsonStringField(body, "heatOffF").toFloat();
  if (jsonHasField(body, "fanOnF")) next.fanOnF = jsonStringField(body, "fanOnF").toFloat();
  if (jsonHasField(body, "fanOffF")) next.fanOffF = jsonStringField(body, "fanOffF").toFloat();
  if (jsonHasField(body, "ventOpenF")) next.ventOpenF = jsonStringField(body, "ventOpenF").toFloat();
  if (jsonHasField(body, "ventCloseF")) next.ventCloseF = jsonStringField(body, "ventCloseF").toFloat();
  if (jsonHasField(body, "soilOn")) next.soilOn = jsonStringField(body, "soilOn").toFloat();
  if (jsonHasField(body, "soilOff")) next.soilOff = jsonStringField(body, "soilOff").toFloat();
  if (jsonHasField(body, "lightOnMin")) next.lightOnMin = (uint16_t)jsonStringField(body, "lightOnMin").toInt();
  if (jsonHasField(body, "lightOffMin")) next.lightOffMin = (uint16_t)jsonStringField(body, "lightOffMin").toInt();
  String error;
  if (!sanitizeSettings(next, error)) {
    String out = String("{\"ok\":false,\"error\":\"") + error + "\"}";
    server.send(400, "application/json", out);
    return;
  }
  settings = next;
  saveSettings();
  server.send(200, "application/json", "{\"ok\":true}");
}

void setupWeb() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/action", HTTP_POST, handleAction);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.begin();
}

// -----------------------------------------------------------------------------
// Wi-Fi, time, watchdog
// -----------------------------------------------------------------------------
void setupWatchdog() {
  esp_task_wdt_config_t cfg = {
      .timeout_ms = (uint32_t)WATCHDOG_TIMEOUT_SECONDS * 1000U,
      .idle_core_mask = 0,
      .trigger_panic = true};
  esp_err_t err = esp_task_wdt_init(&cfg);
  if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_reconfigure(&cfg);
  if (err != ESP_OK) Serial.printf("Watchdog setup error: %d\n", (int)err);
  esp_task_wdt_add(NULL);
}

bool connectWifi(unsigned long timeoutMs) {
  if (WiFi.status() == WL_CONNECTED) {
    wifiReady = true;
    return true;
  }
  Serial.printf("Connecting to Wi-Fi '%s'...\n", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(250);
    Serial.print('.');
    feedWatchdog();
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    wifiReady = true;
    Serial.print("Wi-Fi connected. Address: ");
    Serial.println(WiFi.localIP());
    if (MDNS.begin(MDNS_NAME)) {
      Serial.printf("Dashboard: http://%s.local\n", MDNS_NAME);
    }
    return true;
  }
  wifiReady = false;
  Serial.println("Wi-Fi did not connect. Climate control still runs with saved settings.");
  return false;
}

void setupTime() {
  if (!wifiReady) return;
  configTzTime(POSIX_TIMEZONE, "pool.ntp.org", "time.nist.gov");
  for (int i = 0; i < 20; i++) {
    feedWatchdog();
    if (time(nullptr) > 1600000000) {
      ntpReady = true;
      Serial.print("Clock set: ");
      Serial.println(timeNowString());
      return;
    }
    delay(250);
  }
  ntpReady = false;
  Serial.println("Clock not set yet. Grow lights stay off until time is available.");
}

// -----------------------------------------------------------------------------
// Setup and loop
// -----------------------------------------------------------------------------
void setupPins() {
  pinMode(PIN_RELAY_FAN, OUTPUT);
  pinMode(PIN_RELAY_HEATER, OUTPUT);
  pinMode(PIN_RELAY_PUMP, OUTPUT);
  pinMode(PIN_RELAY_LIGHTS, OUTPUT);
  pinMode(PIN_RELAY_VENT_OPEN, OUTPUT);
  pinMode(PIN_RELAY_VENT_CLOSE, OUTPUT);
  allOff();

  pinMode(PIN_SOIL_1, INPUT);
  pinMode(PIN_SOIL_2, INPUT);
  pinMode(PIN_FLOAT_SWITCH, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_SOIL_1, ADC_11db);
  analogSetPinAttenuation(PIN_SOIL_2, ADC_11db);

  if (VENT_USE_SERVO) {
    ledcAttach(PIN_VENT_SERVO, SERVO_FREQUENCY, 16);
    setServoPulse(SERVO_CLOSED_US);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("Greenhouse controller starting");

  setupPins();
  setupWatchdog();

  prefs.begin("gh", false);
  loadSettings();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  bool tempFound = beginTempSensor();
  Serial.println(tempFound ? "Temperature sensor found." : "Temperature sensor NOT found.");
  if (!tempFound) {
    sensorOk = false;
    sensorFailStreak = SENSOR_FAIL_STREAK;
  }

  if (ENABLE_LIGHT_SENSOR) {
    lightSensorOk = beginLightSensor();
    Serial.println(lightSensorOk ? "Light sensor found." : "Light sensor not found (optional).");
  }

  connectWifi(20000);
  setupTime();
  setupWeb();

  readAllSensors();
  controlLoop();
  Serial.println("Controller is running.");
}

void loop() {
  feedWatchdog();
  server.handleClient();

  if (WiFi.status() != WL_CONNECTED) {
    wifiReady = false;
    if (millis() - lastWifiAttemptMs > 15000) {
      lastWifiAttemptMs = millis();
      connectWifi(8000);
      if (wifiReady && !ntpReady) setupTime();
    }
  } else if (!wifiReady) {
    wifiReady = true;
  }

  if (wifiReady && !ntpReady && millis() % 60000 < 50) setupTime();

  if (millis() - lastControlMs >= 2000) {
    lastControlMs = millis();
    readAllSensors();
    controlLoop();
    checkAlerts();
  }

  if (millis() - lastStatusPrintMs >= 15000) {
    lastStatusPrintMs = millis();
    Serial.printf("T=%s F  RH=%s  soil1=%s  soil2=%s  fan=%d heat=%d pump=%d lights=%d vent=%s  %s\n",
                  isnan(tempF) ? "n/a" : String(tempF, 1).c_str(),
                  isnan(humidity) ? "n/a" : String(humidity, 0).c_str(),
                  isnan(soil1Pct) ? "n/a" : String(soil1Pct, 0).c_str(),
                  isnan(soil2Pct) ? "n/a" : String(soil2Pct, 0).c_str(),
                  outputs.fan, outputs.heater, outputs.pump, outputs.lights,
                  ventName(ventPos),
                  timeNowString().c_str());
  }
}
