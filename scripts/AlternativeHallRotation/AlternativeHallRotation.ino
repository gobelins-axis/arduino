#include <Wire.h>
#include <SoftwareWire.h>

// Minimal alternative controller for the Axis launcher.
// Handshake: the launcher opens the port at 115200 and sends "type:ping";
// the board answers "type:ready__controller:<name>" within 3 s.
const long BAUD_RATE = 115200;
const char* CONTROLLER_NAME = "casque";
String incomingLine;

SoftwareWire wire2(2, 3);   // SDA sur D2, SCL sur D3

// Angles (degrés) mesurés pour chaque casque : progress 0 = ouvert, 1 = fermé
const float CASQUE1_OPEN = 280.0;
const float CASQUE1_CLOSED = 190.0;
const float CASQUE2_OPEN = 135.0;
const float CASQUE2_CLOSED = 65.0;

// Map an angle to 0 (open) .. 1 (closed), clamped
float angleToProgress(float angle, float open, float closed) {
  float progress = (angle - open) / (closed - open);
  return constrain(progress, 0.0, 1.0);
}

void setup() {
  Serial.begin(BAUD_RATE);
  sendReady();
  Wire.begin();    // bus matériel : A4/A5
  wire2.begin();   // bus logiciel : D2/D3
}

void loop() {
  // Capteur 1, bus matériel
  Wire.beginTransmission(0x36);
  Wire.write(0x0C);
  Wire.endTransmission();
  Wire.requestFrom(0x36, 2);
  int hi1 = Wire.read();
  int lo1 = Wire.read();

  // Capteur 2, bus logiciel : exactement les mêmes fonctions
  wire2.beginTransmission(0x36);
  wire2.write(0x0C);
  wire2.endTransmission();
  wire2.requestFrom(0x36, 2);
  int hi2 = wire2.read();
  int lo2 = wire2.read();

  // Serial.print(((hi1 << 8) | lo1) * 360.0 / 4096);
  // Serial.print("\t");
  // Serial.println(((hi2 << 8) | lo2) * 360.0 / 4096);

  float raw1 = (hi1 << 8) | lo1;
  float angle1 = raw1 * 360.0 / 4096;
  float progress1 = angleToProgress(angle1, CASQUE1_OPEN, CASQUE1_CLOSED);

  float raw2 = (hi2 << 8) | lo2;
  float angle2 = raw2 * 360.0 / 4096;
  float progress2 = angleToProgress(angle2, CASQUE2_OPEN, CASQUE2_CLOSED);

  Serial.print("type:alternative__key:casque1__raw:");
  Serial.print(raw1);
  Serial.print("__angle:");
  Serial.print(angle1);
  Serial.print("__progress:");
  Serial.println(progress1, 3);

  Serial.print("type:alternative__key:casque2__raw:");
  Serial.print(raw2);
  Serial.print("__angle:");
  Serial.print(angle2);
  Serial.print("__progress:");
  Serial.println(progress2, 3);

  delay(50);

  readSerial();
}

/**
 * Protocol
 */
void sendReady() {
  Serial.print("type:ready__controller:");
  Serial.println(CONTROLLER_NAME);
}

/**
 * Serial input
 */
void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      incomingLine.trim();
      if (incomingLine == "type:ping") sendReady();
      incomingLine = "";
    } else {
      incomingLine += c;
    }
  }
}