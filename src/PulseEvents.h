/*
 * PulseEvents.h - tiny static event bus + rules layer for microcontrollers
 *
 * Features:
 *   - signals are small integer ids (no string compares, no PROGMEM tricks)
 *   - emit() / emitFromISR() are queued; update() dispatches from loop()
 *   - slots can carry a context pointer (objects, state) and a typed payload
 *   - rules: throttle, true debounce, condition gate, dependencies, chains,
 *     delayed/repeating emits, record + non-blocking playback
 *   - inputs read in update(): buttons, pins, analog levels, rotary encoders, keys
 *   - no heap, no STL, no virtual calls
 *
 * Author: Alex Gabriel Malisa
 * License: MIT
 */
#ifndef PULSEEVENTS_H
#define PULSEEVENTS_H

#include <Arduino.h>
#include <Print.h>
#include <stdint.h>
#include "PulseEventsConfig.h"

// ---------------------------------------------------------------
// Basic types
// ---------------------------------------------------------------
typedef uint8_t  SignalId;                 // 0 .. PE_MAX_SIGNALS-1
typedef uint16_t SchedHandle;              // scheduler handle (generation + index)
typedef uint8_t  SlotHandle;               // returned by connect(); 0 = not connected

static const SignalId    PE_ANY            = 0xFF;    // wildcard (connectAll)
static const SignalId    PE_NONE           = 0xFE;    // reserved / tombstone
static const SchedHandle PE_INVALID_HANDLE = 0xFFFF;
static const uint32_t    PE_NEVER          = 0xFFFFFFFF;  // msSince(): the signal has not fired

// How every function takes a signal: a number, a plain enum or an enum class all
// convert to it, so `enum class Sig : SignalId { Start, Stop };` works without
// casts: events.emit(Sig::Start). It is one byte and costs nothing at run time.
template <bool B> struct PEEnableIf {};
template <> struct PEEnableIf<true> { typedef int type; };
template <class T> struct PEIsEnum { enum { value = __is_enum(T) }; };   // no <type_traits> on AVR
struct SignalRef {
    SignalId v;
    SignalRef(SignalId id) : v(id) {}
    template <class E>
    SignalRef(E e, typename PEEnableIf<PEIsEnum<E>::value>::type = 0) : v(static_cast<SignalId>(e)) {}
    operator SignalId() const { return v; }
};
static const SlotHandle  PE_NO_SLOT        = 0;
static const uint32_t    PE_NO_DEADLINE    = 0xFFFFFFFFUL;   // msUntilNext(): nothing timed is pending

// Put this on your own interrupt handlers that call emitFromISR():
//     void PE_ISR_ATTR onPin() { events.emitFromISR(SIG_PIN); }
// ESP8266 requires ISRs, and the code they call, to live in IRAM; so does ESP32
// when its core registers ISRs as IRAM-only (ARDUINO_ISR_ATTR). Empty elsewhere.
#if defined(ESP32) && defined(ARDUINO_ISR_ATTR)
  #define PE_ISR_ATTR ARDUINO_ISR_ATTR
#elif defined(ESP32) || defined(ESP8266)
  #define PE_ISR_ATTR IRAM_ATTR
#else
  #define PE_ISR_ATTR
#endif

// Payload carried by an event. 4 bytes, copied by value into the queue, so it
// can never dangle. (Arg::Str / Arg::Ptr point at things YOU keep alive.)
union Arg {
    int32_t     i;
    uint32_t    u;
    float       f;
    const char* s;
    void*       p;
#if PE_ENABLE_WIDE_ARG
    // 8-byte payload (PE_ENABLE_WIDE_ARG): every queued event, schedule and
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
enum PEDiag {
    PE_DIAG_QUEUE_FULL   = 1,   // event dropped, queue full           (detail = 0)
    PE_DIAG_CHAIN_DEPTH  = 2,   // emit->emit cycle or emitNow nesting cut off (detail = hops or nesting level)
    PE_DIAG_SLOW_SLOT    = 3,   // slot ran longer than threshold      (detail = ms, clamped to 255)
    PE_DIAG_BAD_SIGNAL   = 4,   // id >= PE_MAX_SIGNALS, or another argument out of range
    PE_DIAG_POOL_FULL    = 5,   // slot / dependency / chain / debounce / input / key pool is full
    PE_DIAG_SCHED_FULL   = 6,   // scheduler table full
    PE_DIAG_WATCHDOG     = 7,   // a watchdog ran out; id = the signal it waited for
    PE_DIAG_LINE_TOO_LONG = 8   // a command line longer than PE_COMMAND_LINE was dropped
};

// Members that interrupts call must be inlined into them, not called in flash.
#define PE_INLINE inline __attribute__((always_inline))

// ---------------------------------------------------------------
// Channels and mailboxes: data bigger than an Arg, passed by copy
// ---------------------------------------------------------------
// The work is done here, once, for every type; the templates below only pass
// the sizes. Safe from interrupts and from the other core (ESP32, Pico).
struct PERingState { uint8_t head; uint8_t count; uint8_t peak; uint16_t dropped; };
bool     peRingPush(PERingState& r, uint8_t* buf, uint8_t size, uint8_t capacity, const void* item);
bool     peRingPop(PERingState& r, uint8_t* buf, uint8_t size, uint8_t capacity, void* item);
uint16_t peRingDropped(const PERingState& r);
void     peRingClear(PERingState& r);
struct PEBoxState { uint16_t version; uint16_t seen; };
void     peBoxWrite(PEBoxState& b, uint8_t* buf, uint8_t size, const void* item);
bool     peBoxRead(PEBoxState& b, const uint8_t* buf, uint8_t size, void* item, uint16_t& seen);
uint16_t peBoxVersion(const PEBoxState& b);

// A queue of N values of type T, for data that does not fit an Arg: a position,
// a CAN frame, a block of samples. push() copies a value in and pop() copies the
// oldest one out, so nobody keeps a pointer to the other side's memory. Both are
// safe from interrupts and from the other core. A full channel refuses the value
// and counts it in dropped(). The usual pattern: whoever has the data pushes it
// and emits a signal; the slot for that signal pops everything waiting.
// T must be a plain struct or number (copied byte by byte), up to 255 bytes.
template <class T, uint8_t N>
class PEChannel {
    static_assert(N >= 1, "a channel needs at least one place");
    static_assert(sizeof(T) <= 255, "a channel item can be at most 255 bytes");
public:
    constexpr PEChannel() {}
    PE_INLINE bool push(const T& v) { return peRingPush(st_, bytes(), (uint8_t)sizeof(T), N, &v); }
    PE_INLINE bool pop(T& v)        { return peRingPop(st_, bytes(), (uint8_t)sizeof(T), N, &v); }
    uint8_t  count() const    { return st_.count; }
    bool     isEmpty() const  { return st_.count == 0; }
    uint8_t  capacity() const { return N; }
    uint8_t  peak() const     { return st_.peak; }        // most values waiting at once
    uint16_t dropped() const  { return peRingDropped(st_); }
    void     clear()          { peRingClear(st_); }
private:
    PE_INLINE uint8_t* bytes() { return reinterpret_cast<uint8_t*>(buf_); }
    T buf_[N] {};
    PERingState st_ {};
};

// The latest value of type T, for state where only the newest value counts: a
// position, a set point, the last sample. write() replaces it; read() copies it
// out and returns true if it changed since the last read(). Safe from interrupts
// and from the other core. Several readers can each keep their own place with
// read(v, seen), starting from seen = 0.
template <class T>
class PEMailbox {
    static_assert(sizeof(T) <= 255, "a mailbox value can be at most 255 bytes");
public:
    constexpr PEMailbox() {}
    PE_INLINE void write(const T& v)            { peBoxWrite(st_, bytes(), (uint8_t)sizeof(T), &v); }
    PE_INLINE bool read(T& v)                   { return peBoxRead(st_, bytes(), (uint8_t)sizeof(T), &v, st_.seen); }
    PE_INLINE bool read(T& v, uint16_t& seen)   { return peBoxRead(st_, bytes(), (uint8_t)sizeof(T), &v, seen); }
    uint16_t version() const  { return peBoxVersion(st_); }   // counts the writes; 0 = never written
    bool     hasValue() const { return version() != 0; }
private:
    PE_INLINE uint8_t* bytes() { return reinterpret_cast<uint8_t*>(&buf_); }
    T buf_ {};
    PEBoxState st_ {};
};

#if PE_ENABLE_SEQUENCES
// ---------------------------------------------------------------
// Sequences: steps that wait, written as straight-line code
// ---------------------------------------------------------------
static const uint32_t PE_FOREVER = 0xFFFFFFFFUL;   // a wait with no time limit

// A sequence is a function that runs step by step. At each wait it returns, and
// the bus calls it again when the wait is over, so it continues at that step:
//
//   PESequence homing(homingSteps);           // a global, like the bus
//   void homingSteps(PESequence& seq) {
//     PE_BEGIN(seq);
//     events.emit(SIG_SEEK);
//     PE_AWAIT(seq, 5000, SIG_LIMIT);          // the limit switch, or 5 s
//     if (seq.timedOut()) { events.emit(SIG_ALARM); PE_EXIT(seq); }
//     PE_DELAY(seq, 200);
//     PE_END(seq);
//   }
//   events.startSequence(homing);
//
// Rules, because the function really returns at every wait:
// - Values that must survive a wait go in globals or statics, not locals. A
//   local declared before a wait in the same block is a compile error
//   ("jump to case label").
// - The PE_ macros go in the sequence function itself, not in functions it
//   calls, at most one per line, and not inside a switch statement.
struct PESequence {
    typedef void (*Body)(PESequence&);
    constexpr explicit PESequence(Body body) : body_(body) {}

