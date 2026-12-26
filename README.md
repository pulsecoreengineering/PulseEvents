# PulseEvents

PulseEvents helps an Arduino sketch react to things that happen: a button press, a sensor reading,
a timer running out. Instead of a pile of `millis()` checks and flags in `loop()`, you give each
event a name, say which functions should run when it happens, and report it when it does.
PulseEvents then runs those functions for you, one after another, from `loop()`.

It also has ready-made parts for jobs people usually write by hand: read buttons, knobs and
rotary encoders, ignore button bounce, limit how often something can run, do something later or
every few seconds, "only allow B after A", steps that wait for each other, keypads, the on-delay
and off-delay timers of a PLC, commands typed into the Serial Monitor, and an emergency stop that
goes ahead of everything else.

It never uses `new` or `malloc`, and it fits on an Arduino Uno: with the default settings it
takes 568 bytes of RAM, and from about 3.1 KB of flash for a small sketch to 10.5 KB when every
default feature is in use.

## Status

This is version 1.0.0. [CHANGELOG.md](CHANGELOG.md) lists what changed.

- Every change is compiled for Arduino Uno, Mega 2560, Nano Every, ESP32, ESP8266, Raspberry
  Pi Pico and STM32F411RC.
- The tests run on a computer in 28 different settings, with memory error checking turned on.
  With every default feature on that is 793 checks, including a randomized stress test, and they
  run 99.9 % of the library's lines. Each example is also run there, with simulated key presses,
  button presses and analog readings.
- On real hardware, an earlier build of the core passed all 11 SelfTest checks on an Arduino Uno
  and on a classic ESP32 (an ESP32-S board). In the interrupt test, interrupts arrived while the
  main loop sent events into the same queue (2,942 and 41,892 on the Uno, 6,000 and 159,712 on
  the ESP32), and every event was delivered once, in order. The second-core test has not run on
  a board yet, and nothing has run on a Mega, Nano Every, ESP8266, Pico or STM32. Analog pins,
  encoders, repeat buttons, keys, urgent signals, sequences, channels and mailboxes, commands,
  timer control, input readers, PLC timers and keypads have only been tested on the computer so
  far. SelfTest checks the library on your board in about 10 seconds (see
  [Check it on your board](#check-it-on-your-board)).

## Install

PulseEvents is not in the Arduino Library Manager yet.

In the Arduino IDE:

1. On the GitHub page of this repository, click **Code**, then **Download ZIP**.
2. In the Arduino IDE, choose **Sketch > Include Library > Add .ZIP Library** and pick the file.
3. The examples are now under **File > Examples > PulseEvents**.

In PlatformIO, add this to `platformio.ini`:

```ini
lib_deps = https://github.com/pulsecoreengineering/PulseEvents.git
```

## Four words to know

| Word | What it means |
|---|---|
| Signal | A name for something that can happen, like "button pressed". In code it is a number, written as an `enum`. |
| Slot | A normal function that should run when a signal happens. |
| Emit | Reporting that a signal just happened: `events.emit(SIG_BUTTON)`. |
| Update | `events.update()`, called in `loop()`. This is when your slots actually run. |

## Your first sketch

This sketch needs no wiring. It toggles the board's LED when you type `t` in the Serial Monitor.

```cpp
#include <PulseEvents.h>

// 1. Give each event a name. SIG_COUNT stays last (see below the sketch).
enum Sig : SignalId { SIG_TOGGLE, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

// 2. Create the event bus. One is enough for the whole sketch.
PulseEvents events;

// 3. A slot: a normal function that runs when its signal happens.
bool ledOn = false;
void toggleLed() {
  ledOn = !ledOn;
  digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  events.connect(SIG_TOGGLE, toggleLed);   // 4. When SIG_TOGGLE happens, run toggleLed()
}

void loop() {
  if (Serial.read() == 't') {
    events.emit(SIG_TOGGLE);               // 5. Report that it happened
  }
  events.update();                         // 6. Run the slots for everything that happened
}
```

Upload it, open the Serial Monitor at 115200 baud, type `t` and press Enter. (If your board has
no `LED_BUILTIN`, use the pin number of any LED.)

You could call `toggleLed()` directly here. The point of a signal is that the code that notices
an event does not need to know what should happen next. Later you can connect more slots to
`SIG_TOGGLE`, add a rule to it, or emit it from a timer or an interrupt, and the code above stays
the same.

SIG_COUNT is not an event. The compiler numbers the names in an `enum` from 0, so the name at the
end gets the number of names before it: here SIG_TOGGLE is 0 and SIG_COUNT is 1, the number of
signals. Keep it last when you add signals. The `static_assert` line uses it to stop the build if
the sketch has more signals than the board allows (8 on an Uno, see
[Settings](#settings-and-memory)). Without that line the sketch would compile, but `connect()`
would fail for the extra signals and they would never fire. The examples and the snippets below
all end their `enum` with SIG_COUNT for this reason. The SignalCount example shows it at work.

If you prefer a scoped enum, that works the same way, and `connect()` and `emit()` need no casts.
Only the check does, because an enum class value does not turn into a number by itself:

```cpp
#include <PulseEvents.h>

enum class Sig : SignalId { Toggle, Count };
static_assert((int)Sig::Count <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
bool ledOn = false;

void toggleLed() {
  ledOn = !ledOn;
  digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  events.connect(Sig::Toggle, toggleLed);  // no cast needed
}

void loop() {
  if (Serial.read() == 't') {
    events.emit(Sig::Toggle);
  }
  events.update();
}
```

Two things to remember from the start:

- `emit()` only writes the event down. Nothing runs until `events.update()`, so call it in every pass
  of `loop()`.
- Keep `loop()` and your slots fast. A `delay(1000)` anywhere holds up every event for a second.

## Learn it step by step

Each step adds one idea, and each one is a complete sketch: paste it into the Arduino IDE and
upload it. Open the Serial Monitor at 115200 baud to see what it prints.

### 1. Send a value with the event

An event can carry one small value: a whole number, a decimal number or a piece of text.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TEMP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void showTemperature(Arg a) {          // a slot that takes an Arg receives the value
  Serial.print("Temperature: ");
  Serial.println(a.f);
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_TEMP, showTemperature);
  events.emit(SIG_TEMP, Arg::Float(23.5));  // send the value with the event
}

void loop() {
  events.update();                          // showTemperature() runs here
}
```

| To send | Write | Read it in the slot as |
|---|---|---|
| A whole number | `Arg::Int(-5)` | `a.i` |
| A positive whole number | `Arg::Uint(42)` | `a.u` |
| A decimal number | `Arg::Float(23.5)` | `a.f` |
| Text | `Arg::Str("hello")` | `a.s` |
| A pointer to your own data | `Arg::Ptr(&myData)` | `a.p` |

Numbers are copied, so sending a local variable is fine. Text and pointers are not copied: the
text or data must still exist when the slot runs. Text in quotes, like `"hello"`, always does.

Need two numbers at once, a 64-bit number or a `double`? Turn on `PE_ENABLE_WIDE_ARG` (see
[Settings](#settings-and-memory)). The value then grows to 8 bytes and gains `Arg::Pair(x, y)`
(read `a.xy.x` and `a.xy.y`), `Arg::Long` (`a.l`), `Arg::ULong` (`a.ul`) and `Arg::Double` (`a.d`).
On AVR a `double` is the same as a `float`.

### 2. Do something later, or again and again

`every()` emits a signal again and again, and `after()` emits it once after a delay. This is
"Blink" without `delay()`, and it stops blinking after 10 seconds:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_BLINK, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
bool ledOn = false;

void toggleLed() {
  ledOn = !ledOn;
  digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
}

void stopBlinking() {
  events.cancelAll(SIG_BLINK);             // stop the every() timer
  digitalWrite(LED_BUILTIN, LOW);      // and leave the LED off
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  events.connect(SIG_BLINK, toggleLed);
  events.connect(SIG_STOP, stopBlinking);
  events.every(500, SIG_BLINK);            // every 500 ms, the first time 500 ms from now
  events.after(10000, SIG_STOP);           // once, 10 s from now
}

void loop() {
  events.update();                         // the timers are checked here
}
```

Times are in milliseconds and can be up to about 24 days. Both return a handle; pass it to
`events.cancel(handle)` to stop that one timer, or call `events.cancelAll(SIG_BLINK)` to stop every timer
of a signal, as `stopBlinking()` does. Both can send a value as well:
`events.every(1000, SIG_TICK, Arg::Int(1))`.

`schedule()` is the long form, for when the first wait differs from the repeat time:
`events.schedule(SIG_BLINK, 2000, Arg(), true, 500)` waits 2 seconds, then repeats every 500 ms. On an
Uno, 4 timers can run at once.

### 3. Change a timer while it runs

Keep the handle that `every()` or `after()` returns, and you can change that timer later:
`setPeriod()` gives it a new time, and `restart()` makes it wait its whole time again from now.
Here each key typed in the Serial Monitor makes the LED blink twice as fast, and after 5 seconds
without a key it slows down again:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_BLINK, SIG_KEY, SIG_CALM, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
SchedHandle blinkTimer;
SchedHandle calmTimer;
uint32_t blinkMs = 1000;
bool ledOn = false;

void toggleLed() {
  ledOn = !ledOn;
  digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
}

void faster() {
  if (blinkMs > 100) blinkMs /= 2;
  events.setPeriod(blinkTimer, blinkMs);   // the running timer takes the new time
  if (!events.restart(calmTimer))          // wait the whole 5 s again from now, but once
    calmTimer = events.after(5000, SIG_CALM);   // it has fired it is finished: start a new one
  Serial.print("blinking every ");
  Serial.print(blinkMs);
  Serial.println(" ms");
}

void calmDown() {
  blinkMs = 1000;
  events.setPeriod(blinkTimer, blinkMs);
  Serial.println("no key for 5 s: back to 1 s");
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  events.connect(SIG_BLINK, toggleLed);
  events.connect(SIG_KEY, faster);
  events.connect(SIG_CALM, calmDown);
  events.onKey(Serial, 0, SIG_KEY);        // any key
  blinkTimer = events.every(blinkMs, SIG_BLINK);
  calmTimer = events.after(5000, SIG_CALM);
}

void loop() {
  events.update();
}
```

`events.remaining(calmTimer)` tells how many milliseconds are left before the timer fires, or
`PE_NEVER` if it is not running. `events.repeat(3, 200, SIG_BEEP)` fires SIG_BEEP three times, 200 ms
apart, and then stops by itself. A one-shot timer is finished once it has fired, and so is a
`repeat()` timer after its last time. Its handle then no longer works: `restart()` and
`setPeriod()` return false, which is why `faster()` checks. The TimerControl example uses all
four.

### 4. Read a button

A push button does not switch cleanly: for a few milliseconds the contact flickers, so one press
can look like many. `addButton()` deals with that and turns presses into signals.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_CLICK, SIG_HOLD, SIG_DOUBLE, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onClick()  { Serial.println("click"); }
void onHold()   { Serial.println("long press"); }
void onDouble() { Serial.println("double click"); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_CLICK, onClick);
  events.connect(SIG_HOLD, onHold);
  events.connect(SIG_DOUBLE, onDouble);
  events.addButton(2, SIG_CLICK, SIG_HOLD, SIG_DOUBLE);   // button between pin 2 and GND
}

void loop() {
  events.update();                         // the button is read here
}
```

You get a click for a short press, when the button is let go. A long press fires once while the
button is still held after 0.8 seconds, and letting go after it is not a click. Two presses within
0.3 seconds give one double click and no click. Because a click then has to wait 0.3 seconds to be
sure no second press is coming, leave out the double-click signal if you do not need it, and clicks
come straight away. Leave out any signal you do not need: `events.addButton(2, SIG_CLICK)` reports
only clicks.

`events.setButtonTiming(30, 800, 300)` changes the debounce, long-press and double-click times (ms).
Each event carries the pin number (`a.u`), so one slot can serve several buttons. For a switch or
sensor where only the level matters, `events.watchPin(pin, SIG_DOOR)` emits `SIG_DOOR` with `HIGH` or
`LOW` (`a.i`) each time the pin changes and stays changed for the debounce time; set its mode with
`pinMode()` yourself.

For + and - buttons that should keep counting while held, use `addRepeatButton()`:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_UP, SIG_DOWN, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
int value = 0;

void onUp()   { value++; Serial.println(value); }
void onDown() { value--; Serial.println(value); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_UP, onUp);
  events.connect(SIG_DOWN, onDown);
  events.addRepeatButton(4, SIG_UP);       // buttons between pins 4 and 5 and GND:
  events.addRepeatButton(5, SIG_DOWN);     // they fire on the press, then again while held
}

void loop() {
  events.update();
}
```

It fires as soon as the button is pressed, again after half a second of holding, and then every
0.15 seconds until you let go. `events.setRepeatTiming(500, 150)` changes the two times.

`addButton()` and `addRepeatButton()` expect a button between the pin and GND: the pin reads HIGH
at rest and LOW while pressed. Some buttons work the other way round and read HIGH while pressed:
a button wired from the pin to 3.3 V or 5 V, a touch sensor such as the TTP223, or a button module
with its own resistor. Without help, letting go of one of those would count as a press. Tell
PulseEvents after adding the button:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TOUCH, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onTouch() { Serial.println("touched"); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_TOUCH, onTouch);
  events.addButton(4, SIG_TOUCH);          // a touch sensor's output on pin 4
  events.setPressedLevel(4, HIGH);         // this button reads HIGH when pressed
}

void loop() {
  events.update();
}
```

This also switches on the pin's internal pull-down on boards that have one (ESP32, Raspberry Pi
Pico, STM32, SAMD). An Uno, Mega or Nano has none, so add a 10 kΩ resistor from the pin to GND.
A module that drives its own output, like the touch sensor, needs no resistor.

An Uno has room for 3 inputs (buttons, watched pins, analog pins and encoders together), a Mega
for 4 and 32-bit boards for 8. They are read in `update()`, so `loop()` must come round at least
every few milliseconds.

### 5. Read a knob or a sensor

An analog pin gives a number instead of HIGH or LOW: 0 to 1023 on an Uno. `watchAnalog()` turns
it into two signals, one for when the reading rises above a level and one for when it falls below
a lower level. This sketch fills a tank with a pump until a level sensor says it is full:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TANK_FULL, SIG_TANK_OK, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t PUMP_PIN = 7;            // the pump's relay

PulseEvents events;

void stopPump()  { digitalWrite(PUMP_PIN, LOW);  Serial.println("tank full: pump off"); }
void startPump() { digitalWrite(PUMP_PIN, HIGH); Serial.println("tank low: pump on"); }

void setup() {
  Serial.begin(115200);
  pinMode(PUMP_PIN, OUTPUT);
  events.connect(SIG_TANK_FULL, stopPump);
  events.connect(SIG_TANK_OK, startPump);
  events.watchAnalog(A0, SIG_TANK_FULL, 800, SIG_TANK_OK, 700);   // level sensor on A0
}

void loop() {
  events.update();                         // the pin is read here, every 10 ms
}
```

SIG_TANK_FULL fires when the reading rises above 800. It cannot fire again until the reading has
dropped below 700 and SIG_TANK_OK has fired. The gap between the two levels stops a reading that
wobbles around 800 from switching the pump on and off many times a second. If the tank is
already full when the sketch starts, SIG_TANK_FULL fires at the first reading.

The pin is read every 10 ms. Each reading counts for one eighth of an average, so a single noisy
reading moves it only a little. Each event carries the average reading (`a.u`).

To follow a knob, or to show a sensor on a display, `trackAnalog()` sends the reading each time it
has moved by a set amount:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_KNOB, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onKnob(Arg a) {
  Serial.print("knob: ");
  Serial.println(a.u);                 // 0 to 1023
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_KNOB, onKnob);
  events.trackAnalog(A1, SIG_KNOB, 10);    // the first reading, then each move of 10 or more
}

void loop() {
  events.update();
}
```

On an ESP32 the readings go up to 4095. Call `analogReadResolution(10)` in `setup()` to get 0 to
1023, as on an Uno.

### 6. Read a rotary encoder

A rotary encoder is a knob that turns all the way round and clicks as it turns. Common modules
such as the KY-040 have two pins for the turning, marked CLK and DT.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TURN, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
int volume = 0;

void onTurn(Arg a) {
  volume += a.i;                       // +1 one way, -1 the other
  Serial.print("volume: ");
  Serial.println(volume);
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_TURN, onTurn);
  events.addEncoder(2, 3, SIG_TURN);       // CLK on pin 2, DT on pin 3
}

