# ESP32 Battery Dashboard — Implementation Guide

A live web dashboard that shows your 18650 battery's voltage, estimated charge %, and status — built with an ESP32, a TP4056 charger module, and a resistor voltage divider.

---

## 1. Bill of Materials

| # | Part | Notes |
|---|---|---|
| 1 | ESP32 DevKit board (any WROOM-32 variant) | |
| 2 | TP4056 Li-ion charger module | your variant has no CHRG/STDBY breakout — that's fine, this guide accounts for it |
| 3 | 18650 Li-ion cell | charged, 3.0–4.2V |
| 4 | Resistor, 10kΩ | R1 |
| 5 | Resistor, 10kΩ | R2 |
| 6 | Breadboard | |
| 7 | Jumper wires | |
| 8 | USB cable (for ESP32 programming + TP4056 charging) | |
| 9 | Multimeter | for calibration — strongly recommended |
| 10 | 100nF ceramic capacitor | optional, reduces ADC noise |

---

## 2. Safety Notes (read before wiring)

- Never let the battery's bare + and − leads touch each other or any metal — that's a short circuit and Li-ion cells can vent, get hot, or catch fire.
- Always connect the **battery to the TP4056 first**, before connecting anything else — the TP4056 protects the cell from over-discharge and over-charge.
- Double-check polarity (+ / −) on every connection before powering on. Reversed polarity can destroy the ESP32 or the TP4056.
- Don't leave the battery charging unattended for the first cycle — watch that the TP4056's charge LED behaves normally and nothing gets more than warm to the touch.

---

## 3. Assembly — Wiring Order

Wire it in this order so you can catch mistakes before the ESP32 is in the loop.

### Step 1 — Battery to TP4056
- Battery **+** → TP4056 **B+**
- Battery **−** → TP4056 **B−**

### Step 2 — Voltage divider (battery voltage sense)
- Battery **+** (same node as TP4056 B+/OUT+) → one leg of **R1** (10kΩ)
- Other leg of **R1** → shared row = other leg of **R2** (10kΩ) = this is the node you'll wire to GPIO34
- Other leg of **R2** → **GND**

At this point you have a three-way junction: R1, R2, and (in the next step) a wire to GPIO34, all meeting at one breadboard row.

*(Optional)* Add a 100nF capacitor across R2 — one leg on the same row as GPIO34, the other leg on GND. This filters ADC noise; skip it for now and add it later if readings look jumpy.

### Step 3 — TP4056 to ESP32 (power)
- TP4056 **OUT+** → ESP32 **VIN** (5V pin)
- TP4056 **OUT−** → ESP32 **GND**

### Step 4 — Voltage divider to ESP32
- The R1/R2 junction node → ESP32 **GPIO34**

### Step 5 — Sanity check before powering on
- Confirm no bare wires are touching each other
- Confirm battery polarity matches TP4056 B+/B−
- Confirm the divider taps battery+ (not OUT+ through a different unrelated node) — same net, just double-check

---

## 4. Software Setup

### Step 1 — Install Arduino IDE
Download and install the latest Arduino IDE (2.x) from arduino.cc if you don't have it.

### Step 2 — Add ESP32 board support
1. Open **File → Preferences**
2. In "Additional Board Manager URLs," add:
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. Open **Tools → Board → Boards Manager**, search "esp32", install the package by Espressif Systems.

### Step 3 — Select your board
**Tools → Board → ESP32 Arduino →** pick your specific board (e.g. "ESP32 Dev Module").

### Step 4 — Open the sketch
Open `battery_dashboard.ino` (from earlier in this conversation) in the Arduino IDE. No extra libraries needed — `WiFi.h` and `WebServer.h` ship with the ESP32 core.

### Step 5 — Set your WiFi credentials
Near the top of the sketch:
```cpp
const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";
```
Replace with your actual network name and password. The ESP32 must be on the same 2.4GHz WiFi network as the phone/laptop you'll view the dashboard from.

### Step 6 — Upload
1. Connect the ESP32 to your computer via USB.
2. Select the correct **Port** under Tools.
3. Click **Upload**. If it fails to connect, hold the **BOOT** button on the ESP32 while upload starts.

---

## 5. First Power-Up & Testing

1. Open **Tools → Serial Monitor**, set baud rate to **115200**.
2. Power the ESP32 (via USB or via the TP4056/battery).
3. Watch the Serial Monitor — it will print WiFi connection progress, then:
   ```
   Dashboard ready at: http://<some IP address>
   ```
4. Open that IP address in a browser on a device on the same WiFi network.
5. You should see the dashboard: battery percentage, voltage, status, and a connection history table updating every 3 seconds.

---

## 6. Calibration

The ADC on the ESP32 has some part-to-part variance, so the voltage it reports may not exactly match reality.

1. Measure the battery voltage directly with a multimeter (probe B+ and B− on the TP4056, or the battery terminals).
2. Compare to the voltage shown on the dashboard.
3. If they differ, open the sketch and adjust:
   ```cpp
   const float CALIBRATION_OFFSET = 0.0;  // change this
   ```
   e.g. if the multimeter reads 3.95V and the dashboard shows 3.88V, set `CALIBRATION_OFFSET = 0.07`.
4. Re-upload and re-check.

---

## 7. Known Limitation — Charging Detection

Your TP4056 variant doesn't expose CHRG/STDBY pins, so the ESP32 can't directly sense "currently charging" vs "fully charged." The dashboard instead derives status (Low/Medium/High) purely from voltage — which will read a bit high while USB is plugged in and current is actively flowing into the battery. For an accurate reading, briefly unplug USB before checking the dashboard, or plan to add charge detection later (see below).

---

## 8. Troubleshooting

| Symptom | Likely cause |
|---|---|
| ESP32 won't connect to WiFi | Wrong SSID/password, or network is 5GHz-only (ESP32 needs 2.4GHz) |
| Dashboard shows 0% or wildly wrong voltage | Divider miswired — check R1/R2/GPIO34 junction, check battery+ is actually reaching R1 |
| Voltage reading jumps around | Add the 100nF capacitor across R2; also increase `ADC_SAMPLES` in the sketch |
| ESP32 won't power on from battery | Check TP4056 OUT+/OUT− → ESP32 VIN/GND polarity; confirm battery is actually charged |
| Upload fails / "Failed to connect" | Hold BOOT button during upload; check USB cable supports data (not charge-only) |
| Dashboard reads high while charging | Expected — see Section 7. Unplug USB briefly to get a resting-voltage reading |

---

## 9. Optional Upgrades

- **Add the 100nF capacitor** across R2/GPIO34 for cleaner readings.
- **Add real charge detection**: if you swap to a TP4056 board that does break out CHRG/STDBY, wire them to two spare GPIOs (e.g. 32/33) and restore the pin-based charging logic.
- **3D-printed or laser-cut enclosure** once the breadboard version works, to make it a permanent build.
- **mDNS hostname** (e.g. `battery.local`) instead of typing the IP address — can add via the `ESPmDNS` library if you want it later.