    bool     isRunning() const { return state_ != IDLE; }
    bool     timedOut() const  { return result_ == PE_NONE; }   // the last wait ran out of time
    SignalId signal() const    { return result_; }               // the signal that ended the last PE_AWAIT
    Arg      arg() const       { return arg_; }                  // the value that signal carried

    // ---- for the PE_ macros and the bus; not meant to be called directly ----
    enum { IDLE = 0, RUN, WAIT, POLL };
    enum { F_DEADLINE = 1, F_ALL = 2 };
    template <class... T> void awaitAny_(uint32_t ms, T... ids) {
        static_assert(sizeof...(T) >= 1 && sizeof...(T) <= PE_SEQ_MAX_WAIT, "PE_AWAIT names 1 to PE_SEQ_MAX_WAIT signals");
        const SignalId list[] = { static_cast<SignalId>(ids)... };   // numbers, enums and enum classes
        setWait_(ms, 0, list, (uint8_t)sizeof...(T));
    }
    template <class... T> void awaitAll_(uint32_t ms, T... ids) {
        static_assert(sizeof...(T) >= 1 && sizeof...(T) <= PE_SEQ_MAX_WAIT, "PE_AWAIT_ALL names 1 to PE_SEQ_MAX_WAIT signals");
        const SignalId list[] = { static_cast<SignalId>(ids)... };   // numbers, enums and enum classes
        setWait_(ms, F_ALL, list, (uint8_t)sizeof...(T));
    }
    void delay_(uint32_t ms) { setWait_(ms, 0, nullptr, 0); }
    void setWait_(uint32_t ms, uint8_t flags, const SignalId* ids, uint8_t count);
    void poll_(uint32_t ms);
    bool pollExpired_() const;
    void pollEnd_(bool ok);

    Body     body_;
    uint32_t deadline_ {};
    Arg      arg_ {};
    uint16_t line_ {};
    uint8_t  state_ {};
    uint8_t  flags_ {};
    uint8_t  count_ {};
    uint8_t  got_ {};
    SignalId result_ {};
    SignalId wait_[PE_SEQ_MAX_WAIT] {};
};

// Start and end of the steps. PE_EXIT ends the sequence early.
#define PE_BEGIN(s)  switch ((s).line_) { case 0:
#define PE_END(s)    } (void)(s)
#define PE_EXIT(s)   do { (void)(s); return; } while (0)
// Wait until any one of the signals fires, or `ms` pass (PE_FOREVER: no limit).
// Afterwards seq.signal() says which one fired, seq.arg() its value, and
// seq.timedOut() whether time ran out first.
#define PE_AWAIT(s, ms, ...) \
    do { (s).line_ = __LINE__; (s).awaitAny_((uint32_t)(ms), __VA_ARGS__); return; case __LINE__:; } while (0)
// Wait until every one of the signals has fired (in any order), or `ms` pass.
#define PE_AWAIT_ALL(s, ms, ...) \
    do { (s).line_ = __LINE__; (s).awaitAll_((uint32_t)(ms), __VA_ARGS__); return; case __LINE__:; } while (0)
// Wait `ms` milliseconds.
#define PE_DELAY(s, ms) \
    do { (s).line_ = __LINE__; (s).delay_((uint32_t)(ms)); return; case __LINE__:; } while (0)
// Wait until `cond` is true, checked on every update(), or `ms` pass. `cond` is
// evaluated several times, so it must not change anything.
#define PE_WAIT_UNTIL(s, ms, cond) \
    do { if (!(cond)) { (s).line_ = __LINE__; (s).poll_((uint32_t)(ms)); return; case __LINE__: \
         if (!(cond) && !(s).pollExpired_()) return; } (s).pollEnd_(cond); } while (0)
#endif

typedef void (*PEDiagFn)(uint8_t code, SignalId id, uint8_t detail);
typedef const char* (*PENameFn)(SignalId id);          // optional, for printing only
// Same, returning F("...") text: on AVR the names then stay in flash, not RAM.
typedef const __FlashStringHelper* (*PEFlashNameFn)(SignalId id);
typedef bool (*PEBeforeHook)(SignalId id, Arg& arg);   // return false to block
typedef void (*PEAfterHook)(SignalId id, Arg arg);

class PulseEvents {
public:
    // Every member starts at zero (see the data section), and the constructor is
    // constexpr, so a global PulseEvents is ready before any code runs. A global
    // object in another file may connect to it from its own constructor, and
    // nothing clears that connection afterwards.
    constexpr PulseEvents() {}