void loop() {
  events.update();                         // the encoder is read here
}
```

SIG_TURN fires once per click. If it counts the wrong way, swap the two pins. Most encoders make 4
signal changes per click; for one that makes 2 or 1, pass that number last:
`events.addEncoder(2, 3, SIG_TURN, 2)`. The module's push button, marked SW, is an ordinary button
for `addButton()`.

The encoder is read in `update()`, so turning it fast while `loop()` is busy can lose clicks. For
a knob turned by hand, a `loop()` without long delays is fast enough.

### 7. Show values on a display

Drawing on a display is slow: a 16x2 LCD takes a few milliseconds per line, and an SSD1306 OLED
about 25 ms for each screen. Nothing else runs while it draws, so a slot that draws on every
change makes the whole sketch slow, and an encoder turned meanwhile loses steps. Keep the drawing
in one place instead. Slots only change values and mark what changed, and the first change asks
for one redraw 100 ms later, which draws everything that changed in the meantime:

```cpp
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <PulseEvents.h>

enum Sig : SignalId { SIG_READ, SIG_TURN, SIG_REDRAW, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
LiquidCrystal_I2C lcd(0x27, 16, 2);    // I2C address (some modules use 0x3F), 16 x 2

// What the screen shows. Slots change these values; only redraw() uses the LCD.
int reading = 0;
int setpoint = 25;

const uint8_t LINE_READING = 1, LINE_SET = 2;
uint8_t dirty = 0;                     // the lines that changed since the last redraw
bool redrawWaiting = false;

void changed(uint8_t lines) {          // call after changing anything shown
  dirty |= lines;
  if (!redrawWaiting) {                // one redraw, 100 ms after the first change
    redrawWaiting = true;
    events.after(100, SIG_REDRAW);
  }
}

void redraw() {
  redrawWaiting = false;
  if (dirty & LINE_READING) {
    lcd.setCursor(0, 0);
    lcd.print("Reading ");
    lcd.print(reading);
    lcd.print("     ");                // spaces wipe out a longer old value
  }
  if (dirty & LINE_SET) {
    lcd.setCursor(0, 1);
    lcd.print("Set     ");
    lcd.print(setpoint);
    lcd.print("     ");
  }
  dirty = 0;
}

void readSensor() {
  int r = analogRead(A0);
  if (r != reading) {
    reading = r;
    changed(LINE_READING);
  }
}

void onTurn(Arg a) {                   // +1 or -1 per click of the encoder
  setpoint += a.i;
  changed(LINE_SET);
}

void setup() {
  lcd.init();
  lcd.backlight();
  events.connect(SIG_READ, readSensor);
  events.connect(SIG_TURN, onTurn);
  events.connect(SIG_REDRAW, redraw);
  events.every(500, SIG_READ);             // read A0 twice a second
  events.addEncoder(2, 3, SIG_TURN);       // encoder CLK on pin 2, DT on pin 3
  changed(LINE_READING | LINE_SET);    // draw the whole screen once
}

void loop() {
  events.update();
}
```

It needs the "LiquidCrystal I2C" library by Frank de Brabander. The screen is redrawn at most 10
times a second, always shows the latest values, and is left alone while nothing changes. Two
quick clicks of the encoder give one redraw of one line. `setThrottle()` would not do here,
because it drops the last change, and neither would `setDebounce()`, which waits until the
changes stop, so a knob that keeps turning would never be shown.

The same pattern works on other displays:

- An OLED with a screen buffer, such as the SSD1306 with the Adafruit or U8g2 library, sends the
  whole screen on every redraw, so keep the limit of 10 a second or lower. Draw everything in
  `redraw()` and skip the `dirty` lines.
- On a TFT, draw only the regions that changed, and never clear the whole screen.
- An e-paper screen takes seconds to refresh but only holds its BUSY pin while it does. If your
  driver can start a refresh without waiting, a sequence can wait for the pin with
  `PE_WAIT_UNTIL(seq, 20000, digitalRead(BUSY_PIN) == LOW)` while the rest keeps running.
- Values from an interrupt or from the other core of an ESP32 go through an `PEMailbox`; the
  slot that reads it calls `changed()`.
- For a menu, keep the menu's position in variables that the encoder and button slots change,
  and draw it in `redraw()`.

The DisplayLCD example is a thermostat on a 16x2 LCD, and DisplayOLED shows a knob on an SSD1306.

### 8. Inputs on an expander

Buttons and switches do not have to sit on the board's own pins. Give PulseEvents a function that
reads a pin, and every input reads through it. Number the extra pins as you like, for example
from 100 up, and pass the board's own pins on to `digitalRead()`. Here the buttons sit on a
74HC165 shift register, which has 8 inputs and needs 3 of the board's pins:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_CLICK, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t LOAD_PIN = 8, CLOCK_PIN = 9, DATA_PIN = 10;   // to the 74HC165's PL, CP and Q7
const uint8_t EXTRA = 100;             // its inputs D0 to D7 are pins 100 to 107

PulseEvents events;
uint8_t extraBits = 0xFF;              // the last reading; 1 = released

void readShiftRegister() {
  digitalWrite(LOAD_PIN, LOW);         // take in all 8 inputs at once
  digitalWrite(LOAD_PIN, HIGH);
  uint8_t bits = 0;
  for (uint8_t i = 0; i < 8; i++) {    // D7 comes out first
    bits = (uint8_t)((bits << 1) | digitalRead(DATA_PIN));
    digitalWrite(CLOCK_PIN, HIGH);
    digitalWrite(CLOCK_PIN, LOW);
  }
  extraBits = bits;
}

int readPin(uint8_t pin) {
  if (pin >= EXTRA) return (extraBits >> (pin - EXTRA)) & 1;
  return digitalRead(pin);             // the board's own pins
}

void onClick(Arg pin) {
  Serial.print("click on pin ");
  Serial.println(pin.u);
}

void setup() {
  Serial.begin(115200);
  pinMode(LOAD_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);
  pinMode(DATA_PIN, INPUT);
  digitalWrite(LOAD_PIN, HIGH);
  events.setPinReader(readPin);            // before adding the inputs
  events.connect(SIG_CLICK, onClick);
  events.addButton(EXTRA + 0, SIG_CLICK);  // buttons from D0, D1 and D2 to GND
  events.addButton(EXTRA + 1, SIG_CLICK);
  events.addButton(EXTRA + 2, SIG_CLICK);
}

void loop() {
  readShiftRegister();                 // all 8 inputs, then update() reads them through readPin()
  events.update();
}
```

The 74HC165 has no pull-up resistors, so each of its inputs needs one (10 kΩ to 5 V). With a
reader set, PulseEvents does not call `pinMode()` for inputs, so set up any of the board's own
pins you use yourself. `setAnalogReader()` does the same for analog pins, for an analog
multiplexer such as the CD74HC4067 or an external converter. An Uno has room for 3 inputs; set
`PE_MAX_INPUTS` for more. The Expander example reads a PCF8574 I2C expander instead.

### 9. Read a keypad

The 4x4 and 3x4 membrane keypads wire their keys in rows and columns, so 16 keys need only 8
pins. `addKeypad()` scans them every 5 ms and fires a signal for each key pressed, carrying the
key's character:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_KEY, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t ROW_PINS[4] = { 9, 8, 7, 6 };   // the keypad's first four wires
const uint8_t COL_PINS[4] = { 5, 4, 3, 2 };   // and the last four

PulseEvents events;

void onKeyPress(Arg a) {
  Serial.print("key ");
  Serial.println((char)a.i);           // '1', 'A', '#' ...
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_KEY, onKeyPress);
  events.addKeypad(ROW_PINS, 4, COL_PINS, 4, "123A456B789C*0#D", SIG_KEY);
}

