// Sketch 2: Modbus RTU slave + PLC logic on the Arduino Uno (servo as the actuator)
// Library: ModbusRtu.h (github.com/smarmengol/Modbus-Master-Slave-for-Arduino)
#include <Wire.h>
#include <Servo.h>
#include <ModbusRtu.h>

#define SLAVE_ID 1
#define BAUD     9600

const uint8_t LIMIT_PIN = 2;            // limit switch NO -> D2, COM -> GND
const uint8_t SERVO_PIN = 9;            // servo signal wire
const uint8_t ANGLE_ON  = 90;           // ON  -> servo at 90 deg (open)
const uint8_t ANGLE_OFF = 0;            // OFF -> servo at 0 deg  (closed)
const uint8_t MPU_ADDR  = 0x68;
const uint8_t LUNA_ADDR = 0x10;
const unsigned long LINK_TIMEOUT_MS = 2000;   // no master message for 2 s -> fail-safe

// Holding-register map (master reads with FC3, writes with FC6)
enum {
  R_LIMIT,            // 0  limit switch, 1 = pressed
  R_DIST,             // 1  TF-Luna distance, cm
  R_AMP,              // 2  TF-Luna signal strength
  R_AX, R_AY, R_AZ,   // 3-5  accel raw, 16384 = 1 g
  R_GX, R_GY, R_GZ,   // 6-8  gyro raw, 131 = 1 deg/s
  R_RELAY,            // 9  actuator state, 1 = servo at 90 deg
  R_MODE,             // 10 master writes: 0 = AUTO, 1 = MANUAL
  R_CMD,              // 11 master writes: servo command in MANUAL
  R_THRESH,           // 12 master writes: AUTO threshold, cm
  R_COUNT,            // 13 heartbeat, +1 every scan
  R_STATUS,           // 14 bit0 = MPU ok, bit1 = LiDAR ok
  N_REGS
};
uint16_t regs[N_REGS];

Modbus slave(SLAVE_ID, Serial, 0);      // 0 = no RS-485 TX-enable pin (USB link)
Servo valve;
unsigned long lastScan = 0;
unsigned long lastMsg = 0;              // time of the last valid master message
int lastAngle = -1;                     // only move the servo when the state changes

int16_t read16() {                      // big-endian byte pair from the I2C buffer
  uint8_t hi = Wire.read();
  uint8_t lo = Wire.read();
  return (int16_t)((hi << 8) | lo);
}

void mpuWake() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);                     // PWR_MGMT_1
  Wire.write(0x00);                     // clear SLEEP bit
  Wire.endTransmission();
}

bool readMPU() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);                     // ACCEL_XOUT_H, start of 14-byte block
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, (uint8_t)14) != 14) return false;
  regs[R_AX] = read16();
  regs[R_AY] = read16();
  regs[R_AZ] = read16();
  read16();                             // temperature, not used
  regs[R_GX] = read16();
  regs[R_GY] = read16();
  regs[R_GZ] = read16();
  return true;
}

bool lunaByte(uint8_t reg, uint8_t &val) {
  Wire.beginTransmission(LUNA_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(LUNA_ADDR, (uint8_t)1) != 1) return false;
  val = Wire.read();
  return true;
}

bool readLuna() {
  uint8_t b[4];
  for (uint8_t i = 0; i < 4; i++)       // 0x00-0x03: dist L/H, amp L/H
    if (!lunaByte(i, b[i])) return false;
  regs[R_DIST] = b[0] | (b[1] << 8);
  regs[R_AMP]  = b[2] | (b[3] << 8);
  return true;
}

void scan() {
  // 1. Input scan
  regs[R_LIMIT] = (digitalRead(LIMIT_PIN) == LOW);
  bool mpuOk = readMPU();
  if (!mpuOk) mpuWake();                // try again next scan
  bool lunaOk = readLuna() && regs[R_AMP] >= 100;   // amp < 100 = unreliable
  regs[R_STATUS] = (mpuOk ? 1 : 0) | (lunaOk ? 2 : 0);

  // 2. Fail-safe: master silent too long -> leave MANUAL, servo command off
  if (regs[R_MODE] == 1 && millis() - lastMsg > LINK_TIMEOUT_MS) {
    regs[R_MODE] = 0;
    regs[R_CMD] = 0;
  }

  // 3. PLC logic
  bool on;
  if (regs[R_LIMIT])          on = false;                   // interlock wins
  else if (regs[R_MODE] == 1) on = (regs[R_CMD] != 0);      // MANUAL
  else on = lunaOk && regs[R_DIST] > 0 && regs[R_DIST] < regs[R_THRESH]; // AUTO

  // 4. Output update
  int angle = on ? ANGLE_ON : ANGLE_OFF;
  if (angle != lastAngle) {             // move only on a change
    valve.write(angle);
    lastAngle = angle;
  }
  regs[R_RELAY] = on;
  regs[R_COUNT]++;
  digitalWrite(LED_BUILTIN, (regs[R_COUNT] / 10) % 2);   // heartbeat, ~1 Hz
}

void setup() {
  pinMode(LIMIT_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  valve.attach(SERVO_PIN);
  valve.write(ANGLE_OFF);               // start closed
  lastAngle = ANGLE_OFF;
  Wire.begin();
  Wire.setWireTimeout(3000, true);      // a stuck I2C bus cannot freeze Modbus
  mpuWake();
  regs[R_THRESH] = 30;                  // default AUTO threshold, cm
  Serial.begin(BAUD);                   // no Serial.print anywhere in this sketch
  slave.start();
}

void loop() {
  if (slave.poll(regs, N_REGS) > 4) lastMsg = millis();   // valid frame answered
  if (millis() - lastScan >= 50) {      // 20 Hz scan cycle
    lastScan = millis();
    scan();
  }
}