#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_now.h>
#include <SPI.h>
#include <RF24.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ========================================
// WIFI CONFIGURATION
// ========================================

const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// ========================================
// THINGSPEAK CONFIGURATION
// ========================================

const char* apiKey = "YOUR_THINGSPEAK_WRITE_KEY";
const char* server = "https://api.thingspeak.com/update";

// ========================================
// NRF24L01 CONFIGURATION
// ========================================

#define CE_PIN 4
#define CSN_PIN 5

RF24 radio(CE_PIN, CSN_PIN);

const byte address[6] = "MQ001";

// ========================================
// DS18B20 CONFIGURATION
// ========================================

#define ONE_WIRE_BUS 27

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

// ========================================
// ESP-NOW DATA STRUCTURE
// ========================================

typedef struct {
  float temperature;
  float humidity;
} SensorData;

SensorData receivedData;

portMUX_TYPE dataMux = portMUX_INITIALIZER_UNLOCKED;

volatile bool newESPNowData = false;
volatile uint32_t espNowPacketCount = 0;
volatile uint32_t invalidPacketCount = 0;

// ========================================
// SENSOR VALUES
// ========================================

float dhtTemperature = NAN;
float dhtHumidity = NAN;
float dsTemperature = NAN;

int16_t mqValue = 0;

bool dhtReceived = false;
bool mqReceived = false;

// ========================================
// TIMERS
// ========================================

unsigned long lastSensorRead = 0;
unsigned long lastDisplay = 0;
unsigned long lastUpload = 0;
unsigned long lastWiFiAttempt = 0;

const unsigned long SENSOR_INTERVAL = 2000;
const unsigned long DISPLAY_INTERVAL = 10000;
const unsigned long UPLOAD_INTERVAL = 16000;

// ========================================
// ESP-NOW RECEIVE CALLBACK
// ========================================

void onDataRecv(
  const esp_now_recv_info_t *info,
  const uint8_t *data,
  int len
) {
  portENTER_CRITICAL(&dataMux);

  if (len == sizeof(SensorData)) {

    memcpy(
      &receivedData,
      data,
      sizeof(SensorData)
    );

    newESPNowData = true;
    espNowPacketCount++;

  } else {
    invalidPacketCount++;
  }

  portEXIT_CRITICAL(&dataMux);
}

// ========================================
// THINGSPEAK UPLOAD
// ========================================

void uploadThingSpeak() {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi NOT CONNECTED!");
    return;
  }

  if (!mqReceived || isnan(dsTemperature)) {
    Serial.println("Waiting for MQ / DS18B20...");
    return;
  }

  WiFiClientSecure client;

  // Only for prototype testing
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(5000);

  if (!http.begin(client, server)) {
    Serial.println("HTTP START ERROR!");
    return;
  }

  http.addHeader(
    "Content-Type",
    "application/x-www-form-urlencoded"
  );

  String postData = String("api_key=") + apiKey;

  // FIELD 1: DHT11 TEMPERATURE
  // FIELD 2: DHT11 HUMIDITY

  if (dhtReceived &&
      !isnan(dhtTemperature) &&
      !isnan(dhtHumidity)) {

    postData +=
      "&field1=" + String(dhtTemperature, 2);

    postData +=
      "&field2=" + String(dhtHumidity, 2);
  }

  // FIELD 3: MQ SENSOR
  postData += "&field3=" + String(mqValue);

  // FIELD 4: DS18B20
  postData +=
    "&field4=" + String(dsTemperature, 2);

  int httpCode = http.POST(postData);

  if (httpCode == 200) {

    String response = http.getString();

    if (response.toInt() > 0) {

      Serial.println("THINGSPEAK UPLOAD OK!");

      Serial.print("Entry ID: ");
      Serial.println(response);

    } else {

      Serial.println("THINGSPEAK UPDATE FAILED!");

      Serial.print("Response: ");
      Serial.println(response);
    }

  } else {

    Serial.print("HTTP ERROR: ");
    Serial.println(httpCode);
  }

  http.end();
}

// ========================================
// SETUP
// ========================================