void loop() {
  events.update();                         // the keypad is scanned here
}
```

The text lists the keys row by row, as they are printed on the keypad; for a 3x4 keypad pass 3
columns and `"123456789*0#"`. A key arrives the same way a key typed with `onKey()` does, so
`events.onKey(Serial, 0, SIG_KEY)` lets the same slot take keys from the Serial Monitor too. A second
signal after the first, as in `addKeypad(ROW_PINS, 4, COL_PINS, 4, keys, SIG_KEY, SIG_KEY_UP)`,
fires when a key is let go. Keys pressed together
are each reported, and a key must read the same for the debounce time (`setButtonTiming()`, 30 ms)
before it counts.

The pin arrays must stay in memory, so make them global. The row pins get their pull-ups
switched on, and the columns are driven LOW one at a time, so they must be the board's own
pins; rows can also be read through `setPinReader()`. A keypad has up to 32 keys. Keypads are on
for every board except chips with 1 KB of RAM or less, and each takes 34 bytes on an Uno. The
Keypad example asks for a code to unlock.

Keys can be held, like buttons. A third signal fires once when a key is still down after the
long-press time (`setButtonTiming()`, 800 ms), carrying the key, as in
`addKeypad(ROW_PINS, 4, COL_PINS, 4, keys, SIG_KEY, PE_NONE, SIG_HOLD)`. `setKeypadRepeat(SIG_KEY,
"AB")` makes A and B fire their press signal again and again while held, like `addRepeatButton()`
(after 500 ms, then every 150 ms, see `setRepeatTiming()`), for up and down keys. A key that repeats
does not fire the hold signal. Hold and repeat follow the key pressed last.

#### A keypad on one analog pin

A keypad can also take a single analog pin. Resistors between its rows and between its columns
make a divider, so each key gives the pin its own reading, and `addAnalogKeypad()` turns the
reading back into the key. You give the keys, the reading of each and the reading with no key
down:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_KEY, SIG_HOLD, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

// 5V to row 1, 4.7k between the rows, 1k between the columns,
// column 4 to A0 and 10k from A0 to GND
const uint16_t LEVELS[16] = { 787, 852, 930, 1023,  578, 613, 652, 696,
                              457, 478, 501, 527,   377, 392, 408, 424 };

PulseEvents events;

void onKeyPress(Arg a) {
  Serial.print("key ");
  Serial.println((char)a.i);
}

void onKeyHold(Arg a) {
  Serial.print("held ");
  Serial.println((char)a.i);
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_KEY, onKeyPress);
  events.connect(SIG_HOLD, onKeyHold);
  events.addAnalogKeypad(A0, "123A456B789C*0#D", LEVELS, 0, SIG_KEY, PE_NONE, SIG_HOLD);
  events.setKeypadRepeat(SIG_KEY, "AB");   // A and B repeat while held
}

void loop() {
  events.update();                         // the pin is read here, every 5 ms
}
```

A reading counts as the key with the nearest level, and it must stay on that key for the debounce
time, so a key that is still being pressed is not taken for another. The levels above are for
those resistors on a 5 V board; resistors are never exact, so measure yours: `trackAnalog(A0,
SIG_READING, 5)` prints each key's reading as you press it. With a pull-up instead of a
pull-down, no key reads the analog maximum (1023 on an Uno), so pass that as the no-key level. Only
one key at a time: two keys pressed together give a reading of their own. Press, release, hold
and repeat work as on a row and column keypad. The AnalogKeypad example sets a number with
repeating up and down keys and saves it when you hold D.

### 10. Keys from the Serial Monitor

`onKey()` turns a key typed in the Serial Monitor into a signal. It helps to test a sketch before
the buttons are wired:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_START, SIG_STOP, SIG_OTHER, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onStart() { Serial.println("start"); }
void onStop()  { Serial.println("stop"); }

void onOther(Arg a) {
  Serial.print("no command for ");
  Serial.println((char)a.i);           // the key that was typed
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_START, onStart);
  events.connect(SIG_STOP, onStop);
  events.connect(SIG_OTHER, onOther);
  events.onKey(Serial, 's', SIG_START);
  events.onKey(Serial, 'x', SIG_STOP);
  events.onKey(Serial, 0, SIG_OTHER);      // every other key
}

void loop() {
  events.update();                         // the keys are read here
}
```

Type `s` and press Enter, and SIG_START fires. The event carries the key (`a.i`). Key 0 catches
every key that has no signal of its own, line endings excepted. An Uno has room for 4 keys, a
Mega for 8 and 32-bit boards for 16.

### 11. Commands with numbers

`onKey()` reads single keys. For commands with values after them, such as `speed 250` or
`goto 10 -2.5`, use `onCommand()`. Its slot gets what was typed after the name as text, and
`argInt()`, `argFloat()` and `argWord()` take that apart:

```cpp
#include <PulseEvents.h>

#if !PE_ENABLE_COMMANDS
#error "Commands are off on this board: put #define PE_ENABLE_COMMANDS 1 in PulseEventsSettings.h"
#endif

