/*
  ESP32 Battery Dashboard
  --------------------------------------------------
  Reads an 18650 Li-ion battery's voltage through a resistor divider,
  converts it to an estimated charge percentage, and serves a live
  web dashboard over WiFi.

  Hardware:
    Battery -> TP4056 B+/B-
    TP4056 OUT+/OUT- -> ESP32 5V (VIN) and GND (powers the board)
    Battery+ -> R1 (10k) -> GPIO34 -> R2 (10k) -> GND   (voltage divider)
    Optional: 100nF capacitor across R2 (GPIO34 to GND) for noise filtering

  Note: this TP4056 variant has no CHRG/STDBY breakout, so charging
  state can't be read directly from the module -- the percentage/status
  below comes from voltage only, which will read a bit high while USB
  is plugged in and current is flowing into the battery.
*/

#include <WiFi.h>
#include <WebServer.h>

const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

#define BATTERY_ADC_PIN   34

// Voltage divider resistor values (ohms)
const float R1 = 10000.0;
const float R2 = 10000.0;
const int   ADC_SAMPLES = 20;

// If your multimeter reading and the dashboard reading disagree,
// tweak this offset (in volts) until they match.
const float CALIBRATION_OFFSET = 0.0;

WebServer server(80);

struct VoltPoint { float voltage; int percent; };

// Approximate 1S Li-ion discharge curve (resting voltage -> % remaining)
VoltPoint curve[] = {
  {4.20, 100}, {4.06, 90}, {3.98, 80}, {3.92, 70}, {3.87, 60},
  {3.82, 50},  {3.79, 40}, {3.77, 30}, {3.74, 20}, {3.68, 10},
  {3.45, 5},   {3.00, 0}
};
const int CURVE_SIZE = sizeof(curve) / sizeof(curve[0]);

float readBatteryVoltage() {
  uint32_t sum = 0;
  for (int i = 0; i < ADC_SAMPLES; i++) {
    sum += analogReadMilliVolts(BATTERY_ADC_PIN);
    delay(2);
  }
  float pinVolts = (sum / (float)ADC_SAMPLES) / 1000.0;
  float batteryVoltage = pinVolts * ((R1 + R2) / R2);
  return batteryVoltage + CALIBRATION_OFFSET;
}

int voltageToPercent(float v) {
  if (v >= curve[0].voltage) return 100;
  if (v <= curve[CURVE_SIZE - 1].voltage) return 0;
  for (int i = 0; i < CURVE_SIZE - 1; i++) {
    if (v <= curve[i].voltage && v >= curve[i + 1].voltage) {
      float span = curve[i].voltage - curve[i + 1].voltage;
      float frac = (v - curve[i + 1].voltage) / span;
      return curve[i + 1].percent + frac * (curve[i].percent - curve[i + 1].percent);
    }
  }
  return 0;
}

String getStatus(int percent) {
  if (percent > 70) return "High";
  if (percent > 30) return "Medium";
  return "Low";
}

const char* htmlPage = R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Battery Dashboard</title>
<style>
  body { background:#0d1117; color:#fff; font-family:Arial, sans-serif; text-align:center; margin:0; padding:20px; }
  h1 { color:#3ddc97; font-size:22px; margin-bottom:0; }
  p.sub { color:#888; margin-top:4px; font-size:12px; }
  .battery-wrap { width:160px; height:280px; border:4px solid #444; border-radius:16px; margin:30px auto; position:relative; overflow:hidden; background:#1c1f26; }
  .battery-fill { position:absolute; bottom:0; width:100%; background:linear-gradient(#4ade80,#22c55e); transition: height 0.6s ease; }
  .percent-label { position:absolute; top:45%; width:100%; font-size:28px; font-weight:bold; color:#fff; text-shadow: 0 1px 3px rgba(0,0,0,0.6); }
  .stats { display:flex; justify-content:space-around; max-width:320px; margin:20px auto; }
  .stat-box { background:#1c1f26; border-radius:10px; padding:10px 16px; }
  .stat-label { font-size:11px; color:#888; }
  .stat-value { font-size:18px; font-weight:bold; margin-top:4px; }
  .status-high { color:#22c55e; } .status-medium { color:#f59e0b; } .status-low { color:#ef4444; }
  table { width:100%; max-width:340px; margin:20px auto; border-collapse:collapse; font-size:12px; }
  th, td { padding:6px; border-bottom:1px solid #2a2f3a; }
  th { color:#3ddc97; }
</style>
</head>
<body>
  <h1>BATTERY DASHBOARD</h1>
  <p class="sub">Live Telemetry Monitor</p>
  <div class="battery-wrap">
    <div class="battery-fill" id="fill" style="height:0%;"></div>
    <div class="percent-label" id="percentLabel">--%</div>
  </div>
  <div class="stats">
    <div class="stat-box"><div class="stat-label">VOLTAGE</div><div class="stat-value" id="voltage">-- V</div></div>
    <div class="stat-box"><div class="stat-label">STATUS</div><div class="stat-value" id="status">--</div></div>
  </div>
  <h3 style="color:#3ddc97; font-size:14px;">Connection History</h3>
  <table>
    <thead><tr><th>Time</th><th>Status</th><th>%</th></tr></thead>
    <tbody id="historyBody"></tbody>
  </table>

<script>
let history = [];
async function poll() {
  try {
    const res = await fetch('/data');
    const d = await res.json();
    document.getElementById('fill').style.height = d.percent + '%';
    document.getElementById('percentLabel').innerText = d.percent + '%';
    document.getElementById('voltage').innerText = d.voltage.toFixed(2) + ' V';
    const statusEl = document.getElementById('status');
    statusEl.innerText = d.status;
    statusEl.className = 'stat-value status-' + d.status.toLowerCase();

    const time = new Date().toLocaleTimeString();
    history.unshift({time, status:d.status, percent:d.percent});
    history = history.slice(0, 6);
    document.getElementById('historyBody').innerHTML = history.map(h =>
      `<tr><td>${h.time}</td><td>${h.status}</td><td>${h.percent}%</td></tr>`).join('');
  } catch (e) { console.error(e); }
}
setInterval(poll, 3000);
poll();
</script>
</body>
</html>
)HTML";

void handleRoot() {
  server.send(200, "text/html", htmlPage);
}

void handleData() {
  float voltage = readBatteryVoltage();
  int percent = voltageToPercent(voltage);
  String status = getStatus(percent);

  String json = "{";
  json += "\"voltage\":" + String(voltage, 2) + ",";
  json += "\"percent\":" + String(percent) + ",";
  json += "\"status\":\"" + status + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Dashboard ready at: http://");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.begin();
}

void loop() {
  server.handleClient();
}