    // begin() exists for API familiarity (no hardware to init). reset() clears everything;
    // called from inside a slot, it waits until the current event has finished.
    bool begin();
    void reset();

    // -----------------------------------------------------------
    // Connecting slots
    // -----------------------------------------------------------
    // Higher priority runs first; equal priority runs in connect order.
    // Safe to call from inside a slot (the new slot first runs on the next event).
    // Each returns a handle for disconnectSlot(), or PE_NO_SLOT (0) if the slot
    // could not be added, so `if (events.connect(...))` still works as a success test.
    SlotHandle connect(SignalRef id, void (*fn)(),    uint8_t prio = PE_DEFAULT_PRIORITY);
    SlotHandle connect(SignalRef id, void (*fn)(Arg), uint8_t prio = PE_DEFAULT_PRIORITY);
    SlotHandle connectCtx(SignalRef id, void (*fn)(void* ctx, Arg), void* ctx, uint8_t prio = PE_DEFAULT_PRIORITY);
    SlotHandle connectString(SignalRef id, void (*fn)(const char*), uint8_t prio = PE_DEFAULT_PRIORITY);

    // Runs the first time the signal fires, then disconnects itself.
    SlotHandle connectOnce(SignalRef id, void (*fn)(),    uint8_t prio = PE_DEFAULT_PRIORITY);
    SlotHandle connectOnce(SignalRef id, void (*fn)(Arg), uint8_t prio = PE_DEFAULT_PRIORITY);

    // Wildcard: runs for EVERY fired signal and is told which one.
    SlotHandle connectAll(void (*fn)(void* ctx, SignalId id, Arg), void* ctx = nullptr, uint8_t prio = PE_DEFAULT_PRIORITY);

