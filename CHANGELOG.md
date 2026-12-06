# Changelog

Versions follow semantic versioning: a change that can break a working sketch raises the first
number, new features raise the second, fixes raise the third.

## 1.0.0

First release.

- Signals are small numbers, written as a plain enum or an enum class. Slots can be plain
  functions, functions that take the event's value, text or your own data, member functions,
  one function for every signal, or slots that run once. Priorities set the order. `connect()`
  returns a handle for `disconnectSlot()`; `mute()` silences a signal.
- `emit()` queues an event, from `loop()` or from an interrupt with `emitFromISR()`; `update()`
  runs the slots, at most 16 events per call. `emitNow()` runs them at once. `setLatestOnly()`
  keeps one waiting event per signal, and `setUrgent()` gives a signal a queue of its own that
  `update()` empties first.
- Timers: `every()`, `after()`, `schedule()` and `repeat()`, up to about 24 days, with
  `cancel()`, `restart()`, `setPeriod()` and `remaining()`.
- Rules: throttle, condition, debounce, changes only, "only after" dependencies with a time
  limit, and watchdogs that report an event that never came. `msSince()` and `lastValue()` tell
  when a signal last fired and with what value.
- PLC timers, the TON, TOF and TP of IEC 61131-3: `onDelay()`, `offDelay()` and `pulse()`.
- Sequences: steps that wait for signals, time or a condition, written one after the other in
  one function. Chains of timed follow-up events. Recording with non-blocking playback.
- `PEChannel<T, N>` and `PEMailbox<T>` pass data bigger than an event's 4 bytes, safely from
  interrupts and from the other core of an ESP32 or Pico.
- Inputs read in `update()`: buttons with click, long press, double click and repeat, watched
  pins, analog levels and tracking, rotary encoders, row-and-column keypads, Serial keys, and
  commands with numbers typed into the Serial Monitor. `setPinReader()` and `setAnalogReader()`
  read them through I/O expanders and multiplexers.
- Checks: a trace of every event, a diagnostics callback, `printSystemState()` with signal names
  kept in flash, usage peaks for sizing the pools, the slow-slot watch, hooks, and `msUntilNext()`
  for sleeping between events.
- Sizes are picked from the board's RAM, every feature can be switched off in
  `PulseEventsSettings.h`, and a sketch built with other settings than the library fails to
  link instead of corrupting memory. With the default settings it takes 559 B of RAM on an Uno.
- 793 checks in 28 settings combinations, 99.9 % of the library's lines run by the tests. Every
  example runs on a computer with simulated input and is built for seven boards in CI.
