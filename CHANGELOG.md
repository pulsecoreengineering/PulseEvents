# Changelog

Versions follow semantic versioning: a change that can break a working sketch raises the first
number, new features raise the second, fixes raise the third.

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
