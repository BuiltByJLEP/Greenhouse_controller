#pragma once

// =============================================================================
// Greenhouse Controller — USER SETTINGS
// =============================================================================
// Edit this file before you upload the program.
// You only need to change the Wi-Fi name, Wi-Fi password, and (if you want
// phone alerts) the ntfy topic name. Everything else has safe starting values
// you can also change later from your phone.
// =============================================================================

// -----------------------------------------------------------------------------
// 1) Wi-Fi  (required)
//    The ESP32 only works with 2.4 GHz networks, not 5 GHz.
// -----------------------------------------------------------------------------
#define WIFI_SSID     "YOUR_WIFI_NAME"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// Optional simple password for the phone dashboard. Leave empty for no login.
// Use this if you do not want anyone else on your Wi-Fi to change settings.
#define DASHBOARD_PASSWORD ""

// Name used on your network. After it connects, open http://greenhouse.local
#define MDNS_NAME "greenhouse"

// Time zone: Eastern Time (Fremont, OH), with automatic daylight saving.
#define POSIX_TIMEZONE "EST5EDT,M3.2.0,M11.1.0"

// -----------------------------------------------------------------------------
// 2) Phone alerts via ntfy.sh  (recommended)
//    1. Pick a long, hard-to-guess topic name. Anyone who knows this name
//       can read your alerts, so do not use something obvious.
//    2. Type that exact name below.
//    3. Install the free "ntfy" app on your iPhone and subscribe to the
//       same topic. Step-by-step instructions are in the README.
//    Leave the topic empty ("") to turn alerts off.
// -----------------------------------------------------------------------------
#define NTFY_TOPIC    ""
#define NTFY_SERVER   "https://ntfy.sh"
#define ALERT_COOLDOWN_SECONDS 1800   // wait 30 minutes before repeating the same alert

// -----------------------------------------------------------------------------
// 3) Which sensors and vent type you are using
// -----------------------------------------------------------------------------
// Temperature / humidity sensor: use SHT31 (recommended) or BME280.
#define TEMP_SHT31  1
#define TEMP_BME280 2
#define TEMP_SENSOR_TYPE TEMP_SHT31

#define ENABLE_SOIL_SENSOR_1  1
#define ENABLE_SOIL_SENSOR_2  1
#define ENABLE_LIGHT_SENSOR   1   // set to 0 if you did not buy the BH1750
#define ENABLE_FLOAT_SWITCH   1   // set to 0 if you did not buy a float switch

// Vent opener: a 12 V linear actuator (two relays) is the usual choice.
// Set this to 1 to use a hobby servo instead.
#define VENT_USE_SERVO 0

// -----------------------------------------------------------------------------
// 4) Pin map  (ESP32-WROOM-32 DevKit, 30-pin or 38-pin)
//    Do not change these unless your board is labeled differently.
// -----------------------------------------------------------------------------
#define PIN_I2C_SDA          21
#define PIN_I2C_SCL          22

#define PIN_SOIL_1           36   // ADC, input only
#define PIN_SOIL_2           39   // ADC, input only
#define PIN_FLOAT_SWITCH     32   // uses the internal pull-up resistor

#define PIN_RELAY_FAN        16   // exhaust / ventilation fan
#define PIN_RELAY_HEATER     17
#define PIN_RELAY_PUMP       18   // watering pump or 12 V solenoid valve
#define PIN_RELAY_LIGHTS     19   // grow lights
#define PIN_RELAY_VENT_OPEN  25   // linear actuator: extend / open
#define PIN_RELAY_VENT_CLOSE 26   // linear actuator: retract / close
#define PIN_VENT_SERVO       13   // only used if VENT_USE_SERVO is 1

// How a "relay on" signal works:
//   - Digital Loggers IoT Relay (recommended for wall-plug devices):
//     the outlet turns ON when the ESP32 pin is HIGH. Use false.
//   - Typical 8-channel opto-isolated relay module:
//     the relay turns ON when the ESP32 pin is LOW. Use true.
// If you use IoT Relays for the fan, heater, and lights, and the 8-channel
// module only for the 12 V pump and vent, leave these as they are.
#define MAINS_RELAY_ACTIVE_LOW  0   // fan, heater, lights
#define LV_RELAY_ACTIVE_LOW     1   // pump, vent actuator

