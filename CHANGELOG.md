# Changelog

Versions follow semantic versioning: a change that can break a working sketch raises the first
number, new features raise the second, fixes raise the third.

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
