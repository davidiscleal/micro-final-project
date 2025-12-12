// ===== Sensor Node (ESP32 → Tiva over UART) =====
#include <DHT.h>

// --- Pins & sensor config ---
#define DHTPIN   4
#define DHTTYPE  DHT11
const int LDR_PIN  = 34;

// HC-SR04 pins
const int TRIG_PIN = 16;  // OUTPUT
const int ECHO_PIN = 35;  // INPUT (via 1k/2k divider)

DHT dht(DHTPIN, DHTTYPE);

// ---- UART to Tiva C ----
HardwareSerial TivaSerial(2);        // use UART2 peripheral on ESP32
const int TIVA_RX_PIN = 25;          // ESP32 RX (optional; for future use)
const int TIVA_TX_PIN = 26;          // ESP32 TX -> Tiva RX
const uint32_t TIVA_BAUD = 9600;   // must match Tiva UART baud

// Optional: struct to keep things organized (local use only)
typedef struct {
  uint32_t ms;
  uint32_t seq;
  float tempC;
  float tempF;
  float humidity;
  float hiC;
  float hiF;
  uint16_t lightRaw;   // 0..4095
  float water_mm;      // HC-SR04 distance (millimeters)
} SensorPacket;

uint32_t seq = 0;

// Compute heat index in °C using DHT library (which works in °F)
float computeHeatIndexC(float tC, float rh, DHT &dht) {
  float hiF = dht.computeHeatIndex(tC * 1.8f + 32.0f, rh);
  return (hiF - 32.0f) / 1.8f;
}

// Read HC-SR04 distance in millimeters
float readUltrasonicMM() {
  digitalWrite(TRIG_PIN, LOW);  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long dur_us = pulseIn(ECHO_PIN, HIGH, 25000UL); // timeout ~25ms
  Serial.printf("Echo duration: %lu us\n", dur_us);
  if (dur_us == 0) return NAN;

  // speed of sound ≈ 0.343 mm/µs; divide by 2 for one-way distance
  return (dur_us * 0.1715f);  // mm
}

// Send one packet worth of data to Tiva as CSV
// Format: tempC,humidity,lightRaw,water_mm\n
void sendPacketToTiva(const SensorPacket &pkt) {
  TivaSerial.print(pkt.tempC, 1);      // temperature °C (1 decimal)
  TivaSerial.print(',');
  TivaSerial.print(pkt.humidity, 1);   // humidity % (1 decimal)
  TivaSerial.print(',');
  TivaSerial.print(pkt.lightRaw);      // raw LDR (0–4095)
  TivaSerial.print(',');
  TivaSerial.print(pkt.water_mm, 1);   // distance in mm (1 decimal)
  TivaSerial.println();                // newline terminator
}

void setup() {
  Serial.begin(9600);
  delay(500);

  // Init sensors
  dht.begin();
  analogSetPinAttenuation(LDR_PIN, ADC_11db);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // Init UART2 to talk to Tiva
  TivaSerial.begin(TIVA_BAUD, SERIAL_8N1, TIVA_RX_PIN, TIVA_TX_PIN);
  Serial.println("UART2 (TivaSerial) initialized");
  Serial.println("ESP32 sensor node ready");
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;  // 1 Hz update rate
  last = millis();

  float h   = dht.readHumidity();
  float tC  = dht.readTemperature();
  float tF  = dht.readTemperature(true);
  int   ldr = analogRead(LDR_PIN);
  float water = readUltrasonicMM();

  // Replace NaNs with sentinel values so we ALWAYS send something
  if (isnan(h))     h     = -1.0f;
  if (isnan(tC))    tC    = -273.15f;
  if (isnan(tF))    tF    = -459.67f;
  if (isnan(water)) water = -1.0f;   // means "no echo"

  SensorPacket pkt{};
  pkt.ms       = millis();
  pkt.seq      = seq++;
  pkt.tempC    = tC;
  pkt.tempF    = tF;
  pkt.humidity = h;
  pkt.hiC      = computeHeatIndexC(tC, h, dht);
  pkt.hiF      = dht.computeHeatIndex(tF, h);
  pkt.lightRaw = (uint16_t)ldr;
  pkt.water_mm = water;

  // Debug to USB serial
  Serial.print("Seq "); Serial.print(pkt.seq);
  Serial.print(" | T(C)="); Serial.print(pkt.tempC);
  Serial.print(" H(%)=");   Serial.print(pkt.humidity);
  Serial.print(" LDR=");    Serial.print(pkt.lightRaw);
  Serial.print(" Water(mm)="); Serial.println(pkt.water_mm);

  // Send key values to Tiva over UART
  sendPacketToTiva(pkt);
}
