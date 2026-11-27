// Minimal alternative controller for the Axis launcher.
// Handshake: the launcher opens the port at 115200 and sends "type:ping";
// the board answers "type:ready__controller:<name>" within 3 s.
const long BAUD_RATE = 115200;
const char* CONTROLLER_NAME = "my-controller";
const unsigned long TICK_INTERVAL = 1000;

String incomingLine;
unsigned long lastTick = 0;

/**
 * Protocol
 */
void sendReady() {
  Serial.print("type:ready__controller:");
  Serial.println(CONTROLLER_NAME);
}

void sendTick() {
  // Only "type:alternative" lines are forwarded to the page.
  Serial.println("type:alternative__event:tick");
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

/**
 * Tick
 */
void updateTick() {
  if (millis() - lastTick < TICK_INTERVAL) return;
  lastTick = millis();
  sendTick();
}

/**
 * Lifecycle
 */
void setupSerial() {
  Serial.begin(BAUD_RATE);
  // Wait for the host to open the port.
  while (!Serial && millis() < 2000) {}
}

void setup() {
  setupSerial();
  sendReady();
}

void loop() {
  readSerial();
  updateTick();
}