    // Member-function slots, no heap, no std::function:
    //   events.connectMethod<Pump, &Pump::onStart>(SIG_START, &pump);
    template <class T, void (T::*M)(Arg)>
    SlotHandle connectMethod(SignalRef id, T* obj, uint8_t prio = PE_DEFAULT_PRIORITY) {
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

#if PE_ENABLE_URGENT
    // Urgent signals, such as an emergency stop or a fault, have their own queue
    // with PE_URGENT_QUEUE_SIZE places. update() empties it before it takes the
    // next normal event, so an urgent event waits at most for the slot that is
    // running, and a full normal queue cannot keep it out. It applies however the
    // signal is emitted: emit(), emitFromISR(), timers, chains and inputs.
    void    setUrgent(SignalRef id, bool on = true);
    bool    isUrgent(SignalRef id) const;
    uint8_t queuedUrgent() const { return uCount; }
    uint8_t peakUrgent() const   { return uPeak; }   // most urgent events waiting at once
#endif

    // -----------------------------------------------------------
    // Emitting
    // -----------------------------------------------------------
    bool emit(SignalRef id, Arg arg = Arg());               // queued. main context.
    bool emitFromISR(SignalRef id, Arg arg = Arg());        // queued. safe inside an ISR.
    bool emitNow(SignalRef id, Arg arg = Arg()) {          // synchronous. main context only.
        PESettingsCheck::check();                          // see the end of PulseEventsConfig.h
        return runEmitNow(id, arg);
    }
                                                           // false if nested deeper than PE_MAX_NESTING.

    // Run from loop(): services scheduler/debounce/playback/watchdogs, then
    // dispatches up to PE_MAX_EVENTS_PER_UPDATE queued events.
    void update() { PESettingsCheck::check(); runUpdate(); }   // check: see PulseEventsConfig.h

    // How long until update() next has timed work: a scheduled emit, a debounced
    // event, a playback step or a watchdog deadline. 0 means call update() now
    // (events are queued or something is already due); PE_NO_DEADLINE means
    // nothing timed is pending. Lets a sketch sleep between updates. An interrupt
    // that emits can still wake the board earlier, so call update() after waking.
    uint32_t msUntilNext() const;

    // -----------------------------------------------------------
    // Rules
    // -----------------------------------------------------------
#if PE_ENABLE_CONSTRAINTS
    // Throttle: signal may fire at most once per minIntervalMs. First emit after
    // boot always passes. Extra events are dropped (counted in getBlockedCount).
    void setThrottle(SignalRef id, uint16_t minIntervalMs);
    // Gate: signal only fires while cond() returns true.
    void setCondition(SignalRef id, bool (*cond)());
    void setSignalConstraints(SignalRef id, uint16_t minIntervalMs, bool (*cond)() = nullptr);
    uint8_t getBlockedCount(SignalRef id) const;
#endif

#if PE_ENABLE_DEBOUNCING
    // True (trailing-edge) debounce: fires once, quietMs after the LAST emit of
    // a burst, carrying the last payload. quietMs = 0 disables it.
    bool setDebounce(SignalRef id, uint16_t quietMs);
#endif

#if PE_ENABLE_DEPENDENCIES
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

#if PE_ENABLE_SCHEDULING
    // Emit `id` after delayMs, then (with repeat) every intervalMs. Both <= ~24 days.
    // Returns a handle or PE_INVALID_HANDLE. Finished one-shot entries are recycled.
    SchedHandle schedule(SignalRef id, uint32_t delayMs, Arg arg = Arg(), bool repeat = false, uint32_t intervalMs = 0);
    bool cancel(SchedHandle h);
    uint8_t cancelAll(SignalRef id);                        // returns how many were cancelled
    // Short forms: every(1000, SIG_TICK) emits SIG_TICK once a second, starting a
    // second from now; after(500, SIG_OFF) emits SIG_OFF once, half a second from now.
    SchedHandle every(uint32_t ms, SignalRef id, Arg arg = Arg()) { return schedule(id, ms, arg, true, ms); }
    SchedHandle after(uint32_t ms, SignalRef id, Arg arg = Arg()) { return schedule(id, ms, arg, false, 0); }
    // Emit `id` `times` times, every everyMs, the first time everyMs from now.
    SchedHandle repeat(uint16_t times, uint32_t everyMs, SignalRef id, Arg arg = Arg());
    // With a timer's handle: restart() waits the whole time again from now (the
    // delay of a one-shot timer, the interval of a repeating one); setPeriod()
    // sets a new delay or interval and restarts with it; remaining() tells how
    // long until it fires next, or PE_NEVER if it is not running. A timer that
    // has fired its last time is finished, and its handle no longer works.
    bool        restart(SchedHandle h);
    bool        setPeriod(SchedHandle h, uint32_t ms);
    uint32_t    remaining(SchedHandle h) const;
#endif

#if PE_ENABLE_SEQUENCES
    // Run a sequence (see PESequence above) from its first step. It runs until its
    // first wait right away; signals and update() carry it on from there. A
    // sequence that is already running starts again from the top. Each sequence
    // takes one of PE_MAX_SEQUENCES places the first time it starts. False if
    // there is no place left, or if called from inside the sequence itself.
    bool startSequence(PESequence& seq);
    void stopSequence(PESequence& seq);
#endif

#if PE_ENABLE_LAST_FIRED
    // How long ago `id` last fired, in ms (up to about 49 days), or PE_NEVER if it
    // has not fired since start or reset().
    uint32_t msSince(SignalRef id) const;
    // The value `id` last fired with; Arg() (zero) if it has not fired.
    Arg      lastValue(SignalRef id) const;
    // Changes only: an event that carries the same value the signal last fired
    // with is dropped (and counted in getBlockedCount()). Checked after every other
    // rule, just before the slots run. For a sensor that reports the same reading
    // again and again.
    void setChangesOnly(SignalRef id, bool on = true);
    bool isChangesOnly(SignalRef id) const;
#endif

#if PE_ENABLE_CHAINS
    // When `trigger` fires, emit each of sigs[] (after delaysMs[i]; 0 = immediately queued).
    bool addChain(SignalRef trigger, const SignalId* sigs, const uint16_t* delaysMs, uint8_t count);
#endif

#if PE_ENABLE_RECORDING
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

#if PE_ENABLE_WATCHDOGS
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

#if PE_ENABLE_PLC_TIMERS
    // PLC timers, the TON, TOF and TP of IEC 61131-3. Each follows an input that
    // is on or off and switches an output: outOn fires when the output turns on,
    // and outOff, if given, when it turns off.
    //   onDelay:  the output turns on once the input has stayed on for ms, and
    //             off as soon as the input goes off ("open for 10 s").
    //   offDelay: the output turns on as soon as the input goes on, and off once
    //             the input has stayed off for ms ("run on for 30 s after").
    //   pulse:    the output turns on when the input goes on, and off ms later,
    //             whatever the input does meanwhile. Another pulse needs the
    //             input to go off and on again.
    // Each event of `input` sets the input from its value: non-zero is on, as
    // watchPin() sends HIGH. For any other input, such as a pin that is on when
    // LOW, or the two signals of watchAnalog(), pass PE_NONE as input and set it
    // from a slot of your own with setPlcInput(). Inputs and outputs start off.
    // A timer is known by its outOn signal. ms is 1 ms to about 24 days.
    bool onDelay(SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff = PE_NONE);
    bool offDelay(SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff = PE_NONE);
    bool pulse(SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff = PE_NONE);
    void setPlcInput(SignalRef outOn, bool on);   // set the input of the timer with this outOn
    bool isPlcOn(SignalRef outOn) const;          // is that timer's output on
#endif

#if PE_ENABLE_INPUTS
    // Pins and keys are read in update(), so call it every few milliseconds for
    // these to work. Pins, buttons, analog pins and encoders share PE_MAX_INPUTS
    // places; keys have PE_MAX_KEYS.
    //
    // watchPin: emits `sig` with Arg::Int(HIGH or LOW) each time the pin changes
    // level and then stays there for the debounce time. Set the pin's mode yourself.
    bool watchPin(uint8_t pin, SignalRef sig);
    // addButton: a push button between `pin` and GND (this switches the internal
    // pull-up on). onClick fires for a short press. onLongPress fires once while the
    // button is still held after the long-press time, and the release after it is
    // not a click. With onDoubleClick set, a click waits the double-click time after
    // release to be sure no second press follows, and two quick presses give one
    // onDoubleClick and no click. Pass PE_NONE for any you do not need. Each event
    // carries the pin number (Arg::Uint), so one slot can serve several buttons.
    bool addButton(uint8_t pin, SignalRef onClick, SignalRef onLongPress = PE_NONE, SignalRef onDoubleClick = PE_NONE);
    // Times used by every input. Defaults: 30 ms debounce, 800 ms long press,
    // 300 ms double click.
    void setButtonTiming(uint16_t debounceMs, uint16_t longPressMs, uint16_t doubleClickMs);
    // addRepeatButton: for + and - buttons. `sig` fires as soon as the button is
    // pressed, and again and again while it is held: first after 500 ms, then
    // every 150 ms (see setRepeatTiming). Carries the pin number, like addButton.
    bool addRepeatButton(uint8_t pin, SignalRef sig);
    // everyMs 0: no repeats, only the press.
    void setRepeatTiming(uint16_t firstMs, uint16_t everyMs);
    // For a button that connects the pin to 3.3 V / 5 V when pressed (or a module
    // whose output goes HIGH, like a touch sensor), call setPressedLevel(pin, HIGH)
    // after adding it. It switches the pin's internal pull-down on where the board
    // has one (ESP32, Pico, STM32, SAMD); on an Uno, Mega or Nano, fit a 10k resistor from
    // the pin to GND. LOW goes back to the normal wiring. False if no button
    // (addButton or addRepeatButton) uses that pin.
    bool setPressedLevel(uint8_t pin, uint8_t level);

    // addEncoder: a rotary encoder on two pins (CLK and DT on the common KY-040
    // module). `sig` fires once per click, carrying +1 one way and -1 the other
    // (Arg::Int); swap the pins if it counts the wrong way. stepsPerClick is how
    // many signal changes one click makes: 4 on most encoders, 2 or 1 on some.
    // The pins are read in update(), so a loop() that blocks misses fast turns.
    bool addEncoder(uint8_t pinA, uint8_t pinB, SignalRef sig, uint8_t stepsPerClick = 4);

    // Analog pins are read every PE_INPUT_POLL_MS (10 ms), and each reading counts
    // for 1/8 of an average, so a single noisy reading moves it only a little.
    // Events carry the average reading (Arg::Uint).
    //
    // watchAnalog: onHigh fires when the reading rises above highLevel, onLow when
    // it falls below lowLevel. After one has fired, it cannot fire again until the
    // reading has crossed the other level, so a reading that wobbles around one
    // level does not fire over and over. If the reading is already above highLevel
    // (or below lowLevel) when watching starts, that event fires at the first
    // reading. Pass PE_NONE for a signal you do not need; lowLevel must not be
    // above highLevel.
    bool watchAnalog(uint8_t pin, SignalRef onHigh, uint16_t highLevel, SignalRef onLow, uint16_t lowLevel);
    // trackAnalog: `sig` fires with the first reading, then each time the reading
    // has moved by minChange or more from the last one sent. For knobs, sliders
    // and showing a sensor on a display.
    bool trackAnalog(uint8_t pin, SignalRef sig, uint16_t minChange);

    // onKey: a key typed into `from` (normally Serial, as in onKey(Serial, 'r',
    // SIG_REPORT)) emits `sig`, carrying the key (Arg::Int). Key 0 catches every key
    // that has no signal of its own, except line endings. Mapping a key again
    // replaces its signal. Keys are read in update(), all from the same stream.
    bool onKey(Stream& from, char key, SignalRef sig);

    // Inputs on an I/O expander, shift register or multiplexer: give a function
    // that reads them. Every input then reads through it, so number the
    // expander's pins as you like (for example 100 and up) and pass the other
    // numbers on to digitalRead(). With a reader set, the library does not call
    // pinMode(): set your pins up yourself. Set readers before adding inputs.
    void setPinReader(int (*read)(uint8_t pin))    { pinReader = read; }
    void setAnalogReader(int (*read)(uint8_t pin)) { analogReader = read; }
#endif

#if PE_ENABLE_KEYPADS
    // addKeypad: a keypad of rows and columns, such as the 4x4 and 3x4 membrane
    // keypads, scanned every 5 ms in update(). onPress fires when a key is
    // pressed and onRelease, if given, when it is let go, each carrying the
    // key's character (Arg::Int) from keyMap, which lists them row by row:
    // "123A456B789C*0#D" for a 4x4. A key typed with onKey() carries its
    // character the same way, so one slot can serve both.
    // rowPins and colPins are arrays that must stay, such as globals. The rows
    // are inputs with the pull-up on, read like any input (also through
    // setPinReader()); the columns are driven LOW one at a time and must be the
    // board's own pins. Up to 32 keys. Keys pressed together are each reported.
    // Keys use the button debounce time (setButtonTiming, 30 ms by default).
    // onHold, if given, fires once when a key is still held after the long-press
    // time (setButtonTiming, 800 ms by default), carrying the key like onPress.
    // Hold and repeat follow the key pressed last, one key at a time.
    bool addKeypad(const uint8_t* rowPins, uint8_t rows, const uint8_t* colPins, uint8_t cols,
                   const char* keyMap, SignalRef onPress, SignalRef onRelease = PE_NONE,
                   SignalRef onHold = PE_NONE);
    // addAnalogKeypad: a keypad on one analog pin, whose keys join resistors
    // into a divider so each key gives the pin its own reading. keyMap lists the
    // keys and levels[] the reading of each, in the same order (as many levels
    // as keys, up to 32); noKeyLevel is the reading with no key down, 0 with a
    // pull-down and the analog maximum with a pull-up. A reading counts as the
    // key with the nearest level, so measure the levels on your board, for
    // example with trackAnalog(). levels must stay, such as a global array. The
    // pin is read through setAnalogReader() if one is set. One key at a time:
    // two keys together give a reading of their own. Events, debounce, hold and
    // repeat work as for addKeypad().
    bool addAnalogKeypad(uint8_t pin, const char* keyMap, const uint16_t* levels, uint16_t noKeyLevel,
                         SignalRef onPress, SignalRef onRelease = PE_NONE, SignalRef onHold = PE_NONE);
    // setKeypadRepeat: the keys listed fire onPress again and again while held,
    // like addRepeatButton (first after 500 ms, then every 150 ms, see
    // setRepeatTiming), for + and - or up and down keys: setKeypadRepeat(SIG_KEY,
    // "AB"). A key that repeats does not fire onHold. The keypad is known by its
    // onPress signal; every keypad with that signal gets the list. The text must
    // stay, as keyMap does; nullptr stops the repeats. False if no keypad has
    // that onPress signal.
    bool setKeypadRepeat(SignalRef onPress, const char* repeatKeys);
#endif

#if PE_ENABLE_COMMANDS
    // onCommand: a line typed into `from` (normally Serial) that starts with
    // `name` emits `sig` at once (emitNow), carrying the rest of the line as text
    // (Arg::Str): "move 10 -2.5" gives "10 -2.5". Connect a slot that takes text
    // (connectString) and take the text apart with argInt(), argFloat() and
    // argWord(). The text is only valid until the slots return. Names match
    // without regard to case. help is shown by printCommands(). Use F("...") for
    // name and help together to keep them in flash on AVR.
    // Keys mapped with onKey() still act at once, even in the middle of a line,
    // so map only characters no command contains, such as ! ? ~. Every other
    // character goes into the line, which ends with Enter (CR or LF).
    bool onCommand(Stream& from, const char* name, SignalRef sig, const char* help = nullptr);
    bool onCommand(Stream& from, const __FlashStringHelper* name, SignalRef sig, const __FlashStringHelper* help = nullptr);
    void onUnknownCommand(SignalRef sig);       // any other line; carries the whole line
    void printCommands(Print& out = Serial);    // every command with its help
    // The parts of a command's text, separated by spaces: index 0 is the first.
    // argInt() reads whole numbers (0x.. for hex), argFloat() decimals; both
    // return `fallback` if that part is missing or not a number. argWord()
    // copies a part into out (with its terminating zero); false if missing.
    static uint8_t argCount(const char* args);
    static long    argInt(const char* args, uint8_t index, long fallback = 0);
    static float   argFloat(const char* args, uint8_t index, float fallback = 0.0f);
    static bool    argWord(const char* args, uint8_t index, char* out, uint8_t size);
#endif

#if PE_ENABLE_PERFORMANCE
    void enablePerformanceMonitoring(bool enable) { perfEnabled = enable; }
    bool getStats(SignalRef id, uint16_t& fireCount, uint32_t& avgMicros) const;
#endif

#if PE_ENABLE_SLOW_WATCH
    // Report (via diagnostics) any slot that takes longer than thresholdMs.
    // NOTE: this DETECTS slow slots after they return; it cannot interrupt one.
    void setSlowSlotThreshold(uint16_t thresholdMs) { slowThreshold = thresholdMs; slowSet = true; }
    bool wasSlowSlotDetected() const { return slowDetected; }
    void getLastSlowSlot(SignalId& id, uint32_t& durationMs) const { id = slowSig; durationMs = slowMs; }
#endif

#if PE_ENABLE_HOOKS
    // Before-hook runs once per emitted event (before debounce/rules); it may
    // change the payload or block the event. After-hook runs after a fire.
    void setBeforeHook(PEBeforeHook h) { beforeHook = h; }
    void setAfterHook(PEAfterHook h)   { afterHook = h; }
#endif

    // -----------------------------------------------------------
    // Diagnostics / info
    // -----------------------------------------------------------
#if PE_ENABLE_TRACE
    // Prints a line for every event as it happens: the time, the signal (its name
    // if setNameResolver() gives one), its value as a whole number, and the rule
    // that stopped it, if one did:
    //   1200 ms  BUTTON (2)
    //   1250 ms  REPORT (0)  blocked: throttle
    // traceOff() stops it. Its printing code is only linked in if traceTo() is called.
    void traceTo(Print& out) { traceOut = &out; traceFn = &PulseEvents::traceLine; }
    void traceOff()          { traceFn = nullptr; }
#endif
    void setDiagnosticsCallback(PEDiagFn fn) { diagFn = fn; }
    // Names for printSystemState(). Return nullptr for a signal without a name.
    void setNameResolver(PENameFn fn)        { nameFn = fn; flashNameFn = nullptr; }
    void setNameResolver(PEFlashNameFn fn)   { flashNameFn = fn; nameFn = nullptr; }

#if PE_ENABLE_URGENT
    uint8_t  queuedEvents() const { return (uint8_t)(qCount + uCount); }   // normal and urgent
#else
    uint8_t  queuedEvents() const { return qCount; }
#endif
    uint16_t droppedEvents() const;                        // safe to call while ISRs emit
    void     printSystemState(Print& out = Serial);
    static uint32_t getFreeRAM();                          // 0 if the platform can't tell

    // Peaks: the most that was in use at the same time since start (or since
    // resetPeaks()). Compare them with PE_QUEUE_SIZE, PE_MAX_SLOTS and
    // PE_MAX_SCHEDULED to size those settings. Rules, dependencies and chains are
    // never freed, so their current counts (printSystemState) are their peaks.
    uint8_t  peakQueued() const    { return qPeak; }   // normal queue
    uint8_t  peakSlots() const     { return slotPeak; }
#if PE_ENABLE_SCHEDULING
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
#if PE_ENABLE_PRIORITIES
        uint8_t  prio;
#endif
    };

