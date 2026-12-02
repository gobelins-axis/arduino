// V6-LED-DEBUG - find which Teensy pin drives which LED strip, and run swap tests.
//
// Standalone diagnostic sketch, no buttons, no joysticks, no launcher protocol.
// Flash it, open the Arduino IDE serial monitor (newline line ending), watch the
// cabinet. Close the launcher first: it holds the serial port. Reflash V6-LED after.
//
// Modes (type the command in the serial monitor):
//
//   SCAN  (default at boot) lights ONE candidate pin at a time, all 55 pixels
//         green, and prints its number. Watch which strip lights up and note it.
//           scan          restart the automatic scan from the first pin
//           hold          stop on the current pin (it stays lit)
//           n / p         next / previous pin (stops the automatic scan)
//           pin <n>       light only pin <n>, e.g. "pin 24"
//
//   MAP   lights the V6-LED pin map, one colour per strip:
//           1 left = red, 2 right = green, 3 controller 1 = blue, 4 controller 2 = yellow
//           map           show the map
//           swap <a> <b>  swap the pins of strips a and b, e.g. "swap 3 4"  (swap test)
//           set <s> <n>   drive strip s from pin n, e.g. "set 3 28"
//           reset         back to the V6-LED pin map
//
//   off   everything dark          list   candidate pins     help   this text
//
// Reading the results:
//   - Controller 1 strip never lights during a full scan  -> not a pin problem:
//     level shifter channel (OE pin to GND?), dead channel, or strip wiring/power.
//   - It lights on a pin other than 17 (A3)               -> wiring differs from
//     V6-LED: change LED_PINS in V6-LED.ino to the pin you found.
//   - "swap 3 4" drives controller 1's colour (blue) from pin 24, the pin that
//     already works for controller 2:
//       controller 1 lights blue   -> strip is fine, pin 17 / its shifter channel is the problem.
//       controller 1 stays dark    -> the problem is on the strip side (DIN direction, 5V, GND, an LED).
//
// SAFETY: only pins that are NOT inputs in V6-LED are driven. Button pins (0-10)
// are excluded: a button connects its pin to 3.3V, driving it as an output while
// pressed would short it. Joystick pins (19, 20, 22, 23) are excluded too.
// If something else is wired to one of the candidate pins, remove it from the list.

#include <OctoWS2811.h>

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

// Every pin the scan may drive. V6-LED's strips use 14, 25, 17 and 24.
const uint8_t CANDIDATE_PINS[] = {
    11, 12, 13, 14, 15, 16, 17, 18, 21,
    24, 25, 26, 27, 28, 29, 30, 31, 32, 33,
    34, 35, 36, 37, 38, 39, 40, 41,
};
const uint8_t PIN_COUNT = sizeof(CANDIDATE_PINS) / sizeof(CANDIDATE_PINS[0]);

// Longest strip; every pin sends this many pixels (extra pixels are ignored by short strips).
const uint16_t LEDS_PER_PIN = 55;

// 0..255. Keep it low: a full 55-pixel strip is lit during the scan.
const uint8_t BRIGHTNESS = 64;

// Automatic scan timing.
const uint32_t SCAN_ON_MS = 2000;
const uint32_t SCAN_OFF_MS = 500;

const uint8_t SCAN_COLOR[3] = { 0, 255, 0 };

// V6-LED strip map (LED_PINS = { A0, A11, A3, A10 }). Lengths are the physical
// strips (controller 1 has 6 LEDs: W A X I S Home), V6-LED itself declares 5.
const uint8_t STRIP_COUNT = 4;
const uint8_t DEFAULT_STRIP_PINS[STRIP_COUNT] = { 14, 25, 17, 24 };
const uint16_t STRIP_LENGTHS[STRIP_COUNT] = { 51, 51, 6, 5 };
const char* const STRIP_NAMES[STRIP_COUNT] = {
    "left strip", "right strip", "controller 1 buttons", "controller 2 buttons",
};
const char* const STRIP_COLOR_NAMES[STRIP_COUNT] = { "red", "green", "blue", "yellow" };
const uint8_t STRIP_COLORS[STRIP_COUNT][3] = {
    { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 255, 160, 0 },
};

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

const int BUFFER_INTS = (LEDS_PER_PIN * PIN_COUNT * 3 + 3) / 4;
DMAMEM int displayMemory[BUFFER_INTS];
int drawingMemory[BUFFER_INTS];

OctoWS2811 octo(LEDS_PER_PIN, displayMemory, drawingMemory,
                WS2811_GRB | WS2811_800kHz, PIN_COUNT, CANDIDATE_PINS);

enum Mode { MODE_SCAN, MODE_MAP, MODE_OFF };
Mode mode = MODE_SCAN;

uint8_t stripPins[STRIP_COUNT];

