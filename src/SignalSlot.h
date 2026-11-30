/*
 * SignalSlot.h - tiny static event bus + rules layer for microcontrollers
 *
 * Features:
 *   - signals are small integer ids (no string compares, no PROGMEM tricks)
 *   - emit() / emitFromISR() are queued; update() dispatches from loop()
 *   - slots can carry a context pointer (objects, state) and a typed payload
 *   - rules: throttle, true debounce, condition gate, dependencies, chains,
 *     delayed/repeating emits, record + non-blocking playback
 *   - no heap, no STL, no virtual calls
 *
 * Author: Alex Gabriel Malisa
 * License: MIT
 */
#ifndef SIGNALSLOT_H
#define SIGNALSLOT_H

#include <Arduino.h>
#include <Print.h>
#include <stdint.h>
#include "SignalSlotConfig.h"

// ---------------------------------------------------------------
// Basic types
// ---------------------------------------------------------------
typedef uint8_t  SignalId;                 // 0 .. SS_MAX_SIGNALS-1
typedef uint16_t SchedHandle;              // scheduler handle (generation + index)
typedef uint8_t  SlotHandle;               // returned by connect(); 0 = not connected

static const SignalId    SS_ANY            = 0xFF;    // wildcard (connectAll)
static const SignalId    SS_NONE           = 0xFE;    // reserved / tombstone
static const SchedHandle SS_INVALID_HANDLE = 0xFFFF;

// How every function takes a signal: a number, a plain enum or an enum class all
// convert to it, so `enum class Sig : SignalId { Start, Stop };` works without
// casts: ss.emit(Sig::Start). It is one byte and costs nothing at run time.
template <bool B> struct SSEnableIf {};
template <> struct SSEnableIf<true> { typedef int type; };
template <class T> struct SSIsEnum { enum { value = __is_enum(T) }; };   // no <type_traits> on AVR
struct SignalRef {
    SignalId v;
    SignalRef(SignalId id) : v(id) {}
    template <class E>
    SignalRef(E e, typename SSEnableIf<SSIsEnum<E>::value>::type = 0) : v(static_cast<SignalId>(e)) {}
    operator SignalId() const { return v; }
};
static const SlotHandle  SS_NO_SLOT        = 0;
static const uint32_t    SS_NO_DEADLINE    = 0xFFFFFFFFUL;   // msUntilNext(): nothing timed is pending

// Put this on your own interrupt handlers that call emitFromISR():
//     void SS_ISR_ATTR onPin() { ss.emitFromISR(SIG_PIN); }
// ESP8266 requires ISRs, and the code they call, to live in IRAM; so does ESP32
// when its core registers ISRs as IRAM-only (ARDUINO_ISR_ATTR). Empty elsewhere.
#if defined(ESP32) && defined(ARDUINO_ISR_ATTR)
  #define SS_ISR_ATTR ARDUINO_ISR_ATTR
#elif defined(ESP32) || defined(ESP8266)
  #define SS_ISR_ATTR IRAM_ATTR
#else
  #define SS_ISR_ATTR
#endif

// Payload carried by an event. 4 bytes, copied by value into the queue, so it
// can never dangle. (Arg::Str / Arg::Ptr point at things YOU keep alive.)
union Arg {
    int32_t     i;
    uint32_t    u;
    float       f;
    const char* s;
    void*       p;
#if SS_ENABLE_WIDE_ARG
    // 8-byte payload (SS_ENABLE_WIDE_ARG): every queued event, schedule and
    // debounce entry grows by 4 bytes on 32-bit and AVR boards.
    int64_t     l;
    uint64_t    ul;
    double      d;                         // on AVR a double is 4 bytes, like float
    struct { int32_t x, y; } xy;
    constexpr Arg() : ul(0) {}
    static Arg Long(int64_t v)            { Arg a; a.l = v; return a; }
    static Arg ULong(uint64_t v)          { Arg a; a.ul = v; return a; }
    static Arg Double(double v)           { Arg a; a.d = v; return a; }
    static Arg Pair(int32_t x, int32_t y) { Arg a; a.xy.x = x; a.xy.y = y; return a; }
#else
    constexpr Arg() : u(0) {}
#endif
    static Arg Int(int32_t v)      { Arg a; a.i = v; return a; }
    static Arg Uint(uint32_t v)    { Arg a; a.u = v; return a; }
    static Arg Float(float v)      { Arg a; a.f = v; return a; }
    static Arg Str(const char* v)  { Arg a; a.s = v; return a; }
    static Arg Ptr(void* v)        { Arg a; a.p = v; return a; }
};