    struct Event { Arg arg; SignalId id; uint8_t depth; };

#if PE_ENABLE_CONSTRAINTS || PE_ENABLE_PERFORMANCE
    struct Meta {
        uint8_t  blocked;
#if PE_ENABLE_CONSTRAINTS && !PE_ENABLE_LAST_FIRED   // with it, lastAt[] and firedBits[] serve
        uint8_t  fired;                   // has fired at least once (throttle start condition)
        uint32_t lastFire;
#endif
#if PE_ENABLE_CONSTRAINTS
        uint16_t minInterval;
        bool   (*cond)();
#endif
#if PE_ENABLE_PERFORMANCE
        uint16_t count;
        uint32_t totalUs;
#endif
    };
#endif

#if PE_ENABLE_SCHEDULING
    // interval: the repeat interval, or for a one-shot timer its delay (restart() uses it).
    // left: firings left for repeat(); 0 = no limit.
    struct Sched { uint32_t due; uint32_t interval; Arg arg; SignalId sig; uint8_t flags; uint16_t gen; uint16_t left; };
    enum { SCHED_ACTIVE = 1, SCHED_REPEAT = 2 };
#endif
#if PE_ENABLE_DEBOUNCING
    struct Debounce { uint32_t due; Arg arg; uint16_t quietMs; SignalId sig; uint8_t pending; };
#endif
#if PE_ENABLE_DEPENDENCIES
    enum { DEP_EVENT = 0, DEP_STATE, DEP_HYBRID };
    enum { DEP_MET = 1, DEP_CONSUME = 2 };
    struct Dep { uint32_t metAt; uint32_t timeout; bool (*cond)(); SignalId sig; SignalId prereq; uint8_t type; uint8_t flags; };
#endif
#if PE_ENABLE_CHAINS
    struct Chain { SignalId trigger; uint8_t count; SignalId sigs[PE_MAX_CHAIN_LEN]; uint16_t delays[PE_MAX_CHAIN_LEN]; };
#endif
#if PE_ENABLE_RECORDING
    struct Rec { uint32_t t; Arg arg; SignalId sig; };
#endif
#if PE_ENABLE_INPUTS
    enum { IN_PIN = 0, IN_BUTTON, IN_REPEAT, IN_THRESHOLD, IN_TRACK, IN_ENCODER };     // Input::kind
    // Input::flags. Pins and buttons use the first six; analog inputs use their own
    // three in the same bits.
    enum { IN_RAW = 1, IN_STABLE = 2, IN_LONG_SENT = 4, IN_WAIT_DOUBLE = 8, IN_SUPPRESS = 16, IN_PRESS_HIGH = 32,
           IN_ABOVE = 1, IN_BELOW = 2, IN_SENT = 4 };
    // t: press start (long press), release time (double click) or next repeat
    struct PinIn     { uint32_t rawSince; uint32_t t; };
    // sum: 8 x the average reading. Threshold: high/low are the levels. Track:
    // high is the smallest change sent, low the last reading sent.
    struct AnalogIn  { uint32_t sum; uint16_t high; uint16_t low; };
    // state: the pins now (bits 0-1) and at a click position (bits 2-3)
    struct EncoderIn { uint8_t pinB; uint8_t state; int8_t count; uint8_t steps; };
    // a, b, c: signals (button: click, long press, double click; threshold: high, low)
    struct Input { union { PinIn dig; AnalogIn ana; EncoderIn enc; }; uint8_t pin; uint8_t kind; uint8_t flags; SignalId a, b, c; };
    struct Key   { char key; SignalId sig; };
#endif
#if PE_ENABLE_WATCHDOGS
    struct Watchdog { uint32_t deadline; uint32_t timeout; SignalId trigger; SignalId expected; SignalId fault; uint8_t armed; };
#endif
#if PE_ENABLE_PLC_TIMERS
    // kind: PLC_ON_DELAY, PLC_OFF_DELAY or PLC_PULSE. flags: P_IN the input is
    // on, P_Q the output is on, P_SENT the output last emitted (a full queue can
    // hold it back), P_RUN timing until `due`.
    enum { PLC_ON_DELAY = 0, PLC_OFF_DELAY, PLC_PULSE };
    enum { P_IN = 1, P_Q = 2, P_SENT = 4, P_RUN = 8 };
    struct PlcTimer { uint32_t due; uint32_t ms; SignalId input; SignalId outOn; SignalId outOff; uint8_t kind; uint8_t flags; };
#endif
#if PE_ENABLE_KEYPADS
    // raw: the keys down at the last scan, stable: the keys reported down;
    // changedAt: when raw last changed (low 16 bits of millis). held: the bit of
    // the key pressed last while it stays down (KP_NONE: none), heldAt: when it
    // was pressed or last repeated. A one-pin analog keypad (KP_ANALOG) has its
    // levels in place of the row pins, its no-key level in place of the column
    // pins, its pin in rows and its key count in cols.
    enum { KP_NONE = 0xFF, KP_HOLD_SENT = 1, KP_REPEATING = 2, KP_ANALOG = 4 };
    struct Keypad { union { const uint8_t* rowPins; const uint16_t* levels; };
                    union { const uint8_t* colPins; uint16_t noKey; };
                    const char* keys; const char* repeat; uint32_t raw; uint32_t stable;
                    uint16_t changedAt; uint16_t heldAt; uint8_t rows; uint8_t cols;
                    uint8_t held; uint8_t flags; SignalId press; SignalId release; SignalId hold; };
#endif

