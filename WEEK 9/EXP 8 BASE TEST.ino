#include "DHT.h"

#define DHTPIN  4          
#define DHTTYPE DHT22      

DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(115200);
  dht.begin();
  Serial.println(F("DHT22 test: one reading every 2 s"));
}

void loop() {
  delay(2000);                          
  float temp = dht.readTemperature();   
  float hum  = dht.readHumidity();      

  if (isnan(temp) || isnan(hum)) {
    Serial.println(F("Failed to read from DHT22 sensor!"));
    return;
  }
  Serial.print(F("Temp: "));
  Serial.print(temp, 1);
  Serial.print(F(" °C | Hum: "));
  Serial.print(hum, 1);
  Serial.println(F(" %"));
}