// Diagnostic codes delivered to the optional diagnostics callback.
// (Codes, not strings, so diagnostics cost zero RAM.)
enum SSDiag {
    SS_DIAG_QUEUE_FULL   = 1,   // event dropped, queue full           (detail = 0)
    SS_DIAG_CHAIN_DEPTH  = 2,   // emit->emit cycle or emitNow nesting cut off (detail = hops or nesting level)
    SS_DIAG_SLOW_SLOT    = 3,   // slot ran longer than threshold      (detail = ms, clamped to 255)
    SS_DIAG_BAD_SIGNAL   = 4,   // id >= SS_MAX_SIGNALS
    SS_DIAG_POOL_FULL    = 5,   // slot / dependency / chain / debounce pool is full
    SS_DIAG_SCHED_FULL   = 6,   // scheduler table full
    SS_DIAG_WATCHDOG     = 7    // a watchdog ran out; id = the signal it waited for
};

typedef void (*SSDiagFn)(uint8_t code, SignalId id, uint8_t detail);
typedef const char* (*SSNameFn)(SignalId id);          // optional, for printing only
// Same, returning F("...") text: on AVR the names then stay in flash, not RAM.
typedef const __FlashStringHelper* (*SSFlashNameFn)(SignalId id);
typedef bool (*SSBeforeHook)(SignalId id, Arg& arg);   // return false to block
typedef void (*SSAfterHook)(SignalId id, Arg arg);

class SignalSlot {
public:
    // Every member starts at zero (see the data section), and the constructor is
    // constexpr, so a global SignalSlot is ready before any code runs. A global
    // object in another file may connect to it from its own constructor, and
    // nothing clears that connection afterwards.
    constexpr SignalSlot() {}

    // begin() exists for API familiarity (no hardware to init). reset() clears everything;
    // called from inside a slot, it waits until the current event has finished.
    bool begin();
    void reset();

    // -----------------------------------------------------------
    // Connecting slots
    // -----------------------------------------------------------
    // Higher priority runs first; equal priority runs in connect order.
    // Safe to call from inside a slot (the new slot first runs on the next event).
    // Each returns a handle for disconnectSlot(), or SS_NO_SLOT (0) if the slot
    // could not be added, so `if (ss.connect(...))` still works as a success test.
    SlotHandle connect(SignalRef id, void (*fn)(),    uint8_t prio = SS_DEFAULT_PRIORITY);
    SlotHandle connect(SignalRef id, void (*fn)(Arg), uint8_t prio = SS_DEFAULT_PRIORITY);
    SlotHandle connectCtx(SignalRef id, void (*fn)(void* ctx, Arg), void* ctx, uint8_t prio = SS_DEFAULT_PRIORITY);
    SlotHandle connectString(SignalRef id, void (*fn)(const char*), uint8_t prio = SS_DEFAULT_PRIORITY);

    // Runs the first time the signal fires, then disconnects itself.
    SlotHandle connectOnce(SignalRef id, void (*fn)(),    uint8_t prio = SS_DEFAULT_PRIORITY);
    SlotHandle connectOnce(SignalRef id, void (*fn)(Arg), uint8_t prio = SS_DEFAULT_PRIORITY);

    // Wildcard: runs for EVERY fired signal and is told which one.
    SlotHandle connectAll(void (*fn)(void* ctx, SignalId id, Arg), void* ctx = nullptr, uint8_t prio = SS_DEFAULT_PRIORITY);

