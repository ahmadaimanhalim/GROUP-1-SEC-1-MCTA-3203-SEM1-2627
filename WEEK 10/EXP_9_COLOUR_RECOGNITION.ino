#include <SoftwareSerial.h>
#include "HUSKYLENS.h"

HUSKYLENS huskylens;
SoftwareSerial mySerial(4, 5);   // RX = D4 (from HuskyLens T), TX = D5 (to HuskyLens R)

void setup() {
  Serial.begin(9600);
  mySerial.begin(9600);          // HuskyLens Protocol Type must be Serial 9600
  while (!huskylens.begin(mySerial)) {
    Serial.println("HuskyLens not connected! Check T->D4, R->D5 and Protocol Type");
    delay(1000);
  }
  huskylens.writeAlgorithm(ALGORITHM_COLOR_RECOGNITION);
  Serial.println("HuskyLens Ready.");
}

void loop() {
  unsigned long t0 = millis();
  bool ok = huskylens.request();
  unsigned long dt = millis() - t0;          // request round-trip time, ms
  if (!ok) { Serial.println("ERR,request"); delay(200); return; }

  // keep only the largest block in the frame: ID,xCenter,yCenter,width,height,request_ms
  int id = -1, x = 0, y = 0, w = 0, h = 0;   // -1 = nothing in view
  while (huskylens.available()) {
    HUSKYLENSResult r = huskylens.read();
    if (r.command == COMMAND_RETURN_BLOCK && r.width * r.height > w * h) {
      id = r.ID; x = r.xCenter; y = r.yCenter; w = r.width; h = r.height;
    }
  }
  Serial.print(id); Serial.print(','); Serial.print(x); Serial.print(',');
  Serial.print(y);  Serial.print(','); Serial.print(w); Serial.print(',');
  Serial.print(h);  Serial.print(','); Serial.println(dt);
  delay(50);
}