#include "DHT.h"
#include "BluetoothSerial.h"     // ESP32 Classic Bluetooth (SPP)
#include "soc/soc.h"             // brownout register
#include "soc/rtc_cntl_reg.h"    // brownout register

#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED) || !defined(CONFIG_BT_SPP_ENABLED)
#error "Classic Bluetooth SPP is not available. Select an original ESP32 board (not ESP32-S2/S3/C3/C6)."
#endif

#define DHTPIN  4          
#define DHTTYPE DHT22      
#define FAN_PIN 23         

DHT dht(DHTPIN, DHTTYPE);
BluetoothSerial bluetooth;

const unsigned long INTERVAL_MS = 2000;    
unsigned long lastRead = 0;

String rxLine = "";                
unsigned long lastRxByte = 0;      

void handleCommand(String cmd) {
  cmd.trim();                      
  cmd.toUpperCase();               
  if (cmd == "FAN ON") {
    digitalWrite(FAN_PIN, HIGH);
    bluetooth.println("OK FAN ON");         
    Serial.println(F("Command: FAN ON"));
  } else if (cmd == "FAN OFF") {
    digitalWrite(FAN_PIN, LOW);
    bluetooth.println("OK FAN OFF");
    Serial.println(F("Command: FAN OFF"));
  } else if (cmd.length() > 0) {
    bluetooth.print("Unknown command: ");
    bluetooth.println(cmd);
    Serial.print(F("Unknown command: "));
    Serial.println(cmd);
  }
}

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);   
  setCpuFrequencyMhz(80);                      

  pinMode(FAN_PIN, OUTPUT);
  for (int i = 0; i < 3; i++) {                
    digitalWrite(FAN_PIN, HIGH); delay(150);
    digitalWrite(FAN_PIN, LOW);  delay(150);
  }
  delay(1100);                                 

  Serial.begin(115200);                        
  bool btOk = bluetooth.begin("ESP32-DHT22");  
  Serial.println(btOk ? F("Bluetooth started") : F("Bluetooth FAILED to start"));
  digitalWrite(FAN_PIN, btOk ? HIGH : LOW);    
  delay(1000);
  digitalWrite(FAN_PIN, LOW);

  dht.begin();
  Serial.println(F("DHT22 + Bluetooth Monitoring Ready"));
}

void loop() {
  static bool wasConnected = false;
  bool isConnected = bluetooth.hasClient();
  if (isConnected != wasConnected) {
    wasConnected = isConnected;
    Serial.println(isConnected ? F("Bluetooth client connected") : F("Bluetooth client disconnected"));
  }

  while (bluetooth.available()) {
    char c = bluetooth.read();
    lastRxByte = millis();
    if (c == '\r' || c == '\n') {
      handleCommand(rxLine);
      rxLine = "";
    } else if (rxLine.length() < 40) {
      rxLine += c;
    }
  }
 
  if (rxLine.length() > 0 && millis() - lastRxByte > 1500) {
    handleCommand(rxLine);
    rxLine = "";
  }

  if (millis() - lastRead >= INTERVAL_MS) {
    lastRead = millis();
    float temp = dht.readTemperature();   
    float hum  = dht.readHumidity();

    if (!isnan(temp) && !isnan(hum)) {
      bluetooth.print(temp);              
      bluetooth.print(",");
      bluetooth.println(hum);

      Serial.print(F("Temp: "));          
      Serial.print(temp);
      Serial.print(F(" °C | Hum: "));
      Serial.print(hum);
      Serial.println(F(" %"));
    } else {
      Serial.println(F("Failed to read from DHT22 sensor!"));
    }
  }
}