void setup() {

  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("ESP32 MASTER START!");

  // ======================================
  // DS18B20
  // ======================================

  sensors.begin();

  // ======================================
  // NRF24L01
  // ======================================

  SPI.begin(18, 19, 23, 5);

  if (!radio.begin()) {

    Serial.println("NRF24L01 ERROR!");

    while (true) {
      delay(1000);
    }
  }

  radio.setChannel(76);
  radio.setPALevel(RF24_PA_LOW);
  radio.setDataRate(RF24_250KBPS);

  radio.openReadingPipe(1, address);
  radio.startListening();

  Serial.println("NRF24L01 READY!");

  // ======================================
  // WIFI AP + STA MODE
  // ======================================

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);

  bool apStarted = WiFi.softAP(
    "ESP32_NODE",
    "CHANGE_ME_AP_PASSWORD",
    6
  );

  if (apStarted) {
    Serial.println("ESP32 ACCESS POINT READY!");
  } else {
    Serial.println("ESP32 ACCESS POINT ERROR!");
  }

  Serial.print("ESP32 STA MAC: ");
  Serial.println(WiFi.macAddress());

  Serial.print("ESP32 AP MAC: ");
  Serial.println(WiFi.softAPmacAddress());

  // ======================================
  // TELEKOM WIFI CONNECTION
  // ======================================

  Serial.print("Connecting to Telekom WiFi");

  WiFi.begin(ssid, password);

  unsigned long start = millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - start < 15000
  ) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("WIFI CONNECTED!");

    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

    Serial.print("WiFi Channel: ");
    Serial.println(WiFi.channel());

  } else {
    Serial.println("WIFI CONNECTION FAILED!");
  }

  if (
    WiFi.status() == WL_CONNECTED &&
    WiFi.channel() != 6
  ) {
    Serial.println(
      "WARNING: WIFI CHANNEL IS NOT 6!"
    );
  }

  // ======================================
  // ESP-NOW INITIALIZATION
  // ======================================

  if (esp_now_init() != ESP_OK) {

    Serial.println("ESP-NOW INIT ERROR!");

    while (true) {
      delay(1000);
    }
  }

  if (
    esp_now_register_recv_cb(onDataRecv) != ESP_OK
  ) {

    Serial.println("ESP-NOW CALLBACK ERROR!");

    while (true) {
      delay(1000);
    }
  }

  Serial.println("ESP-NOW RECEIVER READY!");
  Serial.println("SYSTEM READY!");
}

// ========================================
// MAIN LOOP
// ========================================

void loop() {

  // ======================================
  // 1. RECEIVE MQ FROM ARDUINO UNO
  // ======================================

  while (radio.available()) {

    radio.read(
      &mqValue,
      sizeof(mqValue)
    );

    mqReceived = true;
  }

  // ======================================
  // 2. RECEIVE DHT11 FROM ESP8266
  // ======================================

  SensorData latestData;
  bool hasNewData = false;

  portENTER_CRITICAL(&dataMux);

  if (newESPNowData) {

    latestData = receivedData;
    newESPNowData = false;
    hasNewData = true;
  }

  portEXIT_CRITICAL(&dataMux);

  if (hasNewData) {

    dhtTemperature = latestData.temperature;
    dhtHumidity = latestData.humidity;

    if (
      !isnan(dhtTemperature) &&
      !isnan(dhtHumidity)
    ) {
      dhtReceived = true;
    }
  }

  // ======================================
  // 3. READ DS18B20 EVERY 2 SECONDS
  // ======================================

  if (
    millis() - lastSensorRead >= SENSOR_INTERVAL
  ) {

    lastSensorRead = millis();

    sensors.requestTemperatures();

    float reading =
      sensors.getTempCByIndex(0);

    if (reading != DEVICE_DISCONNECTED_C) {
      dsTemperature = reading;
    } else {
      dsTemperature = NAN;
    }
  }

  // ======================================
  // 4. SERIAL DISPLAY EVERY 10 SECONDS
  // ======================================

  if (
    millis() - lastDisplay >= DISPLAY_INTERVAL
  ) {

    lastDisplay = millis();

    uint32_t packets;
    uint32_t invalidPackets;

    portENTER_CRITICAL(&dataMux);

    packets = espNowPacketCount;
    invalidPackets = invalidPacketCount;

    portEXIT_CRITICAL(&dataMux);

    Serial.println();
    Serial.println("===== SENSOR DATA =====");

    if (dhtReceived) {

      Serial.print("DHT11 Temperature: ");
      Serial.print(dhtTemperature, 2);
      Serial.println(" C");

      Serial.print("DHT11 Humidity: ");
      Serial.print(dhtHumidity, 2);
      Serial.println(" %");

    } else {

      Serial.println("DHT11: WAITING FOR ESP8266");
    }

    if (mqReceived) {

      Serial.print("MQ Value: ");
      Serial.println(mqValue);

    } else {

      Serial.println("MQ: WAITING FOR UNO");
    }

    if (!isnan(dsTemperature)) {

      Serial.print("DS18B20 Temperature: ");
      Serial.print(dsTemperature, 2);
      Serial.println(" C");

    } else {

      Serial.println("DS18B20 ERROR!");
    }

    Serial.print("ESP-NOW Packets: ");
    Serial.println(packets);

    Serial.print("Invalid Packets: ");
    Serial.println(invalidPackets);

    Serial.print("WiFi Channel: ");
    Serial.println(WiFi.channel());

    Serial.println("=======================");
  }

  // ======================================
  // 5. THINGSPEAK EVERY 16 SECONDS
  // ======================================

  if (
    millis() - lastUpload >= UPLOAD_INTERVAL
  ) {

    lastUpload = millis();
    uploadThingSpeak();
  }

  // ======================================
  // 6. WIFI RECONNECTION
  // ======================================

  if (
    WiFi.status() != WL_CONNECTED &&
    millis() - lastWiFiAttempt >= 15000
  ) {

    lastWiFiAttempt = millis();
    WiFi.reconnect();
  }
}
