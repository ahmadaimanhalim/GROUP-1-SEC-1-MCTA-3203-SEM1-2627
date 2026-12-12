#include <SoftwareSerial.h>
#include "HUSKYLENS.h"

HUSKYLENS huskylens;
SoftwareSerial mySerial(4, 5);          // RX = D4 (HuskyLens T), TX = D5 (HuskyLens R)

const int LED_RED = 11;                 // ID1
const int LED_YEL = 9;                 // ID2
const int LED_BLU = 10;                  // ID3

const bool LOG_CSV = false;             // set true only when running husky_log.py

int lastId = -2;                        // forces the first message to print

void showId(int id) {                   // light only the LED for this ID
  digitalWrite(LED_RED, id == 1);
  digitalWrite(LED_YEL, id == 2);
  digitalWrite(LED_BLU, id == 3);
}

void printColour(int id) {
  switch (id) {
    case 1:  Serial.println("Red detected");    break;
    case 2:  Serial.println("Blue detected"); break;
    case 3:  Serial.println("Yellow detected");   break;
    default: Serial.println("Unlearned colour detected"); 
  }
}

void setup() {
  pinMode(LED_RED, OUTPUT); pinMode(LED_YEL, OUTPUT); pinMode(LED_BLU, OUTPUT);
  showId(-1);
  Serial.begin(9600);
  mySerial.begin(9600);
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
  unsigned long dt = millis() - t0;     // request round-trip, ms
  if (!ok) { showId(-1); Serial.println("Request failed"); delay(200); return; }

  int id = -1, x = 0, y = 0, w = 0, h = 0;   // keep the largest block in view
  while (huskylens.available()) {
    HUSKYLENSResult r = huskylens.read();
    if (r.command == COMMAND_RETURN_BLOCK && r.width * r.height > w * h) {
      id = r.ID; x = r.xCenter; y = r.yCenter; w = r.width; h = r.height;
    }
  }
  showId(id);

  if (id != lastId) {                   // message only when the colour changes
    printColour(id);
    lastId = id;
  }

  if (LOG_CSV) {                        // ID,x,y,w,h,request_ms for husky_log.py
    Serial.print(id); Serial.print(','); Serial.print(x); Serial.print(',');
    Serial.print(y);  Serial.print(','); Serial.print(w); Serial.print(',');
    Serial.print(h);  Serial.print(','); Serial.println(dt);
  }
  delay(50);
}