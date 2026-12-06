/*
 * DisplayLCD - a thermostat on a 16x2 LCD, redrawn only when something changed
 *
 * The first line shows the temperature, read once a second. The second line
 * shows the set point, which a rotary encoder or the + and - keys change, and
 * whether the heater is on.
 *
 * Drawing on a display is slow, and nothing else runs while it draws. So the
 * slots here never draw: they change a value and call changed(), which marks
 * the line and asks for one redraw 100 ms later. Changes that come in the
 * meantime are drawn by that same redraw. The screen is then redrawn at most
 * 10 times a second, always shows the latest values, and is left alone while
 * nothing changes. Only the lines that changed are drawn again.
 *
 * Wiring:
 *   - a 16x2 LCD with an I2C backpack: GND to GND, VCC to 5 V, SDA and SCL to
 *     the board's SDA and SCL (on an Uno, A4 and A5)
 *   - a TMP36 temperature sensor, flat side towards you: left pin to 5 V,
 *     middle pin to A0, right pin to GND. On a 3.3 V board use 3.3 V, and set
 *     VREF_MV to 3300.
 *   - a rotary encoder (KY-040): CLK to pin 2, DT to pin 3 (on an ESP32 pins
 *     18 and 19, on an ESP8266 pins 14 and 12), + to 5 V and GND to GND.
 *     Without one, type + or - in the Serial Monitor (115200 baud) and press
 *     Enter.
 *
 * Needs the "LiquidCrystal I2C" library by Frank de Brabander (Library
 * Manager). If the screen stays empty, try address 0x3F instead of 0x27, and
 * turn the contrast screw on the backpack.
 */
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t ENC_CLK = 18, ENC_DT = 19;
#elif defined(ESP8266)
const uint8_t ENC_CLK = 14, ENC_DT = 12;
#else
const uint8_t ENC_CLK = 2, ENC_DT = 3;
#endif
const float VREF_MV = 5000;              // 3300 on a 3.3 V board

enum Sig : SignalId { SIG_READ, SIG_TURN, SIG_UP, SIG_DOWN, SIG_REDRAW, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
LiquidCrystal_I2C lcd(0x27, 16, 2);      // I2C address, 16 columns, 2 lines

// What the screen shows. Slots change these; only redraw() talks to the LCD.
float temperature = 0;
int setpoint = 22;
bool heating = false;

const uint8_t LINE_TEMP = 1, LINE_SET = 2;
uint8_t dirty = 0;                       // the lines that changed since the last redraw
bool redrawWaiting = false;

void changed(uint8_t lines) {            // call after changing anything shown
  dirty |= lines;
  if (!redrawWaiting) {                  // one redraw, 100 ms after the first change
    redrawWaiting = true;
    events.after(100, SIG_REDRAW);
  }
}

void redraw() {
  redrawWaiting = false;
  if (dirty & LINE_TEMP) {
    lcd.setCursor(0, 0);
    lcd.print(F("Temp "));
    lcd.print(temperature, 1);
    lcd.print(F(" C     "));             // spaces wipe out a longer old value
  }
  if (dirty & LINE_SET) {
    lcd.setCursor(0, 1);
    lcd.print(F("Set "));
    lcd.print(setpoint);
    lcd.print(heating ? F(" C  heat  ") : F(" C  off   "));
  }
  dirty = 0;
}

void control() {                         // the heater is on below the set point
  bool on = temperature < setpoint;
  if (on != heating) {
    heating = on;
    // digitalWrite(HEATER_PIN, on ? HIGH : LOW);
    changed(LINE_SET);
  }
}

void readSensor() {
  float mv = analogRead(A0) * VREF_MV / 1023;
  float t = (mv - 500) / 10;             // TMP36: 10 mV per degree, 500 mV at 0 C
  if (t != temperature) {
    temperature = t;
    changed(LINE_TEMP);
    control();
  }
}

void setSetpoint(int value) {
  setpoint = constrain(value, 5, 35);
  changed(LINE_SET);
  control();
}

void onTurn(Arg a) { setSetpoint(setpoint + a.i); }   // +1 or -1 per click
void onUp()        { setSetpoint(setpoint + 1); }
void onDown()      { setSetpoint(setpoint - 1); }

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.backlight();
  events.connect(SIG_READ, readSensor);
  events.connect(SIG_TURN, onTurn);
  events.connect(SIG_UP, onUp);
  events.connect(SIG_DOWN, onDown);
  events.connect(SIG_REDRAW, redraw);
  events.every(1000, SIG_READ);              // read the sensor once a second
  events.addEncoder(ENC_CLK, ENC_DT, SIG_TURN);
  events.onKey(Serial, '+', SIG_UP);
  events.onKey(Serial, '-', SIG_DOWN);
  readSensor();
  changed(LINE_TEMP | LINE_SET);         // draw the whole screen once
}

void loop() {
  events.update();
}
