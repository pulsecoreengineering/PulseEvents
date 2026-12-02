# Changelog

Versions follow semantic versioning: a change that can break a working sketch raises the first
number, new features raise the second, fixes raise the third.

## 1.3.0

PLC timers, keypads, and examples for displays. Sketches written for 1.0, 1.1 and 1.2 work
unchanged.

- PLC timers, the TON, TOF and TP of IEC 61131-3: `onDelay()` turns its output on once the input
  has stayed on for a time, `offDelay()` turns it off once the input has stayed off for a time,
  and `pulse()` turns it on for a set time when the input goes on. The input is a signal whose
  value says on or off, so `watchPin()` drives a timer directly; `setPlcInput()` sets it from
  your own code, and `isPlcOn()` reads the output. Outputs are emitted as events, and one signal
  for both edges carries 1 and 0, so timers can feed each other. Switch:
  `SS_ENABLE_PLC_TIMERS`; size: `SS_MAX_PLC_TIMERS` (4 on SMALL, 8 on LARGE).
- `addKeypad()` scans a keypad of rows and columns, such as the 4x4 and 3x4 membrane keypads,
  every 5 ms. Each key fires a signal carrying its character, as `onKey()` does, with an
  optional signal when it is let go. Keys are debounced, keys pressed together are each
  reported, and the rows can be read through `setPinReader()`. Switch: `SS_ENABLE_KEYPADS`
  (it needs the inputs); size: `SS_MAX_KEYPADS`.
- Keypads are on for every preset except chips with 1 KB of RAM or less. PLC timers are on for
  SMALL and LARGE and off for TINY.
- RAM with the default settings: 559 B on an Uno (534 B in 1.2.0), of which the keypad takes
  25 B; 1,696 B on a Mega (1,618 B); 4,612 B on 32-bit boards (4,416 B). Switched on, PLC timers
  cost 27 B on an Uno.
- New examples PlcTimers (a door alarm, a fan that runs on and a lube pulse), Keypad (a code to
  unlock, from a keypad or the Serial Monitor), DisplayLCD (a thermostat on a 16x2 I2C LCD) and
  DisplayOLED (a knob on an SSD1306). The README has a step for each, and the display step
  explains how to draw only when something changed, at most 10 times a second.
- The host example runner can press keypad keys, and has stand-ins for the "LiquidCrystal I2C"
  and "Adafruit SSD1306" libraries that report what is on the screen and how often it was drawn.
  CI builds the display examples for all seven boards.
- 793 checks in 28 settings combinations, 99.9 % of the library's lines run by the tests.

## 1.2.0

Six features for bigger projects such as machine controllers: urgent signals, sequences,
channels and mailboxes, commands with numbers, timer control, and inputs read through your own
function. Sketches written for 1.0 and 1.1 work unchanged.

- `setUrgent(SIG_STOP)` gives a signal a queue of its own, which `update()` empties before it
  takes the next normal event. An emergency stop then waits at most for the slot that is
  running, and a full normal queue cannot keep it out. It works with `emit()`, `emitFromISR()`,
  timers, chains and inputs, and together with `setLatestOnly()`. `queuedUrgent()` and
  `peakUrgent()` show how full the urgent queue is. Switch: `SS_ENABLE_URGENT`; size:
  `SS_URGENT_QUEUE_SIZE`.
- Sequences: steps that wait, written one after the other in one function. `SS_AWAIT` waits for
  one of up to 4 signals, `SS_AWAIT_ALL` for all of them, `SS_DELAY` for a time and
  `SS_WAIT_UNTIL` for a condition, each with a time limit or `SS_FOREVER`. `timedOut()`,
  `signal()` and `arg()` tell how a wait ended. `startSequence()`, `stopSequence()` and
  `SS_EXIT` start and end them. No heap and no stack per sequence: each `SSSequence` takes about
  22 bytes. Switch: `SS_ENABLE_SEQUENCES`; sizes: `SS_MAX_SEQUENCES`, `SS_SEQ_MAX_WAIT`.
- `SSChannel<T, N>` is a queue of N values of any plain type, and `SSMailbox<T>` keeps only the
  newest value. Both copy the data in and out and are safe from interrupts and from the other
  core of an ESP32 or Pico, for data bigger than the 4-byte value of an event. They need no
  setting and work on every board.
