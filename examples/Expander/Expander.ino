/*
 * Expander - buttons on an I2C port expander, read like the board's own pins
 *
 * A PCF8574 module adds 8 inputs over the two I2C wires. The sketch reads all
 * eight every 5 ms and gives PulseEvents a pin reader: pins below 100 are the
 * board's own, and 100 to 107 are the expander's P0 to P7. addButton(),
 * watchPin() and the other inputs then work on expander pins as usual. A
 * 74HC165 shift register or an MCP23017 works the same way: only
 * readExpander() changes.
 *
 * Wiring: the PCF8574 module's SDA and SCL to the board's SDA and SCL, VCC to
 * 5 V (3.3 V on a 3.3 V board), GND to GND, and its address pins A0, A1 and A2
 * to GND (address 0x20). Buttons from P0 and P1 to GND, and one from pin 4 of
 * the board to GND (on an ESP32 use pin 18, on an ESP8266 pin 14).
 *
 * Open the Serial Monitor at 115200 baud. Click or hold a button.
 */
#include <Wire.h>
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t BOARD_BUTTON = 18;
#elif defined(ESP8266)
const uint8_t BOARD_BUTTON = 14;
#else
const uint8_t BOARD_BUTTON = 4;
#endif

const uint8_t EXPANDER = 0x20;           // I2C address of the PCF8574 (0x38 for a PCF8574A)
const uint8_t EXP = 100;                 // the expander's pins are numbered from 100

enum Sig : SignalId { SIG_CLICK, SIG_LONG, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
uint8_t expanderBits = 0xFF;             // the last reading; a 1 is a released button

void readExpander() {
  if (Wire.requestFrom(EXPANDER, (uint8_t)1) == 1) expanderBits = (uint8_t)Wire.read();
}

int readPin(uint8_t pin) {               // every input is read through this
  if (pin >= EXP) return (expanderBits >> (pin - EXP)) & 1;
  return digitalRead(pin);
}

void printButton(Arg pin) {              // each event carries its pin number
  if (pin.u >= EXP) {
    Serial.print(F("P"));
    Serial.print((unsigned long)(pin.u - EXP));
  } else {
    Serial.print(F("pin "));
    Serial.print((unsigned long)pin.u);
  }
}

void onClick(Arg pin) {
  printButton(pin);
  Serial.println(F(": click"));
}

void onLong(Arg pin) {
  printButton(pin);
  Serial.println(F(": long press"));
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.beginTransmission(EXPANDER);
  Wire.write((uint8_t)0xFF);             // a PCF8574 pin written 1 is an input with a pull-up
  if (Wire.endTransmission() != 0) Serial.println(F("No PCF8574 answers at 0x20: check the wiring."));

  events.setPinReader(readPin);              // before adding the inputs
  pinMode(BOARD_BUTTON, INPUT_PULLUP);   // with a reader set, pin modes are yours to set
  events.connect(SIG_CLICK, onClick);
  events.connect(SIG_LONG, onLong);
  events.addButton(EXP + 0, SIG_CLICK, SIG_LONG);
  events.addButton(EXP + 1, SIG_CLICK, SIG_LONG);
  events.addButton(BOARD_BUTTON, SIG_CLICK, SIG_LONG);
  Serial.println(F("Click or hold a button."));
}

void loop() {
  static uint32_t lastRead = 0;
  if (millis() - lastRead >= 5) {        // one I2C read takes about 0.3 ms
    lastRead = millis();
    readExpander();
  }
  events.update();
}