    // Member-function slots, no heap, no std::function:
    //   ss.connectMethod<Pump, &Pump::onStart>(SIG_START, &pump);
    template <class T, void (T::*M)(Arg)>
    SlotHandle connectMethod(SignalRef id, T* obj, uint8_t prio = SS_DEFAULT_PRIORITY) {
        return connectCtx(id, &methodTrampoline<T, M>, static_cast<void*>(obj), prio);
    }

    bool disconnect(SignalRef id);                          // all slots of this signal
    bool disconnect(SignalRef id, void (*fn)());
    bool disconnect(SignalRef id, void (*fn)(Arg));
    bool disconnectCtx(SignalRef id, void (*fn)(void*, Arg), void* ctx);
    // Removes exactly the slot a connect call returned. A handle stays valid until
    // its slot is removed; after that its number may be given to a new slot.
    bool disconnectSlot(SlotHandle h);

    // A muted signal is ignored: its events are accepted but blocked before any
    // rule or slot, and counted in getBlockedCount(). Emitting it does nothing
    // until unmute(). The slots stay connected.
    void mute(SignalRef id);
    void unmute(SignalRef id);
    bool isMuted(SignalRef id) const;

    // Keep only the latest: at most one event of this signal waits in the queue.
    // A new one (also from an ISR) replaces the payload of the waiting one, which
    // keeps its place, instead of taking another queue entry. For readings where
    // only the newest value matters (a sensor, an encoder position), so a fast
    // source cannot fill the queue. Costs a short scan of the queue per emit.
    void setLatestOnly(SignalRef id, bool on = true);
    bool isLatestOnly(SignalRef id) const;

    // -----------------------------------------------------------
    // Emitting
    // -----------------------------------------------------------
    bool emit(SignalRef id, Arg arg = Arg());               // queued. main context.
    bool emitFromISR(SignalRef id, Arg arg = Arg());        // queued. safe inside an ISR.
    bool emitNow(SignalRef id, Arg arg = Arg()) {          // synchronous. main context only.
        SSSettingsCheck::check();                          // see the end of SignalSlotConfig.h
        return runEmitNow(id, arg);
    }
                                                           // false if nested deeper than SS_MAX_NESTING.

    // Run from loop(): services scheduler/debounce/playback/watchdogs, then
    // dispatches up to SS_MAX_EVENTS_PER_UPDATE queued events.
    void update() { SSSettingsCheck::check(); runUpdate(); }   // check: see SignalSlotConfig.h

    // How long until update() next has timed work: a scheduled emit, a debounced
    // event, a playback step or a watchdog deadline. 0 means call update() now
    // (events are queued or something is already due); SS_NO_DEADLINE means
    // nothing timed is pending. Lets a sketch sleep between updates. An interrupt
    // that emits can still wake the board earlier, so call update() after waking.
    uint32_t msUntilNext() const;