- `onCommand(Serial, "goto", SIG_GOTO)` runs a command typed in the Serial Monitor, with the rest
  of the line as text. `argInt()`, `argFloat()`, `argWord()` and `argCount()` take it apart.
  `onUnknownCommand()` catches every other line, and `printCommands()` lists the commands with
  their help. Names and help can be `F("...")` text in flash. A line that is too long is dropped
  and reported with the new problem code 8, `SS_DIAG_LINE_TOO_LONG`. Switch: `SS_ENABLE_COMMANDS`
  (it needs the inputs); sizes: `SS_MAX_COMMANDS`, `SS_COMMAND_LINE`.
- Timer control: `restart()` makes a timer wait its whole time again, `setPeriod()` gives a
  running timer a new time, `remaining()` tells how long until it fires, and
  `repeat(3, 200, SIG_BEEP)` fires a set number of times.
- `setPinReader()` and `setAnalogReader()` read every input through your own function, so
  buttons, pins, encoders and analog inputs work on I/O expanders, shift registers and
  multiplexers. With a reader set, the library leaves `pinMode()` to the sketch.
- `update()` now reads up to 64 typed characters at a time, of which up to 8 can fire keys. In
  1.1 it read 8 characters.
- Urgent signals, sequences and commands are on for SMALL and LARGE and off for TINY. Each can
  be switched on for TINY in `SignalSlotSettings.h`, which lists the new settings, and the
  Settings example prints them.
- RAM with the default settings: 534 B on an Uno (522 B in 1.1.0), 1,618 B on a Mega (1,436 B),
  4,416 B on 32-bit boards (3,960 B). On the Uno, the 12 bytes pay for the two readers and the
  count of `repeat()`. Switched on there, urgent signals cost 17 B, sequences 9 B and commands
  63 B.
- New examples UrgentStop, Sequence, Channels, Commands, TimerControl and Expander. Sequence
  homes a machine axis with a limit switch, and UrgentStop runs on the Uno without the urgent
  queue to show the difference it makes. The README has a step for each feature, each a complete
  sketch.
- The host example runner can now type whole lines, call an interrupt when a pin changes, and
  let pins change during `delay()`, as on a board.
- 731 checks in 25 settings combinations, 99.9 % of the library's lines run by the tests.

## 1.1.0

New inputs, shorter timer calls, a trace, and a record of when each signal last fired. Sketches
written for 1.0 work unchanged.

- `watchAnalog()` emits one signal when an analog reading rises above a level and another when it
  falls below a lower one, with the gap between them keeping a wobbling reading from firing over
  and over. `trackAnalog()` sends the reading each time it moves by a set amount. Analog pins are
  read every 10 ms and averaged.
- `addEncoder()` reads a rotary encoder and emits +1 or -1 per click. A missed step or a bouncing
  contact does not shift later clicks.
- `addRepeatButton()` fires on the press and again while the button is held, with
  `setRepeatTiming()` for the two times. `setPressedLevel(pin, HIGH)` handles buttons and modules
  that read HIGH when pressed, and switches on the pin's pull-down where the board has one.
- `onKey(Serial, 'r', SIG_REPORT)` turns a key typed in the Serial Monitor into a signal.
- `every(ms, sig)` and `after(ms, sig)` are short forms of `schedule()`.
- `traceTo(Serial)` prints a line for every event, with the rule that blocked it if one did.
  Switch: `SS_ENABLE_TRACE`.
- `msSince()` and `lastValue()` tell when a signal last fired and with what value.
  `setChangesOnly()` drops an event that carries the same value as the last one. Switch:
  `SS_ENABLE_LAST_FIRED`. The throttle shares this record instead of keeping its own times.
- Settings now go in a file of their own, `SignalSlotSettings.h`, placed next to the SignalSlot
  folder in the Arduino libraries folder (or on the include path in PlatformIO). The sketch and
  the library both read it, and it survives library updates. `extras/SignalSlotSettings.h` is a
  template that lists every setting with its defaults, and the new Settings example prints the
  settings in use and whether the file was found.
