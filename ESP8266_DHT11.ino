#include <ESP8266WiFi.h>
#include <espnow.h>
#include <DHT.h>
extern "C" {
  #include <user_interface.h>
}
// DHT11 CONFIGURATION
#define DHTPIN D4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);
// ESP32 MASTER AP MAC
// Replace with your ESP32 AP MAC from Serial Monitor.
uint8_t masterMAC[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// WIFI CHANNEL
#define WIFI_CHANNEL 6
// DATA STRUCTURE
typedef struct {
  float temperature;
  float humidity;
} SensorData;
SensorData sensorData;
// TIMERS
unsigned long lastSend = 0;
unsigned long lastDisplay = 0;
const unsigned long SEND_INTERVAL = 3000;
const unsigned long DISPLAY_INTERVAL = 10000;
// SEND STATUS
volatile bool sendStatusReady = false;
volatile uint8_t lastSendStatus = 255;
bool espNowReady = false;
// SEND CALLBACK
void onDataSent(
  uint8_t *mac_addr,
  uint8_t status
) {
  lastSendStatus = status;
  sendStatusReady = true;
}
// SETUP
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("ESP8266 DHT11 SENDER START!");
  // DHT11 sensor
  dht.begin();
  // WIFI CONFIGURATION
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(300);
  if (!wifi_set_channel(WIFI_CHANNEL)) {
    Serial.println("WIFI CHANNEL SET ERROR!");
  }
  delay(100);
  Serial.print("ESP8266 MAC: ");
  Serial.println(WiFi.macAddress());
  Serial.print("WiFi Channel: ");
  Serial.println(wifi_get_channel());
  // ESP-NOW INITIALIZATION
  if (esp_now_init() != 0) {
    Serial.println("ESP-NOW INIT ERROR!");
    return;
  }
  esp_now_set_self_role(
    ESP_NOW_ROLE_CONTROLLER
  );
  esp_now_register_send_cb(onDataSent);
  // REGISTER ESP32 MASTER
  int result = esp_now_add_peer(
    masterMAC,
    ESP_NOW_ROLE_SLAVE,
    WIFI_CHANNEL,
    NULL,
    0
  );
  if (result != 0) {
    Serial.print("ADD PEER ERROR: ");
    Serial.println(result);
    return;
  }
  espNowReady = true;
  Serial.println(
    "ESP32 AP MAC: 84:1F:E8:69:06:F1"
  );
  Serial.println("ESP-NOW READY!");
  Serial.println("SYSTEM READY!");
}
// MAIN LOOP
void loop() {
  // ESP-NOW DELIVERY STATUS
  if (sendStatusReady) {
    uint8_t status = lastSendStatus;
    sendStatusReady = false;
    if (status == 0) {
      Serial.println(
        "ESP-NOW DELIVERY SUCCESS!"
      );
    } else {
      Serial.println(
        "ESP-NOW DELIVERY FAILED!"
      );
    }
  }
  if (!espNowReady) {
    delay(1000);
    return;
  }
  // SEND DATA EVERY 3 SECONDS
  if (
    millis() - lastSend >= SEND_INTERVAL
  ) {
    lastSend = millis();
    float temperature =
      dht.readTemperature();
    float humidity =
      dht.readHumidity();
    if (
      isnan(temperature) ||
      isnan(humidity)
    ) {
      Serial.println("DHT11 READ ERROR!");
      return;
    }
    sensorData.temperature = temperature;
    sensorData.humidity = humidity;
    // SEND DATA TO ESP32
    int result = esp_now_send(
      masterMAC,
      (uint8_t *)&sensorData,
      sizeof(sensorData)
    );
    if (result != 0) {
      Serial.print("ESP-NOW SEND ERROR: ");
      Serial.println(result);
    }
    // DISPLAY EVERY 10 SECONDS
    if (
      millis() - lastDisplay >= DISPLAY_INTERVAL
    ) {
      lastDisplay = millis();
      Serial.println();
      Serial.println("===== DHT11 DATA =====");
      Serial.print("Temperature: ");
      Serial.print(temperature, 2);
      Serial.println(" C");
      Serial.print("Humidity: ");
      Serial.print(humidity, 2);
      Serial.println(" %");
      Serial.print("WiFi Channel: ");
      Serial.println(wifi_get_channel());
      Serial.println("======================");
    }
  }
}