    // -----------------------------------------------------------
    // Rules
    // -----------------------------------------------------------
#if SS_ENABLE_CONSTRAINTS
    // Throttle: signal may fire at most once per minIntervalMs. First emit after
    // boot always passes. Extra events are dropped (counted in getBlockedCount).
    void setThrottle(SignalRef id, uint16_t minIntervalMs);
    // Gate: signal only fires while cond() returns true.
    void setCondition(SignalRef id, bool (*cond)());
    void setSignalConstraints(SignalRef id, uint16_t minIntervalMs, bool (*cond)() = nullptr);
    uint8_t getBlockedCount(SignalRef id) const;
#endif

#if SS_ENABLE_DEBOUNCING
    // True (trailing-edge) debounce: fires once, quietMs after the LAST emit of
    // a burst, carrying the last payload. quietMs = 0 disables it.
    bool setDebounce(SignalRef id, uint16_t quietMs);
#endif

#if SS_ENABLE_DEPENDENCIES
    // "id may only fire after prereq has fired".
    //   timeoutMs : prerequisite expires this long after it fired (0 = never)
    //   consume   : the prerequisite is used up each time `id` fires
    bool addEventDependency(SignalRef id, SignalRef prereq, uint32_t timeoutMs = 0, bool consume = false);
    // "id may only fire while cond() is true".
    bool addStateDependency(SignalRef id, bool (*cond)());
    // both of the above
    bool addHybridDependency(SignalRef id, SignalRef prereq, bool (*cond)(), uint32_t timeoutMs = 0, bool consume = false);
    void satisfyDependency(SignalRef prereq);               // manually mark prereq as having fired
    void unsatisfyDependency(SignalRef prereq);             // manually reset it
    bool areDependenciesMet(SignalRef id);
#endif

#if SS_ENABLE_SCHEDULING
    // Emit `id` after delayMs, then (with repeat) every intervalMs. Both <= ~24 days.
    // Returns a handle or SS_INVALID_HANDLE. Finished one-shot entries are recycled.
    SchedHandle schedule(SignalRef id, uint32_t delayMs, Arg arg = Arg(), bool repeat = false, uint32_t intervalMs = 0);
    bool cancel(SchedHandle h);
    uint8_t cancelAll(SignalRef id);                        // returns how many were cancelled
#endif

#if SS_ENABLE_CHAINS
    // When `trigger` fires, emit each of sigs[] (after delaysMs[i]; 0 = immediately queued).
    bool addChain(SignalRef trigger, const SignalId* sigs, const uint16_t* delaysMs, uint8_t count);
#endif

#if SS_ENABLE_RECORDING
    void    startRecording();
    void    stopRecording();
    void    clearRecording();
    uint8_t getRecordingCount() const { return recCount; }
    bool    isRecording() const { return recording; }
    // Non-blocking: update() replays the recording on its original timeline.
    // speed 2.0 plays twice as fast, 0.5 at half speed. Written as a number in the
    // sketch, the speed is turned into 1/256 steps when compiling, so playback
    // needs no floating-point code. Speeds from 1/256 to just under 256.
    bool    startPlayback(float speed = 1.0f) {
        return speed > 0.0f && speed < 256.0f && startPlaybackScaled((uint16_t)(speed * 256.0f + 0.5f));
    }
    // The same in 1/256 steps: 256 is normal speed, 512 double, 128 half.
    bool    startPlaybackScaled(uint16_t speedX256);
    void    stopPlayback();
    bool    isPlaying() const { return playing; }
#endif

#if SS_ENABLE_WATCHDOGS
    // Watchdog: after `trigger` fires, `expected` must fire within timeoutMs, or
    // `fault` is emitted once, carrying the expected signal's id (Arg::Uint) so one
    // fault slot can serve several watchdogs. With trigger == expected it is a
    // heartbeat: once it has fired, the signal must keep firing at least every
    // timeoutMs. Only events that fire count: one blocked by a rule neither
    // starts nor stops a watchdog. timeoutMs is 1 ms .. about 24 days.
    bool addWatchdog(SignalRef trigger, SignalRef expected, uint32_t timeoutMs, SignalRef fault);
    void armWatchdog(SignalRef expected);       // start waiting now, without the trigger
    void disarmWatchdog(SignalRef expected);    // stop waiting (e.g. the machine was stopped)
    bool isWatchdogArmed(SignalRef expected) const;
#endif

#if SS_ENABLE_INPUTS
    // Pins are read in update(), so call it every few milliseconds for these to work.
    //
    // watchPin: emits `sig` with Arg::Int(HIGH or LOW) each time the pin changes
    // level and then stays there for the debounce time. Set the pin's mode yourself.
    bool watchPin(uint8_t pin, SignalRef sig);
    // addButton: a push button between `pin` and GND (this switches the internal
    // pull-up on). onClick fires for a short press. onLongPress fires once while the
    // button is still held after the long-press time, and the release after it is
    // not a click. With onDoubleClick set, a click waits the double-click time after
    // release to be sure no second press follows, and two quick presses give one
    // onDoubleClick and no click. Pass SS_NONE for any you do not need. Each event
    // carries the pin number (Arg::Uint), so one slot can serve several buttons.
    bool addButton(uint8_t pin, SignalRef onClick, SignalRef onLongPress = SS_NONE, SignalRef onDoubleClick = SS_NONE);
    // Times used by every input. Defaults: 30 ms debounce, 800 ms long press,
    // 300 ms double click.
    void setButtonTiming(uint16_t debounceMs, uint16_t longPressMs, uint16_t doubleClickMs);
#endif

#if SS_ENABLE_PERFORMANCE
    void enablePerformanceMonitoring(bool enable) { perfEnabled = enable; }
    bool getStats(SignalRef id, uint16_t& fireCount, uint32_t& avgMicros) const;
#endif

#if SS_ENABLE_SLOW_WATCH
    // Report (via diagnostics) any slot that takes longer than thresholdMs.
    // NOTE: this DETECTS slow slots after they return; it cannot interrupt one.
    void setSlowSlotThreshold(uint16_t thresholdMs) { slowThreshold = thresholdMs; slowSet = true; }
    bool wasSlowSlotDetected() const { return slowDetected; }
    void getLastSlowSlot(SignalId& id, uint32_t& durationMs) const { id = slowSig; durationMs = slowMs; }
#endif

#if SS_ENABLE_HOOKS
    // Before-hook runs once per emitted event (before debounce/rules); it may
    // change the payload or block the event. After-hook runs after a fire.
    void setBeforeHook(SSBeforeHook h) { beforeHook = h; }
    void setAfterHook(SSAfterHook h)   { afterHook = h; }
#endif

