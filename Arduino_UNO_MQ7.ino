#include <SPI.h>
#include <RF24.h>
// MQ GAS SENSOR
#define MQ_PIN A0
// NRF24L01 CONFIGURATION
#define CE_PIN 9
#define CSN_PIN 10
RF24 radio(CE_PIN, CSN_PIN);
const byte address[6] = "MQ001";
// TIMERS
unsigned long lastSend = 0;
const unsigned long SEND_INTERVAL = 1000;
// SETUP
void setup() {
  Serial.begin(9600);
  delay(1000);
  Serial.println();
  Serial.println("ARDUINO UNO MQ SENDER START!");
  // Initialize MQ sensor
  pinMode(MQ_PIN, INPUT);
  // Initialize NRF24L01
  if (!radio.begin()) {
    Serial.println("NRF24L01 ERROR!");
    while (true) {
      delay(1000);
    }
  }
  // NRF24L01 configuration
  radio.setChannel(76);
  radio.setPALevel(RF24_PA_LOW);
  radio.setDataRate(RF24_250KBPS);
  radio.setRetries(5, 15);
  // ESP32 receiver address
  radio.openWritingPipe(address);
  // Set transmitter mode
  radio.stopListening();
  Serial.println("NRF24L01 READY!");
  Serial.println("ESP32 RECEIVER CONFIGURED!");
  Serial.println("SYSTEM READY!");
}
// MAIN LOOP
void loop() {
  if (millis() - lastSend >= SEND_INTERVAL) {
    lastSend = millis();
    // Read MQ analog signal
    int mqValue = analogRead(MQ_PIN);
    // Send value to ESP32
    bool success = radio.write(
      &mqValue,
      sizeof(mqValue)
    );
    // Serial Monitor
    Serial.println();
    Serial.println("===== MQ SENSOR =====");
    Serial.print("MQ Value: ");
    Serial.println(mqValue);
    if (success) {
      Serial.println("NRF DATA SENT!");
    } else {
      Serial.println("NRF DELIVERY FAILED!");
    }
    Serial.println("=====================");
  }
}