- New size `SS_MAX_KEYS` (4, 8 or 16). TINY now has room for 3 inputs instead of 2.
- On chips with 1 KB of RAM or less (ATtiny85, ATtiny84, ATmega8), TINY uses smaller pools and
  no last-fired record: 350 B instead of 453 B in 1.0.1.
- ESP8266: `emitFromISR()` now saves and restores the interrupt level. It used the
  `noInterrupts()`/`interrupts()` fallback, which switched interrupts back on inside the
  interrupt that called it.
- Diagnostic code 4 now also covers values out of range, such as `watchAnalog()` levels the wrong
  way round.
- RAM with the default settings: 522 B on an Uno (453 B in 1.0.1), 1,436 B on a Mega (1,345 B),
  3,960 B on 32-bit boards (3,760 B).
- STM32: every example is built for the STM32F411RC in CI, `setPressedLevel()` uses the STM32's
  internal pull-down, and SelfTest uses PA6 and PA7 for its interrupt wire.
- Every example checks when compiling that its signals fit the board (`static_assert` on the
  `SIG_COUNT` at the end of its `enum`), and the README explains what `SIG_COUNT` is for. The
  SignalCount example shows it at work.
- Every code block in the README is now a complete sketch that can be pasted and uploaded as it
  is. CI builds and runs each one.
- New examples Analog, Encoder, Sensor, Settings, SignalCount, DHT22 and SHT31. DHT22 shows how
  to live with a sensor whose read blocks, and SHT31 how to split a read into two steps with
  `after()` so nothing waits. Blink uses `every()` and `after()`, and Diagnostics
  reads its keys with `onKey()` and can turn the trace on.
- 532 checks in 21 settings combinations, 99.7 % of the library's lines run by the tests.

## 1.0.1

Fixes and a smaller build. Sketches written for 1.0.0 work unchanged.

- A schedule handle could match a new schedule after 256 reuses of the same entry, so `cancel()`
  with an old handle stopped the wrong one. Handles now repeat only after 16,384 reuses on an Uno
  and 4,096 on 32-bit boards. This costs 1 byte of RAM per schedule entry on AVR.
- `emitFromISR()` is now safe from the second core of the Raspberry Pi Pico (RP2040, RP2350),
  through a hardware spinlock. SelfTest gains a test for the second core on ESP32 and Pico.
- Playback speed is kept in 1/256 steps instead of a `float`, which takes 488 bytes off the flash
  of an AVR sketch that uses recording. `startPlaybackScaled()` takes the speed in those steps.
- Tests for five calls that had none, found by a coverage report that now runs in CI and shows
  99.8 % of the library's lines being run by the tests.

## 1.0.0

First release.

- Signals are small numbers, written as a plain enum or an enum class. Slots can be plain
  functions, functions that take the event's value or your own data, member functions, one
  function for every signal, or slots that run once. `connect()` returns a handle for
  `disconnectSlot()`.
- `emit()` queues an event, from `loop()` or from an interrupt with `emitFromISR()`; `update()`
  runs the slots, at most 16 events per call. `emitNow()` runs them at once.
- Rules: throttle, condition, debounce, "only after" dependencies with a time limit, watchdogs
  that report an event that never came, mute, and keep-only-the-latest.
- Schedules (once or repeating, up to about 24 days), chains of timed follow-up events, and
  recording with non-blocking playback.
- Buttons with click, long press and double click, and debounced pin watching, read in
  `update()`.
- `msUntilNext()` for sleeping between events, and usage peaks for sizing the queue and pools.
- A diagnostics callback, and `printSystemState()` with signal names kept in flash.
- Sizes are picked from the board's RAM, every feature can be switched off, and a sketch built
  with other settings than the library fails to link instead of corrupting memory.
- Tested on a computer in 19 settings combinations with AddressSanitizer and UBSan, each example
  run there with simulated input, and every example built for Arduino Uno, Mega 2560, Nano Every,
  ESP32, ESP8266 and Raspberry Pi Pico. On hardware, SelfTest passed all 11 checks, the
  interrupt test included, on an Arduino Uno and a classic ESP32; it has not been run on other
  physical boards yet.