enum Sig : SignalId { SIG_SPEED, SIG_GOTO, SIG_HELP, SIG_UNKNOWN, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onSpeed(const char* args) {       // args: what was typed after "speed"
  long rpm = PulseEvents::argInt(args, 0, -1);   // -1 if missing or not a number
  if (rpm < 0) {
    Serial.println("type speed and a number, such as speed 250");
    return;
  }
  Serial.print("speed set to ");
  Serial.println(rpm);
}

void onGoto(const char* args) {
  float x = PulseEvents::argFloat(args, 0);
  float y = PulseEvents::argFloat(args, 1);
  Serial.print("going to ");
  Serial.print(x);
  Serial.print(", ");
  Serial.println(y);
}

void onHelp(const char*) {
  events.printCommands();                  // every command with its help text
}

void onUnknown(const char* line) {     // the whole line
  Serial.print("unknown command: ");
  Serial.println(line);
}

void setup() {
  Serial.begin(115200);
  events.connectString(SIG_SPEED, onSpeed);
  events.connectString(SIG_GOTO, onGoto);
  events.connectString(SIG_HELP, onHelp);
  events.connectString(SIG_UNKNOWN, onUnknown);
  events.onCommand(Serial, "speed", SIG_SPEED, "<rpm>");
  events.onCommand(Serial, "goto", SIG_GOTO, "<x> <y>");
  events.onCommand(Serial, "help", SIG_HELP, "this list");
  events.onUnknownCommand(SIG_UNKNOWN);
}

void loop() {
  events.update();                         // typed lines are read here
}
```

In the Serial Monitor, choose Newline in the menu at the bottom, type `goto 10 -2.5` and press
Enter. Names match in upper or lower case. The parts after the name are separated by spaces and
counted from 0. `argInt()` and `argFloat()` give back the fallback you pass (0 if you pass none)
when a part is missing or is not a number, `argInt()` also reads hex such as `0x1F`, and
`argCount()` tells how many parts there are. The text is only there until the slots return, so
copy out anything you want to keep.

A line can be up to 64 characters on a Mega and 96 on 32-bit boards (`PE_COMMAND_LINE`). A
longer one is dropped and reported with problem code 8. Write `F("speed")` and `F("<rpm>")` to
keep names and help in flash on AVR. Keys mapped with `onKey()` still act on their own while
commands are on, as soon as they are typed, even in the middle of a line, so give them characters
no command uses, such as `!` or `?`. Commands are off on the Uno to save memory, and on for the
Mega, Nano Every and 32-bit boards. The Commands example is a small console with help.

### 12. Ignore bursts (debounce)

`setDebounce()` does the same waiting as a button for any signal, whoever emits it: the signal
fires once, a set time after the last event of a burst, with the last value. Here `loop()` reads a
door switch itself and emits every change, flickers included:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_DOOR, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t DOOR_PIN = 2;            // door switch between pin 2 and GND

PulseEvents events;
int lastLevel = HIGH;

void onDoor(Arg a) {
  Serial.println(a.i == LOW ? "door closed" : "door open");
}

void setup() {
  Serial.begin(115200);
  pinMode(DOOR_PIN, INPUT_PULLUP);
  events.connect(SIG_DOOR, onDoor);
  events.setDebounce(SIG_DOOR, 50);        // fire once, 50 ms after the last change
}

void loop() {
  int level = digitalRead(DOOR_PIN);
  if (level != lastLevel) {
    lastLevel = level;
    events.emit(SIG_DOOR, Arg::Int(level));
  }
  events.update();
}
```

Use it for a sensor that sends many readings in a row, or a switch you read yourself. Buttons
added with `addButton()` are already debounced.

### 13. Limit how often, and when, something runs

A throttle lets a signal through at most once in a given time: `events.setThrottle(SIG_REPORT, 1000)`
lets SIG_REPORT through at most once per second. The first one passes right away; the rest are
dropped until the time is up.

A condition lets a signal through only while a function of yours returns `true`:
`events.setCondition(SIG_START_MOTOR, doorIsClosed)`.

A sensor read on a timer often reports the same value many times in a row.
`events.setChangesOnly(SIG_TEMP)` drops an event that carries the same value as the last one that
fired. The first event always passes.

This sketch uses all three:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_REPORT, SIG_START_MOTOR, SIG_READ, SIG_TEMP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t DOOR_PIN = 2;            // door switch between pin 2 and GND: LOW = closed

PulseEvents events;

bool doorIsClosed() { return digitalRead(DOOR_PIN) == LOW; }

void sendReport()    { Serial.println("report"); }
void startMotor()    { Serial.println("motor started"); }
void readSensor()    { events.emit(SIG_TEMP, Arg::Int(analogRead(A0) / 10)); }
void showTemp(Arg a) { Serial.print("new reading: "); Serial.println(a.i); }

void setup() {
  Serial.begin(115200);
  pinMode(DOOR_PIN, INPUT_PULLUP);
  events.connect(SIG_REPORT, sendReport);
  events.connect(SIG_START_MOTOR, startMotor);
  events.connect(SIG_READ, readSensor);
  events.connect(SIG_TEMP, showTemp);

  events.setThrottle(SIG_REPORT, 1000);                // at most once per second
  events.setCondition(SIG_START_MOTOR, doorIsClosed);  // only while the door is closed
  events.setChangesOnly(SIG_TEMP);                     // only when the reading changes

  events.onKey(Serial, 'r', SIG_REPORT);               // type r a few times quickly
  events.onKey(Serial, 'm', SIG_START_MOTOR);          // type m with the door open, then closed
  events.every(500, SIG_READ);                         // read the sensor twice a second
}

void loop() {
  events.update();
}
```

Debounce and throttle both reduce how often a slot runs, but they behave differently. Debounce
waits for things to go quiet and then fires once with the last value. Throttle fires the first
event at once and ignores the rest for a while. Events that a rule drops are counted:
`events.getBlockedCount(SIG_REPORT)` tells you how many.

### 14. How long ago did it happen

PulseEvents remembers when each signal last fired, and with what value. This sketch warns when a
door has been open for more than a minute:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_DOOR, SIG_CHECK, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t DOOR_PIN = 2;            // door switch between pin 2 and GND: HIGH = open

PulseEvents events;

void checkDoor() {
  bool doorIsOpen = events.lastValue(SIG_DOOR).i == HIGH;   // the level the door last reported
  if (doorIsOpen && events.msSince(SIG_DOOR) > 60000) {
    Serial.println("the door has been open for more than a minute");
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(DOOR_PIN, INPUT_PULLUP);
  events.watchPin(DOOR_PIN, SIG_DOOR);     // SIG_DOOR with HIGH or LOW each time the door moves
  events.connect(SIG_CHECK, checkDoor);
  events.every(1000, SIG_CHECK);
}

void loop() {
  events.update();
}
```

`msSince()` returns `PE_NEVER` if the signal has not fired since the start, and counts up to about
49 days. `lastValue()` returns the value the signal last fired with. A signal fires even when no
slot is connected to it, as SIG_DOOR here. Only events that fire count: one that a rule blocks
changes neither value.

### 15. Allow B only after A (dependencies)

A machine must not run before it has found its home position:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_HOMED, SIG_RUN, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onHomed() { Serial.println("homed"); }
void onRun()   { Serial.println("running"); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_HOMED, onHomed);
  events.connect(SIG_RUN, onRun);
  events.addEventDependency(SIG_RUN, SIG_HOMED);   // SIG_RUN is ignored until SIG_HOMED has happened
  events.onKey(Serial, 'r', SIG_RUN);              // type r: ignored before homing
  events.onKey(Serial, 'h', SIG_HOMED);            // type h, then r again
}

void loop() {
  events.update();
}
```

Two optional values change how long SIG_HOMED counts. With
`events.addEventDependency(SIG_RUN, SIG_HOMED, 5000)` it counts for 5 seconds, and with
`events.addEventDependency(SIG_RUN, SIG_HOMED, 0, true)` each SIG_HOMED allows one SIG_RUN.

`events.unsatisfyDependency(SIG_HOMED)` makes PulseEvents forget that SIG_HOMED happened, and
`events.satisfyDependency(SIG_HOMED)` marks it as happened without emitting it.

An event that a rule blocks does not count as having happened. If SIG_HOMED is throttled and gets
dropped, SIG_RUN stays blocked.

### 16. Notice when something does not happen (watchdogs)

Some faults show up as silence: a valve was told to open, but its limit switch never reports that
it did. A watchdog waits for the second event and complains if it does not come in time.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_VALVE_OPEN, SIG_VALVE_IS_OPEN, SIG_SENSOR_DATA, SIG_FAULT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onFault(Arg a) {
  Serial.print("timed out waiting for signal ");
  Serial.println(a.u);                 // the signal it waited for
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_FAULT, onFault);
  events.addWatchdog(SIG_VALVE_OPEN, SIG_VALVE_IS_OPEN, 2000, SIG_FAULT);
  events.addWatchdog(SIG_SENSOR_DATA, SIG_SENSOR_DATA, 5000, SIG_FAULT);   // at least every 5 s

  events.onKey(Serial, 'o', SIG_VALVE_OPEN);      // type o: the valve is told to open
  events.onKey(Serial, 'l', SIG_VALVE_IS_OPEN);   // type l within 2 s: the limit switch reports
  events.onKey(Serial, 'd', SIG_SENSOR_DATA);     // type d now and then: sensor data
}

void loop() {
  events.update();
}
```

When SIG_VALVE_OPEN fires, a 2 second timer starts. If SIG_VALVE_IS_OPEN fires in time, the
timer stops and nothing else happens. If it does not, SIG_FAULT is emitted once. The fault carries
the number of the signal that never came, so one fault slot can handle several watchdogs.

The second watchdog gives the same signal twice, to check that something keeps happening, like
data from a sensor. Every SIG_SENSOR_DATA restarts the timer, and SIG_FAULT fires if 5 seconds
pass without one. The timer first starts at the first SIG_SENSOR_DATA; call
`events.armWatchdog(SIG_SENSOR_DATA)` in `setup()` to start it at boot instead.
`events.disarmWatchdog(SIG_SENSOR_DATA)` stops waiting, for example when the machine is switched off.

As with dependencies, only events that actually fire count: a blocked SIG_VALVE_OPEN does not
start the timer. An Uno has room for 2 watchdogs, a Mega for 4 and 32-bit boards for 8.

### 17. Timers that follow an input (PLC timers)

A PLC has three timers for inputs that stay on or off for a while, and PulseEvents has them too.
Each follows an input and switches an output:

| Timer | The output turns on | The output turns off | For example |
|---|---|---|---|
| `onDelay` | once the input has stayed on for the time | as soon as the input goes off | an alarm when a door stays open for 10 s |
| `offDelay` | as soon as the input goes on | once the input has stayed off for the time | a fan that runs on for 30 s after the motor stops |
| `pulse` | when the input goes on | the time later, whatever the input does | a 2 s lube pulse each time the spindle starts |

```cpp
#include <PulseEvents.h>

#if !PE_ENABLE_PLC_TIMERS
#error "PLC timers are off on this board: put #define PE_ENABLE_PLC_TIMERS 1 in PulseEventsSettings.h"
#endif

enum Sig : SignalId { SIG_MOTOR, SIG_FAN, SIG_START, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void startMotor() {
  events.emit(SIG_MOTOR, Arg::Int(1));     // the timer's input: 1 is on
  Serial.println("motor on");
}

void stopMotor() {
  events.emit(SIG_MOTOR, Arg::Int(0));     // 0 is off
  Serial.println("motor off");
}

void onFan(Arg on) {                   // 1 when the fan turns on, 0 when it turns off
  Serial.println(on.i ? "fan on" : "fan off");
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_START, startMotor);
  events.connect(SIG_STOP, stopMotor);
  events.connect(SIG_FAN, onFan);
  events.offDelay(SIG_MOTOR, 5000, SIG_FAN, SIG_FAN);   // the fan runs with the motor and 5 s after
  events.onKey(Serial, 's', SIG_START);
  events.onKey(Serial, 'x', SIG_STOP);
}

void loop() {
  events.update();
}
```