    template <class T, void (T::*M)(Arg)>
    static void methodTrampoline(void* c, Arg a) { (static_cast<T*>(c)->*M)(a); }

    // ---- data ----
    Slot     slots[PE_MAX_SLOTS] {};
    uint8_t  slotCount {};
    bool     slotsDirty {};                  // tombstones / unsorted appends pending
    uint8_t  dispatchLevel {};
    uint8_t  curDepth {};
    bool     resetPending {};                // reset() was called from inside a slot
    uint8_t  lastUid {};                     // last slot handle handed out
    uint8_t  muteBits[(PE_MAX_SIGNALS + 7) / 8] {};
    uint8_t  latestBits[(PE_MAX_SIGNALS + 7) / 8] {};
#if PE_ENABLE_URGENT
    uint8_t  urgentBits[(PE_MAX_SIGNALS + 7) / 8] {};
    Event    urgentQ[PE_URGENT_QUEUE_SIZE] {};
    uint8_t  uHead {}, uTail {}, uCount {}, uPeak {};
#endif

    Event    queue[PE_QUEUE_SIZE] {};
    uint8_t  qHead {}, qTail {}, qCount {};
    uint16_t dropped {};
    uint8_t  qPeak {};                       // most events queued at once
    uint8_t  slotPeak {};                    // most slots in use at once

#if PE_ENABLE_CONSTRAINTS || PE_ENABLE_PERFORMANCE
    Meta     meta[PE_MAX_SIGNALS] {};
#endif
#if PE_ENABLE_SCHEDULING
    Sched    sched[PE_MAX_SCHEDULED] {};
    uint8_t  schedPeak {};                   // most schedules active at once
#endif
#if PE_ENABLE_DEBOUNCING
    Debounce deb[PE_MAX_DEBOUNCE] {};
    uint8_t  debCount {};
#endif
#if PE_ENABLE_DEPENDENCIES
    Dep      deps[PE_MAX_DEPENDENCIES] {};
    uint8_t  depCount {};
#endif
#if PE_ENABLE_CHAINS
    Chain    chains[PE_MAX_CHAINS] {};
    uint8_t  chainCount {};
#endif
#if PE_ENABLE_RECORDING
    Rec      rec[PE_MAX_RECORDING] {};
    uint8_t  recCount {};
    bool     recording {};
    bool     playing {};
    uint8_t  playIdx {};
    uint32_t recStart {};
    uint32_t playStart {};
    uint16_t playSpeedX256 {};              // 256 = normal speed
#endif
#if PE_ENABLE_WATCHDOGS
    Watchdog dogs[PE_MAX_WATCHDOGS] {};
    uint8_t  dogCount {};
#endif
#if PE_ENABLE_PLC_TIMERS
    PlcTimer plc[PE_MAX_PLC_TIMERS] {};
    uint8_t  plcCount {};
#endif
#if PE_ENABLE_KEYPADS
    Keypad   keypads[PE_MAX_KEYPADS] {};
    uint8_t  keypadCount {};
    uint16_t keypadAt {};                  // when the keypads were last scanned (low 16 bits of millis)
    void   (*keypadPoll)(PulseEvents&, uint32_t) = nullptr;   // set by the first addKeypad()
    // set once a keypad has a hold signal or repeat keys, so sketches without
    // them do not link that code
    void   (*keypadHoldFn)(PulseEvents&, Keypad&, uint16_t) = nullptr;
#endif
#if PE_ENABLE_INPUTS
    Input    inputs[PE_MAX_INPUTS] {};
    uint8_t  inputCount {};
    uint16_t debounceMs {}, longPressMs {}, doubleClickMs {}, repeatFirstMs {}, repeatEveryMs {};
    bool     timingSet {};                 // false: defaults are filled in when first needed
    uint16_t analogAt {};                  // when the analog pins were last read (low 16 bits of millis)
    Key      keys[PE_MAX_KEYS] {};
    uint8_t  keyCount {};
    Stream*  keyIn {};
    // Set when the first input of each kind is added. update() calls the input
    // code only through these, so a sketch does not link the code for kinds of
    // input it never adds.
    void   (*inputPoll)(PulseEvents&, uint32_t) = nullptr;     // pins and buttons
    void   (*analogPoll)(PulseEvents&, uint32_t) = nullptr;
    void   (*encoderPoll)(PulseEvents&, uint32_t) = nullptr;
    void   (*keyPoll)(PulseEvents&, uint32_t) = nullptr;
    int    (*pinReader)(uint8_t) = nullptr;      // setPinReader(); nullptr = digitalRead()
    int    (*analogReader)(uint8_t) = nullptr;   // setAnalogReader(); nullptr = analogRead()
#endif
#if PE_ENABLE_SEQUENCES
    PESequence* seqs[PE_MAX_SEQUENCES] {};
    uint8_t  seqCount {};
    // Set by the first startSequence(), so sketches without sequences do not link their code.
    void   (*seqResume)(PulseEvents&, SignalId, const Arg&) = nullptr;
    void   (*seqService)(PulseEvents&, uint32_t) = nullptr;
#endif
#if PE_ENABLE_COMMANDS
    struct Command { const char* name; const char* help; SignalId sig; uint8_t flash; };
    Command  cmds[PE_MAX_COMMANDS] {};
    uint8_t  cmdCount {};
    char     cmdLine[PE_COMMAND_LINE] {};
    uint8_t  cmdLen {};
    bool     cmdOverflow {};
    bool     cmdUnknownSet {};
    SignalId cmdUnknown {};
    void   (*cmdFeed)(PulseEvents&, char) = nullptr;   // set by onCommand()
#endif
#if PE_ENABLE_LAST_FIRED
    uint32_t lastAt[PE_MAX_SIGNALS] {};
    Arg      lastVal[PE_MAX_SIGNALS] {};
    uint8_t  firedBits[(PE_MAX_SIGNALS + 7) / 8] {};
    uint8_t  changesBits[(PE_MAX_SIGNALS + 7) / 8] {};
#endif
#if PE_ENABLE_TRACE
    Print*   traceOut {};
    void   (*traceFn)(PulseEvents&, SignalId, const Arg&, uint8_t) = nullptr;
#endif
#if PE_ENABLE_PERFORMANCE
    bool     perfEnabled {};
#endif
#if PE_ENABLE_SLOW_WATCH
    uint16_t slowThreshold {};
    bool     slowSet {};                   // false: use the 1000 ms default
    bool     slowDetected {};
    SignalId slowSig {};
    uint32_t slowMs {};
#endif
#if PE_ENABLE_HOOKS
    PEBeforeHook beforeHook {};
    PEAfterHook  afterHook {};
#endif
    PEDiagFn diagFn {};
    PENameFn nameFn {};
    PEFlashNameFn flashNameFn {};

