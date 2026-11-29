# SignalSlot 4.0

A tiny static event bus with a rules layer for microcontrollers. No heap, no STL, no virtual calls.
Fits a 2 KB Arduino Uno (about 350 bytes of RAM in the default preset).

Most embedded event libraries are plain publish/subscribe. SignalSlot also handles the things you
usually hand-roll with `millis()`: debounce, rate limiting, "X only after Y", delayed and repeating
emits, follow-up chains, and record/playback for testing.

## Quick start

```cpp
#include <SignalSlot.h>

enum Sig : SignalId { SIG_BUTTON, SIG_TICK, SIG_COUNT };
SignalSlot ss;

void onButton()      { /* ... */ }
void onTick(Arg a)   { Serial.println(a.i); }

void SS_ISR_ATTR isr() { ss.emitFromISR(SIG_BUTTON); }   // safe in an interrupt

void setup() {
  ss.connect(SIG_BUTTON, onButton);
  ss.connect(SIG_TICK, onTick);
  ss.setDebounce(SIG_BUTTON, 30);                    // once, 30 ms after the last bounce
  ss.schedule(SIG_TICK, 1000, Arg::Int(1), true, 1000);
  attachInterrupt(digitalPinToInterrupt(2), isr, FALLING);
}

void loop() { ss.update(); }                         // dispatches everything
```

## How it works

* Signals are small integer ids (an `enum`). Lookup is an array index, not a string compare.
* `emit()` and `emitFromISR()` put the event in a ring buffer. `update()` (call it from `loop()`)
  runs the scheduler, debounce and playback, then dispatches up to `SS_MAX_EVENTS_PER_UPDATE` events.
  Slots therefore never run in interrupt context, and emit-inside-a-slot cannot overflow the stack.
* `emitNow()` is the synchronous version (main context only). Nesting stops at `SS_MAX_NESTING`
  (default 8) levels, since every level uses stack.