Type `s`, then `x`: the fan goes on with the motor and off 5 seconds after it stops. Each event
of the input signal sets the input from its value, where anything but 0 is on, so `watchPin()`
can drive a timer directly: it sends HIGH and LOW. The two signals after the time fire when the
output turns on and when it turns off. Give the same signal twice, as here, and it carries 1 and
0, so one slot handles both, and that signal can be the input of another timer. Leave the second
out if you only need to know when the output turns on.

For an input that is on when its pin is LOW, or one that comes as two signals, give `PE_NONE` as
the input and set it from your own slot with `events.setPlcInput(SIG_FAN, on)`, naming the timer by
its first output signal. For example, a heater that stays more than 20 degrees below its target
for 30 seconds is a fault: `watchAnalog()` sends one signal when the reading drops below the
lower level and another when it rises above the upper one, their slots call `setPlcInput()` with
`true` and `false`, and `events.onDelay(PE_NONE, 30000, SIG_RUNAWAY)` does the rest.
`events.isPlcOn(SIG_FAN)` tells whether an output is on.

A watchdog waits for an event that should come; a PLC timer measures how long an input stays on
or off. Times can be up to about 24 days. PLC timers are off on the Uno and on for the Mega (4
timers, as on the Nano Every) and 32-bit boards (8). The PlcTimers example has all three: a door alarm, a
fan that runs on and a lube pulse.

### 18. One event starts others (chains)

A chain emits other signals when one fires, each after its own delay.

```cpp
#include <PulseEvents.h>

#if !PE_ENABLE_CHAINS
#error "Chains are off on this board: put #define PE_ENABLE_CHAINS 1 in PulseEventsSettings.h"
#endif

enum Sig : SignalId { SIG_START, SIG_VALVE_OPEN, SIG_PUMP_ON, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

SignalId steps[]  = { SIG_VALVE_OPEN, SIG_PUMP_ON };
uint16_t delays[] = { 0, 2000 };       // open the valve now, start the pump 2 s later

void openValve() { Serial.println("valve open"); }
void startPump() { Serial.println("pump on"); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_VALVE_OPEN, openValve);
  events.connect(SIG_PUMP_ON, startPump);
  events.addChain(SIG_START, steps, delays, 2);
  events.onKey(Serial, 's', SIG_START);    // type s to start the sequence
}

void loop() {
  events.update();
}
```

Chains are off on the Uno to save memory, so on an Uno this sketch stops with the message above.
[Changing a setting](#changing-a-setting) shows how to turn them on. Each step's delay can be up
to 65,535 ms.

### 19. Steps that wait (sequences)

Some jobs are a row of steps that each wait for something: open a valve, wait until the tank is
full, close the valve, wait 2 seconds, start the pump. With slots alone, every wait needs a flag
or a state, and the steps end up spread over several functions. A sequence keeps them in order,
in one function:

```cpp
#include <PulseEvents.h>

#if !PE_ENABLE_SEQUENCES
#error "Sequences are off on this board: put #define PE_ENABLE_SEQUENCES 1 in PulseEventsSettings.h"
#endif

enum Sig : SignalId { SIG_FILL, SIG_FULL, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void fillSteps(PESequence& seq) {
  PE_BEGIN(seq);
  Serial.println("valve open");
  PE_AWAIT(seq, 30000, SIG_FULL);      // wait for SIG_FULL, at most 30 s
  Serial.println("valve closed");
  if (seq.timedOut()) {
    Serial.println("not full after 30 s: check the water supply");
    PE_EXIT(seq);                      // the sequence ends here
  }
  PE_DELAY(seq, 2000);                 // wait 2 s
  Serial.println("pump on");
  PE_END(seq);
}

PESequence filling(fillSteps);

void startFilling() {
  events.startSequence(filling);
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_FILL, startFilling);
  events.onKey(Serial, 'f', SIG_FILL);     // f: start filling
  events.onKey(Serial, 'w', SIG_FULL);     // w: the tank is full (a float switch, on a real tank)
}

void loop() {
  events.update();                         // carries the sequence on
}
```

Type `f`, then `w` within 30 seconds. At each wait the function returns, and PulseEvents calls it
again when the wait is over, so it carries on after that line. Meanwhile `loop()` and every
other slot keep running.

| Wait | Ends when |
|---|---|
| `PE_AWAIT(seq, ms, SIG_A, SIG_B)` | one of up to 4 signals fires, or `ms` pass. `seq.signal()` says which one, `seq.arg()` gives its value. |
| `PE_AWAIT_ALL(seq, ms, SIG_A, SIG_B)` | every one of them has fired, in any order, or `ms` pass. |
| `PE_DELAY(seq, ms)` | `ms` have passed. |
| `PE_WAIT_UNTIL(seq, ms, condition)` | the condition is true, checked on every `update()`, or `ms` pass. |

Give `PE_FOREVER` as the time to wait without a limit. After a wait, `seq.timedOut()` is true if
time ran out first. `PE_EXIT(seq)` ends the sequence early, `events.stopSequence(filling)` stops it
from outside at whatever step it is on, and `filling.isRunning()` tells whether it is still
going. Starting a sequence that is running starts it again from the top.

Because the function really returns at every wait, three rules apply:

- A local variable does not keep its value across a wait. Use global or `static` variables for
  anything a later step needs. If a local is declared before a wait in the same block, the
  compiler stops with "jump to case label".
- The `PE_` lines go in the sequence's own function, not in a function it calls, and one per
  line.
- They cannot go inside a `switch` statement of your own. Use `if` and `else` there.

Chains are simpler when the steps only need fixed delays. A sequence can also wait for signals and
conditions and decide what to do next. The Sequence example homes a machine axis with a limit
switch. Sequences are off on the Uno. On the Mega and Nano Every 4 can be started, and 8 on 32-bit
boards (`PE_MAX_SEQUENCES`). Each `PESequence` takes about 22 bytes.

### 20. Events from interrupts

An interrupt function must be short and must not use `Serial`. Inside it, call `emitFromISR()`:
it only writes the event down, and your slots run later in `update()`, where they can do anything.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_PIN, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
unsigned long presses = 0;

void PE_ISR_ATTR onPinChange() {     // PE_ISR_ATTR is required on ESP32/ESP8266, harmless elsewhere
  events.emitFromISR(SIG_PIN);
}

void onPress() {
  presses++;
  Serial.print("presses: ");
  Serial.println(presses);
}

void setup() {
  Serial.begin(115200);
  pinMode(2, INPUT_PULLUP);            // button between pin 2 and GND
  events.connect(SIG_PIN, onPress);
  events.setDebounce(SIG_PIN, 30);         // a button bounces: count each press once
  attachInterrupt(digitalPinToInterrupt(2), onPinChange, FALLING);
}

void loop() {
  events.update();                         // onPress() runs here, not in the interrupt
}
```

`emitFromISR()` is the only PulseEvents function that is safe inside an interrupt. If interrupts
come faster than `loop()` handles them, the queue fills up and extra events are dropped and
counted; `events.droppedEvents()` tells you how many.

When only the newest value matters, such as an encoder position or a sensor reading, call
`events.setLatestOnly(SIG_POSITION)`. At most one event of that signal then waits in the queue: a
new one replaces the value of the waiting one instead of taking another place, so a fast source
cannot fill the queue.

### 21. Urgent events

Events run in the order they were emitted. For an emergency stop that is not good enough: if ten
events are already waiting, the stop waits behind them, and if the queue is full it is lost. Mark
such a signal urgent and it gets a queue of its own, which `update()` empties before it takes the
next normal event:

```cpp
#include <PulseEvents.h>

#if !PE_ENABLE_URGENT
#error "Urgent signals are off on this board: put #define PE_ENABLE_URGENT 1 in PulseEventsSettings.h"
#endif

enum Sig : SignalId { SIG_STEP, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
bool stopped = false;

void PE_ISR_ATTR stopPressed() {
  events.emitFromISR(SIG_STOP);
}

void onStep(Arg a) {
  if (stopped) return;
  Serial.print("step ");
  Serial.println(a.i);
}

void onStop() {
  stopped = true;                      // switch the motors off here
  Serial.println("STOP");
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_STEP, onStep);
  events.connect(SIG_STOP, onStop);
  events.setUrgent(SIG_STOP);              // goes ahead of every normal event waiting
  pinMode(2, INPUT_PULLUP);            // a stop button between pin 2 and GND
  attachInterrupt(digitalPinToInterrupt(2), stopPressed, FALLING);
  for (int i = 1; i <= 5; i++) events.emit(SIG_STEP, Arg::Int(i));
  events.emit(SIG_STOP);                   // emitted last, handled first
}

void loop() {
  events.update();
}
```

It prints only `STOP`: SIG_STOP was emitted last but handled first, and the steps that ran after
it found `stopped` set. An urgent event still waits for the slot that is running when it arrives,
since PulseEvents never breaks into a slot. Urgent works however the signal is emitted: `emit()`,
`emitFromISR()`, a timer, a chain or an input.

The urgent queue has 4 places (`PE_URGENT_QUEUE_SIZE`), and `events.queuedUrgent()` and
`events.peakUrgent()` show how full it is and has been. Keep it for the few signals that must not
wait; if everything is urgent, it is just a second queue. Add `events.setLatestOnly(SIG_STOP)` so a
bouncing contact queues the stop only once. The UrgentStop example shows the difference with a
job of moves and a button on an interrupt. Urgent signals are off on the Uno, and on for the
Mega, Nano Every and 32-bit boards.

### 22. Data bigger than one value (channels and mailboxes)

An event carries 4 bytes. For more, such as a position on three axes, a CAN frame or a set of
readings, use a channel or a mailbox:

- `PEChannel<T, N>` is a queue of up to N values of type T. Each value waits until it is taken
  out.
- `PEMailbox<T>` holds only the newest value of type T. Writing replaces it.

Both copy the value in and out, so neither side keeps a pointer into the other's memory, and both
can be used inside an interrupt and from the other core of an ESP32 or Pico.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_MOVE, SIG_SHOW, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

struct Move {
  long x, y;
  int speed;
};

struct Position {
  long x, y;
};

PulseEvents events;
PEChannel<Move, 4> moves;              // up to 4 moves waiting
PEMailbox<Position> position;          // where the machine is now

void addMove(long x, long y, int speed) {
  Move m = { x, y, speed };
  if (moves.push(m)) events.emit(SIG_MOVE);
  else Serial.println("4 moves are waiting already");
}

void runMove() {
  Move m;
  if (!moves.pop(m)) return;           // the oldest move waiting
  Serial.print("moving to ");
  Serial.print(m.x);
  Serial.print(", ");
  Serial.print(m.y);
  Serial.print(" at speed ");
  Serial.println(m.speed);
  // Drive the motors here. On a real machine the step interrupt
  // would write the position as the axes move.
  Position p = { m.x, m.y };
  position.write(p);
}

void showPosition() {
  Position p;
  if (position.read(p)) {              // only when it changed
    Serial.print("at ");
    Serial.print(p.x);
    Serial.print(", ");
    Serial.println(p.y);
  }
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_MOVE, runMove);
  events.connect(SIG_SHOW, showPosition);
  events.every(500, SIG_SHOW);
  addMove(10, 0, 100);
  addMove(10, 20, 100);
  addMove(0, 0, 200);
}

void loop() {
  events.update();
}
```

It prints the three moves, then `at 0, 0` once: the mailbox kept only the newest position. The
usual pattern is to push the value, emit a signal, and let the slot take out what is waiting.
From an interrupt, push and call `emitFromISR()`, mark the signal with `setLatestOnly()` so a
burst waits as one event, and take out everything in the slot. The Channels example does that
with pulses on a pin.

`push()` returns false when the channel is full, and `dropped()` counts those values. `count()`,
`peak()` and `clear()` do what their names say. A mailbox's `read()` returns true only if the
value changed since the last read; with several readers, each keeps its own place with
`read(value, seen)`. T can be a number or a plain struct of up to 255 bytes. It is copied byte by
byte, so it must not hold pointers to its own data, as a `String` does. Channels and mailboxes
work on every board, the Uno included, with no setting. Each takes the size of its values and a
few bytes more.

### 23. Run the slots right now

`emit()` waits for the next `update()`. `emitNow()` runs the slots immediately, before it returns.
Use it from normal code only, never from an interrupt.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t MOTOR_PIN = 7;

PulseEvents events;

void stopMotor() {
  digitalWrite(MOTOR_PIN, LOW);
  Serial.println("motor stopped");
}

void setup() {
  Serial.begin(115200);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, HIGH);
  events.connect(SIG_STOP, stopMotor);
}

