/*
 * DisplayOLED - a knob shown as a number and a bar on an SSD1306 OLED
 *
 * Turn the knob: the number and the bar follow it. While the knob turns, its
 * reading can change a hundred times a second, but the screen is redrawn at
 * most 10 times a second. Each change asks for one redraw 100 ms later, and
 * changes that come in the meantime are drawn by that same redraw. An SSD1306
 * sends its whole screen for every redraw, which takes about 25 ms over I2C,
 * so drawing on every change would leave little time for anything else. The
 * screen also shows how many redraws there have been.
 *
 * Wiring:
 *   - an SSD1306 OLED, 128x64 or 128x32, I2C address 0x3C: GND to GND, VCC to
 *     3.3 V or 5 V, SDA and SCL to the board's SDA and SCL (on an Uno, A4 and
 *     A5)
 *   - a potentiometer: the outer pins to GND and 5 V (3.3 V on a 3.3 V board),
 *     the middle pin to A0
 *
 * Set OLED_HEIGHT to your screen's height. On an Uno, use a 128x32 screen:
 * the library keeps a copy of the screen in RAM, and the 1 KB a 128x64 screen
 * needs does not fit next to everything else on an Uno.
 *
 * Needs the "Adafruit SSD1306" library (Library Manager), which brings the
 * Adafruit GFX library with it.
 */
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <PulseEvents.h>

const uint8_t OLED_HEIGHT = 64;          // 32 for a 128x32 screen
const uint8_t OLED_ADDRESS = 0x3C;       // some screens use 0x3D

enum Sig : SignalId { SIG_KNOB, SIG_REDRAW, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
Adafruit_SSD1306 oled(128, OLED_HEIGHT, &Wire, -1);   // -1: no reset pin

uint16_t knob = 0;                       // the reading, 0 to 1023
unsigned long redraws = 0;
bool redrawWaiting = false;

void changed() {                         // call after changing anything shown
  if (!redrawWaiting) {                  // one redraw, 100 ms after the first change
    redrawWaiting = true;
    events.after(100, SIG_REDRAW);
  }
}

void redraw() {                          // the layout fits a 128x32 screen
  redrawWaiting = false;
  redraws++;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(0, 0);
  oled.print(knob);
  oled.setTextSize(1);
  oled.setCursor(64, 4);
  oled.print(F("redraws "));
  oled.print(redraws);
  oled.drawRect(0, 20, 128, 12, SSD1306_WHITE);                  // the bar's outline
  oled.fillRect(2, 22, (int16_t)(knob * 124UL / 1023), 8, SSD1306_WHITE);
  oled.display();                        // sends the whole screen
}

void onKnob(Arg a) {
  knob = (uint16_t)a.u;
  changed();
}

void setup() {
  Serial.begin(115200);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    Serial.println(F("SSD1306 not found, or not enough RAM for its screen buffer."));
  }
  events.connect(SIG_KNOB, onKnob);
  events.connect(SIG_REDRAW, redraw);
  events.trackAnalog(A0, SIG_KNOB, 4);       // when the reading moves by 4 or more
  changed();                             // draw the screen once
}

void loop() {
  events.update();
}