* Emits caused by one event (a slot emits B, B's slot emits C, ...) are cut off after
  `SS_MAX_CHAIN_DEPTH` hops (default 32) with `SS_DIAG_CHAIN_DEPTH`, which stops accidental
  A->B->A cycles. Queued hops use no stack. A scheduled emit starts a fresh count.
* A payload (`Arg`, 4 bytes: int, uint, float, string pointer or pointer) is copied into the queue, so
  it can never dangle. `Arg::Str` / `Arg::Ptr` point at memory you keep alive.

### Slots

| Call | Slot signature |
|---|---|
| `connect(id, fn)` | `void fn()` |
| `connect(id, fn)` | `void fn(Arg)` |
| `connectCtx(id, fn, ctx)` | `void fn(void* ctx, Arg)` |
| `connectMethod<T,&T::m>(id, &obj)` | `void T::m(Arg)` |
| `connectAll(fn, ctx)` | `void fn(void* ctx, SignalId, Arg)` (wildcard, told which signal fired) |

Higher priority runs first; equal priority runs in connect order. Connecting or disconnecting from
inside a slot is safe (it takes effect after the current event). So is `reset()`: called from a slot,
it waits until the current event has finished, then clears everything, including queued events.

### Rules and their order

For each event: hook, debounce, condition, throttle, dependencies, then fire.

| Rule | Call | Meaning |
|---|---|---|
| Debounce | `setDebounce(id, quietMs)` | True trailing-edge: fires once, `quietMs` after the last emit, with the last payload |
| Throttle | `setThrottle(id, minMs)` | At most once per `minMs`; the first emit after boot always passes |
| Condition | `setCondition(id, fn)` | Only fires while `fn()` is true |
| Dependency | `addEventDependency(id, prereq, timeoutMs, consume)` | Only after `prereq` fired; optional expiry; optionally used up each time |
| | `addStateDependency(id, fn)` / `addHybridDependency(...)` | State-based / both |
| Schedule | `schedule(id, delayMs, arg, repeat, intervalMs)` | Returns a handle; finished entries are recycled; `cancel(h)`, `cancelAll(id)` |
| Chain | `addChain(trigger, sigs, delays, n)` | When `trigger` fires, queue / schedule follow-ups |
| Record | `startRecording()`, `startPlayback(speed)` | Playback is non-blocking, driven by `update()` |

**An event blocked by a rule does not count as having happened**: it does not satisfy prerequisites,
trigger chains or get recorded. `getBlockedCount(id)` tells you how many were blocked.

## Interrupts: what is safe

* `emitFromISR()` is safe from an ISR (short critical section around the queue). It never calls your
  diagnostics callback; check `droppedEvents()` instead.
* Mark your own ISRs `SS_ISR_ATTR`. On ESP8266, and on ESP32 when the core runs ISRs from IRAM,
  handlers and everything they call must be in IRAM; the library already places `emitFromISR()`
  there. Elsewhere the macro is empty.
* Everything else (`emit`, `connect`, `update`, rules) is main-context only.
* Don't emit at kHz rates from an ISR: the queue is small by design. Debounce noisy inputs, and size
  `SS_QUEUE_SIZE` for your burst.

## Memory (measured)

RAM is the size of one `SignalSlot` object. Measured with avr-gcc 7.3 (`-Os`) and arm-none-eabi-g++ 13,
see `test/avr/measure.sh`. Flash is the library code for a representative program and excludes
`printSystemState()` (which pulls in Arduino's `Print`).

| Preset (auto-selected) | Target | RAM | Flash |
|---|---|---|---|
| `SS_PRESET_TINY` | AVR up to 2.5 KB RAM: Uno, Nano, Pro Mini, Leonardo, ATtiny | **351 B** | ~4.7 KB |
| `SS_PRESET_SMALL` | AVR up to 8 KB RAM: Mega 2560, Nano Every | 1,144 B | ~7.1 KB |
| `SS_PRESET_LARGE` | Larger AVR, ESP32, ARM (32-bit) | 3,496 B (Cortex-M) | n/a |

On AVR the preset follows the chip's SRAM size. On parts with 1 KB of RAM or less (ATtiny85,
ATmega8) the TINY preset still takes a large share, so trim the sizes below with build flags.

Uno preset, cost of each feature (turn off with `-DSS_ENABLE_X=0`):

| Feature | RAM |
|---|---|
| Core only (all optional features off) | 121 B |
| Priorities | 12 B |
| Debounce | 37 B |
| Dependencies | 49 B |
| Scheduling | 52 B |
| Throttle / condition | 80 B |

Off by default on Uno, cost if you turn them on: chains +23 B, recording +88 B, performance stats
+49 B, slow-slot watch +8 B, hooks +4 B. Everything on: 523 B.

Every size is a macro (`SS_MAX_SLOTS`, `SS_QUEUE_SIZE`, ...); override with a build flag. See
`src/SignalSlotConfig.h`.

## Testing

* `make -C test` builds and runs 186 checks on your PC (with AddressSanitizer and UBSan), using a
  mock clock. It covers the rollover, queue, rules, scheduler, chains, recording and the compat layer.
* `test/avr/measure.sh <mcu> <label> [-D...]` measures RAM/flash with avr-gcc.
* CI (`.github/workflows/ci.yml`) runs the host tests and the AVR size checks, and compiles every
  example for Uno, Mega 2560, Nano Every, ESP32, ESP8266 and Raspberry Pi Pico, on every push and
  pull request.
* The code has not been tested on physical hardware yet.

## Migrating from v3 (AdvancedSignalSlot)

Either keep your code and include `SignalSlotCompat.h` (string names still work; see the header for
the few differences), or move to ids. What changed and why:

| v3 problem | v4 |
|---|---|
| `streq` copied both names into 32-byte buffers: overflow on long names, garbage on RAM literals (AVR), slow | ids; no string compares |
| `getFreeRAM()` did not link on ESP32 | portable (AVR, ESP, else returns 0) |
| Sketch passed `"ready"` as a `uint16_t` timeout: did not compile | `addEventDependency(id, prereq, timeoutMs, consume)` |
| Scheduler entries never freed; `scheduleEmission` silently failed after N one-shots | entries recycled, generation-checked handles, `SS_DIAG_SCHED_FULL` |
| `now >= executeAt` broke at the 49-day `millis()` rollover | wrap-safe compares everywhere (tested across the wrap) |
| First emit after boot blocked (timestamps started at 0); "debounce" was really a throttle | `setThrottle` passes the first emit; `setDebounce` is a true trailing debounce |
| Event dependencies never expired unless a timeout was set, never consumed | `consume` flag, `unsatisfyDependency()` |
| Blocked emissions could still mark prerequisites | blocked events do not count (documented, tested) |
| Synchronous recursive emit: A->B->A overflows the stack; no ISR path | queued dispatch, depth guard, `emitFromISR()` |
| Recording stored the parameter pointer (dangling); playback blocked in `delay()` | payload copied by value; non-blocking playback |
| Wildcard slots were not told which signal fired, tied to the magic name `"wildcard"` | `connectAll(fn)` receives the id |
| Slots were bare `void(*)()` | `Arg` payload, context pointer, member functions |
| "Timeout detection" only measured after the slot returned | renamed `setSlowSlotThreshold`; honest: detect-only |
| Plugin system was never called by `emitSignal`; used `String` | replaced by `setBeforeHook` / `setAfterHook` |
| Unprefixed `MAX_SIGNALS` etc., inconsistent preset comments, `SS` macro | `SS_` prefix; `SS` macro only in the compat header |
| Hard-coded licence key and checksum gate | removed; library is MIT |

## Known limits

* Scheduler delays and intervals, and dependency timeouts, are valid up to about 24 days (wrap-safe
  compare is 31-bit). Throttle, debounce and chain step delays are 16-bit: at most 65,535 ms.
* A slot cannot be interrupted; a blocking slot blocks everything. Keep slots short.
* One shared slot pool: `SS_MAX_SLOTS` total, not per signal.
* Signals are fixed at compile time (`SS_MAX_SIGNALS`, ids 0..249).
* Names (for `printSystemState`) are optional via `setNameResolver`; string literals cost RAM on AVR.