    // -----------------------------------------------------------
    // Diagnostics / info
    // -----------------------------------------------------------
    void setDiagnosticsCallback(SSDiagFn fn) { diagFn = fn; }
    // Names for printSystemState(). Return nullptr for a signal without a name.
    void setNameResolver(SSNameFn fn)        { nameFn = fn; flashNameFn = nullptr; }
    void setNameResolver(SSFlashNameFn fn)   { flashNameFn = fn; nameFn = nullptr; }

    uint8_t  queuedEvents() const { return qCount; }
    uint16_t droppedEvents() const;                        // safe to call while ISRs emit
    void     printSystemState(Print& out = Serial);
    static uint32_t getFreeRAM();                          // 0 if the platform can't tell

    // Peaks: the most that was in use at the same time since start (or since
    // resetPeaks()). Compare them with SS_QUEUE_SIZE, SS_MAX_SLOTS and
    // SS_MAX_SCHEDULED to size those settings. Rules, dependencies and chains are
    // never freed, so their current counts (printSystemState) are their peaks.
    uint8_t  peakQueued() const    { return qPeak; }
    uint8_t  peakSlots() const     { return slotPeak; }
#if SS_ENABLE_SCHEDULING
    uint8_t  peakScheduled() const { return schedPeak; }
#endif
    void     resetPeaks();                                 // start again from what is in use now

private:
    // ---- slot storage (one shared pool; kept sorted by priority) ----
    enum { K_PLAIN = 0, K_ARG, K_CTX, K_FULL, K_STR };
    enum { K_TYPE = 0x7F, K_ONCE = 0x80 };    // kind = type | K_ONCE for connectOnce
    struct Slot {
        union {
            void (*plain)();
            void (*withArg)(Arg);
            void (*withCtx)(void*, Arg);
            void (*full)(void*, SignalId, Arg);
            void (*withStr)(const char*);
        } fn;
        void*    ctx;
        SignalId sig;
        uint8_t  kind;
        uint8_t  uid;                     // what the SlotHandle refers to (slots move)
#if SS_ENABLE_PRIORITIES
        uint8_t  prio;
#endif
    };

