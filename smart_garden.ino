/***************************************************
 * SMART GARDEN SYSTEM - ESP32
 * Fuzzy Sugeno + Smart Irrigation + Blynk IoT
 * FINAL CLEAN & STABLE VERSION
 ***************************************************/

#define BLYNK_PRINT Serial
#define BLYNK_TEMPLATE_ID   "TMPL6Y-9kqRwN"
#define BLYNK_TEMPLATE_NAME "Smart Garden System"
#define BLYNK_AUTH_TOKEN    "QILYc-tUgvYkEgZ6X12bH0vRKhtdYdpr"

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include "DHT.h"

/* =========================
   WIFI
   ========================= */
char ssid[] = "KOST LELUR";
char pass[] = "shelby117";

/* =========================
   PIN CONFIG
   ========================= */
#define PIN_SOIL   33
#define PIN_RELAY  19
#define PIN_DHT    4
#define DHTTYPE    DHT22

/* =========================
   OBJECT
   ========================= */
DHT dht(PIN_DHT, DHTTYPE);
BlynkTimer timer;

/* =========================
   CALIBRATION
   ========================= */
#define SOIL_WET     1200
#define SOIL_DRY     3500
#define SOIL_SAMPLES 5

/* =========================
   VARIABLE
   ========================= */
int soilBuffer[SOIL_SAMPLES];
int soilIndex = 0;

bool pompaStatus = false;
bool autoMode    = true;   // V4
bool manualPump  = false;  // V5

/* =========================
   PUMP TIMER CONTROL
   ========================= */
bool pumpRunning = false;
unsigned long pumpStartTime = 0;
const unsigned long pumpOnDuration = 3000; // 3 detik (ms)

/* =========================
   WIFI RECONNECT
   ========================= */
unsigned long lastWiFiCheck = 0;
const unsigned long wifiInterval = 10000;

/* =========================
   FUZZY MEMBERSHIP FUNCTION
   ========================= */
float mf_trap(float x, float a, float b, float c, float d) {
  if (x <= a || x >= d) return 0;
  else if (x >= b && x <= c) return 1;
  else if (x > a && x < b) return (x - a) / (b - a);
  else return (d - x) / (d - c);
}

float fuzzySugeno(float soil, float suhu) {
  float soil_kering = mf_trap(soil, 0, 0, 20, 40);
  float soil_lembab = mf_trap(soil, 30, 45, 55, 70);
  float soil_basah  = mf_trap(soil, 60, 80, 100, 100);

  float suhu_dingin = mf_trap(suhu, 0, 0, 20, 25);
  float suhu_normal = mf_trap(suhu, 23, 28, 32, 37);
  float suhu_panas  = mf_trap(suhu, 35, 40, 50, 50);

  float z1 = min(soil_kering, suhu_panas) * 1;
  float z2 = min(soil_kering, suhu_normal) * 1;
  float z3 = min(soil_lembab, suhu_panas) * 1;
  float z4 = soil_basah * 0;
  float z5 = min(soil_lembab, suhu_normal) * 0;
  float z6 = min(soil_kering, suhu_dingin) * 0;

  float sum_w = soil_kering + soil_lembab + soil_basah;
  float sum_z = z1 + z2 + z3 + z4 + z5 + z6;

  if (sum_w == 0) return 0;
  return sum_z / sum_w;
}

/* =========================
   CALIBRATION FUNCTION
   ========================= */
float kalibrasiSoil(int adc) {
  adc = constrain(adc, SOIL_WET, SOIL_DRY);       // Clipping
  return map(adc, SOIL_DRY, SOIL_WET, 0, 100);    // Normalisasi
}

/* =========================
   BLYNK INPUT
   ========================= */
BLYNK_WRITE(V4) {   // Auto / Manual
  autoMode = param.asInt();
}

BLYNK_WRITE(V5) {   // Manual Pump
  manualPump = param.asInt();
}

/* =========================
   MAIN SYSTEM TASK
   ========================= */
void systemTask() {

  /* --- SOIL MOISTURE (AVERAGING) --- */
  soilBuffer[soilIndex] = analogRead(PIN_SOIL);
  soilIndex = (soilIndex + 1) % SOIL_SAMPLES;

  long sum = 0;
  for (int i = 0; i < SOIL_SAMPLES; i++) sum += soilBuffer[i];
  float soilPercent = kalibrasiSoil(sum / SOIL_SAMPLES);

  /* --- TEMPERATURE --- */
  float suhu = dht.readTemperature();
  if (isnan(suhu)) return;

  /* --- FUZZY --- */
  float fuzzyOut = fuzzySugeno(soilPercent, suhu);

  /* --- CONTROL LOGIC --- */
  if (autoMode) {

    if (fuzzyOut > 0.5 && !pumpRunning) {
      pumpRunning = true;
      pumpStartTime = millis();
      pompaStatus = true;
    }

    if (pumpRunning && millis() - pumpStartTime >= pumpOnDuration) {
      pompaStatus = false;
      pumpRunning = false;
    }

    Blynk.virtualWrite(V5, 0); // paksa Manual OFF

  } else {
    pompaStatus = manualPump;
    pumpRunning = false;
  }

  digitalWrite(PIN_RELAY, pompaStatus ? LOW : HIGH);

  /* --- SEND TO BLYNK --- */
  Blynk.virtualWrite(V0, suhu);
  Blynk.virtualWrite(V1, soilPercent);
  Blynk.virtualWrite(V2, pompaStatus);
  Blynk.virtualWrite(V3, fuzzyOut);
}

/* =========================
   WIFI CHECK
   ========================= */
void checkWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    WiFi.begin(ssid, pass);
  }
}

/* =========================
   SETUP
   ========================= */
void setup() {
  Serial.begin(115200);

  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, HIGH); // Pompa OFF

  dht.begin();

  for (int i = 0; i < SOIL_SAMPLES; i++) {
    soilBuffer[i] = analogRead(PIN_SOIL);
  }

  WiFi.begin(ssid, pass);
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);

  autoMode = true;
  Blynk.virtualWrite(V4, 1); // Auto ON
  Blynk.virtualWrite(V5, 0); // Manual OFF

  timer.setInterval(5000L, systemTask); // 5 detik (AMAN)

  Serial.println("=== SMART GARDEN SYSTEM READY ===");
}

/* =========================
   LOOP
   ========================= */
void loop() {
  Blynk.run();
  timer.run();

  if (millis() - lastWiFiCheck > wifiInterval) {
    lastWiFiCheck = millis();
    checkWiFi();
  }
}