void loop() {
  if (Serial.read() == 'x') {          // type x
    events.emitNow(SIG_STOP);              // the motor is off before this line ends
    Serial.println("after emitNow");
  }
  events.update();
}
```

If slots keep calling `emitNow()` inside each other, PulseEvents stops after 8 levels so the stack
cannot overflow, and `emitNow()` returns `false`.

### 24. More ways to connect slots

Several slots can share one signal. Give a priority as the last value to choose the order: higher
runs first, the default is 5, and equal priorities run in the order you connected them.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_ALARM, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void soundBuzzer() { Serial.println("1. buzzer on"); }
void logAlarm()    { Serial.println("2. alarm logged"); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_ALARM, logAlarm, 1);      // connected first, but runs last
  events.connect(SIG_ALARM, soundBuzzer, 9);   // runs first
  events.onKey(Serial, 'a', SIG_ALARM);        // type a
}

void loop() {
  events.update();
}
```

| To connect | Use | The slot looks like |
|---|---|---|
| A function | `connect(id, fn)` | `void fn()` or `void fn(Arg a)` |
| A method of an object | `connectMethod<Pump, &Pump::onStart>(id, &pump)` | `void Pump::onStart(Arg a)` |
| A function plus your own data | `connectCtx(id, fn, &data)` | `void fn(void* data, Arg a)` |
| A function that takes text | `connectString(id, fn)` | `void fn(const char* text)` |
| One function for every signal | `connectAll(fn)` | `void fn(void* data, SignalId id, Arg a)` |

`disconnect(id, fn)` removes one slot and `disconnect(id)` removes all slots of a signal. Both are
safe to call from inside a slot. A slot connected during an event first runs on the next event. A
slot disconnected during an event stops at once: if it had not run yet, it does not run for this
event. `events.reset()` clears everything; called from inside a slot, it waits until that event has
finished.

`connect()` returns a handle. Keep it to remove exactly that slot later with
`events.disconnectSlot(handle)`. A handle of 0 (`PE_NO_SLOT`) means the slot could not be added.
`events.connectOnce(SIG_READY, startUp)` connects a slot that runs the first time the signal fires and
then removes itself. `events.mute(SIG_X)` makes a signal do nothing until `events.unmute(SIG_X)`; its
slots stay connected.

### 25. Record and play back

PulseEvents can record the events that fire, with their timing, and replay them later. This helps
when you test a sketch: record a sequence once, then replay it as often as you like.

```cpp
#include <PulseEvents.h>

#if !PE_ENABLE_RECORDING
#error "Recording is off on this board: put #define PE_ENABLE_RECORDING 1 in PulseEventsSettings.h"
#endif

enum Sig : SignalId { SIG_BEEP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void beep() {
  Serial.print(millis());
  Serial.println(" ms: beep");
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_BEEP, beep);
  Serial.println("r: record, b: beep, s: stop recording, p: play at double speed");
}

void loop() {
  switch (Serial.read()) {
    case 'r': events.startRecording(); break;
    case 'b': events.emit(SIG_BEEP); break;
    case 's': events.stopRecording(); break;
    case 'p': events.startPlayback(2.0); break;
  }
  events.update();                         // playback runs here
}
```

