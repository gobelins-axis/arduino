// Alternative controller that receives messages from the game.
//
// Same handshake as scripts/AlternativeController: the launcher opens the port
// at 115200 and sends "type:ping"; the board answers
// "type:ready__controller:<name>" within 3 s.
//
// A game sends commands with axis-api:
//   const controller = Axis.getAlternativeController("my-receiver");
//   controller.send({ message: "hello world" });
// and the board receives one line per send(), fields joined by "__":
//   type:command__message:hello world
//
// This example answers every "message" field by sending it back to the game:
//   type:alternative__event:received__message:hello world
// so the round trip shows up in the game (or in axis-tools' alternative page).
// Replace handleCommand() with what your controller should do.
const long BAUD_RATE = 115200;
const char* CONTROLLER_NAME = "my-receiver";

// One incoming line. Longer lines are dropped whole: keep commands short.
const size_t LINE_SIZE = 128;
char line[LINE_SIZE];
size_t lineLength = 0;
bool lineOverflow = false;

/**
 * Protocol: outgoing
 */
void sendReady() {
  Serial.print("type:ready__controller:");
  Serial.println(CONTROLLER_NAME);
}

void sendReceived(const char* message) {
  // Only "type:alternative" lines are forwarded to the page.
  Serial.print("type:alternative__event:received__message:");
  Serial.println(message);
}

/**
 * Protocol: incoming
 */
// Copies the value of field `key` of `command` ("type:command__message:hi")
// into `value`. Returns false when the field is missing.
bool getField(const char* command, const char* key, char* value, size_t valueSize) {
  size_t keyLength = strlen(key);
  const char* field = command;

  while (field) {
    const char* next = strstr(field, "__");
    size_t fieldLength = next ? (size_t)(next - field) : strlen(field);

    if (fieldLength > keyLength && strncmp(field, key, keyLength) == 0 && field[keyLength] == ':') {
      size_t length = fieldLength - keyLength - 1;
      if (length > valueSize - 1) length = valueSize - 1;
      memcpy(value, field + keyLength + 1, length);
      value[length] = '\0';
      return true;
    }

    field = next ? next + 2 : NULL;
  }
  return false;
}

// True when the first field is exactly "type:<type>".
bool isType(const char* command, const char* type) {
  if (strncmp(command, "type:", 5) != 0) return false;
  size_t typeLength = strlen(type);
  if (strncmp(command + 5, type, typeLength) != 0) return false;
  char after = command[5 + typeLength];
  return after == '\0' || (after == '_' && command[6 + typeLength] == '_');
}

/**
 * Commands
 */
void handleCommand(const char* command) {
  char message[64];
  if (getField(command, "message", message, sizeof(message))) sendReceived(message);
}

void handleLine(const char* incoming) {
  if (isType(incoming, "ping")) sendReady();
  else if (isType(incoming, "command")) handleCommand(incoming);
}

/**
 * Serial input
 */
void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();

    if (c == '\r') continue;

    if (c == '\n') {
      line[lineLength] = '\0';
      if (!lineOverflow) handleLine(line);
      lineLength = 0;
      lineOverflow = false;
      continue;
    }

    if (lineLength < LINE_SIZE - 1) line[lineLength++] = c;
    else lineOverflow = true;
  }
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
}