    struct Event { Arg arg; SignalId id; uint8_t depth; };

#if SS_ENABLE_CONSTRAINTS || SS_ENABLE_PERFORMANCE
    struct Meta {
        uint8_t  blocked;
#if SS_ENABLE_CONSTRAINTS
        uint8_t  fired;                   // has fired at least once (throttle start condition)
        uint16_t minInterval;
        uint32_t lastFire;
        bool   (*cond)();
#endif
#if SS_ENABLE_PERFORMANCE
        uint16_t count;
        uint32_t totalUs;
#endif
    };
#endif

#if SS_ENABLE_SCHEDULING
    struct Sched { uint32_t due; uint32_t interval; Arg arg; SignalId sig; uint8_t flags; uint16_t gen; };
    enum { SCHED_ACTIVE = 1, SCHED_REPEAT = 2 };
#endif
#if SS_ENABLE_DEBOUNCING
    struct Debounce { uint32_t due; Arg arg; uint16_t quietMs; SignalId sig; uint8_t pending; };
#endif
#if SS_ENABLE_DEPENDENCIES
    enum { DEP_EVENT = 0, DEP_STATE, DEP_HYBRID };
    enum { DEP_MET = 1, DEP_CONSUME = 2 };
    struct Dep { uint32_t metAt; uint32_t timeout; bool (*cond)(); SignalId sig; SignalId prereq; uint8_t type; uint8_t flags; };
#endif
#if SS_ENABLE_CHAINS
    struct Chain { SignalId trigger; uint8_t count; SignalId sigs[SS_MAX_CHAIN_LEN]; uint16_t delays[SS_MAX_CHAIN_LEN]; };
#endif
#if SS_ENABLE_RECORDING
    struct Rec { uint32_t t; Arg arg; SignalId sig; };
#endif
#if SS_ENABLE_INPUTS
    enum { IN_RAW = 1, IN_STABLE = 2, IN_BUTTON = 4, IN_LONG_SENT = 8, IN_WAIT_DOUBLE = 16, IN_SUPPRESS = 32 };
    // t: press start (long press) or release time (double click), never both at once
    struct Input { uint32_t rawSince; uint32_t t; uint8_t pin; uint8_t flags; SignalId a, b, c; };
#endif
#if SS_ENABLE_WATCHDOGS
    struct Watchdog { uint32_t deadline; uint32_t timeout; SignalId trigger; SignalId expected; SignalId fault; uint8_t armed; };
#endif

    template <class T, void (T::*M)(Arg)>
    static void methodTrampoline(void* c, Arg a) { (static_cast<T*>(c)->*M)(a); }

    // ---- data ----
    Slot     slots[SS_MAX_SLOTS] {};
    uint8_t  slotCount {};
    bool     slotsDirty {};                  // tombstones / unsorted appends pending
    uint8_t  dispatchLevel {};
    uint8_t  curDepth {};
    bool     resetPending {};                // reset() was called from inside a slot
    uint8_t  lastUid {};                     // last slot handle handed out
    uint8_t  muteBits[(SS_MAX_SIGNALS + 7) / 8] {};
    uint8_t  latestBits[(SS_MAX_SIGNALS + 7) / 8] {};