Playback runs inside `update()`, so the rest of the sketch keeps working while it plays. Recording
is off on the Uno to save memory, so there the sketch stops with the message above;
[Changing a setting](#changing-a-setting) shows how to turn it on.

### 26. Sleep while nothing is due

`events.msUntilNext()` tells you how many milliseconds can pass before `update()` has timed work again:
a schedule, a debounce, a playback step or a watchdog. It returns 0 when there is work right now,
and `PE_NO_DEADLINE` when nothing timed is waiting. While inputs or keys are in use it returns at
most 10, because they must be read. A battery-powered sketch can sleep that long
instead of running `loop()` thousands of times for nothing:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_BLINK, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;
bool ledOn = false;

void toggleLed() {
  ledOn = !ledOn;
  digitalWrite(LED_BUILTIN, ledOn ? HIGH : LOW);
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  events.connect(SIG_BLINK, toggleLed);
  events.every(2000, SIG_BLINK);
}

void loop() {
  events.update();
  uint32_t idle = events.msUntilNext();
  if (idle > 1000) idle = 1000;        // still run the rest of loop() at least once a second
  if (idle > 10) {
    // Nothing is due for `idle` ms. Put your board's sleep call here, for example on an ESP32:
    //   esp_sleep_enable_timer_wakeup(idle * 1000ULL);
    //   esp_light_sleep_start();
  }
}
```

An interrupt can still emit while the board sleeps, as long as the sleep mode you chose wakes on
that interrupt. `update()` runs straight after waking, so the event is handled.

## Examples

The examples follow the steps above. Open them under **File > Examples > PulseEvents**. Most need
no wiring: you type a letter in the Serial Monitor (115200 baud) to make things happen. Buttons
needs a push button, Analog and Sensor a knob (potentiometer), DHT22 and SHT31 their sensor,
Expander a PCF8574 module, DisplayLCD and DisplayOLED their display, and Keypad and
AnalogKeypad a keypad (or keys typed in the Serial Monitor).

| Example | What it shows |
|---|---|
| FirstSketch | The four parts of every sketch: name, bus, connect, emit. |
| SignalCount | Why every list of signals ends with SIG_COUNT, and the check that uses it. |
| Blink | `every()` and `after()`, and stopping a timer. |
| TimerControl | Changing, restarting and checking timers while they run, and a timer that fires 3 times. |
| Buttons | Click, long press and double click from one button (button between pin 2 and GND). |
| Analog | An LED that switches at two levels of a knob, and the knob's reading as it moves. |
| Encoder | A number set with a rotary encoder, two repeat buttons or the + and - keys. |
| Expander | Buttons on a PCF8574 I2C port expander, read like the board's own pins. |
| DisplayLCD | A thermostat on a 16x2 I2C LCD, redrawn only when something changed. Needs "LiquidCrystal I2C". |
| DisplayOLED | A knob as a number and a bar on an SSD1306 OLED, at most 10 redraws a second. Needs "Adafruit SSD1306". |
| Keypad | A code entered on a 4x4 keypad, or in the Serial Monitor, to unlock. |
| AnalogKeypad | A 4x4 keypad on one analog pin: up and down keys that repeat, and a key to hold. |
| Commands | A serial console: commands with numbers, help, and unknown commands. Off on the Uno. |
| Sensor | A reading on a timer, passed on only when it changes, and how long ago it changed. |
| DHT22 | A slow, blocking sensor read kept in one slot on a timer, its values as events, and a watchdog for a dead sensor. Needs the Adafruit "DHT sensor library". |
| SHT31 | A sensor read in two steps with `after()`, so nothing waits for it. Uses I2C (`Wire`). |
| Rules | Throttle, condition and debounce, and counting blocked events. |
| Dependencies | "Run only after homing", with a time limit and a reset. |
| Watchdog | A limit switch that must report in time, and a sensor heartbeat. Uses an enum class. |
| PlcTimers | A door alarm after 10 s open, a fan that runs on after the motor, and a lube pulse. Off on the Uno. |
| Chains | One event starting a timed sequence. Off on the Uno: it says how to turn chains on. |
| Sequence | Homing a machine axis: wait for a limit switch, a time and a pin, written as steps. Off on the Uno. |
| Recording | Recording events and playing them back at normal or double speed. Off on the Uno. |
| LowPower | Sleeping between events with `msUntilNext()`. |
| Diagnostics | The problem callback, names in flash, `printSystemState()`, the peaks and the trace. |
| Settings | Which settings are in use, and whether your `PulseEventsSettings.h` was found. |
| Basic | A small machine with sensors, controlled over Serial. |
| IsrButton | A button on an interrupt, debounced, calling a method of an object. |
| UrgentStop | An emergency stop on an interrupt that goes ahead of a queue of moves. On the Uno it runs without the urgent queue, which shows the difference. |
| Channels | Structs from an interrupt: a channel with every pulse, and a mailbox with the latest count. |
| SelfTest | Checks the library on your board (next section). |

## Check it on your board

The SelfTest example checks PulseEvents on the board you upload it to.

1. Open **File > Examples > PulseEvents > SelfTest** and upload it.
2. Open the Serial Monitor at 115200 baud and wait about 10 seconds.
3. Each line starts with PASS, FAIL, SKIP or INFO. The last line is `RESULT: PASS` or
   `RESULT: FAIL`.

Without any wiring it checks timing, the order of events, what happens when the queue is full,
and debounce. For the interrupt test, connect one jumper wire between these two pins:

| Board | Wire from | to |
|---|---|---|
| Uno, Nano, Mega, Nano Every | pin 9 | pin 2 |
| ESP32 (DevKit, WROOM and ESP32-S boards) | GPIO 18 | GPIO 19 |
| ESP32-S2, S3, C3, C6 | GPIO 4 | GPIO 5 |
| ESP8266 | GPIO 14 (D5) | GPIO 12 (D6) |
| Raspberry Pi Pico | GP15 | GP14 |
| STM32F411 (Nucleo-F411RE, own boards) | PA6 | PA7 |

The first pin then makes a fast on/off signal (PWM) by itself, so interrupts arrive at random
moments while the main loop is busy with PulseEvents. The test checks that no event is lost, doubled
or delivered out of order. If you use other pins, change `PWM_PIN` and `IRQ_PIN` at the top of the
sketch. On boards with two cores (ESP32, Raspberry Pi Pico) a last test needs no wire: the other
core sends 20,000 events while the main loop uses PulseEvents, and the same checks apply. If a
check fails, please report the output together with the name of your board.

Board makers print pin names differently: GPIO 18 can appear as 18, D18, IO18, P18 or G18.

## When something does not work

| What you see | Likely cause |
|---|---|
| Nothing happens | `events.update()` is missing from `loop()`, or something in `loop()` blocks, such as a long `delay()`. |
| Some events are lost | The queue was full. Check `events.droppedEvents()`, call `update()` more often, or make `PE_QUEUE_SIZE` bigger. |
| A signal never fires | A rule blocked it. `events.traceTo(Serial)` shows which one, and `events.getBlockedCount(SIG_X)` how many times. |
| `connect()` returns 0 | All slots are used (`PE_MAX_SLOTS`), or the signal number is too big (`PE_MAX_SIGNALS`, 8 on an Uno). The `static_assert` line from [Your first sketch](#your-first-sketch) catches the second when compiling. |
| Link error `PulseEvents_settings_differ_from_library<...>` | A setting was `#define`d in the sketch. Put it in `PulseEventsSettings.h` instead, see [Changing a setting](#changing-a-setting). |
| A setting has no effect | `PulseEventsSettings.h` is in the wrong place. The Settings example says whether it was found. |

To see what happens, turn on the trace. It prints a line for every event: the time, the signal,
its value, and the rule that stopped it if one did.

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_BUTTON, SIG_REPORT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

const __FlashStringHelper* signalName(SignalId id) {   // names for the trace
  switch (id) {
    case SIG_BUTTON: return F("BUTTON");
    case SIG_REPORT: return F("REPORT");
    default:         return nullptr;
  }
}

void report() { Serial.println("report sent"); }

void setup() {
  Serial.begin(115200);
  events.setNameResolver(signalName);
  events.connect(SIG_REPORT, report);
  events.setThrottle(SIG_REPORT, 1000);    // at most one report per second
  events.addButton(2, SIG_BUTTON);         // button between pin 2 and GND
  events.onKey(Serial, 'r', SIG_REPORT);   // type r twice quickly: the second is blocked
  events.traceTo(Serial);                  // a line for every event; events.traceOff() stops it
}

void loop() {
  events.update();
}
```

Press the button once, then type `r` twice quickly, and it prints:

```
1130 ms  BUTTON (2)
1200 ms  REPORT (114)
report sent
1250 ms  REPORT (114)  blocked: throttle
```

A trace line comes before the output of the slots it runs. Signals appear as numbers (`#3`)
unless you give them names, as `signalName()` does here. The value is printed as a whole number:
2 is the button's pin, and 114 is the code of the key `r`.

To find out about problems as they happen, give PulseEvents a function to call:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TEST, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onProblem(uint8_t code, SignalId id, uint8_t detail) {
  (void)detail;                        // more about some problems; unused here
  Serial.print("PulseEvents problem ");
  Serial.print(code);
  Serial.print(" on signal ");
  Serial.println(id);
}

void setup() {
  Serial.begin(115200);
  events.setDiagnosticsCallback(onProblem);
  events.emit(40);                         // there is no signal 40: prints "PulseEvents problem 4 on signal 40"
}

void loop() {
  events.update();
}
```

| Code | Meaning |
|---|---|
| 1 `PE_DIAG_QUEUE_FULL` | An event was dropped because the queue was full. |
| 2 `PE_DIAG_CHAIN_DEPTH` | A loop of events was stopped (A emits B, B emits A, ...), or `emitNow()` nested too deep. |
| 3 `PE_DIAG_SLOW_SLOT` | A slot took longer than the limit set with `setSlowSlotThreshold()`. |
| 4 `PE_DIAG_BAD_SIGNAL` | A signal number was too big, or another value was out of range, such as the two levels of `watchAnalog()` the wrong way round. |
| 5 `PE_DIAG_POOL_FULL` | No room for another slot, rule, dependency, chain, watchdog, input, key, command, sequence, PLC timer or keypad. |
| 6 `PE_DIAG_SCHED_FULL` | No room for another schedule. |
| 7 `PE_DIAG_WATCHDOG` | A watchdog ran out. The signal number is the one it waited for. |
| 8 `PE_DIAG_LINE_TOO_LONG` | A command line was longer than `PE_COMMAND_LINE` and was dropped. |

`events.printSystemState()` prints an overview to `Serial`: how many slots, schedules, watchdogs,
inputs and keys are in use, how full the queue is, the most of each that was ever in use at once, and how
many events were dropped. Signals appear as numbers unless you give them names. Return
`F("...")` names, and on an Uno they stay in flash instead of using RAM:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_START, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

const __FlashStringHelper* signalName(SignalId id) {
  switch (id) {
    case SIG_START: return F("start");
    case SIG_STOP:  return F("stop");
    default:        return nullptr;
  }
}

void onStart() { }
void onStop()  { }

void setup() {
  Serial.begin(115200);
  events.setNameResolver(signalName);
  events.connect(SIG_START, onStart);
  events.connect(SIG_STOP, onStop);
  events.printSystemState();               // lists "start: 1 slot(s)" and "stop: 1 slot(s)"
}

void loop() {
  events.update();
}
```

## Settings and memory

PulseEvents picks its sizes from the board, so most sketches need no settings at all.

| Preset | Chosen for | Signals | Slots | Queue | Schedules | Watchdogs | Inputs | Keys | RAM | Flash |
|---|---|---|---|---|---|---|---|---|---|---|
| TINY | AVR with up to 2.5 KB RAM: Uno, Nano, Pro Mini, Leonardo, ATtiny | 8 | 12 | 6 | 4 | 2 | 3 | 4 | 568 B | 10.5 KB |
| SMALL | AVR with up to 8 KB RAM: Mega 2560, Nano Every | 16 | 32 | 16 | 8 | 4 | 4 | 8 | 1,705 B | 14.3 KB |
| LARGE | ESP32, ESP8266, Pico, STM32 and other 32-bit boards, bigger AVR | 32 | 64 | 32 | 16 | 8 | 8 | 16 | 4,632 B on Cortex-M | not measured |

RAM is the size of the `PulseEvents` object. Flash is for a small test program that uses every
feature of the preset, every kind of input included, built the way the Arduino IDE builds it
(avr-gcc 7.3, `-Os`, LTO). Features you never call are left out of the build: a sketch that only
connects and emits needs about 3.1 KB on an Uno.

On a chip with 1 KB of RAM or less (ATtiny85, ATtiny84, ATmega8), TINY uses smaller pools: 8
slots, a queue of 4, 2 schedules, 1 watchdog, 2 inputs and 2 keys, and no keypads and no record
of when signals last fired. That takes 358 B and leaves the rest of the RAM for your sketch.

On TINY, chains, recording, performance stats, the slow-slot watch, hooks, urgent signals,
sequences, commands and PLC timers are off. SMALL has everything except performance stats. LARGE has
everything. Watchdogs, inputs, the trace and the
last-fired record are on in all three, and the 8-byte payload is off in all three. On the Uno,
each feature costs this much RAM:

| Feature | RAM | On in TINY |
|---|---|---|
| Core (signals, slots, queue) | 141 B | always |
| Priorities | 12 B | yes |
| Debounce | 37 B | yes |
| Dependencies | 57 B | yes |
| Schedules | 73 B | yes |
| Throttle and condition | 80 B | yes |
| Watchdogs | 25 B | yes |
| Inputs: buttons, pins, analog pins, encoders, keys | 79 B | yes |
| Keypads | 34 B | yes |
| Trace | 4 B | yes |
| Last fired: `msSince`, `lastValue`, changes only | 66 B, 26 B with the throttle on | yes |
| Chains | 23 B | no |
| Recording | 86 B | no |
| Performance stats | 49 B | no |
| Slow-slot watch | 9 B | no |
| Hooks | 4 B | no |
| Urgent signals | 17 B | no |
| Sequences | 9 B, and about 22 B for each `PESequence` | no |
| Commands | 63 B | no |
| PLC timers | 27 B | no |
| 8-byte payload | 84 B | no |

The last-fired record costs less with the throttle on because the throttle then uses it instead
of keeping its own times. With every feature but the 8-byte payload turned on, an Uno uses 846 B.
Channels and mailboxes need no setting: each takes the size of its values and a few bytes more.

### Finding the right sizes

Let your sketch run for a while under real conditions, then print the peaks. Here the sketch's
own work is a tick every 100 ms, and the peaks are printed every 10 seconds:

```cpp
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TICK, SIG_PRINT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

PulseEvents events;

void onTick() { }                      // your sketch's real work goes here

void printPeaks() {
  Serial.print("most events waiting at once: ");
  Serial.println(events.peakQueued());
  Serial.print("most slots connected at once: ");
  Serial.println(events.peakSlots());
  Serial.print("most timers running at once: ");
  Serial.println(events.peakScheduled());
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_TICK, onTick);
  events.connect(SIG_PRINT, printPeaks);
  events.every(100, SIG_TICK);
  events.every(10000, SIG_PRINT);
}

void loop() {
  events.update();
}
```

If a peak reaches its size (`PE_QUEUE_SIZE`, `PE_MAX_SLOTS`, `PE_MAX_SCHEDULED`), make that size
bigger. `events.peakUrgent()` does the same for the urgent queue, and a channel's `peak()` for the
channel. If it stays far below, you can make the size smaller and save RAM. `events.resetPeaks()` starts
measuring again from what is in use now. Rules, dependencies, chains, watchdogs and inputs are
never removed, so `printSystemState()` already shows their highest count.

### Changing a setting

Settings go in a file of their own, `PulseEventsSettings.h`. The library comes with one that
lists every setting, with its default for each preset and a short description: `extras/PulseEventsSettings.h`
in the library folder. Every line starts switched off with `//`. To change a setting, delete the
`//` and change the number:

```cpp
// in PulseEventsSettings.h, not in your sketch
#define PE_ENABLE_CHAINS 1    // chains on, also on an Uno
#define PE_MAX_SLOTS     24   // room for 24 slots
```

In the Arduino IDE, copy the file into your Arduino `libraries` folder, next to the PulseEvents
folder, not inside it:

```
Documents/Arduino/libraries/PulseEventsSettings.h    <- your settings
Documents/Arduino/libraries/PulseEvents/             <- the library
```

The settings then apply to every sketch you build, and they stay when you install a new version of
the library. To see that they took effect, upload the **Settings** example: it says whether it
found your file and prints every setting in use.

In PlatformIO, put the file in your project's `include` folder and add `build_flags = -I include`
to `platformio.ini`. Build flags also work on their own, without the file:

```ini
build_flags = -DPE_ENABLE_CHAINS=1 -DPE_MAX_SLOTS=24
```

With arduino-cli, the file in the `libraries` folder works as in the IDE, or pass build flags as a
build property:

```sh
arduino-cli compile --build-property "compiler.cpp.extra_flags=-DPE_ENABLE_CHAINS=1" ...
```

Do not put these `#define`s in your sketch. The library is compiled separately and would not see
them, and the two parts would disagree about the size of the `PulseEvents` object. PulseEvents
detects this and stops the build with a link error naming `PulseEvents_settings_differ_from_library`.
The settings file avoids that problem because the sketch and the library both read it.

## How it works

- Signals are small numbers, so finding a signal's slots needs no text comparison.
- `emit()` and `emitFromISR()` put the event in a small queue. The queue is protected from
  interrupts for the few instructions it takes to add or remove an event.
- `update()` first runs schedules, debounce, playback, watchdogs, inputs and keys, and checks
  the sequences' time limits, then handles up to 16 queued events (`PE_MAX_EVENTS_PER_UPDATE`),
  so one `update()` cannot hold up `loop()` for long. Before each event it looks at the urgent
  queue, so urgent events go first. Slots never run inside an interrupt.
- A sequence that waits for a signal carries on right after that signal's slots have run.
- Keypads are scanned every 5 ms. PLC timers check their times in `update()`, like schedules,
  and send their outputs as queued events.
- The value sent with an event is 4 bytes (8 with `PE_ENABLE_WIDE_ARG`) and is copied into the queue.
- Buttons, pins and encoders are read on every `update()`. Analog pins are read every 10 ms
  (`PE_INPUT_POLL_MS`), and each reading counts for one eighth of the average.
- For each event the rules are checked in this order: hook, debounce, condition, throttle,
  dependencies, changes only. Only if all of them pass do the slots run.
- If slots keep emitting each other (A emits B, B emits A), PulseEvents stops the loop after 32
  steps (`PE_MAX_CHAIN_DEPTH`) and reports code 2. A scheduled emit starts a new count.

## Limits

- Schedule delays, repeat times, dependency timeouts and watchdog times can be up to about 24 days. Throttle,
  debounce and chain step delays can be up to 65,535 ms.
- A slot cannot be stopped from outside. A slot that waits holds up every other event.
- All signals share one set of slots: `PE_MAX_SLOTS` in total, not per signal.
- The number of signals is fixed when you compile (`PE_MAX_SIGNALS`, at most 250).
- Only `emitFromISR()` is safe inside an interrupt. It saves the interrupt state and puts it back,
  so it never switches interrupts on inside one, on AVR, ESP32, ESP8266, the Raspberry Pi Pico
  and ARM Cortex-M boards (STM32, SAMD, nRF). On any other board it falls back to
  `noInterrupts()` and `interrupts()`, which does. On ESP32 and on the Pico (RP2040, RP2350) it
  is also safe from the other core, and on ESP32 from other tasks. Everything else must be
  called from one place, normally `setup()`, `loop()` and your slots.
- Recording keeps up to 24 events on SMALL and 64 on LARGE.
- Buttons, pins and encoders are read in `update()`, so a `loop()` that blocks for long misses
  short presses and fast turns of an encoder. A button wired to 3.3 V or 5 V needs
  `setPressedLevel(pin, HIGH)`, and on AVR a pull-down resistor.
- `msSince()` counts up to about 49 days and then starts again from 0.
- The trace prints each value as a whole number, so a decimal value (`Arg::Float`) shows as a
  number that means nothing.
- `setLatestOnly()` looks through the queue on each emit of that signal, with interrupts off: at
  most 6 entries on an Uno and 32 on a 32-bit board.
- Names for `printSystemState()` are optional, through `setNameResolver()`. On AVR, return
  `F("...")` names so they stay in flash.
- One `PE_AWAIT` or `PE_AWAIT_ALL` can name up to 4 signals (`PE_SEQ_MAX_WAIT`, at most 8). Local
  variables in a sequence do not keep their value across a wait.
- A command line can be up to 64 characters on SMALL and 96 on LARGE (`PE_COMMAND_LINE`, at most
  250). Commands and `onKey()` read from the same stream.
- A channel holds up to 255 values, and a value in a channel or mailbox can be up to 255 bytes.
- A keypad has up to 32 keys, and its column pins must be the board's own. A one-pin keypad
  reads one key at a time. Hold and repeat follow one key at a time. PLC timer times can be
  up to about 24 days.

## Reference

| Area | Functions |
|---|---|
| Connect | `connect`, `connectOnce`, `connectCtx`, `connectMethod`, `connectString`, `connectAll`, `disconnect`, `disconnectCtx`, `disconnectSlot` |
| Signals | `mute`, `unmute`, `isMuted`, `setLatestOnly`, `isLatestOnly`, `setUrgent`, `isUrgent` |
| Emit | `emit`, `emitFromISR`, `emitNow`, `update`, `msUntilNext` |
| Throttle and condition | `setThrottle`, `setCondition`, `setSignalConstraints`, `getBlockedCount` |
| Debounce | `setDebounce` |
| Dependencies | `addEventDependency`, `addStateDependency`, `addHybridDependency`, `satisfyDependency`, `unsatisfyDependency`, `areDependenciesMet` |
| Timers | `every`, `after`, `schedule`, `repeat`, `cancel`, `cancelAll`, `restart`, `setPeriod`, `remaining` |
| Sequences | `PESequence`, `startSequence`, `stopSequence`, `PE_BEGIN`, `PE_END`, `PE_EXIT`, `PE_AWAIT`, `PE_AWAIT_ALL`, `PE_DELAY`, `PE_WAIT_UNTIL`, `timedOut`, `signal`, `arg`, `isRunning` |
| Channels and mailboxes | `PEChannel` (`push`, `pop`, `count`, `isEmpty`, `capacity`, `peak`, `dropped`, `clear`), `PEMailbox` (`write`, `read`, `version`, `hasValue`) |
| Last fired | `msSince`, `lastValue`, `setChangesOnly`, `isChangesOnly` |
| Chains | `addChain` |
| Watchdogs | `addWatchdog`, `armWatchdog`, `disarmWatchdog`, `isWatchdogArmed` |
| Inputs | `addButton`, `addRepeatButton`, `watchPin`, `setButtonTiming`, `setRepeatTiming`, `setPressedLevel`, `watchAnalog`, `trackAnalog`, `addEncoder`, `onKey`, `setPinReader`, `setAnalogReader` |
| Commands | `onCommand`, `onUnknownCommand`, `printCommands`, `argCount`, `argInt`, `argFloat`, `argWord` |
| Keypads | `addKeypad`, `addAnalogKeypad`, `setKeypadRepeat` |
| PLC timers | `onDelay`, `offDelay`, `pulse`, `setPlcInput`, `isPlcOn` |
| Recording | `startRecording`, `stopRecording`, `clearRecording`, `getRecordingCount`, `isRecording`, `startPlayback`, `startPlaybackScaled`, `stopPlayback`, `isPlaying` |
| Hooks | `setBeforeHook` (can change the value or block the event), `setAfterHook` |
| Checks | `traceTo`, `traceOff`, `setDiagnosticsCallback`, `setNameResolver`, `queuedEvents`, `droppedEvents`, `peakQueued`, `peakSlots`, `peakScheduled`, `queuedUrgent`, `peakUrgent`, `resetPeaks`, `printSystemState`, `getFreeRAM`, `setSlowSlotThreshold`, `wasSlowSlotDetected`, `getLastSlowSlot`, `enablePerformanceMonitoring`, `getStats` |
| Other | `begin` (does nothing, there for habit), `reset` |

Every function is described in `src/PulseEvents.h`. The examples are listed under
[Examples](#examples).

## For contributors

- `make -C test` builds and runs the tests on your computer with AddressSanitizer and UBSan.
- `bash test/matrix.sh` runs them once per preset and once with each feature turned off, and
  checks that a sketch built with different settings than the library fails to link.
- `bash test/coverage.sh` shows how much of `src/PulseEvents.cpp` the tests run (99.9 %) and lists
  every line they do not; it fails below 97 %.
- `bash test/examples.sh` runs every example on your computer with simulated keys, typed lines,
  pins and interrupts, and checks that each prints what its comment says.
- `bash test/readme.sh` checks that every C++ block in this README is a complete sketch that
  builds and runs, with the default and the Uno settings.
- `bash test/avr/measure.sh <mcu> <label> [-D...]` measures RAM and flash with avr-gcc.
- Version numbers live in `library.properties` and `library.json`, which must match, and each
  version needs an entry in `CHANGELOG.md`. CI checks both, and that a release tag such as
  `v1.0.0` matches them. It also runs `arduino-lint` with the Library Manager rules.
- Every warning is an error. The library also builds with `-Wconversion`.
- CI (`.github/workflows/ci.yml`) runs all of the above and compiles every example for the seven
  boards listed under [Status](#status).

## License

MIT. See `LICENSE`.
