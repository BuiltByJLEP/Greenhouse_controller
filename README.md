# Greenhouse Controller

This project turns an ESP32 board into a small greenhouse controller. It reads temperature, humidity, and soil moisture, then turns these on and off as needed:

- Exhaust / ventilation fan
- Heater
- Watering pump or 12 V solenoid valve
- Grow lights (on a daily schedule, using internet time)
- Roof or window vent opener (12 V linear actuator, or a servo)

You can check readings and change setpoints from your iPhone on the same Wi-Fi network. The controller can also send push alerts to your phone.

## Features

- Reads temperature and humidity (Sensirion SHT31-D by default, or a BME280), two capacitive soil-moisture sensors, and optional light and reservoir-level sensors.
- Serves a mobile dashboard on the ESP32 so you can see live readings, change setpoints, and override a device from a phone on the same Wi-Fi.
- Sends push alerts through [ntfy](https://ntfy.sh/) when the greenhouse is too hot, too cold, very dry, very humid, the temperature sensor fails, or the reservoir is low.
- Saves setpoints on the board and applies fail-safes for a stuck heater, a long watering cycle, a failed sensor, an unset clock, and a frozen program.

The sketch targets `esp32:esp32:esp32` (ESP32 Dev Module) and was compiled with the Espressif ESP32 Arduino core **4.0.0**.

---

## Board and phone alerts — what to use and why

**Board:** a 30-pin or 38-pin **ESP32-WROOM-32 DevKit** (USB-C, headers already soldered). It has built-in Wi-Fi, enough pins for every sensor and relay in this project, and is the board this program is written for. It only joins **2.4 GHz** Wi-Fi, not 5 GHz.

**Phone monitoring and alerts:** a built-in web dashboard plus free push alerts through [ntfy](https://ntfy.sh/).

This is the simplest reliable option for a non-technical setup:

- The dashboard runs on the ESP32 itself. On your iPhone you open a bookmark (or `http://greenhouse.local`). There is no Blynk account, no widget layout to build, and no paid plan.
- You can change temperature, soil, and light-schedule setpoints from the phone. Those changes are saved on the board.
- Alerts use the free ntfy iPhone app. You subscribe to a topic name you choose. Alerts still arrive when you are away from home.

The dashboard works when your phone is on the same Wi-Fi as the greenhouse. Alerts work from anywhere.

---

## Safety — please read this first

**Do not wire 120 V household electricity to a bare relay module yourself unless you are a qualified electrician.** Exposed mains wiring is a shock and fire hazard.

The safer way, and the way this project is written for, is to plug wall-powered equipment (fan, heater, grow lights) into a **pre-built switched outlet** such as the Digital Loggers IoT Relay. You only connect two low-voltage wires from the ESP32 to that box. The appliance itself just plugs in.

Use the 8-channel relay module only for **low-voltage 12 V** loads: the watering pump or solenoid, and the vent actuator.

Keep the ESP32, the relay board, and all 120 V devices inside a dry enclosure. Only the sensors and the 12 V pump or valve go out into the greenhouse. The top electronics on a soil sensor must stay above the soil.

---

## Parts list

Prices below were checked on November 30, 2026, and do not include shipping or tax. Prices change. Buy one of each unless a quantity is shown.

### Controller and sensors

| Item | Qty | Approx. price | Why you need it | Link |
| --- | ---: | ---: | --- | --- |
| ESP32-WROOM-32 DevKit, USB-C, headers pre-soldered | 1 | $8.99 | The controller board | [ShillehTek](https://shillehtek.com/products/esp32-wroom-dev-board-cp2102-usb-c-presoldered) |
| Same board, alternate US seller (Micro-USB version) | 1 | $11.99 | Use this if the listing above is out of stock | [Quality RC Parts](https://qualityrcparts.com/product/esp32-devkit-v1-development-board-30-pin-wroom-32-wifi-bluetooth-dual-core-micro-usb-for-arduino-1-pc/) |
| Adafruit Sensirion SHT31-D temperature and humidity sensor | 1 | $13.95 | Accurate climate sensor (preferred over a DHT22) | [Adafruit 2857](https://www.adafruit.com/product/2857) |
| DFRobot Gravity analog capacitive soil moisture sensor | 2 | $5.90 each | Measures soil moisture in two locations | [DFRobot SEN0193](https://www.dfrobot.com/product-1385.html) |
| Adafruit BH1750 light sensor (optional) | 1 | $4.50 | Shows light level on the dashboard | [Adafruit 4681](https://www.adafruit.com/product/4681) |
| Vertical stainless steel float switch (optional) | 1 | $10.15 | Warns you when the water reservoir is low, and blocks the pump | [Harfington](https://www.harfington.com/products/p-1042809) |

If you would rather use a BME280 instead of the SHT31, that is a compile-time option in `config.h`. The SHT31 is the recommended default.

### Switching and 12 V equipment

| Item | Qty | Approx. price | Why you need it | Link |
| --- | ---: | ---: | --- | --- |
| Digital Loggers IoT Relay (safer mains switching) | 3 | $38.00 each | One each for the fan, heater, and grow lights. Plug the appliance into a **normally off** outlet. | [Digital Loggers](https://dlidirect.com/products/iot-power-relay) |
| 8-channel 5 V opto-isolated relay module | 1 | $15.99 | Switches the 12 V pump/valve and the vent actuator only | [Progressive Automations LC-202](https://www.progressiveautomations.com/products/lc-202) |
| 12 V linear actuator, 6 inch stroke, with mounting brackets | 1 | $35.90 | Opens and closes the vent | [VEVOR at Target](https://www.target.com/p/vevor-12v-linear-actuator-6-inch-stroke-high-load-capacity-330lbs-with-mounting-bracket-and-ip54-protection-silver/-/A-1006591937) |
| 12 V plastic water solenoid valve, 1/2 in | 1 | $6.95 | For watering if your water line has at least about 3 PSI | [Adafruit 997](https://www.adafruit.com/product/997) |
| 12 V 5 A power supply, 5.5 × 2.1 mm center-positive plug | 1 | $24.95 | Powers the actuator and the 12 V valve or pump. The Adafruit unit was out of stock when checked; any UL-listed 12 V 5 A adapter with the same plug is a substitute (typically $15–25). | [Adafruit 352](https://www.adafruit.com/product/352) |
| Female 2.1 mm DC jack to screw terminals | 1 | $2.00 | Makes it easy to distribute 12 V to the relay module | [Adafruit 368](https://www.adafruit.com/product/368) |

If you water from a reservoir instead of a pressurized line, skip the solenoid and use a small 12 V submersible pump (typically about $15). The controller treats the pump and the valve the same way: it simply switches 12 V on for a timed cycle.

### Hookup and enclosure

| Item | Qty | Approx. price | Why you need it | Link |
| --- | ---: | ---: | --- | --- |
| USB-A to USB-C data cable (6 in or longer) | 1 | $2.95 | For programming and for powering a USB-C ESP32. It must be a data cable, not a charge-only cable. | [Adafruit 4472](https://www.adafruit.com/product/4472) |
| Half-size breadboard, 400 tie points | 1 | $4.95 | Holds the ESP32 and sensor jumpers during setup | [Adafruit 64](https://www.adafruit.com/product/64) |
| Male/female jumper wires, 20 × 6 in | 1 | $1.95 | ESP32 pins to the breadboard or sensors | [Adafruit 1954](https://www.adafruit.com/product/1954) |
| Female/female jumper wires, 20 × 6 in | 1 | $1.95 | ESP32 pins to the relay module inputs | [Adafruit 1950](https://www.adafruit.com/product/1950) |
| Weatherproof project enclosure with a clear lid | 1 | $19.95 | Keeps the electronics dry | [Adafruit 905](https://www.adafruit.com/product/905) |

You will also need a **5 V, 2 A or stronger USB wall charger** for everyday power. A phone charger you already have is fine.

### Estimated totals (before shipping and tax)

- **Recommended safer kit** (3 IoT Relays for wall-plug loads, plus the 12 V parts, optional light sensor and float switch): about **$270–$285**.
- **Budget kit** (no IoT Relays; the 8-channel module switches everything, and an electrician does the 120 V wiring): about **$155–$170**, plus the electrician.

If you use only the 8-channel module for the fan, heater, and lights as well, set `MAINS_RELAY_ACTIVE_LOW` to `1` in `config.h`. Have a qualified electrician do that mains wiring, or use the IoT Relays instead.

---

## What the controller does

Starting values are in `config.h`. You can change them later from the phone.

| Equipment | Automatic behavior |
| --- | --- |
| Heater | Turns on at or below 55°F, off at or above 60°F. If it has been on for 20 minutes straight, it is forced off for 5 minutes. |
| Fan | Turns on at or above 80°F, off at or below 75°F. Also turns on if humidity is very high and it is not cold. Will not run at the same time as the heater. |
| Vent | Opens at or above 82°F, closes at or below 76°F. |
| Watering | Runs when soil moisture is below 30%, stops at 45% or after 45 seconds, then waits 30 minutes before the next automatic cycle. Will not run if the reservoir float says the tank is empty. |
| Grow lights | On from 6:00 a.m. to 8:00 p.m. Eastern Time, including daylight saving. If the clock has not been set yet, the lights stay off. |

If the temperature sensor fails, the heater and pump are turned off, an alert is sent, and the lights still follow the clock.

---

## Wiring

Unplug all power before you connect anything. Do the low-voltage wiring first. Do not plug in the heater, fan, or lights until the software is uploaded and you have tested the outputs from the dashboard.

### Pin-by-pin table (ESP32-WROOM-32 DevKit)

| ESP32 pin | Goes to | Notes |
| --- | --- | --- |
| 3V3 (3.3 V) | SHT31 VIN, BH1750 VIN, both soil sensor VCC, and relay module **VCC** (the logic side, after you remove the JD-VCC jumper) | Do not use this pin to power relay coils |
| 5V / VIN | Relay module **JD-VCC** (coil power), and/or the 5 V side of the IoT Relay is not required — IoT Relays are triggered by the GPIO itself | The 5 V pin is powered when USB is connected |
| GND | Every sensor GND, relay module GND, IoT Relay control minus, 12 V supply minus (common ground) | All grounds must be tied together, except you should still keep 120 V wiring inside the IoT Relay box |
| GPIO 21 | SHT31 SDA and BH1750 SDA | I2C data. Both sensors share this wire. |
| GPIO 22 | SHT31 SCL and BH1750 SCL | I2C clock. Both sensors share this wire. |
| GPIO 36 (VP) | Soil sensor 1 analog output | Input only. Do not use as an output. |
| GPIO 39 (VN) | Soil sensor 2 analog output | Input only. Do not use as an output. |
| GPIO 32 | One wire of the float switch. The other float wire goes to GND. | Uses the internal pull-up resistor. |
| GPIO 16 | IoT Relay #1 control plus (fan), or relay module IN1 | |
| GPIO 17 | IoT Relay #2 control plus (heater), or relay module IN2 | |
| GPIO 18 | Relay module IN3 (pump or solenoid) | 12 V load |
| GPIO 19 | IoT Relay #3 control plus (grow lights), or relay module IN4 | |
| GPIO 25 | Relay module IN5 (vent actuator, open / extend) | 12 V load |
| GPIO 26 | Relay module IN6 (vent actuator, close / retract) | 12 V load |
| GPIO 13 | Servo signal only if you set `VENT_USE_SERVO` to 1 | Not used with the linear actuator |

The SHT31 and BH1750 also need their VIN and GND connected as in the table. You can solder the header that comes with each Adafruit sensor and use jumper wires, or plug the sensor into the breadboard.

### 8-channel relay module (12 V pump and vent only)

Most of these boards ship with a small jumper between **JD-VCC** and **VCC**. Remove that jumper.

1. Connect **JD-VCC** to the ESP32 **5V** pin (or to a separate 5 V supply plus).
2. Connect **VCC** to the ESP32 **3.3 V** pin.
3. Connect **GND** to the ESP32 **GND**.
4. Connect IN3, IN5, and IN6 as in the table above. Unused IN terminals can be left disconnected.

### 12 V pump or solenoid

1. Plug the 12 V 5 A supply into the DC-jack-to-screw-terminal adapter.
2. Connect 12 V minus (–) to the pump or valve minus, and also to ESP32 GND.
3. Connect 12 V plus (+) to the relay module **COM** screw for IN3.
4. Connect that relay’s **NO** (normally open) screw to the pump or valve plus.

The valve or pump should be off when the controller is sitting idle.

### 12 V linear actuator (two relays, reversing)

The actuator has two wires. Reversing the polarity extends or retracts it. Use IN5 and IN6 as a reversing pair:

1. On both the IN5 and IN6 relays, connect **NC** (normally closed) to 12 V minus (–).
2. On both the IN5 and IN6 relays, connect **NO** (normally open) to 12 V plus (+).
3. Connect the actuator’s first wire to the **COM** screw of the IN5 relay.
4. Connect the actuator’s second wire to the **COM** screw of the IN6 relay.

The program never turns IN5 and IN6 on at the same time. After each move it turns both off. If the vent moves the wrong way, swap the two actuator wires at the COM screws.

Most actuators have built-in limit switches. Set `VENT_MOVE_MILLISECONDS` in `config.h` a second or two longer than a full stroke so the actuator can reach the end, then stop.

### IoT Relay (fan, heater, grow lights)

For each IoT Relay:

1. Plug the IoT Relay into a wall outlet.
2. Connect the ESP32 ground to the control **minus** terminal.
3. Connect the matching GPIO (16, 17, or 19) to the control **plus** terminal.
4. Plug the fan, heater, or lights into a **normally off** outlet on that IoT Relay.

Do not exceed the current rating printed on the IoT Relay (12 A total). A typical greenhouse heater should be checked against that rating. If your heater draws more, have an electrician install a properly rated contactor instead.

---

## Step-by-step software setup

### 1. Install Arduino IDE

1. On your computer, open [https://www.arduino.cc/en/software](https://www.arduino.cc/en/software).
2. Download Arduino IDE 2 for your operating system and install it.
3. Open Arduino IDE.

### 2. Add ESP32 board support

1. In Arduino IDE, open **File → Preferences**.
2. In **Additional boards manager URLs**, paste this exact address and click OK:

   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`

   If there is already a URL in that box, click the small icon to the right, add this one on its own line, and click OK.
3. Open **Tools → Board → Boards Manager**.
4. Search for `esp32`.
5. Install **esp32** by **Espressif Systems**. Version 4.0.0 or later is fine. This project was compiled with 4.0.0.
6. Close the Boards Manager.

### 3. Install the sensor library

1. Open **Tools → Manage Libraries**.
2. Search for `Adafruit SHT31`.
3. Install **Adafruit SHT31 Library** by Adafruit.
4. When it offers to install **Adafruit BusIO** and **Adafruit Unified Sensor**, click **Install all**.

If you set `config.h` to use a BME280 instead, also install **Adafruit BME280 Library** by Adafruit.

### 4. Enter your Wi-Fi and alert settings

1. Clone or download this repository if it is not already on your computer.
2. In Arduino IDE, choose **File → Open** and open `GreenhouseController/GreenhouseController.ino`. The files `config.h` and `dashboard.h` will appear as extra tabs.
3. Click the **config.h** tab.
4. Change these three lines:

   - `WIFI_SSID` — your 2.4 GHz Wi-Fi name, inside the quotes.
   - `WIFI_PASSWORD` — your Wi-Fi password, inside the quotes.
   - `NTFY_TOPIC` — a long, hard-to-guess name, such as `fcd-greenhouse-7k2p9x`. Leave it as `""` if you do not want phone alerts yet.

   Anyone who knows the ntfy topic name can read those alerts, so do not use a short or obvious word.
5. If you want a login on the dashboard, set `DASHBOARD_PASSWORD` to a password of your choice. The login name is `greenhouse`.
6. If you did not buy the light sensor, set `ENABLE_LIGHT_SENSOR` to `0`. If you did not buy the float switch, set `ENABLE_FLOAT_SWITCH` to `0`.
7. Save the file.

### 5. Upload the program

1. Connect the ESP32 to your computer with the USB data cable.
2. Choose **Tools → Board → esp32 → ESP32 Dev Module**.
3. Choose **Tools → Port** and select the new port that appeared when you plugged the board in (on Windows it looks like `COMx`; on a Mac it looks like `cu.SLAB_USBtoUART` or `cu.usbserial-...`).
4. If no port appears on Windows, install the USB driver for the chip on your board. The ShillehTek board uses a CP2102. Silicon Labs publishes that driver on their website. After it installs, unplug the board, plug it back in, and check **Tools → Port** again.
5. Click the **Upload** button (the right-pointing arrow).
6. Wait until the window at the bottom says the upload is finished.

### 6. Confirm it started

1. Open **Tools → Serial Monitor**.
2. Set the baud rate in the Serial Monitor to **115200**.
3. Press the **EN** or **RESET** button on the ESP32 once.
4. You should see lines similar to:

   - `Temperature sensor found.`
   - `Wi-Fi connected. Address: 192.168.x.x`
   - `Dashboard: http://greenhouse.local`

   Write down the address (the `192.168...` number). You will use it on your phone.

If Wi-Fi does not connect, check that you used the 2.4 GHz network name and that the password in `config.h` is correct, then upload again.

---

## How to use the phone dashboard

1. Join your phone to the **same 2.4 GHz / same home Wi-Fi** the ESP32 is using.
2. In Safari, open `http://greenhouse.local`  
   If that does not load, open `http://` followed by the address you wrote down from the Serial Monitor, for example `http://192.168.1.50`.
3. Add that page to your Home Screen or bookmarks so you do not have to type it again.
4. The page shows temperature, humidity, both soil readings (including the raw number used for calibration), light, reservoir status, and whether each device is on.
5. To change a setpoint, edit the number or the light times and tap **Save settings**. The new values are stored on the board and remain after a power loss.
6. Auto / On / Off buttons let you override one device. Overrides return to Auto after two hours.
7. **Water one cycle now** runs the pump or valve for up to the maximum cycle time (45 seconds by default), then stops.

The dashboard is only reachable from your home network unless you later add a VPN or similar remote access. Alerts, below, already work away from home.

---

## How to get push alerts on an iPhone

1. Install the free **ntfy** app from the App Store: [https://apps.apple.com/app/ntfy/id1625396347](https://apps.apple.com/app/ntfy/id1625396347).
2. Open the app and tap the button to add a subscription.
3. Enter the exact same topic name you put in `NTFY_TOPIC` in `config.h`.
4. Allow notifications when iOS asks.

You will get an alert when:

- The greenhouse is too hot (95°F or above) or too cold (40°F or below)
- The soil is very dry (20% or below)
- Humidity is very high (90% or above)
- The temperature sensor fails
- The reservoir float switch says the water is low

The same alert is not repeated more often than every 30 minutes.

---

## Soil sensor calibration

The moisture percent is only a guess until you calibrate.

1. With the sensors wired and the program running, open the dashboard.
2. Hold soil sensor 1 in dry air. Write down the **raw** number shown for Soil 1.
3. Put the sensing portion (not the top electronics) into a cup of water, or into very wet soil. Write down the new raw number.
4. Repeat for soil sensor 2.
5. In `config.h`, put the dry numbers into `SOIL_1_DRY_RAW` and `SOIL_2_DRY_RAW`, and the wet numbers into `SOIL_1_WET_RAW` and `SOIL_2_WET_RAW`.
6. Upload the program again.

On capacitive sensors the dry raw number is usually higher than the wet number. If a sensor is unplugged, the program treats that reading as invalid and will not water from it.

---

## Fail-safes already built in

- The heater cannot stay on longer than 20 minutes without a 5-minute rest.
- The pump or valve cannot run longer than 45 seconds per cycle, and waits 30 minutes between automatic cycles. A manual “water now” cycle is also capped at 45 seconds.
- If the temperature sensor fails, the heater and watering are forced off and an alert is sent.
- If the clock has not been set, the grow lights stay off.
- If the reservoir is low, the pump stays off.
- A watchdog timer restarts the board if the program freezes for 30 seconds.
- All outputs are set to off as soon as the board powers up, before it begins control.

---

## Troubleshooting

| What you see | What to do |
| --- | --- |
| No USB port in Arduino IDE | Use a data cable, not a charge-only cable. Install the CP2102 or CH340 driver to match the USB chip on your board. Try a different USB port. |
| Wi-Fi never connects | Confirm the network is 2.4 GHz. Re-check the name and password in `config.h` and upload again. |
| `greenhouse.local` does not open | Use the `192.168...` address from the Serial Monitor. The phone must be on the same Wi-Fi. |
| Temperature sensor not found | Check VIN, GND, SDA (21), and SCL (22). Try the other I2C address by leaving the wiring as is — the program already tries 0x44 and 0x45. |
| Relay clicks the wrong way, or a device is on when it should be off | Flip `MAINS_RELAY_ACTIVE_LOW` or `LV_RELAY_ACTIVE_LOW` in `config.h` for that group, then upload again. |
| IoT Relay does not switch | Confirm the control plus wire is on GPIO 16, 17, or 19, and the minus wire is on GND. The appliance must be in a normally off outlet. |
| Vent moves the wrong direction | Swap the two actuator wires on the COM screws. |
| Soil percent looks wrong | Complete the calibration steps above. |
| No ntfy alerts | Confirm `NTFY_TOPIC` is not empty, that it matches the app subscription exactly, and that the Serial Monitor shows Wi-Fi is connected. |

---

## Project files

- `GreenhouseController/GreenhouseController.ino` — main program (you do not need to edit this for a normal install)
- `GreenhouseController/config.h` — all settings, including Wi-Fi, alerts, pins, and setpoints
- `GreenhouseController/dashboard.h` — the phone web page
- `README.md` — this guide
