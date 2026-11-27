// Analog joystick alternative controller for the Axis launcher (ESP32-S3 / C6).
//
// Wiring (2-axis pot joystick module, e.g. KY-023):
//   +5V pin of the module -> ESP32 3V3   (yes, 3V3: the ADC must never see more than 3.3 V)
//   GND                   -> GND
//   VRx                   -> GPIO 5
//   VRy                   -> GPIO 6
//
// Protocol: answers "type:ping" (and announces from setup) with
// "type:ready__controller:<name>", then sends
//   type:alternative__key:joystick__x:<-1000..1000>__y:<-1000..1000>
// only when the stick moves. No keep-alive on purpose: every alternative
// message keeps the machine awake, so a stick at rest must stay silent.
//
// Keep the stick untouched while the board boots: the rest position is
// measured in setup().

const long BAUD_RATE = 115200;
const char* CONTROLLER_NAME = "esp32-joystick";

const int PIN_X = 5;
const int PIN_Y = 6;

// Flip if the debug page shows an axis going the wrong way.
// Convention: right = +x, up = +y.
const bool INVERT_X = false;
const bool INVERT_Y = true;

const int ADC_MAX = 4095;              // 12-bit
const int SAMPLES = 8;                 // averaged per read, ESP32 ADC is noisy
const float SMOOTHING = 0.3;           // low-pass, 0..1 (1 = no smoothing)
const int DEADZONE = 80;               // out of 1000, around the rest position
const int SEND_THRESHOLD = 15;         // out of 1000, minimum change to send
const unsigned long SEND_INTERVAL = 10; // ms, max ~100 messages per second

String incomingLine;
int centerX = ADC_MAX / 2;
int centerY = ADC_MAX / 2;
float smoothX = 0;
float smoothY = 0;
int sentX = 0;
int sentY = 0;
unsigned long lastSend = 0;

/**
 * Protocol
 */
void sendReady() {
  Serial.print("type:ready__controller:");
  Serial.print(CONTROLLER_NAME);
  Serial.print("\r\n");
}

void sendJoystick(int x, int y) {
  Serial.print("type:alternative__key:joystick__x:");
  Serial.print(x);
  Serial.print("__y:");
  Serial.print(y);
  Serial.print("\r\n");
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
    } else if (incomingLine.length() < 64) {
      incomingLine += c;
    }
  }
}

/**
 * Joystick
 */
int readAveraged(int pin) {
  long sum = 0;
  for (int i = 0; i < SAMPLES; i++) sum += analogRead(pin);
  return sum / SAMPLES;
}

// Raw ADC -> -1000..1000 around the measured centre, with deadzone.
// Each side is scaled separately: the centre is rarely at ADC_MAX / 2.
int normalize(int raw, int center, bool invert) {
  float value = raw >= center
    ? (float)(raw - center) / (ADC_MAX - center)
    : (float)(raw - center) / center;
  value = constrain(value * 1000, -1000, 1000);

  if (abs(value) < DEADZONE) return 0;
  // Rescale so the output still starts at 0 right outside the deadzone.
  float sign = value > 0 ? 1 : -1;
  int scaled = sign * (abs(value) - DEADZONE) * 1000 / (1000 - DEADZONE);
  return invert ? -scaled : scaled;
}

void calibrateCenter() {
  long sumX = 0;
  long sumY = 0;
  const int count = 32;
  for (int i = 0; i < count; i++) {
    sumX += readAveraged(PIN_X);
    sumY += readAveraged(PIN_Y);
    delay(2);
  }
  centerX = sumX / count;
  centerY = sumY / count;
}

void updateJoystick() {
  int x = normalize(readAveraged(PIN_X), centerX, INVERT_X);
  int y = normalize(readAveraged(PIN_Y), centerY, INVERT_Y);
  smoothX += (x - smoothX) * SMOOTHING;
  smoothY += (y - smoothY) * SMOOTHING;

  if (millis() - lastSend < SEND_INTERVAL) return;

  // Snap to exact values near rest and at the limits so the last message
  // is always 0 or +-1000, not 3 or 997.
  int outX = abs(smoothX) < 5 ? 0 : constrain(round(smoothX), -1000, 1000);
  int outY = abs(smoothY) < 5 ? 0 : constrain(round(smoothY), -1000, 1000);
  if (abs(outX) > 995) outX = outX > 0 ? 1000 : -1000;
  if (abs(outY) > 995) outY = outY > 0 ? 1000 : -1000;

  bool moved = abs(outX - sentX) >= SEND_THRESHOLD || abs(outY - sentY) >= SEND_THRESHOLD;
  bool settled = (outX != sentX && (outX == 0 || abs(outX) == 1000))
              || (outY != sentY && (outY == 0 || abs(outY) == 1000));
  if (!moved && !settled) return;

  lastSend = millis();
  sentX = outX;
  sentY = outY;
  sendJoystick(outX, outY);
}

/**
 * Lifecycle
 */
void setupSerial() {
  Serial.begin(BAUD_RATE);
  // Native USB: wait for the host to open the port (the launcher pings anyway).
  while (!Serial && millis() < 2000) {}
}

void setup() {
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db); // full 0..3.3 V range
  calibrateCenter();
  setupSerial();
  sendReady();
}

void loop() {
  readSerial();
  updateJoystick();
}
