#define SENSOR_PIN A0        // LM35 output
#define NOISE_PIN A1         // Potentiometer middle pin (simulates noise)
#define ACTUATOR_PIN 9       // Buzzer
#define NUM_SAMPLES 9        // Window size: change to 3, 5 or 9
#define TEMP_THRESHOLD 30.0  // Buzzer turns on above this temperature (°C)
#define PLOTTER_MODE 1       // 0 = neat table (Serial Monitor), 1 = graph (Serial Plotter)

float samples[NUM_SAMPLES];
int sampleIndex = 0;

float readTemperature() {
  analogRead(SENSOR_PIN);                   // Discard the first reading (affected by leftover voltage from A1)
  delay(2);
  int raw = analogRead(SENSOR_PIN);
  float voltage = raw * (5.0 / 1023.0);
  return voltage * 100.0;                   // LM35: 10 mV per °C
}

void printHeader() {
  Serial.println();
  Serial.print("Window size: ");
  Serial.print(NUM_SAMPLES);
  Serial.print("   Threshold: ");
  Serial.print(TEMP_THRESHOLD, 1);
  Serial.println(" C");
  Serial.println("---------------------------------------------------------");
  Serial.println(" Time (s) | Raw (C) | Filtered (C) | Latency (us) | Buzzer");
  Serial.println("---------------------------------------------------------");
}

void printRow(float rawTemp, float filteredTemp, unsigned long latencyUs, bool buzzerOn) {
  char t[16], r[16], f[16], line[80];
  dtostrf(millis() / 1000.0, 8, 1, t);      // Fixed widths keep the columns lined up
  dtostrf(rawTemp, 7, 2, r);
  dtostrf(filteredTemp, 12, 2, f);
  snprintf(line, sizeof(line), " %s | %s | %s | %12lu | %s", t, r, f, latencyUs, buzzerOn ? "ON" : "off");
  Serial.println(line);
}

void setup() {
  Serial.begin(115200);
  pinMode(ACTUATOR_PIN, OUTPUT);

  // Fill the buffer with the current temperature so the graph does not start from 0 °C
  float initTemp = readTemperature();
  for (int i = 0; i < NUM_SAMPLES; i++) {
    samples[i] = initTemp;
  }

  if (!PLOTTER_MODE) printHeader();
}

void loop() {
  // 1. Read the actual temperature from the sensor
  float baseTemp = readTemperature();

  // 2. Add simulated noise, set by the potentiometer (up to ±5 °C)
  int potVal = analogRead(NOISE_PIN);
  float noiseAmp = (potVal / 1023.0) * 5.0;
  float noise = (random(-100, 101) / 100.0) * noiseAmp;
  float noisyTemp = baseTemp + noise;

  // 3. Moving average filter, timed for Task 3
  unsigned long startTime = micros();
  samples[sampleIndex] = noisyTemp;
  sampleIndex = (sampleIndex + 1) % NUM_SAMPLES;

  float sum = 0.0;
  for (int i = 0; i < NUM_SAMPLES; i++) {
    sum += samples[i];
  }
  float filteredTemp = sum / NUM_SAMPLES;
  unsigned long latencyUs = micros() - startTime;

  // 4. Control the buzzer using the filtered temperature (avoids false triggers)
  bool buzzerOn = filteredTemp > TEMP_THRESHOLD;
  digitalWrite(ACTUATOR_PIN, buzzerOn ? HIGH : LOW);

  // 5. Output
  if (PLOTTER_MODE) {
    Serial.print("Raw_Temp:");
    Serial.print(noisyTemp);
    Serial.print(",Threshold:");
    Serial.print(TEMP_THRESHOLD);
    Serial.print(",Filtered_Temp:");
    Serial.print(filteredTemp);
    Serial.print(",Latency_us:");
    Serial.println(latencyUs);
  } else {
    printRow(noisyTemp, filteredTemp, latencyUs, buzzerOn);
  }

  delay(200); // Sampling period = about 200 ms (5 readings per second)
}