    // ---- internals ----
    void init();
#if PE_ENABLE_SLOW_WATCH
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
#if PE_ENABLE_SCHEDULING
    void serviceScheduler(uint32_t now);
    uint8_t activeScheduled() const;
#endif
#if PE_ENABLE_DEBOUNCING
    void serviceDebounce(uint32_t now);
    Debounce* findDebounce(SignalId id);
#endif
#if PE_ENABLE_DEPENDENCIES
    bool checkDependencies(SignalId id, uint32_t now);
    void onFiredDependencies(SignalId id, uint32_t now);
#endif
#if PE_ENABLE_CHAINS
    void triggerChains(SignalId id, uint8_t depth);
#endif
#if PE_ENABLE_RECORDING
    void recordEvent(SignalId id, const Arg& arg, uint32_t now);
    void servicePlayback(uint32_t now);
    uint32_t playbackTime(uint32_t recordedMs) const;
#endif
#if PE_ENABLE_INPUTS
    Input* newInput(uint8_t pin, uint8_t kind, SignalId forDiag);
    bool addPinInput(uint8_t pin, uint8_t kind, SignalId a, SignalId b, SignalId c);
    bool addAnalogInput(uint8_t pin, uint8_t kind, SignalId a, SignalId b, uint16_t high, uint16_t low);
    void timingDefaults();
    void emitInput(SignalId sig, uint8_t pin);
    bool emitReading(SignalId sig, uint16_t value);
    void serviceInputs(uint32_t now);
    void serviceAnalog(uint32_t now);
    void serviceEncoders(uint32_t now);
    void serviceKeys(uint32_t now);
    static void pollInputs(PulseEvents& s, uint32_t now)   { s.serviceInputs(now); }
    static void pollAnalog(PulseEvents& s, uint32_t now)   { s.serviceAnalog(now); }
    static void pollEncoders(PulseEvents& s, uint32_t now) { s.serviceEncoders(now); }
    static void pollKeys(PulseEvents& s, uint32_t now)     { s.serviceKeys(now); }
    int  readPin(uint8_t pin) const    { return pinReader ? pinReader(pin) : digitalRead(pin); }
    int  readAnalog(uint8_t pin) const { return analogReader ? analogReader(pin) : (int)analogRead(pin); }
    void setPinMode(uint8_t pin, uint8_t mode) { if (!pinReader) pinMode(pin, mode); }
    uint8_t encoderPins(uint8_t a, uint8_t b) const;
#endif
#if PE_ENABLE_SEQUENCES
    void runSequence(PESequence& s);
    void resumeSequences(SignalId id, const Arg& arg);
    void serviceSequences(uint32_t now);
    static void seqResumeHook(PulseEvents& s, SignalId id, const Arg& arg) { s.resumeSequences(id, arg); }
    static void seqServiceHook(PulseEvents& s, uint32_t now) { s.serviceSequences(now); }
#endif
#if PE_ENABLE_COMMANDS
    bool addCommand(Stream& from, const char* name, SignalRef sig, const char* help, bool flash);
    void feedCommand(char c);
    void runCommandLine();
    static void cmdFeedHook(PulseEvents& s, char c) { s.feedCommand(c); }
#endif
#if PE_ENABLE_SCHEDULING
    Sched* findSched(SchedHandle h);
#endif
#if PE_ENABLE_TRACE
    // why: 0 = fired, else the rule that stopped the event (TR_...)
    enum { TR_FIRED = 0, TR_MUTED, TR_HOOK, TR_DEBOUNCE, TR_CONDITION, TR_THROTTLE, TR_DEPENDENCY, TR_UNCHANGED };
    static void traceLine(PulseEvents& s, SignalId id, const Arg& arg, uint8_t why);
#endif
#if PE_ENABLE_WATCHDOGS
    void serviceWatchdogs(uint32_t now);
    void onFiredWatchdogs(SignalId id, uint32_t now);
#endif
#if PE_ENABLE_PLC_TIMERS
    bool addPlc(uint8_t kind, SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff);
    void plcInput(PlcTimer& t, bool on, uint32_t now);
    void plcSend(PlcTimer& t);
    void servicePlc(uint32_t now);
    void onFiredPlc(SignalId id, const Arg& arg, uint32_t now);
#endif
#if PE_ENABLE_KEYPADS
    Keypad* newKeypad(const char* keyMap, uint8_t count, SignalRef onPress, SignalRef onRelease, SignalRef onHold);
    uint32_t scanKeypad(const Keypad& k);
    void keypadHold(Keypad& k, uint16_t t);
    static void holdKeypad(PulseEvents& s, Keypad& k, uint16_t t) { s.keypadHold(k, t); }
    void serviceKeypads(uint32_t now);
    static void pollKeypads(PulseEvents& s, uint32_t now) { s.serviceKeypads(now); }
#endif
};

#endif // PULSEEVENTS_H