// Float switch: 1 means a LOW pin (switch closed to ground) is "tank empty".
// If your alerts are backwards, change this to 0.
#define FLOAT_LOW_MEANS_EMPTY 1

// -----------------------------------------------------------------------------
// 5) Climate and watering setpoints  (Fahrenheit)
//    These are the starting values. You can change them from your phone.
//    "Hysteresis" is built in by using a different on and off point, so the
//    heater and fan do not click on and off rapidly.
// -----------------------------------------------------------------------------
#define HEAT_ON_F           55.0   // turn heater on at or below this
#define HEAT_OFF_F          60.0   // turn heater off at or above this
#define FAN_ON_F            80.0   // turn fan on at or above this
#define FAN_OFF_F           75.0   // turn fan off at or below this
#define VENT_OPEN_F         82.0   // open the vent at or above this
#define VENT_CLOSE_F        76.0   // close the vent at or below this

#define HUMIDITY_FAN_ON     85.0   // also run the fan if humidity is this high
#define HUMIDITY_FAN_OFF    80.0   // and temperature is above FAN_HUMIDITY_MIN_F
#define FAN_HUMIDITY_MIN_F  60.0   // do not humidity-fan if it is colder than this

#define SOIL_WATER_BELOW    30.0   // start watering when moisture % is below this
#define SOIL_STOP_ABOVE     45.0   // stop a watering cycle once moisture % reaches this
#define WATER_ON_DRIEST     1      // 1 = water if EITHER sensor is dry; 0 = use the average

// Grow light schedule, local time, 24-hour clock.
#define LIGHT_ON_HOUR        6
#define LIGHT_ON_MINUTE      0
#define LIGHT_OFF_HOUR      20
#define LIGHT_OFF_MINUTE     0

// -----------------------------------------------------------------------------
// 6) Alert thresholds
// -----------------------------------------------------------------------------
#define ALERT_TOO_HOT_F      95.0
#define ALERT_TOO_COLD_F     40.0
#define ALERT_TOO_DRY_PCT    20.0
#define ALERT_HIGH_HUMIDITY  90.0

// -----------------------------------------------------------------------------
// 7) Fail-safes  (do not disable these)
// -----------------------------------------------------------------------------
#define HEATER_MAX_ON_SECONDS      1200  // 20 minutes, then a mandatory rest
#define HEATER_REST_SECONDS         300  // 5 minutes off after a max-on trip
#define PUMP_MAX_ON_SECONDS          45  // longest one watering cycle
#define PUMP_COOLDOWN_SECONDS      1800  // 30 minutes between automatic cycles
#define VENT_MOVE_MILLISECONDS     8000  // how long to run the actuator each way
#define SENSOR_FAIL_STREAK            3  // failed reads in a row before fail-safe
#define WATCHDOG_TIMEOUT_SECONDS     30  // auto-reboot if the program freezes
#define MANUAL_OVERRIDE_SECONDS    7200  // phone overrides return to Auto after 2 hours

// If the temperature sensor fails: heater off, pump off, lights still follow
// the clock, fan and vent stay off. An alert is sent if ntfy is configured.

// -----------------------------------------------------------------------------
// 8) Soil sensor calibration
//    Capacitive sensors read a higher number when the soil is drier.
//    After you wire them up, open the dashboard and write down the "raw"
//    number in dry air and in a cup of water (or very wet soil). Put those
//    numbers here and upload again. Until you do this, the % is only a guess.
// -----------------------------------------------------------------------------
#define SOIL_1_DRY_RAW  2800
#define SOIL_1_WET_RAW  1400
#define SOIL_2_DRY_RAW  2800
#define SOIL_2_WET_RAW  1400

// -----------------------------------------------------------------------------
// 9) Servo vent  (only if VENT_USE_SERVO is 1)
// -----------------------------------------------------------------------------
#define SERVO_CLOSED_US  1000
#define SERVO_OPEN_US    2000
#define SERVO_FREQUENCY    50