    Event    queue[SS_QUEUE_SIZE] {};
    uint8_t  qHead {}, qTail {}, qCount {};
    uint16_t dropped {};
    uint8_t  qPeak {};                       // most events queued at once
    uint8_t  slotPeak {};                    // most slots in use at once

#if SS_ENABLE_CONSTRAINTS || SS_ENABLE_PERFORMANCE
    Meta     meta[SS_MAX_SIGNALS] {};
#endif
#if SS_ENABLE_SCHEDULING
    Sched    sched[SS_MAX_SCHEDULED] {};
    uint8_t  schedPeak {};                   // most schedules active at once
#endif
#if SS_ENABLE_DEBOUNCING
    Debounce deb[SS_MAX_DEBOUNCE] {};
    uint8_t  debCount {};
#endif
#if SS_ENABLE_DEPENDENCIES
    Dep      deps[SS_MAX_DEPENDENCIES] {};
    uint8_t  depCount {};
#endif
#if SS_ENABLE_CHAINS
    Chain    chains[SS_MAX_CHAINS] {};
    uint8_t  chainCount {};
#endif
#if SS_ENABLE_RECORDING
    Rec      rec[SS_MAX_RECORDING] {};
    uint8_t  recCount {};
    bool     recording {};
    bool     playing {};
    uint8_t  playIdx {};
    uint32_t recStart {};
    uint32_t playStart {};
    uint16_t playSpeedX256 {};              // 256 = normal speed
#endif
#if SS_ENABLE_WATCHDOGS
    Watchdog dogs[SS_MAX_WATCHDOGS] {};
    uint8_t  dogCount {};
#endif
#if SS_ENABLE_INPUTS
    Input    inputs[SS_MAX_INPUTS] {};
    uint8_t  inputCount {};
    uint16_t debounceMs {}, longPressMs {}, doubleClickMs {};
    bool     timingSet {};                 // false: defaults are filled in by the first input
    // Set by the first watchPin()/addButton(). update() calls the input code only
    // through this, so a sketch that never adds an input does not link it.
    void   (*inputPoll)(SignalSlot&, uint32_t) = nullptr;
#endif
#if SS_ENABLE_PERFORMANCE
    bool     perfEnabled {};
#endif
#if SS_ENABLE_SLOW_WATCH
    uint16_t slowThreshold {};
    bool     slowSet {};                   // false: use the 1000 ms default
    bool     slowDetected {};
    SignalId slowSig {};
    uint32_t slowMs {};
#endif
#if SS_ENABLE_HOOKS
    SSBeforeHook beforeHook {};
    SSAfterHook  afterHook {};
#endif
    SSDiagFn diagFn {};
    SSNameFn nameFn {};
    SSFlashNameFn flashNameFn {};

    // ---- internals ----
    void init();
#if SS_ENABLE_SLOW_WATCH
    uint16_t slowLimit() const { return slowSet ? slowThreshold : 1000; }   // 1000 ms until set
#endif
    void runUpdate();
    bool runEmitNow(SignalId id, Arg arg);
    SlotHandle addSlot(Slot& s, uint8_t prio);
    void normalizeSlots();
    bool enqueue(SignalId id, const Arg& arg, uint8_t depth);
    bool dequeue(Event& out);
    void process(SignalId id, Arg arg, uint8_t depth, bool fromDebounce);
    void fire(SignalId id, Arg arg, uint8_t depth, uint32_t now);
    void diag(uint8_t code, SignalId id, uint8_t detail);
    void printName(Print& out, SignalId id);
#if SS_ENABLE_SCHEDULING
    void serviceScheduler(uint32_t now);
    uint8_t activeScheduled() const;
#endif
#if SS_ENABLE_DEBOUNCING
    void serviceDebounce(uint32_t now);
    Debounce* findDebounce(SignalId id);
#endif
#if SS_ENABLE_DEPENDENCIES
    bool checkDependencies(SignalId id, uint32_t now);
    void onFiredDependencies(SignalId id, uint32_t now);
#endif
#if SS_ENABLE_CHAINS
    void triggerChains(SignalId id, uint8_t depth);
#endif
#if SS_ENABLE_RECORDING
    void recordEvent(SignalId id, const Arg& arg, uint32_t now);
    void servicePlayback(uint32_t now);
    uint32_t playbackTime(uint32_t recordedMs) const;
#endif
#if SS_ENABLE_INPUTS
    bool addInput(uint8_t pin, uint8_t flags, SignalId a, SignalId b, SignalId c);
    void serviceInputs(uint32_t now);
    static void pollInputs(SignalSlot& s, uint32_t now) { s.serviceInputs(now); }
    void emitInput(SignalId sig, uint8_t pin);
#endif
#if SS_ENABLE_WATCHDOGS
    void serviceWatchdogs(uint32_t now);
    void onFiredWatchdogs(SignalId id, uint32_t now);
#endif
};

#endif // SIGNALSLOT_H