uint8_t  scanIndex = 0;
bool     scanAuto = true;
bool     scanLit = false;
uint32_t scanPhaseStartMs = 0;

char     line[48];
uint8_t  lineLength = 0;

// ---------------------------------------------------------------------------
// Setup / loop
// ---------------------------------------------------------------------------

void setup()
{
    Serial.begin(115200);
    const uint32_t start = millis();
    while (!Serial && millis() - start < 2000) {}

    memcpy(stripPins, DEFAULT_STRIP_PINS, sizeof(stripPins));

    octo.begin();
    clearAll();
    pushFrame();

    Serial.println();
    Serial.println("=== V6-LED-DEBUG ===");
    printHelp();
    startScan();
}

void loop()
{
    readSerial();

    if (mode == MODE_SCAN && scanAuto)
    {
        const uint32_t now = millis();
        const uint32_t elapsed = now - scanPhaseStartMs;
        if (scanLit && elapsed >= SCAN_ON_MS)
        {
            scanLit = false;
            scanPhaseStartMs = now;
            renderScan();
        }
        else if (!scanLit && elapsed >= SCAN_OFF_MS)
        {
            scanIndex = (scanIndex + 1) % PIN_COUNT;
            if (scanIndex == 0) Serial.println("--- scan complete, starting over ---");
            lightScanPin();
        }
    }
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

uint8_t scale(uint8_t v)
{
    return (uint8_t)(((uint16_t)v * BRIGHTNESS + 127) / 255);
}

void clearAll()
{
    for (uint32_t i = 0; i < (uint32_t)LEDS_PER_PIN * PIN_COUNT; i++) octo.setPixel(i, 0, 0, 0);
}

void fillPin(uint8_t pinIndex, const uint8_t color[3], uint16_t count)
{
    if (count > LEDS_PER_PIN) count = LEDS_PER_PIN;
    const uint32_t base = (uint32_t)pinIndex * LEDS_PER_PIN;
    for (uint16_t i = 0; i < count; i++)
    {
        octo.setPixel(base + i, scale(color[0]), scale(color[1]), scale(color[2]));
    }
}

void pushFrame()
{
    while (octo.busy()) {}
    octo.show();
}

void renderScan()
{
    clearAll();
    if (scanLit) fillPin(scanIndex, SCAN_COLOR, LEDS_PER_PIN);
    pushFrame();
}

void renderMap()
{
    clearAll();
    for (uint8_t s = 0; s < STRIP_COUNT; s++)
    {
        const int idx = pinIndexOf(stripPins[s]);
        if (idx >= 0) fillPin((uint8_t)idx, STRIP_COLORS[s], STRIP_LENGTHS[s]);
    }
    pushFrame();
}

// ---------------------------------------------------------------------------
// Modes
// ---------------------------------------------------------------------------

void startScan()
{
    mode = MODE_SCAN;
    scanAuto = true;
    scanIndex = 0;
    Serial.printf("Scanning %u pins, %lu ms each. Type \"hold\" to stop on a pin.\r\n",
                  PIN_COUNT, (unsigned long)SCAN_ON_MS);
    lightScanPin();
}

void lightScanPin()
{
    scanLit = true;
    scanPhaseStartMs = millis();
    renderScan();
    Serial.printf("[%2u/%u] pin %-2u %-5s green  %s\r\n", scanIndex + 1, PIN_COUNT,
                  CANDIDATE_PINS[scanIndex], analogLabel(CANDIDATE_PINS[scanIndex]),
                  usageInV6Led(CANDIDATE_PINS[scanIndex]));
}

void selectPin(uint8_t index)
{
    mode = MODE_SCAN;
    scanAuto = false;
    scanIndex = index;
    lightScanPin();
}

void showMap()
{
    mode = MODE_MAP;
    renderMap();
    Serial.println("Strip map:");
    for (uint8_t s = 0; s < STRIP_COUNT; s++)
    {
        const bool changed = stripPins[s] != DEFAULT_STRIP_PINS[s];
        Serial.printf("  strip %u %-21s pin %-2u %-5s %-6s (%u px)%s\r\n", s + 1, STRIP_NAMES[s],
                      stripPins[s], analogLabel(stripPins[s]), STRIP_COLOR_NAMES[s],
                      STRIP_LENGTHS[s], changed ? "  <- changed" : "");
    }
    for (uint8_t a = 0; a < STRIP_COUNT; a++)
        for (uint8_t b = a + 1; b < STRIP_COUNT; b++)
            if (stripPins[a] == stripPins[b])
                Serial.printf("  warning: strips %u and %u share pin %u, only strip %u's colour shows\r\n",
                              a + 1, b + 1, stripPins[a], b + 1);
}

// ---------------------------------------------------------------------------
// Serial commands
// ---------------------------------------------------------------------------

void readSerial()
{
    while (Serial.available())
    {
        const char c = Serial.read();
        if (c == '\r' || c == '\n')
        {
            if (lineLength > 0)
            {
                line[lineLength] = '\0';
                handleCommand(line);
                lineLength = 0;
            }
        }
        else if (lineLength < sizeof(line) - 1)
        {
            line[lineLength++] = c;
        }
    }
}

void handleCommand(char* cmd)
{
    char word[12] = "";
    int a = -1, b = -1;
    sscanf(cmd, "%11s %d %d", word, &a, &b);

    if (!strcmp(word, "scan"))        startScan();
    else if (!strcmp(word, "hold"))
    {
        if (mode != MODE_SCAN) { Serial.println("hold: only in scan mode"); return; }
        scanAuto = false;
        if (!scanLit) lightScanPin();
        else Serial.printf("Holding on pin %u. n / p to move, scan to resume.\r\n", CANDIDATE_PINS[scanIndex]);
    }
    else if (!strcmp(word, "n"))      selectPin((scanIndex + 1) % PIN_COUNT);
    else if (!strcmp(word, "p"))      selectPin((scanIndex + PIN_COUNT - 1) % PIN_COUNT);
    else if (!strcmp(word, "pin"))
    {
        const int idx = pinIndexOf(a);
        if (idx < 0) { printNotCandidate(a); return; }
        selectPin((uint8_t)idx);
    }
    else if (!strcmp(word, "map"))    showMap();
    else if (!strcmp(word, "swap"))
    {
        if (a < 1 || a > STRIP_COUNT || b < 1 || b > STRIP_COUNT || a == b)
        {
            Serial.println("usage: swap <strip> <strip>, strips 1-4, e.g. swap 3 4");
            return;
        }
        const uint8_t tmp = stripPins[a - 1];
        stripPins[a - 1] = stripPins[b - 1];
        stripPins[b - 1] = tmp;
        Serial.printf("Swapped strips %d and %d.\r\n", a, b);
        showMap();
    }
    else if (!strcmp(word, "set"))
    {
        if (a < 1 || a > STRIP_COUNT) { Serial.println("usage: set <strip 1-4> <pin>, e.g. set 3 28"); return; }
        if (pinIndexOf(b) < 0) { printNotCandidate(b); return; }
        stripPins[a - 1] = (uint8_t)b;
        showMap();
    }
    else if (!strcmp(word, "reset"))
    {
        memcpy(stripPins, DEFAULT_STRIP_PINS, sizeof(stripPins));
        Serial.println("Back to the V6-LED pin map.");
        showMap();
    }
    else if (!strcmp(word, "off"))
    {
        mode = MODE_OFF;
        clearAll();
        pushFrame();
        Serial.println("All off.");
    }
    else if (!strcmp(word, "list"))   printList();
    else if (!strcmp(word, "help"))   printHelp();
    else Serial.printf("unknown command \"%s\", type help\r\n", cmd);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

int pinIndexOf(int pin)
{
    for (uint8_t i = 0; i < PIN_COUNT; i++)
        if (CANDIDATE_PINS[i] == pin) return i;
    return -1;
}

const char* analogLabel(uint8_t pin)
{
    static const char* const LABELS[] = {
        "(A0)", "(A1)", "(A2)", "(A3)", "(A4)", "(A5)", "(A6)",
        "(A7)", "(A8)", "(A9)", "(A10)", "(A11)", "(A12)", "(A13)",
    };
    static const char* const HIGH_LABELS[] = { "(A14)", "(A15)", "(A16)", "(A17)" };
    if (pin >= 14 && pin <= 27) return LABELS[pin - 14];
    if (pin >= 38 && pin <= 41) return HIGH_LABELS[pin - 38];
    return "";
}

const char* usageInV6Led(uint8_t pin)
{
    for (uint8_t s = 0; s < STRIP_COUNT; s++)
    {
        if (DEFAULT_STRIP_PINS[s] == pin)
        {
            static char buf[48];
            snprintf(buf, sizeof(buf), "<- V6-LED strip %u (%s)", s + 1, STRIP_NAMES[s]);
            return buf;
        }
    }
    return "";
}

void printNotCandidate(int pin)
{
    Serial.printf("pin %d is not in CANDIDATE_PINS (button/joystick pins are excluded on purpose). Type list.\r\n", pin);
}

void printList()
{
    Serial.print("Candidate pins:");
    for (uint8_t i = 0; i < PIN_COUNT; i++) Serial.printf(" %u", CANDIDATE_PINS[i]);
    Serial.println();
}

void printHelp()
{
    Serial.println("SCAN: scan | hold | n | p | pin <n>");
    Serial.println("MAP : map | swap <a> <b> | set <strip> <pin> | reset");
    Serial.println("      strips: 1 left=red  2 right=green  3 controller 1=blue  4 controller 2=yellow");
    Serial.println("misc: off | list | help");
}
