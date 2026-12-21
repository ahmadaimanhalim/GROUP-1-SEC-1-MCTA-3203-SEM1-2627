// Sketch 1: wiring check. Serial Monitor at 115200 baud.
#include <Wire.h>

const uint8_t LIMIT_PIN = 2;
const uint8_t RELAY_PIN = 7;
const uint8_t RELAY_ON  = LOW;   // trigger level of your relay module
const uint8_t RELAY_OFF = (RELAY_ON == LOW) ? HIGH : LOW;
const uint8_t MPU_ADDR  = 0x68;
const uint8_t LUNA_ADDR = 0x10;

int16_t mpuAxis(uint8_t reg) {          // one 16-bit MPU6050 register pair
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)2) != 2) return 0;
  uint8_t hi = Wire.read();
  uint8_t lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
}

uint16_t lunaWord(uint8_t reg) {        // TF-Luna: low byte at reg, high at reg+1
  uint8_t v[2] = {0, 0};
  for (uint8_t i = 0; i < 2; i++) {
    Wire.beginTransmission(LUNA_ADDR);
    Wire.write(reg + i);
    Wire.endTransmission();
    if (Wire.requestFrom(LUNA_ADDR, (uint8_t)1) == 1) v[i] = Wire.read();
  }
  return v[0] | (v[1] << 8);
}

void setup() {
  Serial.begin(115200);
  pinMode(LIMIT_PIN, INPUT_PULLUP);
  digitalWrite(RELAY_PIN, RELAY_OFF);
  pinMode(RELAY_PIN, OUTPUT);
  Wire.begin();
  Wire.setWireTimeout(3000, true);

  Serial.println(F("I2C scan:"));
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.print(F("  found 0x"));
      Serial.println(a, HEX);
    }
  }
  Serial.println(F("Expect 0x10 (TF-Luna) and 0x68 (MPU6050)."));

  Wire.beginTransmission(MPU_ADDR);     // wake MPU6050 (PWR_MGMT_1 = 0)
  Wire.write(0x6B);
  Wire.write(0x00);
  Wire.endTransmission();
}

void loop() {
  bool pressed = (digitalRead(LIMIT_PIN) == LOW);
  digitalWrite(RELAY_PIN, pressed ? RELAY_ON : RELAY_OFF);   // relay follows switch

  uint16_t dist = lunaWord(0x00);       // cm
  uint16_t amp  = lunaWord(0x02);       // signal strength
  float az = mpuAxis(0x3F) / 16384.0;   // ACCEL_ZOUT, +-2 g range

  Serial.print(F("limit="));   Serial.print(pressed);
  Serial.print(F("  dist="));  Serial.print(dist);
  Serial.print(F(" cm  amp=")); Serial.print(amp);
  Serial.print(F("  az="));    Serial.print(az, 2);
  Serial.print(F(" g  relay=")); Serial.println(pressed ? F("ON") : F("OFF"));
  delay(200);
}