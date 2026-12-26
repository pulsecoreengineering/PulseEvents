/*
 * PulseEvents.cpp - implementation
 * Author: Alex Gabriel Malisa
 */
#include "PulseEvents.h"
#include <string.h>

// ---------------------------------------------------------------
// Portable critical section (used ONLY around the event queue)
// ---------------------------------------------------------------
// The Raspberry Pi Pico core ships the pico-sdk; its hardware spinlocks can keep
// the second core out of the queue, which masking interrupts alone cannot.
#if defined(ARDUINO_ARCH_RP2040) && defined(__has_include)
  #if __has_include(<hardware/sync.h>)
    #define PE_RP2040_SPINLOCK 1
  #endif
#endif

#if defined(__AVR__)                    // classic AVR and megaAVR (Nano Every) alike
  #include <avr/io.h>
  #include <avr/interrupt.h>
  #define PE_CRIT_VAR   uint8_t peSreg_
  #define PE_LOCK()    do { peSreg_ = SREG; cli(); } while (0)
  // The barrier keeps the compiler from moving queue writes past the SREG
  // restore (a volatile store alone does not order normal memory accesses).
  #define PE_UNLOCK()     do { __asm__ volatile("" ::: "memory"); SREG = peSreg_; } while (0)
#elif defined(ESP32)
  static portMUX_TYPE peMux_ = portMUX_INITIALIZER_UNLOCKED;
  #define PE_CRIT_VAR   uint8_t peDummy_ = 0; (void)peDummy_
  #define PE_LOCK()    portENTER_CRITICAL_SAFE(&peMux_)
  #define PE_UNLOCK()     portEXIT_CRITICAL_SAFE(&peMux_)
#elif defined(ESP8266)
  // One core. Raise the interrupt level, then put the previous level back, so a
  // call from inside an ISR leaves interrupts as it found them (noInterrupts()
  // and interrupts() would switch them on in the middle of the ISR).
  #define PE_CRIT_VAR   uint32_t pePs_
  #define PE_LOCK()    do { pePs_ = xt_rsil(15); } while (0)
  #define PE_UNLOCK()     xt_wsr_ps(pePs_)
#elif defined(PE_RP2040_SPINLOCK)
  // RP2040 / RP2350: either core may emit. Taking the hardware spinlock keeps the
  // other core out and masks interrupts on this one; the saved state goes back on
  // release, so this is also correct inside an ISR. A striped lock may be shared
  // with the SDK, which is safe: it is held only for a few instructions here and
  // never taken twice by the same code.
  #include <hardware/sync.h>
  #define PE_SPINLOCK   spin_lock_instance(PICO_SPINLOCK_ID_STRIPED_FIRST)
  #define PE_CRIT_VAR   uint32_t peIrq_
  #define PE_LOCK()    do { peIrq_ = spin_lock_blocking(PE_SPINLOCK); } while (0)
  #define PE_UNLOCK()     spin_unlock(PE_SPINLOCK, peIrq_)
#elif defined(__ARM_ARCH_6M__) || defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || \
      defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8M_BASE__)
  // Other Cortex-M (SAMD, STM32, nRF...): save/restore PRIMASK, so this is also
  // correct when called from inside an ISR (plain interrupts() would re-enable them)
  #define PE_CRIT_VAR   uint32_t pePrimask_
  #define PE_LOCK()    do { __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(pePrimask_) :: "memory"); } while (0)
  #define PE_UNLOCK()     do { __asm__ volatile("msr primask, %0" :: "r"(pePrimask_) : "memory"); } while (0)
#else
  // Generic fallback. NOTE: interrupts() re-enables unconditionally, so on a
  // platform not listed above, emitFromISR() called inside an interrupt switches
  // interrupts back on before that interrupt has finished.
  #define PE_CRIT_VAR   uint8_t peDummy_ = 0; (void)peDummy_
  #define PE_LOCK()    noInterrupts()
  #define PE_UNLOCK()     interrupts()
#endif

// Saturating blocked-event counter
#if PE_ENABLE_CONSTRAINTS || PE_ENABLE_PERFORMANCE
  #define PE_BUMP_BLOCKED(id) do { if (meta[id].blocked < 255) meta[id].blocked++; } while (0)
#else
  #define PE_BUMP_BLOCKED(id) do { } while (0)
#endif
// One trace line, if traceTo() was called (why: TR_FIRED or the rule that stopped it)
#if PE_ENABLE_TRACE
  #define PE_TRACE(id, arg, why) do { if (traceFn) traceFn(*this, id, arg, why); } while (0)
#else
  #define PE_TRACE(id, arg, why) do { } while (0)
#endif
#define PE_BLOCKED(id, arg, why) do { PE_BUMP_BLOCKED(id); PE_TRACE(id, arg, why); } while (0)

// When each signal last fired: kept for every signal with PE_ENABLE_LAST_FIRED,
// otherwise only in the throttle's table.
#if PE_ENABLE_LAST_FIRED
  #define PE_HAS_FIRED(id)  peBit(firedBits, id)
  #define PE_LAST_FIRE(id)  lastAt[id]
#elif PE_ENABLE_CONSTRAINTS
  #define PE_HAS_FIRED(id)  (meta[id].fired != 0)
  #define PE_LAST_FIRE(id)  meta[id].lastFire
#endif

// One bit per signal (mute, latest-only, changes-only, fired)
static inline bool peBit(const uint8_t* bits, SignalId id) { return (bits[id >> 3] & (1u << (id & 7))) != 0; }
static inline void peSetBit(uint8_t* bits, SignalId id, bool on) {
    if (on) bits[id >> 3] = (uint8_t)(bits[id >> 3] | (1u << (id & 7)));
    else    bits[id >> 3] = (uint8_t)(bits[id >> 3] & ~(1u << (id & 7)));
}

// ---------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------
// update() and emitNow() (inline in PulseEvents.h) call check(), which exists
// only for the settings this file was compiled with, so a sketch built with
// other settings fails to link.
template <int A, int B, int C, int D, int E, int F, int G, int H, int I, int J, int K, int L, int M,
          int N, int O, int P, int Q, int R, int S, int T, int U, int V, int W, int X, int Y, int Z, int Z1,
          int Z2, int Z3, int Z4, int Z5, int Z6, int Z7, int Z8, int Z9, int Y1, int Y2, int Y3, int Y4>
void PulseEvents_settings_differ_from_library<A, B, C, D, E, F, G, H, I, J, K, L, M,
                                             N, O, P, Q, R, S, T, U, V, W, X, Y, Z, Z1,
                                             Z2, Z3, Z4, Z5, Z6, Z7, Z8, Z9, Y1, Y2, Y3, Y4>::check() {}
template struct PulseEvents_settings_differ_from_library<
    PE_ENABLE_PRIORITIES, PE_ENABLE_CONSTRAINTS, PE_ENABLE_DEBOUNCING, PE_ENABLE_DEPENDENCIES,
    PE_ENABLE_SCHEDULING, PE_ENABLE_CHAINS, PE_ENABLE_RECORDING, PE_ENABLE_PERFORMANCE,
    PE_ENABLE_SLOW_WATCH, PE_ENABLE_HOOKS, PE_ENABLE_WATCHDOGS, PE_ENABLE_INPUTS, PE_ENABLE_WIDE_ARG,
    PE_ENABLE_TRACE, PE_ENABLE_LAST_FIRED, PE_ENABLE_URGENT, PE_ENABLE_SEQUENCES, PE_ENABLE_COMMANDS,
    PE_MAX_SIGNALS, PE_MAX_SLOTS, PE_QUEUE_SIZE, PE_MAX_SCHEDULED, PE_MAX_DEBOUNCE,
    PE_MAX_DEPENDENCIES, PE_MAX_CHAINS, PE_MAX_CHAIN_LEN, PE_MAX_RECORDING, PE_MAX_WATCHDOGS, PE_MAX_INPUTS,
    PE_MAX_KEYS, PE_URGENT_QUEUE_SIZE, PE_MAX_SEQUENCES, PE_SEQ_MAX_WAIT, PE_MAX_COMMANDS, PE_COMMAND_LINE,
    PE_ENABLE_PLC_TIMERS, PE_MAX_PLC_TIMERS, PE_ENABLE_KEYPADS, PE_MAX_KEYPADS>;

bool PulseEvents::begin() { return true; }   // no hardware to initialise; kept for API familiarity

void PulseEvents::reset() {
    // Clearing mid-dispatch would zero dispatchLevel under the running fire(),
    // which then wraps it to 255 and update() never dispatches again.
    if (dispatchLevel) { resetPending = true; return; }
    init();
}

// Every member's starting value is zero: defaults that are not zero (the slow-slot
// limit, the button timings) are filled in when first needed. That keeps a
// global object in .bss, with no copy of it in flash and no constructor to run.
void PulseEvents::init() {
#if PE_ENABLE_SEQUENCES
    for (uint8_t i = 0; i < seqCount; i++) { seqs[i]->state_ = PESequence::IDLE; seqs[i]->line_ = 0; }
#endif
    memset((void*)this, 0, sizeof(*this));
}

void PulseEvents::diag(uint8_t code, SignalId id, uint8_t detail) {
    if (diagFn) diagFn(code, id, detail);
}

// ---------------------------------------------------------------
// Slot pool
// ---------------------------------------------------------------
SlotHandle PulseEvents::addSlot(Slot& s, uint8_t prio) {
    if (s.fn.plain == nullptr) return PE_NO_SLOT;
    if (s.sig != PE_ANY && s.sig >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, s.sig, 0); return PE_NO_SLOT; }
    if (slotCount >= PE_MAX_SLOTS) { diag(PE_DIAG_POOL_FULL, s.sig, 0); return PE_NO_SLOT; }

    // Pick the next handle number that no live slot uses. There are at most 250
    // slots and 255 numbers, so this always ends.
    for (;;) {
        if (++lastUid == PE_NO_SLOT) lastUid = 1;
        bool used = false;
        for (uint8_t j = 0; j < slotCount; j++) {
            if (slots[j].uid == lastUid && slots[j].sig != PE_NONE) { used = true; break; }
        }
        if (!used) break;
    }
    s.uid = lastUid;

    Slot ns = s;
#if PE_ENABLE_PRIORITIES
    ns.prio = prio;
#else
    (void)prio;
#endif

    // Inside a dispatch the array must not shift under the running loop:
    // append now, sort later (normalizeSlots runs when the dispatch ends).
    if (dispatchLevel) {
        slots[slotCount++] = ns;
        slotsDirty = true;
        if (slotCount > slotPeak) slotPeak = slotCount;
        return ns.uid;
    }

    uint8_t pos = slotCount;
#if PE_ENABLE_PRIORITIES
    for (uint8_t j = 0; j < slotCount; j++) {
        if (slots[j].prio < prio) { pos = j; break; }   // stable: after equal priorities
    }
    for (uint8_t j = slotCount; j > pos; j--) slots[j] = slots[j - 1];
#endif
    slots[pos] = ns;
    slotCount++;
    if (slotCount > slotPeak) slotPeak = slotCount;
    return ns.uid;
}

void PulseEvents::normalizeSlots() {
    uint8_t w = 0;
    for (uint8_t r = 0; r < slotCount; r++) {
        if (slots[r].sig != PE_NONE) {
            if (w != r) slots[w] = slots[r];
            w++;
        }
    }
    slotCount = w;
#if PE_ENABLE_PRIORITIES
    // stable insertion sort, highest priority first
    for (int16_t i = 1; i < (int16_t)slotCount; i++) {
        Slot key = slots[i];
        int16_t j = i - 1;
        while (j >= 0 && slots[j].prio < key.prio) { slots[j + 1] = slots[j]; j--; }
        slots[j + 1] = key;
    }
#endif
    slotsDirty = false;
}

SlotHandle PulseEvents::connect(SignalRef id, void (*fn)(), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.plain = fn; s.kind = K_PLAIN; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle PulseEvents::connect(SignalRef id, void (*fn)(Arg), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withArg = fn; s.kind = K_ARG; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle PulseEvents::connectCtx(SignalRef id, void (*fn)(void*, Arg), void* ctx, uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withCtx = fn; s.ctx = ctx; s.kind = K_CTX; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle PulseEvents::connectString(SignalRef id, void (*fn)(const char*), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withStr = fn; s.kind = K_STR; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle PulseEvents::connectAll(void (*fn)(void*, SignalId, Arg), void* ctx, uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.full = fn; s.ctx = ctx; s.kind = K_FULL; s.sig = PE_ANY;
    return addSlot(s, prio);
}
SlotHandle PulseEvents::connectOnce(SignalRef id, void (*fn)(), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.plain = fn; s.kind = K_PLAIN | K_ONCE; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle PulseEvents::connectOnce(SignalRef id, void (*fn)(Arg), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withArg = fn; s.kind = K_ARG | K_ONCE; s.sig = id;
    return addSlot(s, prio);
}

bool PulseEvents::disconnect(SignalRef id) {
    if (id == PE_NONE) return false;
    bool any = false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id) { slots[i].sig = PE_NONE; any = true; }
    }
    if (any) { slotsDirty = true; if (!dispatchLevel) normalizeSlots(); }
    return any;
}
bool PulseEvents::disconnect(SignalRef id, void (*fn)()) {
    if (id == PE_NONE) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id && (slots[i].kind & K_TYPE) == K_PLAIN && slots[i].fn.plain == fn) {
            slots[i].sig = PE_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}
bool PulseEvents::disconnect(SignalRef id, void (*fn)(Arg)) {
    if (id == PE_NONE) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id && (slots[i].kind & K_TYPE) == K_ARG && slots[i].fn.withArg == fn) {
            slots[i].sig = PE_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}
bool PulseEvents::disconnectCtx(SignalRef id, void (*fn)(void*, Arg), void* ctx) {
    if (id == PE_NONE) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id && (slots[i].kind & K_TYPE) == K_CTX && slots[i].fn.withCtx == fn && slots[i].ctx == ctx) {
            slots[i].sig = PE_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}

bool PulseEvents::disconnectSlot(SlotHandle h) {
    if (h == PE_NO_SLOT) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].uid == h && slots[i].sig != PE_NONE) {
            slots[i].sig = PE_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}

void PulseEvents::mute(SignalRef id)   { if (id < PE_MAX_SIGNALS) peSetBit(muteBits, id, true); }
void PulseEvents::unmute(SignalRef id) { if (id < PE_MAX_SIGNALS) peSetBit(muteBits, id, false); }
bool PulseEvents::isMuted(SignalRef id) const { return id < PE_MAX_SIGNALS && peBit(muteBits, id); }

void PulseEvents::setLatestOnly(SignalRef id, bool on) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return; }
    peSetBit(latestBits, id, on);
}
bool PulseEvents::isLatestOnly(SignalRef id) const { return id < PE_MAX_SIGNALS && peBit(latestBits, id); }

#if PE_ENABLE_URGENT
// The flag is read by enqueue() inside its critical section, so set it there too.
void PulseEvents::setUrgent(SignalRef id, bool on) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return; }
    PE_CRIT_VAR;
    PE_LOCK();
    peSetBit(urgentBits, id, on);
    PE_UNLOCK();
}
bool PulseEvents::isUrgent(SignalRef id) const { return id < PE_MAX_SIGNALS && peBit(urgentBits, id); }
#endif

// ---------------------------------------------------------------
// Event queue (ring buffer, protected by a short critical section)
// ---------------------------------------------------------------
// An urgent signal goes into its own ring; everything else into the normal one.
// The same code serves both, through pointers to the ring chosen.
bool PE_ISR_ATTR PulseEvents::enqueue(SignalId id, const Arg& arg, uint8_t depth) {   // reached from ISRs
    PE_CRIT_VAR;
    bool ok = false;
    Event* q = queue;
    uint8_t size = PE_QUEUE_SIZE;
    uint8_t* head = &qHead;
    uint8_t* tail = &qTail;
    uint8_t* count = &qCount;
    uint8_t* peak = &qPeak;
    PE_LOCK();
#if PE_ENABLE_URGENT
    if (id < PE_MAX_SIGNALS && (urgentBits[id >> 3] & (1u << (id & 7)))) {
        q = urgentQ; size = PE_URGENT_QUEUE_SIZE; head = &uHead; tail = &uTail; count = &uCount; peak = &uPeak;
    }
#endif
    if (id < PE_MAX_SIGNALS && (latestBits[id >> 3] & (1u << (id & 7)))) {   // keep only the latest
        uint8_t idx = *head;
        for (uint8_t n = 0; n < *count; n++) {
            if (q[idx].id == id) { q[idx].arg = arg; ok = true; break; }
            if (++idx >= size) idx = 0;
        }
    }
    if (ok) {
        // replaced the waiting event's payload: nothing else to do
    } else if (*count < size) {
        q[*tail].arg = arg;
        q[*tail].id = id;
        q[*tail].depth = depth;
        if (++*tail >= size) *tail = 0;
        ++*count;
        if (*count > *peak) *peak = *count;
        ok = true;
    } else {
        if (dropped < 0xFFFF) dropped++;
    }
    PE_UNLOCK();
    return ok;
}

// Urgent events first, so one waits at most for the event being handled.
bool PulseEvents::dequeue(Event& out) {
    PE_CRIT_VAR;
    bool ok = false;
    PE_LOCK();
#if PE_ENABLE_URGENT
    if (uCount > 0) {
        out = urgentQ[uHead];
        if (++uHead >= PE_URGENT_QUEUE_SIZE) uHead = 0;
        uCount--;
        ok = true;
    } else
#endif
    if (qCount > 0) {
        out = queue[qHead];
        if (++qHead >= PE_QUEUE_SIZE) qHead = 0;
        qCount--;
        ok = true;
    }
    PE_UNLOCK();
    return ok;
}

// The counter is 16-bit and written by ISRs: on 8-bit AVR a plain read takes
// two instructions and can catch an ISR between them.
uint16_t PulseEvents::droppedEvents() const {
    PE_CRIT_VAR;
    PE_LOCK();
    uint16_t d = dropped;
    PE_UNLOCK();
    return d;
}

void PulseEvents::resetPeaks() {
    PE_CRIT_VAR;
    PE_LOCK();
    qPeak = qCount;                               // emitFromISR also updates it
#if PE_ENABLE_URGENT
    uPeak = uCount;
#endif
    PE_UNLOCK();
    slotPeak = slotCount;
#if PE_ENABLE_SCHEDULING
    schedPeak = activeScheduled();
#endif
}

// ---------------------------------------------------------------
// Emitting
// ---------------------------------------------------------------
bool PulseEvents::emit(SignalRef id, Arg arg) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return false; }
    uint8_t depth = dispatchLevel ? (uint8_t)(curDepth + 1) : 0;
    if (!enqueue(id, arg, depth)) { diag(PE_DIAG_QUEUE_FULL, id, 0); return false; }
    return true;
}

bool PE_ISR_ATTR PulseEvents::emitFromISR(SignalRef id, Arg arg) {
    if (id >= PE_MAX_SIGNALS) return false;       // no diagnostics callback from ISR context
    return enqueue(id, arg, 0);                   // drop is counted in droppedEvents()
}

bool PulseEvents::runEmitNow(SignalId id, Arg arg) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return false; }
    // Only synchronous nesting grows the stack, so it gets its own, tighter limit.
    if (dispatchLevel > PE_MAX_NESTING) { diag(PE_DIAG_CHAIN_DEPTH, id, dispatchLevel); return false; }
    process(id, arg, dispatchLevel ? (uint8_t)(curDepth + 1) : 0, false);
    return true;                                  // true = id valid (rules may still have blocked it)
}

void PulseEvents::runUpdate() {
    if (dispatchLevel) return;                    // not re-entrant
    uint32_t now = PE_MILLIS();
    (void)now;                                    // unused when every timed feature is off
#if PE_ENABLE_SCHEDULING
    serviceScheduler(now);
#endif
#if PE_ENABLE_DEBOUNCING
    serviceDebounce(now);
#endif
#if PE_ENABLE_RECORDING
    servicePlayback(now);
#endif
#if PE_ENABLE_WATCHDOGS
    serviceWatchdogs(now);
#endif
#if PE_ENABLE_PLC_TIMERS
    servicePlc(now);
#endif
#if PE_ENABLE_INPUTS
    if (inputPoll)   inputPoll(*this, now);
    if (analogPoll)  analogPoll(*this, now);
    if (encoderPoll) encoderPoll(*this, now);
    if (keyPoll)     keyPoll(*this, now);
#endif
#if PE_ENABLE_KEYPADS
    if (keypadPoll)  keypadPoll(*this, now);
#endif
#if PE_ENABLE_SEQUENCES
    if (seqService)  seqService(*this, now);     // timeouts and PE_WAIT_UNTIL checks
#endif
    uint8_t budget = PE_MAX_EVENTS_PER_UPDATE;
    Event e;
    while (budget && dequeue(e)) {
        budget--;
        process(e.id, e.arg, e.depth, false);
    }
}

#if PE_ENABLE_KEYPADS
static const uint8_t PE_KEYPAD_SCAN_MS = 5;       // keypads are scanned this often
#endif

// Time left until `due`, 0 if it has passed (rollover-safe).
static inline uint32_t peTimeLeft(uint32_t due, uint32_t now) {
    int32_t d = (int32_t)(due - now);
    return d > 0 ? (uint32_t)d : 0;
}

uint32_t PulseEvents::msUntilNext() const {
    if (queuedEvents()) return 0;                 // queued events: work to do now
    uint32_t now = PE_MILLIS();
    uint32_t next = PE_NO_DEADLINE;
    (void)now;                                    // unused when every timed feature is off
#if PE_ENABLE_SCHEDULING
    for (uint8_t i = 0; i < PE_MAX_SCHEDULED; i++) {
        if (sched[i].flags & SCHED_ACTIVE) { uint32_t w = peTimeLeft(sched[i].due, now); if (w < next) next = w; }
    }
#endif
#if PE_ENABLE_DEBOUNCING
    for (uint8_t i = 0; i < debCount; i++) {
        if (deb[i].pending) { uint32_t w = peTimeLeft(deb[i].due, now); if (w < next) next = w; }
    }
#endif
#if PE_ENABLE_WATCHDOGS
    for (uint8_t i = 0; i < dogCount; i++) {
        if (dogs[i].armed) { uint32_t w = peTimeLeft(dogs[i].deadline, now); if (w < next) next = w; }
    }
#endif
#if PE_ENABLE_RECORDING
    if (playing && playIdx < recCount) {          // same timeline as servicePlayback()
        uint32_t target  = playbackTime(rec[playIdx].t);
        uint32_t elapsed = now - playStart;
        uint32_t w = target > elapsed ? target - elapsed : 0;
        if (w < next) next = w;
    }
#endif
#if PE_ENABLE_INPUTS
    if ((inputCount || keyPoll) && next > PE_INPUT_POLL_MS) next = PE_INPUT_POLL_MS;   // pins, keys and commands need reading
#endif
#if PE_ENABLE_KEYPADS
    if (keypadCount && next > PE_KEYPAD_SCAN_MS) next = PE_KEYPAD_SCAN_MS;
#endif
#if PE_ENABLE_PLC_TIMERS
    for (uint8_t i = 0; i < plcCount; i++) {
        const PlcTimer& t = plc[i];
        if (((t.flags & P_Q) != 0) != ((t.flags & P_SENT) != 0)) return 0;          // an output to send
        if (t.flags & P_RUN) { uint32_t w = peTimeLeft(t.due, now); if (w < next) next = w; }
    }
#endif
#if PE_ENABLE_SEQUENCES
    for (uint8_t i = 0; i < seqCount; i++) {
        const PESequence& q = *seqs[i];
        if (q.state_ == PESequence::POLL && next > PE_INPUT_POLL_MS) next = PE_INPUT_POLL_MS;   // a condition to check
        if (q.state_ == PESequence::WAIT && (q.flags_ & PESequence::F_DEADLINE)) {
            uint32_t w = peTimeLeft(q.deadline_, now);
            if (w < next) next = w;
        }
    }
#endif
    return next;
}

// Pipeline: hook -> debounce -> condition -> throttle -> dependencies -> fire.
// An event that is blocked by a rule does NOT count as having happened:
// it does not satisfy prerequisites, trigger chains, or get recorded.
void PulseEvents::process(SignalId id, Arg arg, uint8_t depth, bool fromDebounce) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return; }
    if (depth > PE_MAX_CHAIN_DEPTH) { diag(PE_DIAG_CHAIN_DEPTH, id, depth); return; }   // cycle guard
    if (isMuted(id)) { PE_BLOCKED(id, arg, TR_MUTED); return; }
    uint32_t now = PE_MILLIS();

#if PE_ENABLE_HOOKS
    if (!fromDebounce && beforeHook && !beforeHook(id, arg)) { PE_TRACE(id, arg, TR_HOOK); return; }
#endif

#if PE_ENABLE_DEBOUNCING
    if (!fromDebounce) {
        Debounce* d = findDebounce(id);
        if (d && d->quietMs) {
            if (d->pending) PE_BUMP_BLOCKED(id);   // an earlier event of the burst was replaced
            d->arg = arg;
            d->due = now + d->quietMs;
            d->pending = 1;
            PE_TRACE(id, arg, TR_DEBOUNCE);
            return;
        }
    }
#else
    (void)fromDebounce;
#endif

#if PE_ENABLE_CONSTRAINTS
    {
        Meta& m = meta[id];
        if (m.cond && !m.cond()) { PE_BLOCKED(id, arg, TR_CONDITION); return; }
        // the very first emit after boot always passes
        if (m.minInterval && PE_HAS_FIRED(id) && (uint32_t)(now - PE_LAST_FIRE(id)) < m.minInterval) {
            PE_BLOCKED(id, arg, TR_THROTTLE);
            return;
        }
    }
#endif

#if PE_ENABLE_DEPENDENCIES
    if (!checkDependencies(id, now)) { PE_BLOCKED(id, arg, TR_DEPENDENCY); return; }
#endif

#if PE_ENABLE_LAST_FIRED
    if (peBit(changesBits, id) && peBit(firedBits, id) && memcmp(&lastVal[id], &arg, sizeof(Arg)) == 0) {
        PE_BLOCKED(id, arg, TR_UNCHANGED);
        return;
    }
#endif

    fire(id, arg, depth, now);
}

void PulseEvents::fire(SignalId id, Arg arg, uint8_t depth, uint32_t now) {
    (void)now;                                    // unused in a core-only build
    PE_TRACE(id, arg, TR_FIRED);                  // before the slots, so their output follows it
#if PE_ENABLE_LAST_FIRED
    lastAt[id] = now;
    lastVal[id] = arg;
    peSetBit(firedBits, id, true);
#elif PE_ENABLE_CONSTRAINTS
    meta[id].lastFire = now;
    meta[id].fired = 1;
#endif

    uint8_t prevDepth = curDepth;
    curDepth = depth;
    dispatchLevel++;

#if PE_ENABLE_PERFORMANCE
    uint32_t perfStart = perfEnabled ? (uint32_t)PE_MICROS() : 0;
#endif

    const uint8_t n = slotCount;                  // slots appended during dispatch wait for the next event
    for (uint8_t i = 0; i < n; i++) {
        const Slot& s = slots[i];
        if (s.sig != id && s.sig != PE_ANY) continue;   // also skips tombstones (PE_NONE)

#if PE_ENABLE_SLOW_WATCH
        uint32_t slotStart = slowLimit() ? (uint32_t)PE_MILLIS() : 0;
#endif
        // connectOnce: remove it before the call, so an emitNow() of the same
        // signal from inside the slot cannot run it a second time.
        if (s.kind & K_ONCE) { slots[i].sig = PE_NONE; slotsDirty = true; }
        switch (s.kind & K_TYPE) {
            case K_PLAIN: s.fn.plain(); break;
            case K_ARG:   s.fn.withArg(arg); break;
            case K_CTX:   s.fn.withCtx(s.ctx, arg); break;
            case K_FULL:  s.fn.full(s.ctx, id, arg); break;
            case K_STR:   s.fn.withStr(arg.s); break;
            default: break;
        }
#if PE_ENABLE_SLOW_WATCH
        if (slowLimit()) {
            uint32_t d = (uint32_t)PE_MILLIS() - slotStart;
            if (d > slowLimit()) {
                slowDetected = true; slowSig = id; slowMs = d;
                diag(PE_DIAG_SLOW_SLOT, id, d > 255 ? 255 : (uint8_t)d);
            }
        }
#endif
    }

#if PE_ENABLE_PERFORMANCE
    if (perfEnabled) {
        meta[id].totalUs += (uint32_t)PE_MICROS() - perfStart;
        if (meta[id].count < 0xFFFF) meta[id].count++;
    }
#endif

    dispatchLevel--;
    curDepth = prevDepth;
    if (dispatchLevel == 0 && resetPending) { init(); return; }   // everything below is cleared state
    if (dispatchLevel == 0 && slotsDirty) normalizeSlots();

#if PE_ENABLE_DEPENDENCIES
    onFiredDependencies(id, now);
#endif
#if PE_ENABLE_WATCHDOGS
    onFiredWatchdogs(id, now);
#endif
#if PE_ENABLE_PLC_TIMERS
    onFiredPlc(id, arg, now);
#endif
#if PE_ENABLE_RECORDING
    recordEvent(id, arg, now);
#endif
#if PE_ENABLE_CHAINS
    triggerChains(id, depth);
#endif
#if PE_ENABLE_HOOKS
    if (afterHook) afterHook(id, arg);
#endif
#if PE_ENABLE_SEQUENCES
    if (seqResume) seqResume(*this, id, arg);    // sequences waiting for this signal go on
#endif
}

// ---------------------------------------------------------------
// Throttle / condition
// ---------------------------------------------------------------
#if PE_ENABLE_CONSTRAINTS
void PulseEvents::setThrottle(SignalRef id, uint16_t minIntervalMs) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return; }
    meta[id].minInterval = minIntervalMs;
}
void PulseEvents::setCondition(SignalRef id, bool (*cond)()) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return; }
    meta[id].cond = cond;
}
void PulseEvents::setSignalConstraints(SignalRef id, uint16_t minIntervalMs, bool (*cond)()) {
    setThrottle(id, minIntervalMs);
    setCondition(id, cond);
}
uint8_t PulseEvents::getBlockedCount(SignalRef id) const {
    return id < PE_MAX_SIGNALS ? meta[id].blocked : 0;
}
#endif

// ---------------------------------------------------------------
// Debounce (true trailing-edge)
// ---------------------------------------------------------------
#if PE_ENABLE_DEBOUNCING
PulseEvents::Debounce* PulseEvents::findDebounce(SignalId id) {
    for (uint8_t i = 0; i < debCount; i++) if (deb[i].sig == id) return &deb[i];
    return nullptr;
}

bool PulseEvents::setDebounce(SignalRef id, uint16_t quietMs) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return false; }
    Debounce* d = findDebounce(id);
    if (!d) {
        if (quietMs == 0) return true;
        if (debCount >= PE_MAX_DEBOUNCE) { diag(PE_DIAG_POOL_FULL, id, 0); return false; }
        d = &deb[debCount++];
        memset((void*)d, 0, sizeof(*d));
        d->sig = id;
    }
    d->quietMs = quietMs;       // a pending event (if any) still fires when its time comes
    return true;
}

void PulseEvents::serviceDebounce(uint32_t now) {
    for (uint8_t i = 0; i < debCount; i++) {
        if (deb[i].pending && (int32_t)(now - deb[i].due) >= 0) {
            deb[i].pending = 0;
            process(deb[i].sig, deb[i].arg, 0, true);
        }
    }
}
#endif

// ---------------------------------------------------------------
// Dependencies
// ---------------------------------------------------------------
#if PE_ENABLE_DEPENDENCIES
static inline bool depEventPart(uint8_t& flags, uint32_t metAt, uint32_t timeout, uint32_t now, uint8_t metBit) {
    bool met = (flags & metBit) != 0;
    if (met && timeout && (uint32_t)(now - metAt) > timeout) { flags &= (uint8_t)~metBit; met = false; }
    return met;
}

bool PulseEvents::addEventDependency(SignalRef id, SignalRef prereq, uint32_t timeoutMs, bool consume) {
    if (id >= PE_MAX_SIGNALS || prereq >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return false; }
    if (depCount >= PE_MAX_DEPENDENCIES) { diag(PE_DIAG_POOL_FULL, id, 0); return false; }
    Dep& d = deps[depCount++];
    memset((void*)&d, 0, sizeof(d));
    d.sig = id; d.prereq = prereq; d.type = DEP_EVENT; d.timeout = timeoutMs;
    d.flags = consume ? DEP_CONSUME : 0;
    return true;
}

bool PulseEvents::addStateDependency(SignalRef id, bool (*cond)()) {
    if (id >= PE_MAX_SIGNALS || !cond) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return false; }
    if (depCount >= PE_MAX_DEPENDENCIES) { diag(PE_DIAG_POOL_FULL, id, 0); return false; }
    Dep& d = deps[depCount++];
    memset((void*)&d, 0, sizeof(d));
    d.sig = id; d.prereq = PE_NONE; d.type = DEP_STATE; d.cond = cond;
    return true;
}

bool PulseEvents::addHybridDependency(SignalRef id, SignalRef prereq, bool (*cond)(), uint32_t timeoutMs, bool consume) {
    if (id >= PE_MAX_SIGNALS || prereq >= PE_MAX_SIGNALS || !cond) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return false; }
    if (depCount >= PE_MAX_DEPENDENCIES) { diag(PE_DIAG_POOL_FULL, id, 0); return false; }
    Dep& d = deps[depCount++];
    memset((void*)&d, 0, sizeof(d));
    d.sig = id; d.prereq = prereq; d.type = DEP_HYBRID; d.cond = cond; d.timeout = timeoutMs;
    d.flags = consume ? DEP_CONSUME : 0;
    return true;
}

bool PulseEvents::checkDependencies(SignalId id, uint32_t now) {
    for (uint8_t i = 0; i < depCount; i++) {
        Dep& d = deps[i];
        if (d.sig != id) continue;
        bool met = false;
        switch (d.type) {
            case DEP_EVENT:  met = depEventPart(d.flags, d.metAt, d.timeout, now, DEP_MET); break;
            case DEP_STATE:  met = d.cond ? d.cond() : false; break;
            case DEP_HYBRID: met = depEventPart(d.flags, d.metAt, d.timeout, now, DEP_MET) && d.cond && d.cond(); break;
        }
        if (!met) return false;
    }
    return true;
}

void PulseEvents::onFiredDependencies(SignalId id, uint32_t now) {
    for (uint8_t i = 0; i < depCount; i++) {                   // 1) used-up prerequisites of `id`
        if (deps[i].sig == id && (deps[i].flags & DEP_CONSUME)) deps[i].flags &= (uint8_t)~DEP_MET;
    }
    for (uint8_t i = 0; i < depCount; i++) {                   // 2) `id` is itself a prerequisite for others
        if (deps[i].type != DEP_STATE && deps[i].prereq == id) {
            deps[i].flags |= DEP_MET;
            deps[i].metAt = now;
        }
    }
}

void PulseEvents::satisfyDependency(SignalRef prereq) {
    uint32_t now = PE_MILLIS();
    for (uint8_t i = 0; i < depCount; i++) {
        if (deps[i].type != DEP_STATE && deps[i].prereq == prereq) { deps[i].flags |= DEP_MET; deps[i].metAt = now; }
    }
}

void PulseEvents::unsatisfyDependency(SignalRef prereq) {
    for (uint8_t i = 0; i < depCount; i++) {
        if (deps[i].type != DEP_STATE && deps[i].prereq == prereq) deps[i].flags &= (uint8_t)~DEP_MET;
    }
}

bool PulseEvents::areDependenciesMet(SignalRef id) {
    return checkDependencies(id, PE_MILLIS());
}
#endif

// ---------------------------------------------------------------
// Scheduler
// ---------------------------------------------------------------
#if PE_ENABLE_SCHEDULING
// A handle is the entry's index in its low bits and, in every bit the index does
// not need, a generation that changes each time the entry is reused. An old
// handle only matches a new schedule after that many reuses of the same entry:
// 16384 with the 4 entries of TINY, 4096 with LARGE's 16.
#if PE_MAX_SCHEDULED <= 2
  #define PE_SCHED_INDEX_BITS 1
#elif PE_MAX_SCHEDULED <= 4
  #define PE_SCHED_INDEX_BITS 2
#elif PE_MAX_SCHEDULED <= 8
  #define PE_SCHED_INDEX_BITS 3
#elif PE_MAX_SCHEDULED <= 16
  #define PE_SCHED_INDEX_BITS 4
#elif PE_MAX_SCHEDULED <= 32
  #define PE_SCHED_INDEX_BITS 5
#elif PE_MAX_SCHEDULED <= 64
  #define PE_SCHED_INDEX_BITS 6
#elif PE_MAX_SCHEDULED <= 128
  #define PE_SCHED_INDEX_BITS 7
#else
  #define PE_SCHED_INDEX_BITS 8
#endif
static const uint16_t PE_SCHED_INDEX_MASK = (uint16_t)((1u << PE_SCHED_INDEX_BITS) - 1);
static const uint16_t PE_SCHED_GEN_MASK   = (uint16_t)((1u << (16 - PE_SCHED_INDEX_BITS)) - 1);

SchedHandle PulseEvents::schedule(SignalRef id, uint32_t delayMs, Arg arg, bool repeat, uint32_t intervalMs) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return PE_INVALID_HANDLE; }
    for (uint8_t i = 0; i < PE_MAX_SCHEDULED; i++) {
        if (!(sched[i].flags & SCHED_ACTIVE)) {               // finished entries are recycled here
            Sched& s = sched[i];
            s.due = (uint32_t)PE_MILLIS() + delayMs;
            s.arg = arg;
            s.interval = (repeat && intervalMs) ? intervalMs : delayMs;   // what restart() waits
            s.sig = id;
            s.left = 0;
            s.flags = SCHED_ACTIVE | ((repeat && intervalMs) ? SCHED_REPEAT : 0);
            uint8_t active = activeScheduled();
            if (active > schedPeak) schedPeak = active;
            SchedHandle h;
            do {                                          // PE_INVALID_HANDLE is never handed out
                s.gen = (uint16_t)((s.gen + 1u) & PE_SCHED_GEN_MASK);
                h = (SchedHandle)((s.gen << PE_SCHED_INDEX_BITS) | i);
            } while (h == PE_INVALID_HANDLE);
            return h;
        }
    }
    diag(PE_DIAG_SCHED_FULL, id, 0);
    return PE_INVALID_HANDLE;
}

uint8_t PulseEvents::activeScheduled() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < PE_MAX_SCHEDULED; i++) if (sched[i].flags & SCHED_ACTIVE) n++;
    return n;
}

// The running timer a handle names, or nullptr for a stale or unknown handle.
PulseEvents::Sched* PulseEvents::findSched(SchedHandle h) {
    if (h == PE_INVALID_HANDLE) return nullptr;
    uint8_t  idx = (uint8_t)(h & PE_SCHED_INDEX_MASK);
    uint16_t gen = (uint16_t)(h >> PE_SCHED_INDEX_BITS);
    if (idx >= PE_MAX_SCHEDULED) return nullptr;
    if (!(sched[idx].flags & SCHED_ACTIVE) || sched[idx].gen != gen) return nullptr;   // stale handle
    return &sched[idx];
}

bool PulseEvents::cancel(SchedHandle h) {
    Sched* s = findSched(h);
    if (!s) return false;
    s->flags = 0;
    return true;
}

bool PulseEvents::restart(SchedHandle h) {
    Sched* s = findSched(h);
    if (!s) return false;
    s->due = (uint32_t)PE_MILLIS() + s->interval;
    return true;
}

bool PulseEvents::setPeriod(SchedHandle h, uint32_t ms) {
    Sched* s = findSched(h);
    if (!s) return false;
    s->interval = ms;
    if (!ms) s->flags &= (uint8_t)~SCHED_REPEAT;     // a 0 ms interval would fire on every update
    s->due = (uint32_t)PE_MILLIS() + ms;
    return true;
}

uint32_t PulseEvents::remaining(SchedHandle h) const {
    const Sched* s = const_cast<PulseEvents*>(this)->findSched(h);
    if (!s) return PE_NEVER;
    int32_t d = (int32_t)(s->due - (uint32_t)PE_MILLIS());
    return d > 0 ? (uint32_t)d : 0;
}

SchedHandle PulseEvents::repeat(uint16_t times, uint32_t everyMs, SignalRef id, Arg arg) {
    if (!times || !everyMs) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return PE_INVALID_HANDLE; }
    SchedHandle h = schedule(id, everyMs, arg, true, everyMs);
    Sched* s = findSched(h);
    if (s) s->left = times;
    return h;
}

uint8_t PulseEvents::cancelAll(SignalRef id) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < PE_MAX_SCHEDULED; i++) {
        if ((sched[i].flags & SCHED_ACTIVE) && sched[i].sig == id) { sched[i].flags = 0; n++; }
    }
    return n;
}

void PulseEvents::serviceScheduler(uint32_t now) {
    for (uint8_t i = 0; i < PE_MAX_SCHEDULED; i++) {
        Sched& s = sched[i];
        if (!(s.flags & SCHED_ACTIVE)) continue;
        if ((int32_t)(now - s.due) < 0) continue;            // rollover-safe compare
        if (!enqueue(s.sig, s.arg, 0)) continue;             // queue full: keep it and retry next update
        if (s.left && --s.left == 0) { s.flags = 0; continue; }   // repeat(): that was the last one
        if (s.flags & SCHED_REPEAT) {
            s.due += s.interval;                              // drift-free
            if ((int32_t)(now - s.due) >= 0) s.due = now + s.interval;   // far behind: skip missed ticks
        } else {
            s.flags = 0;                                      // free the entry for reuse
        }
    }
}
#endif

// ---------------------------------------------------------------
// Chains
// ---------------------------------------------------------------
#if PE_ENABLE_CHAINS
bool PulseEvents::addChain(SignalRef trigger, const SignalId* sigs, const uint16_t* delaysMs, uint8_t count) {
    if (trigger >= PE_MAX_SIGNALS || !sigs || count == 0 || count > PE_MAX_CHAIN_LEN) { diag(PE_DIAG_BAD_SIGNAL, trigger, 0); return false; }
    for (uint8_t i = 0; i < count; i++) if (sigs[i] >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, sigs[i], 0); return false; }
    if (chainCount >= PE_MAX_CHAINS) { diag(PE_DIAG_POOL_FULL, trigger, 0); return false; }
    Chain& c = chains[chainCount++];
    memset((void*)&c, 0, sizeof(c));
    c.trigger = trigger;
    c.count = count;
    for (uint8_t i = 0; i < count; i++) {
        c.sigs[i] = sigs[i];
        c.delays[i] = delaysMs ? delaysMs[i] : 0;
    }
    return true;
}

void PulseEvents::triggerChains(SignalId id, uint8_t depth) {
    for (uint8_t i = 0; i < chainCount; i++) {
        if (chains[i].trigger != id) continue;
        for (uint8_t j = 0; j < chains[i].count; j++) {
            if (chains[i].delays[j] == 0) {
                // Queued (not recursive) and depth-tagged, so A->B->A cycles are cut off
                if (!enqueue(chains[i].sigs[j], Arg(), (uint8_t)(depth + 1))) diag(PE_DIAG_QUEUE_FULL, chains[i].sigs[j], 0);
            } else {
                schedule(chains[i].sigs[j], chains[i].delays[j]);
            }
        }
    }
}
#endif

// ---------------------------------------------------------------
// Recording / non-blocking playback
// ---------------------------------------------------------------
#if PE_ENABLE_RECORDING
void PulseEvents::startRecording() {
    playing = false;
    recording = true;
    recCount = 0;
    recStart = PE_MILLIS();
}
void PulseEvents::stopRecording() { recording = false; }
void PulseEvents::clearRecording() { recording = false; playing = false; recCount = 0; }

void PulseEvents::recordEvent(SignalId id, const Arg& arg, uint32_t now) {
    if (!recording || playing || recCount >= PE_MAX_RECORDING) return;
    rec[recCount].sig = id;
    rec[recCount].arg = arg;                 // payload is copied by value: nothing can dangle
    rec[recCount].t = now - recStart;
    recCount++;
}

bool PulseEvents::startPlaybackScaled(uint16_t speedX256) {
    if (recCount == 0 || speedX256 == 0) return false;
    recording = false;
    playing = true;
    playIdx = 0;
    playSpeedX256 = speedX256;
    playStart = PE_MILLIS();
    return true;
}

// When a recorded time comes up in playback: recordedMs * 256 / speed, split so
// that every step stays within 32 bits and no floating point is needed.
uint32_t PulseEvents::playbackTime(uint32_t recordedMs) const {
    uint32_t s = playSpeedX256;
    return (recordedMs / s) * 256u + ((recordedMs % s) * 256u) / s;
}
void PulseEvents::stopPlayback() { playing = false; }

void PulseEvents::servicePlayback(uint32_t now) {
    while (playing && playIdx < recCount) {
        uint32_t target = playbackTime(rec[playIdx].t);
        if ((uint32_t)(now - playStart) < target) break;
        if (!enqueue(rec[playIdx].sig, rec[playIdx].arg, 0)) break;     // retry next update
        playIdx++;
    }
    if (playing && playIdx >= recCount) playing = false;
}
#endif

// ---------------------------------------------------------------
// Inputs: pins, buttons, analog pins, encoders and keys, read in update()
// ---------------------------------------------------------------
#if PE_ENABLE_INPUTS
// A button pressed to HIGH needs a pull-down. Every STM32 pin has one. Boards on
// the common Arduino API (Pico, Nano Every, Uno R4, Nano 33) name it even where
// the chip has none, in which case the pin is left floating and needs a
// resistor, as on AVR.
#if defined(INPUT_PULLDOWN) || defined(ARDUINO_API_VERSION) || defined(ARDUINO_ARCH_STM32)
  #define PE_PULLDOWN INPUT_PULLDOWN
#else
  #define PE_PULLDOWN INPUT
#endif

static inline bool peValidOrNone(SignalId s) { return s < PE_MAX_SIGNALS || s == PE_NONE; }

PulseEvents::Input* PulseEvents::newInput(uint8_t pin, uint8_t kind, SignalId forDiag) {
    if (inputCount >= PE_MAX_INPUTS) { diag(PE_DIAG_POOL_FULL, forDiag, 0); return nullptr; }
    Input& in = inputs[inputCount++];
    memset((void*)&in, 0, sizeof(in));
    in.pin = pin;
    in.kind = kind;
    in.a = in.b = in.c = PE_NONE;
    return &in;
}

void PulseEvents::timingDefaults() {
    if (timingSet) return;
    debounceMs = 30; longPressMs = 800; doubleClickMs = 300;
    repeatFirstMs = 500; repeatEveryMs = 150;
    timingSet = true;
}

// Pins and buttons start from the level the pin has now: no event for it.
bool PulseEvents::addPinInput(uint8_t pin, uint8_t kind, SignalId a, SignalId b, SignalId c) {
    Input* in = newInput(pin, kind, a);
    if (!in) return false;
    timingDefaults();
    inputPoll = &PulseEvents::pollInputs;
    in->dig.rawSince = PE_MILLIS();
    if (readPin(pin) == HIGH) in->flags = IN_RAW | IN_STABLE;
    in->a = a; in->b = b; in->c = c;
    return true;
}

bool PulseEvents::watchPin(uint8_t pin, SignalRef sig) {
    if (sig >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, sig, 0); return false; }
    return addPinInput(pin, IN_PIN, sig, PE_NONE, PE_NONE);
}

bool PulseEvents::addButton(uint8_t pin, SignalRef onClick, SignalRef onLongPress, SignalRef onDoubleClick) {
    if (!peValidOrNone(onClick) || !peValidOrNone(onLongPress) || !peValidOrNone(onDoubleClick)) {
        diag(PE_DIAG_BAD_SIGNAL, onClick, 0);
        return false;
    }
    if (inputCount >= PE_MAX_INPUTS) { diag(PE_DIAG_POOL_FULL, onClick, 0); return false; }
    setPinMode(pin, INPUT_PULLUP);
    return addPinInput(pin, IN_BUTTON, onClick, onLongPress, onDoubleClick);
}

bool PulseEvents::addRepeatButton(uint8_t pin, SignalRef sig) {
    if (sig >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, sig, 0); return false; }
    if (inputCount >= PE_MAX_INPUTS) { diag(PE_DIAG_POOL_FULL, sig, 0); return false; }
    setPinMode(pin, INPUT_PULLUP);
    return addPinInput(pin, IN_REPEAT, sig, PE_NONE, PE_NONE);
}

void PulseEvents::setButtonTiming(uint16_t debounce, uint16_t longPress, uint16_t doubleClick) {
    timingDefaults();
    debounceMs = debounce; longPressMs = longPress; doubleClickMs = doubleClick;
}

void PulseEvents::setRepeatTiming(uint16_t firstMs, uint16_t everyMs) {
    timingDefaults();
    repeatFirstMs = firstMs; repeatEveryMs = everyMs;
}

bool PulseEvents::setPressedLevel(uint8_t pin, uint8_t level) {
    bool found = false;
    for (uint8_t i = 0; i < inputCount; i++) {
        Input& in = inputs[i];
        if (in.pin != pin || (in.kind != IN_BUTTON && in.kind != IN_REPEAT)) continue;
        setPinMode(pin, level == HIGH ? PE_PULLDOWN : INPUT_PULLUP);
        // Start again from the level the pin has with the new wiring.
        in.flags = (uint8_t)((level == HIGH ? IN_PRESS_HIGH : 0) | (readPin(pin) == HIGH ? (IN_RAW | IN_STABLE) : 0));
        in.dig.rawSince = PE_MILLIS();
        found = true;
    }
    return found;
}

void PulseEvents::emitInput(SignalId sig, uint8_t pin) {
    if (sig == PE_NONE) return;
    if (!enqueue(sig, Arg::Uint(pin), 0)) diag(PE_DIAG_QUEUE_FULL, sig, 0);
}

void PulseEvents::serviceInputs(uint32_t now) {
    for (uint8_t i = 0; i < inputCount; i++) {
        Input& in = inputs[i];
        if (in.kind > IN_REPEAT) continue;                  // analog pins and encoders have their own
        bool high = readPin(in.pin) == HIGH;

        // Debounce: a new level must hold for debounceMs before it counts.
        if (high != ((in.flags & IN_RAW) != 0)) { in.flags ^= IN_RAW; in.dig.rawSince = now; }
        bool changed = high != ((in.flags & IN_STABLE) != 0) && (uint32_t)(now - in.dig.rawSince) >= debounceMs;
        if (changed) in.flags ^= IN_STABLE;

        if (in.kind == IN_PIN) {                            // watchPin: report the new level
            if (changed && !enqueue(in.a, Arg::Int(high ? HIGH : LOW), 0)) diag(PE_DIAG_QUEUE_FULL, in.a, 0);
            continue;
        }

        // Wired to GND, LOW is pressed; with setPressedLevel(pin, HIGH), HIGH is.
        bool pressed = ((in.flags & IN_STABLE) != 0) == ((in.flags & IN_PRESS_HIGH) != 0);

        if (in.kind == IN_REPEAT) {
            if (changed && pressed) {
                emitInput(in.a, in.pin);                    // at once on the press
                in.dig.t = now + repeatFirstMs;
            } else if (pressed && repeatEveryMs && (int32_t)(now - in.dig.t) >= 0) {
                emitInput(in.a, in.pin);                    // and again while held
                in.dig.t = now + repeatEveryMs;
            }
            continue;
        }

        if (changed && pressed) {
            if (in.flags & IN_WAIT_DOUBLE) {
                in.flags &= (uint8_t)~IN_WAIT_DOUBLE;
                if ((uint32_t)(now - in.dig.t) <= doubleClickMs) {
                    emitInput(in.c, in.pin);                // second press in time: a double click
                    in.flags |= IN_SUPPRESS;                // its release is not a click
                } else {
                    emitInput(in.a, in.pin);                // too late: the first was a single click
                }
            }
            in.flags &= (uint8_t)~IN_LONG_SENT;
            in.dig.t = now;                                 // press start, for the long press
        } else if (changed) {                               // released
            if (in.flags & (IN_LONG_SENT | IN_SUPPRESS)) {
                in.flags &= (uint8_t)~(IN_LONG_SENT | IN_SUPPRESS);
            } else if (in.c != PE_NONE) {
                in.flags |= IN_WAIT_DOUBLE;                 // maybe the first of a double click
                in.dig.t = now;
            } else {
                emitInput(in.a, in.pin);                    // a click
            }
        }

        if (pressed && in.b != PE_NONE && !(in.flags & (IN_LONG_SENT | IN_SUPPRESS)) &&
            (uint32_t)(now - in.dig.t) >= longPressMs) {
            in.flags |= IN_LONG_SENT;
            emitInput(in.b, in.pin);                        // still held: a long press
        }
        if (!pressed && (in.flags & IN_WAIT_DOUBLE) && (uint32_t)(now - in.dig.t) > doubleClickMs) {
            in.flags &= (uint8_t)~IN_WAIT_DOUBLE;
            emitInput(in.a, in.pin);                        // no second press came: a single click
        }
    }
}

// ---- analog pins ----
// The average starts from one reading taken now; the first comparison is made
// at the first reading in update().
bool PulseEvents::addAnalogInput(uint8_t pin, uint8_t kind, SignalId a, SignalId b, uint16_t high, uint16_t low) {
    Input* in = newInput(pin, kind, a);
    if (!in) return false;
    analogPoll = &PulseEvents::pollAnalog;
    in->ana.sum = (uint32_t)(uint16_t)readAnalog(pin) * 8u;
    in->ana.high = high;
    in->ana.low = low;
    in->a = a; in->b = b;
    return true;
}

bool PulseEvents::watchAnalog(uint8_t pin, SignalRef onHigh, uint16_t highLevel, SignalRef onLow, uint16_t lowLevel) {
    if (!peValidOrNone(onHigh) || !peValidOrNone(onLow) || lowLevel > highLevel) {
        diag(PE_DIAG_BAD_SIGNAL, onHigh, 0);
        return false;
    }
    return addAnalogInput(pin, IN_THRESHOLD, onHigh, onLow, highLevel, lowLevel);
}

bool PulseEvents::trackAnalog(uint8_t pin, SignalRef sig, uint16_t minChange) {
    if (sig >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, sig, 0); return false; }
    return addAnalogInput(pin, IN_TRACK, sig, PE_NONE, minChange ? minChange : 1, 0);
}

// Queued with the reading; false if the queue is full (the caller tries again
// at the next reading, so a level change is never lost for good).
bool PulseEvents::emitReading(SignalId sig, uint16_t value) {
    if (sig == PE_NONE) return true;
    if (enqueue(sig, Arg::Uint(value), 0)) return true;
    diag(PE_DIAG_QUEUE_FULL, sig, 0);
    return false;
}

void PulseEvents::serviceAnalog(uint32_t now) {
    if ((uint16_t)((uint16_t)now - analogAt) < PE_INPUT_POLL_MS) return;
    analogAt = (uint16_t)now;
    for (uint8_t i = 0; i < inputCount; i++) {
        Input& in = inputs[i];
        if (in.kind != IN_THRESHOLD && in.kind != IN_TRACK) continue;
        // The sum holds 8 x the average: each reading replaces 1/8 of it.
        in.ana.sum = in.ana.sum - in.ana.sum / 8u + (uint16_t)readAnalog(in.pin);
        uint16_t value = (uint16_t)(in.ana.sum / 8u);

        if (in.kind == IN_TRACK) {
            uint16_t moved = value > in.ana.low ? (uint16_t)(value - in.ana.low) : (uint16_t)(in.ana.low - value);
            if ((!(in.flags & IN_SENT) || moved >= in.ana.high) && emitReading(in.a, value)) {
                in.ana.low = value;
                in.flags |= IN_SENT;
            }
            continue;
        }
        uint8_t side = (uint8_t)(value > in.ana.high ? IN_ABOVE : value < in.ana.low ? IN_BELOW : 0);
        if (!side || (in.flags & side)) continue;       // between the levels, or already reported
        if (emitReading(side == IN_ABOVE ? in.a : in.b, value)) in.flags = side;
    }
}

// ---- rotary encoders ----
// Change of the two pins (before << 2 | now) -> one step forward, back, or none
// (no change, or both pins changed at once: a step was missed).
static const int8_t peQuadrature[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };

uint8_t PulseEvents::encoderPins(uint8_t a, uint8_t b) const {
    return (uint8_t)((readPin(a) == HIGH ? 2 : 0) | (readPin(b) == HIGH ? 1 : 0));
}

bool PulseEvents::addEncoder(uint8_t pinA, uint8_t pinB, SignalRef sig, uint8_t stepsPerClick) {
    if (sig >= PE_MAX_SIGNALS || (stepsPerClick != 1 && stepsPerClick != 2 && stepsPerClick != 4)) {
        diag(PE_DIAG_BAD_SIGNAL, sig, 0);
        return false;
    }
    if (inputCount >= PE_MAX_INPUTS) { diag(PE_DIAG_POOL_FULL, sig, 0); return false; }
    setPinMode(pinA, INPUT_PULLUP);
    setPinMode(pinB, INPUT_PULLUP);
    Input* in = newInput(pinA, IN_ENCODER, sig);
    encoderPoll = &PulseEvents::pollEncoders;
    uint8_t pins = encoderPins(pinA, pinB);              // the encoder rests at a click now
    in->enc.pinB = pinB;
    in->enc.state = (uint8_t)(pins << 2 | pins);
    in->enc.steps = stepsPerClick;
    in->a = sig;
    return true;
}

void PulseEvents::serviceEncoders(uint32_t) {
    for (uint8_t i = 0; i < inputCount; i++) {
        Input& in = inputs[i];
        if (in.kind != IN_ENCODER) continue;
        uint8_t pins = encoderPins(in.pin, in.enc.pinB);
        uint8_t before = (uint8_t)(in.enc.state & 3);
        if (pins == before) continue;
        in.enc.count = (int8_t)(in.enc.count + peQuadrature[before << 2 | pins]);
        uint8_t rest = (uint8_t)(in.enc.state >> 2);
        in.enc.state = (uint8_t)((in.enc.state & 12) | pins);
        // A click is counted when the encoder is back at a click position, so a
        // missed step or a contact that bounces does not shift every later click.
        bool atClick = in.enc.steps == 4 ? pins == rest
                     : in.enc.steps == 2 ? (pins == rest || pins == (rest ^ 3))
                     : true;                                // 1 step per click: every position
        if (!atClick) continue;
        int8_t half = (int8_t)((in.enc.steps + 1) / 2);
        if (in.enc.count >= half || in.enc.count <= -half) {
            int32_t dir = in.enc.count > 0 ? 1 : -1;
            if (!enqueue(in.a, Arg::Int(dir), 0)) diag(PE_DIAG_QUEUE_FULL, in.a, 0);
        }
        in.enc.count = 0;
    }
}

// ---- keys ----
bool PulseEvents::onKey(Stream& from, char key, SignalRef sig) {
    if (sig >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, sig, 0); return false; }
    keyIn = &from;
    keyPoll = &PulseEvents::pollKeys;
    for (uint8_t i = 0; i < keyCount; i++) {
        if (keys[i].key == key) { keys[i].sig = sig; return true; }   // mapped again: new signal
    }
    if (keyCount >= PE_MAX_KEYS) { diag(PE_DIAG_POOL_FULL, sig, 0); return false; }
    keys[keyCount].key = key;
    keys[keyCount].sig = sig;
    keyCount++;
    return true;
}

// Up to 8 key events per update, so a burst cannot fill the queue at once.
// Characters that go into a command line queue nothing, so more of them may
// be read in one go: a fast stream must not overrun the serial buffer.
void PulseEvents::serviceKeys(uint32_t) {
    uint8_t events = 0;
    // keyIn is checked every time: a command's slot may reset() the bus mid-loop.
    for (uint8_t n = 0; n < 64 && events < 8 && keyIn && keyIn->available() > 0; n++) {
        int c = keyIn->read();
        if (c < 0) break;
        SignalId sig = PE_NONE, other = PE_NONE;
        for (uint8_t i = 0; i < keyCount; i++) {
            if (keys[i].key == (char)c) sig = keys[i].sig;
            else if (keys[i].key == 0) other = keys[i].sig;
        }
#if PE_ENABLE_COMMANDS
        if (sig == PE_NONE && cmdFeed) { cmdFeed(*this, (char)c); continue; }   // part of a command line
#endif
        if (sig == PE_NONE && c != '\r' && c != '\n') sig = other;
        if (sig == PE_NONE) continue;
        events++;
        if (!enqueue(sig, Arg::Int(c), 0)) diag(PE_DIAG_QUEUE_FULL, sig, 0);
    }
}
#endif

#if PE_ENABLE_KEYPADS
// Checks the signals and the key list, and takes a free keypad. count: the keys
// it has, 1 to 32; keyMap must list at least that many.
PulseEvents::Keypad* PulseEvents::newKeypad(const char* keyMap, uint8_t count, SignalRef onPress,
                                            SignalRef onRelease, SignalRef onHold) {
    if (onPress >= PE_MAX_SIGNALS || (onRelease != PE_NONE && onRelease >= PE_MAX_SIGNALS) ||
        (onHold != PE_NONE && onHold >= PE_MAX_SIGNALS) ||
        !keyMap || count == 0 || count > 32 || strlen(keyMap) < count) {
        diag(PE_DIAG_BAD_SIGNAL, onPress, 0);
        return nullptr;
    }
    if (keypadCount >= PE_MAX_KEYPADS) { diag(PE_DIAG_POOL_FULL, onPress, 0); return nullptr; }
    timingDefaults();
    Keypad& k = keypads[keypadCount++];
    k = Keypad();
    k.keys      = keyMap;
    k.held      = KP_NONE;
    k.press     = onPress;
    k.release   = onRelease;
    k.hold      = onHold;
    keypadPoll  = &PulseEvents::pollKeypads;
    if (onHold != PE_NONE) keypadHoldFn = &PulseEvents::holdKeypad;
    return &k;
}

bool PulseEvents::addKeypad(const uint8_t* rowPins, uint8_t rows, const uint8_t* colPins, uint8_t cols,
                           const char* keyMap, SignalRef onPress, SignalRef onRelease, SignalRef onHold) {
    uint16_t count = (uint16_t)(rows * cols);
    if (!rowPins || !colPins || rows == 0 || cols == 0 || count > 32) {
        diag(PE_DIAG_BAD_SIGNAL, onPress, 0);
        return false;
    }
    Keypad* k = newKeypad(keyMap, (uint8_t)count, onPress, onRelease, onHold);
    if (!k) return false;
    k->rowPins = rowPins;
    k->colPins = colPins;
    k->rows    = rows;
    k->cols    = cols;
    for (uint8_t r = 0; r < rows; r++) setPinMode(rowPins[r], INPUT_PULLUP);
    for (uint8_t c = 0; c < cols; c++) pinMode(colPins[c], INPUT);   // not driven until scanned
    return true;
}

bool PulseEvents::addAnalogKeypad(uint8_t pin, const char* keyMap, const uint16_t* levels, uint16_t noKeyLevel,
                                 SignalRef onPress, SignalRef onRelease, SignalRef onHold) {
    size_t count = keyMap ? strlen(keyMap) : 0;
    if (!levels || count > 32) { diag(PE_DIAG_BAD_SIGNAL, onPress, 0); return false; }
    Keypad* k = newKeypad(keyMap, (uint8_t)count, onPress, onRelease, onHold);
    if (!k) return false;
    k->levels = levels;
    k->noKey   = noKeyLevel;
    k->rows    = pin;
    k->cols    = (uint8_t)count;
    k->flags   = KP_ANALOG;
    return true;
}

bool PulseEvents::setKeypadRepeat(SignalRef onPress, const char* repeatKeys) {
    bool found = false;
    for (uint8_t i = 0; i < keypadCount; i++) {
        if (keypads[i].press != onPress) continue;
        keypads[i].repeat = repeatKeys;
        found = true;
        if (repeatKeys) keypadHoldFn = &PulseEvents::holdKeypad;
    }
    return found;
}

// Bit b is the key keys[b]. A row-and-column keypad drives one column LOW at a
// time and reads the rows: a key that is down joins its row to that column, and
// bit r * cols + c is the key in row r, column c. A one-pin keypad reads its pin
// and takes the level nearest to the reading: one key, or none.
uint32_t PulseEvents::scanKeypad(const Keypad& k) {
    if (k.flags & KP_ANALOG) {
        uint16_t v = (uint16_t)readAnalog(k.rows);
        uint16_t best = (uint16_t)(v > k.noKey ? v - k.noKey : k.noKey - v);
        uint32_t down = 0;
        for (uint8_t b = 0; b < k.cols; b++) {
            uint16_t d = (uint16_t)(v > k.levels[b] ? v - k.levels[b] : k.levels[b] - v);
            if (d < best) { best = d; down = (uint32_t)1 << b; }
        }
        return down;
    }
    uint32_t down = 0;
    for (uint8_t c = 0; c < k.cols; c++) {
        uint8_t pin = k.colPins[c];
        digitalWrite(pin, LOW);
        pinMode(pin, OUTPUT);
        delayMicroseconds(5);                     // let the row lines settle
        for (uint8_t r = 0; r < k.rows; r++) {
            if (readPin(k.rowPins[r]) == LOW) down |= (uint32_t)1 << (r * k.cols + c);
        }
        pinMode(pin, INPUT);                      // let go of the column
    }
    return down;
}

// The key pressed last, while it stays down: a repeat key fires onPress again
// after the repeat times, any other key fires onHold once after the long press.
void PulseEvents::keypadHold(Keypad& k, uint16_t t) {
    if (k.held == KP_NONE) return;
    uint16_t since = (uint16_t)(t - k.heldAt);
    char key = k.keys[k.held];
    if (k.repeat && strchr(k.repeat, key)) {
        uint16_t wait = (k.flags & KP_REPEATING) ? repeatEveryMs : repeatFirstMs;
        if (repeatEveryMs == 0 || since < wait) return;
        k.heldAt = t;
        k.flags |= KP_REPEATING;
        if (!enqueue(k.press, Arg::Int((unsigned char)key), 0)) diag(PE_DIAG_QUEUE_FULL, k.press, 0);
    } else if (k.hold != PE_NONE && !(k.flags & KP_HOLD_SENT) && since >= longPressMs) {
        k.flags |= KP_HOLD_SENT;
        if (!enqueue(k.hold, Arg::Int((unsigned char)key), 0)) diag(PE_DIAG_QUEUE_FULL, k.hold, 0);
    }
}

// A change is reported once the keys have read the same for the debounce time.
void PulseEvents::serviceKeypads(uint32_t now) {
    uint16_t t = (uint16_t)now;
    if ((uint16_t)(t - keypadAt) < PE_KEYPAD_SCAN_MS) return;
    keypadAt = t;
    for (uint8_t i = 0; i < keypadCount; i++) {
        Keypad& k = keypads[i];
        uint32_t down = scanKeypad(k);
        if (down != k.raw) { k.raw = down; k.changedAt = t; }                       // still settling
        else if (down != k.stable && (uint16_t)(t - k.changedAt) >= debounceMs) {
            uint32_t changed = down ^ k.stable;
            k.stable = down;
            uint8_t count = (k.flags & KP_ANALOG) ? k.cols : (uint8_t)(k.rows * k.cols);
            for (uint8_t b = 0; b < count; b++) {
                if (!((changed >> b) & 1)) continue;
                bool pressed = (down >> b) & 1;
                if (pressed) { k.held = b; k.heldAt = t; k.flags &= KP_ANALOG; }
                else if (k.held == b) k.held = KP_NONE;
                SignalId sig = pressed ? k.press : k.release;
                if (sig == PE_NONE) continue;
                if (!enqueue(sig, Arg::Int((unsigned char)k.keys[b]), 0)) diag(PE_DIAG_QUEUE_FULL, sig, 0);
            }
            continue;
        }
        if (keypadHoldFn) keypadHoldFn(*this, k, t);
    }
}
#endif

// ---------------------------------------------------------------
// Line commands: a non-blocking reader over the key stream
// ---------------------------------------------------------------
#if PE_ENABLE_COMMANDS
// One character of a name that may sit in flash (AVR) or in RAM.
static inline char peNameChar(const char* p, uint8_t i, bool flash) {
#if defined(__AVR__)
    if (flash) return (char)pgm_read_byte(p + i);
#else
    (void)flash;
#endif
    return p[i];
}
static inline char peLower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }
static inline bool peSpace(char c) { return c == ' ' || c == '\t'; }

bool PulseEvents::addCommand(Stream& from, const char* name, SignalRef sig, const char* help, bool flash) {
    if (sig >= PE_MAX_SIGNALS || !name || !peNameChar(name, 0, flash)) { diag(PE_DIAG_BAD_SIGNAL, sig, 0); return false; }
    if (cmdCount >= PE_MAX_COMMANDS) { diag(PE_DIAG_POOL_FULL, sig, 0); return false; }
    keyIn = &from;
    keyPoll = &PulseEvents::pollKeys;
    cmdFeed = &PulseEvents::cmdFeedHook;
    Command& c = cmds[cmdCount++];
    c.name = name;
    c.help = help;
    c.sig = sig;
    c.flash = flash ? 1 : 0;
    return true;
}

bool PulseEvents::onCommand(Stream& from, const char* name, SignalRef sig, const char* help) {
    return addCommand(from, name, sig, help, false);
}

bool PulseEvents::onCommand(Stream& from, const __FlashStringHelper* name, SignalRef sig, const __FlashStringHelper* help) {
    return addCommand(from, reinterpret_cast<const char*>(name), sig, reinterpret_cast<const char*>(help), true);
}

void PulseEvents::onUnknownCommand(SignalRef sig) {
    if (sig >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, sig, 0); return; }
    cmdUnknown = sig;
    cmdUnknownSet = true;
}

void PulseEvents::printCommands(Print& out) {
    for (uint8_t i = 0; i < cmdCount; i++) {
        const Command& c = cmds[i];
        uint8_t len = 0;
        if (c.flash) out.print(reinterpret_cast<const __FlashStringHelper*>(c.name));
        else out.print(c.name);
        while (peNameChar(c.name, len, c.flash)) len++;
        if (c.help) {
            do { out.print(' '); } while (++len < 12);   // help text in a column
            if (c.flash) out.print(reinterpret_cast<const __FlashStringHelper*>(c.help));
            else out.print(c.help);
        }
        out.println();
    }
}

void PulseEvents::feedCommand(char c) {
    if (c == '\r' || c == '\n') {                 // end of the line
        if (cmdOverflow) diag(PE_DIAG_LINE_TOO_LONG, PE_NONE, 0);
        else if (cmdLen) runCommandLine();
        cmdLen = 0;
        cmdOverflow = false;
        return;
    }
    if (c == 8 || c == 127) {                     // backspace
        if (cmdLen) cmdLen--;
        return;
    }
    if (cmdLen < PE_COMMAND_LINE - 1) cmdLine[cmdLen++] = c;
    else cmdOverflow = true;                      // dropped whole when the line ends
}

// Match the first word against the commands and emit at once, so the text the
// slots receive (a pointer into cmdLine) is valid while they run.
void PulseEvents::runCommandLine() {
    cmdLine[cmdLen] = 0;
    char* p = cmdLine;
    while (peSpace(*p)) p++;
    if (!*p) return;                              // an empty line
    uint8_t len = 0;
    while (p[len] && !peSpace(p[len])) len++;
    char* args = p + len;
    while (peSpace(*args)) args++;
    for (uint8_t i = 0; i < cmdCount; i++) {
        const Command& c = cmds[i];
        uint8_t k = 0;
        while (k < len && peLower(peNameChar(c.name, k, c.flash)) == peLower(p[k])) k++;
        if (k == len && !peNameChar(c.name, len, c.flash)) {
            runEmitNow(c.sig, Arg::Str(args));
            return;
        }
    }
    if (cmdUnknownSet) runEmitNow(cmdUnknown, Arg::Str(p));
}

// Finds part `index` of the text: its start and length, or false.
static bool peArgPart(const char* args, uint8_t index, const char*& start, uint8_t& len) {
    if (!args) return false;
    const char* p = args;
    for (uint8_t i = 0; ; i++) {
        while (peSpace(*p)) p++;
        if (!*p) return false;
        const char* q = p;
        while (*q && !peSpace(*q)) q++;
        if (i == index) {
            start = p;
            len = (uint8_t)((q - p) > 250 ? 250 : (q - p));
            return true;
        }
        p = q;
    }
}

uint8_t PulseEvents::argCount(const char* args) {
    uint8_t n = 0;
    const char* start;
    uint8_t len;
    while (peArgPart(args, n, start, len)) n++;
    return n;
}

bool PulseEvents::argWord(const char* args, uint8_t index, char* out, uint8_t size) {
    const char* start;
    uint8_t len;
    if (!out || !size || !peArgPart(args, index, start, len)) return false;
    if (len >= size) len = (uint8_t)(size - 1);
    memcpy(out, start, len);
    out[len] = 0;
    return true;
}

long PulseEvents::argInt(const char* args, uint8_t index, long fallback) {
    char buf[24];
    if (!argWord(args, index, buf, sizeof(buf))) return fallback;
    const char* digits = buf;
    int base = 10;
    if (buf[0] == '0' && (buf[1] == 'x' || buf[1] == 'X')) { digits = buf + 2; base = 16; }
    if (!*digits) return fallback;
    char* end;
    long v = strtol(digits, &end, base);
    return *end ? fallback : v;                   // something after the number: not a number
}

float PulseEvents::argFloat(const char* args, uint8_t index, float fallback) {
    char buf[24];
    if (!argWord(args, index, buf, sizeof(buf))) return fallback;
    char* end;
    double v = strtod(buf, &end);
    return (*end || end == buf) ? fallback : (float)v;
}
#endif

// ---------------------------------------------------------------
// Sequences
// ---------------------------------------------------------------
#if PE_ENABLE_SEQUENCES
void PESequence::setWait_(uint32_t ms, uint8_t flags, const SignalId* ids, uint8_t count) {
    flags_ = flags;
    count_ = count;
    got_ = 0;
    for (uint8_t i = 0; i < count; i++) wait_[i] = ids[i];
    if (ms != PE_FOREVER) { deadline_ = (uint32_t)PE_MILLIS() + ms; flags_ |= F_DEADLINE; }
    result_ = PE_NONE;
    arg_ = Arg();
    state_ = WAIT;
}

void PESequence::poll_(uint32_t ms) {
    flags_ = 0;
    count_ = 0;
    if (ms != PE_FOREVER) { deadline_ = (uint32_t)PE_MILLIS() + ms; flags_ = F_DEADLINE; }
    result_ = PE_NONE;
    arg_ = Arg();
    state_ = POLL;
}

bool PESequence::pollExpired_() const {
    return (flags_ & F_DEADLINE) && (int32_t)((uint32_t)PE_MILLIS() - deadline_) >= 0;
}

void PESequence::pollEnd_(bool ok) {
    result_ = ok ? PE_ANY : PE_NONE;              // PE_NONE: the time ran out first
    state_ = RUN;
}

bool PulseEvents::startSequence(PESequence& seq) {
    if (seq.state_ == PESequence::RUN || !seq.body_) return false;   // its own code is running
    uint8_t i = 0;
    while (i < seqCount && seqs[i] != &seq) i++;
    if (i == seqCount) {                          // first start: take a place
        if (seqCount >= PE_MAX_SEQUENCES) { diag(PE_DIAG_POOL_FULL, PE_NONE, 0); return false; }
        seqs[seqCount++] = &seq;
        seqResume = &PulseEvents::seqResumeHook;
        seqService = &PulseEvents::seqServiceHook;
    }
    seq.line_ = 0;
    seq.flags_ = 0;
    seq.count_ = 0;
    seq.result_ = 0;
    seq.arg_ = Arg();
    seq.state_ = PESequence::RUN;
    runSequence(seq);
    return true;
}

void PulseEvents::stopSequence(PESequence& seq) {
    seq.state_ = PESequence::IDLE;
    seq.line_ = 0;
}

// Runs the steps up to the next wait. Returning without waiting ends it.
void PulseEvents::runSequence(PESequence& s) {
    s.body_(s);
    if (s.state_ == PESequence::RUN) { s.state_ = PESequence::IDLE; s.line_ = 0; }
}

void PulseEvents::resumeSequences(SignalId id, const Arg& arg) {
    const uint8_t n = seqCount;                   // sequences started from here wait for a later event
    for (uint8_t i = 0; i < n && i < seqCount; i++) {
        PESequence& s = *seqs[i];
        if (s.state_ != PESequence::WAIT) continue;
        uint8_t j = 0;
        while (j < s.count_ && s.wait_[j] != id) j++;
        if (j == s.count_) continue;
        if (s.flags_ & PESequence::F_ALL) {
            s.got_ = (uint8_t)(s.got_ | (1u << j));
            if (s.got_ != (uint8_t)((1u << s.count_) - 1)) continue;   // not all of them yet
        }
        s.result_ = id;
        s.arg_ = arg;
        s.state_ = PESequence::RUN;
        runSequence(s);
    }
}

void PulseEvents::serviceSequences(uint32_t now) {
    for (uint8_t i = 0; i < seqCount; i++) {
        PESequence& s = *seqs[i];
        if (s.state_ == PESequence::POLL) {
            runSequence(s);                       // PE_WAIT_UNTIL checks its condition
        } else if (s.state_ == PESequence::WAIT && (s.flags_ & PESequence::F_DEADLINE) &&
                   (int32_t)(now - s.deadline_) >= 0) {
            s.result_ = PE_NONE;                  // time ran out
            s.arg_ = Arg();
            s.state_ = PESequence::RUN;
            runSequence(s);
        }
    }
}
#endif

// ---------------------------------------------------------------
// Channels and mailboxes
// ---------------------------------------------------------------
// Byte by byte rather than memcpy: these run inside interrupts, and on
// ESP8266 and ESP32 code an interrupt calls must not sit in flash.
static inline void PE_ISR_ATTR peCopy(uint8_t* to, const uint8_t* from, uint8_t n) {
    while (n--) *to++ = *from++;
}

bool PE_ISR_ATTR peRingPush(PERingState& r, uint8_t* buf, uint8_t size, uint8_t capacity, const void* item) {
    PE_CRIT_VAR;
    bool ok = false;
    PE_LOCK();
    if (r.count < capacity) {
        uint16_t slot = (uint16_t)((r.head + r.count) % capacity);
        peCopy(buf + slot * size, static_cast<const uint8_t*>(item), size);
        r.count++;
        if (r.count > r.peak) r.peak = r.count;
        ok = true;
    } else if (r.dropped < 0xFFFF) {
        r.dropped++;
    }
    PE_UNLOCK();
    return ok;
}

bool PE_ISR_ATTR peRingPop(PERingState& r, uint8_t* buf, uint8_t size, uint8_t capacity, void* item) {
    PE_CRIT_VAR;
    bool ok = false;
    PE_LOCK();
    if (r.count) {
        peCopy(static_cast<uint8_t*>(item), buf + (uint16_t)r.head * size, size);
        r.head = (uint8_t)((r.head + 1) % capacity);
        r.count--;
        ok = true;
    }
    PE_UNLOCK();
    return ok;
}

uint16_t peRingDropped(const PERingState& r) {
    PE_CRIT_VAR;
    PE_LOCK();
    uint16_t d = r.dropped;
    PE_UNLOCK();
    return d;
}

void peRingClear(PERingState& r) {
    PE_CRIT_VAR;
    PE_LOCK();
    r.head = 0;
    r.count = 0;
    PE_UNLOCK();
}

void PE_ISR_ATTR peBoxWrite(PEBoxState& b, uint8_t* buf, uint8_t size, const void* item) {
    PE_CRIT_VAR;
    PE_LOCK();
    peCopy(buf, static_cast<const uint8_t*>(item), size);
    if (++b.version == 0) b.version = 1;          // 0 means "never written"
    PE_UNLOCK();
}

bool PE_ISR_ATTR peBoxRead(PEBoxState& b, const uint8_t* buf, uint8_t size, void* item, uint16_t& seen) {
    PE_CRIT_VAR;
    PE_LOCK();
    peCopy(static_cast<uint8_t*>(item), buf, size);
    bool changed = b.version != seen;
    seen = b.version;
    PE_UNLOCK();
    return changed;
}

uint16_t peBoxVersion(const PEBoxState& b) {
    PE_CRIT_VAR;
    PE_LOCK();
    uint16_t v = b.version;
    PE_UNLOCK();
    return v;
}

// ---------------------------------------------------------------
// Last fired: time and value of each signal's last fire
// ---------------------------------------------------------------
#if PE_ENABLE_LAST_FIRED
uint32_t PulseEvents::msSince(SignalRef id) const {
    if (id >= PE_MAX_SIGNALS || !peBit(firedBits, id)) return PE_NEVER;
    return (uint32_t)PE_MILLIS() - lastAt[id];
}

Arg PulseEvents::lastValue(SignalRef id) const {
    return id < PE_MAX_SIGNALS ? lastVal[id] : Arg();
}

void PulseEvents::setChangesOnly(SignalRef id, bool on) {
    if (id >= PE_MAX_SIGNALS) { diag(PE_DIAG_BAD_SIGNAL, id, 0); return; }
    peSetBit(changesBits, id, on);
}
bool PulseEvents::isChangesOnly(SignalRef id) const { return id < PE_MAX_SIGNALS && peBit(changesBits, id); }
#endif

// ---------------------------------------------------------------
// Trace
// ---------------------------------------------------------------
#if PE_ENABLE_TRACE
void PulseEvents::traceLine(PulseEvents& s, SignalId id, const Arg& arg, uint8_t why) {
    Print& out = *s.traceOut;
    out.print((uint32_t)PE_MILLIS()); out.print(F(" ms  "));
    s.printName(out, id);
    out.print(F(" (")); out.print(arg.i); out.print(')');
    switch (why) {
        case TR_MUTED:      out.print(F("  blocked: muted")); break;
        case TR_HOOK:       out.print(F("  blocked: hook")); break;
        case TR_DEBOUNCE:   out.print(F("  waiting: debounce")); break;
        case TR_CONDITION:  out.print(F("  blocked: condition")); break;
        case TR_THROTTLE:   out.print(F("  blocked: throttle")); break;
        case TR_DEPENDENCY: out.print(F("  blocked: dependency")); break;
        case TR_UNCHANGED:  out.print(F("  blocked: unchanged")); break;
        default: break;
    }
    out.println();
}
#endif

// ---------------------------------------------------------------
// Watchdogs
// ---------------------------------------------------------------
#if PE_ENABLE_WATCHDOGS
bool PulseEvents::addWatchdog(SignalRef trigger, SignalRef expected, uint32_t timeoutMs, SignalRef fault) {
    if (trigger >= PE_MAX_SIGNALS || expected >= PE_MAX_SIGNALS || fault >= PE_MAX_SIGNALS) {
        diag(PE_DIAG_BAD_SIGNAL, trigger, 0);
        return false;
    }
    if (timeoutMs == 0 || timeoutMs > 0x7FFFFFFFUL) return false;     // wrap-safe compare limit
    if (dogCount >= PE_MAX_WATCHDOGS) { diag(PE_DIAG_POOL_FULL, trigger, 0); return false; }
    Watchdog& w = dogs[dogCount++];
    w.deadline = 0;
    w.timeout  = timeoutMs;
    w.trigger  = trigger;
    w.expected = expected;
    w.fault    = fault;
    w.armed    = 0;
    return true;
}

void PulseEvents::armWatchdog(SignalRef expected) {
    uint32_t now = PE_MILLIS();
    for (uint8_t i = 0; i < dogCount; i++) {
        if (dogs[i].expected == expected) { dogs[i].armed = 1; dogs[i].deadline = now + dogs[i].timeout; }
    }
}

void PulseEvents::disarmWatchdog(SignalRef expected) {
    for (uint8_t i = 0; i < dogCount; i++) if (dogs[i].expected == expected) dogs[i].armed = 0;
}

bool PulseEvents::isWatchdogArmed(SignalRef expected) const {
    for (uint8_t i = 0; i < dogCount; i++) if (dogs[i].expected == expected && dogs[i].armed) return true;
    return false;
}

// Called after `id` fired. Stop first, then start: with trigger == expected
// (a heartbeat) every fire restarts the wait.
void PulseEvents::onFiredWatchdogs(SignalId id, uint32_t now) {
    for (uint8_t i = 0; i < dogCount; i++) {
        Watchdog& w = dogs[i];
        if (w.expected == id) w.armed = 0;                           // what it waited for happened
        if (w.trigger == id) { w.armed = 1; w.deadline = now + w.timeout; }
    }
}

void PulseEvents::serviceWatchdogs(uint32_t now) {
    for (uint8_t i = 0; i < dogCount; i++) {
        Watchdog& w = dogs[i];
        if (!w.armed || (int32_t)(now - w.deadline) < 0) continue;  // rollover-safe compare
        // Queue full: stay armed and try again next update, so a fault is never lost.
        if (!enqueue(w.fault, Arg::Uint(w.expected), 0)) continue;
        w.armed = 0;
        diag(PE_DIAG_WATCHDOG, w.expected, 0);
    }
}
#endif

// ---------------------------------------------------------------
// PLC timers
// ---------------------------------------------------------------
#if PE_ENABLE_PLC_TIMERS
bool PulseEvents::addPlc(uint8_t kind, SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff) {
    if ((input != PE_NONE && input >= PE_MAX_SIGNALS) || outOn >= PE_MAX_SIGNALS ||
        (outOff != PE_NONE && outOff >= PE_MAX_SIGNALS) || ms == 0 || ms > 0x7FFFFFFFUL) {
        diag(PE_DIAG_BAD_SIGNAL, outOn, 0);
        return false;
    }
    if (plcCount >= PE_MAX_PLC_TIMERS) { diag(PE_DIAG_POOL_FULL, outOn, 0); return false; }
    PlcTimer& t = plc[plcCount++];
    t.due    = 0;
    t.ms     = ms;
    t.input  = input;
    t.outOn  = outOn;
    t.outOff = outOff;
    t.kind   = kind;
    t.flags  = 0;
    return true;
}

bool PulseEvents::onDelay(SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff) {
    return addPlc(PLC_ON_DELAY, input, ms, outOn, outOff);
}
bool PulseEvents::offDelay(SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff) {
    return addPlc(PLC_OFF_DELAY, input, ms, outOn, outOff);
}
bool PulseEvents::pulse(SignalRef input, uint32_t ms, SignalRef outOn, SignalRef outOff) {
    return addPlc(PLC_PULSE, input, ms, outOn, outOff);
}

// Sends the output when it differs from the one last sent: outOn with value 1,
// outOff with value 0. If the queue is full, servicePlc() tries again on the
// next update(); an output that turned on and off again meanwhile sends nothing.
void PulseEvents::plcSend(PlcTimer& t) {
    bool q = (t.flags & P_Q) != 0;
    if (q == ((t.flags & P_SENT) != 0)) return;
    SignalId sig = q ? t.outOn : t.outOff;
    if (sig != PE_NONE && !enqueue(sig, Arg::Int(q ? 1 : 0), 0)) return;
    t.flags = q ? (uint8_t)(t.flags | P_SENT) : (uint8_t)(t.flags & ~P_SENT);
}

// Only a change of the input counts: on while on does nothing.
void PulseEvents::plcInput(PlcTimer& t, bool on, uint32_t now) {
    if (on == ((t.flags & P_IN) != 0)) return;
    uint8_t f = on ? (uint8_t)(t.flags | P_IN) : (uint8_t)(t.flags & ~P_IN);
    if (t.kind == PLC_ON_DELAY) {
        if (on) { f = (uint8_t)(f | P_RUN); t.due = now + t.ms; }          // on once it stays on
        else    f = (uint8_t)(f & ~(P_RUN | P_Q));                          // off at once
    } else if (t.kind == PLC_OFF_DELAY) {
        if (on) f = (uint8_t)((f | P_Q) & ~P_RUN);                          // on at once
        else if (f & P_Q) { f = (uint8_t)(f | P_RUN); t.due = now + t.ms; } // off once it stays off
    } else if (on && !(f & P_Q)) {                                          // pulse: starts when the input goes on
        f = (uint8_t)(f | P_Q | P_RUN);
        t.due = now + t.ms;
    }
    t.flags = f;
    plcSend(t);
}

void PulseEvents::servicePlc(uint32_t now) {
    for (uint8_t i = 0; i < plcCount; i++) {
        PlcTimer& t = plc[i];
        if ((t.flags & P_RUN) && (int32_t)(now - t.due) >= 0) {             // rollover-safe compare
            uint8_t f = (uint8_t)(t.flags & ~P_RUN);
            t.flags = t.kind == PLC_ON_DELAY ? (uint8_t)(f | P_Q) : (uint8_t)(f & ~P_Q);
        }
        plcSend(t);                                                         // also retries one held back
    }
}

void PulseEvents::onFiredPlc(SignalId id, const Arg& arg, uint32_t now) {
    for (uint8_t i = 0; i < plcCount; i++) if (plc[i].input == id) plcInput(plc[i], arg.u != 0, now);
}

void PulseEvents::setPlcInput(SignalRef outOn, bool on) {
    uint32_t now = PE_MILLIS();
    for (uint8_t i = 0; i < plcCount; i++) if (plc[i].outOn == outOn) plcInput(plc[i], on, now);
}

bool PulseEvents::isPlcOn(SignalRef outOn) const {
    for (uint8_t i = 0; i < plcCount; i++) if (plc[i].outOn == outOn) return (plc[i].flags & P_Q) != 0;
    return false;
}
#endif

// ---------------------------------------------------------------
// Performance stats
// ---------------------------------------------------------------
#if PE_ENABLE_PERFORMANCE
bool PulseEvents::getStats(SignalRef id, uint16_t& fireCount, uint32_t& avgMicros) const {
    if (id >= PE_MAX_SIGNALS) return false;
    fireCount = meta[id].count;
    avgMicros = meta[id].count ? meta[id].totalUs / meta[id].count : 0;
    return true;
}
#endif

// ---------------------------------------------------------------
// Info / printing
// ---------------------------------------------------------------
#if defined(__AVR__)
extern int __heap_start, *__brkval;
uint32_t PulseEvents::getFreeRAM() {
    int v;
    return (uint16_t)((int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval));
}
#elif defined(ESP32) || defined(ESP8266)
uint32_t PulseEvents::getFreeRAM() { return ESP.getFreeHeap(); }
#else
uint32_t PulseEvents::getFreeRAM() { return 0; }
#endif

void PulseEvents::printName(Print& out, SignalId id) {
    if (flashNameFn) {
        const __FlashStringHelper* fn = flashNameFn(id);
        if (fn) { out.print(fn); return; }
    }
    const char* n = nameFn ? nameFn(id) : nullptr;
    if (n) out.print(n);
    else { out.print('#'); out.print((int)id); }
}

void PulseEvents::printSystemState(Print& out) {
    out.println(F("=== PulseEvents ==="));
    out.print(F("slots: ")); out.print((int)slotCount); out.print('/'); out.print((int)PE_MAX_SLOTS);
    out.print(F("  peak ")); out.println((int)slotPeak);
    out.print(F("queue: ")); out.print((int)qCount); out.print('/'); out.print((int)PE_QUEUE_SIZE);
    out.print(F("  peak ")); out.print((int)qPeak);
    out.print(F("  dropped: ")); out.println((unsigned)droppedEvents());
#if PE_ENABLE_URGENT
    out.print(F("urgent queue: ")); out.print((int)uCount); out.print('/'); out.print((int)PE_URGENT_QUEUE_SIZE);
    out.print(F("  peak ")); out.println((int)uPeak);
#endif

    for (uint8_t id = 0; id < PE_MAX_SIGNALS; id++) {
        uint8_t c = 0;
        for (uint8_t i = 0; i < slotCount; i++) if (slots[i].sig == id) c++;
        if (!c) continue;
        out.print(F("  ")); printName(out, id);
        out.print(F(": ")); out.print((int)c); out.print(F(" slot(s)"));
        out.println(isMuted(id) ? F("  muted") : F(""));
    }
#if PE_ENABLE_SCHEDULING
    out.print(F("scheduled: ")); out.print((int)activeScheduled()); out.print('/'); out.print((int)PE_MAX_SCHEDULED);
    out.print(F("  peak ")); out.println((int)schedPeak);
#endif
#if PE_ENABLE_DEPENDENCIES
    out.print(F("dependencies: ")); out.println((int)depCount);
#endif
#if PE_ENABLE_DEBOUNCING
    out.print(F("debounce rules: ")); out.println((int)debCount);
#endif
#if PE_ENABLE_CHAINS
    out.print(F("chains: ")); out.println((int)chainCount);
#endif
#if PE_ENABLE_INPUTS
    out.print(F("inputs: ")); out.print((int)inputCount); out.print('/'); out.print((int)PE_MAX_INPUTS);
    out.print(F("  keys: ")); out.print((int)keyCount); out.print('/'); out.println((int)PE_MAX_KEYS);
#endif
#if PE_ENABLE_WATCHDOGS
    { uint8_t armed = 0; for (uint8_t i = 0; i < dogCount; i++) if (dogs[i].armed) armed++;
      out.print(F("watchdogs: ")); out.print((int)dogCount); out.print('/'); out.print((int)PE_MAX_WATCHDOGS);
      out.print(F("  armed ")); out.println((int)armed); }
#endif
#if PE_ENABLE_PLC_TIMERS
    { uint8_t on = 0; for (uint8_t i = 0; i < plcCount; i++) if (plc[i].flags & P_Q) on++;
      out.print(F("plc timers: ")); out.print((int)plcCount); out.print('/'); out.print((int)PE_MAX_PLC_TIMERS);
      out.print(F("  on ")); out.println((int)on); }
#endif
#if PE_ENABLE_KEYPADS
    out.print(F("keypads: ")); out.print((int)keypadCount); out.print('/'); out.println((int)PE_MAX_KEYPADS);
#endif
#if PE_ENABLE_RECORDING
    out.print(F("recording: ")); out.print(recording ? F("on") : F("off"));
    out.print(F(" (")); out.print((int)recCount); out.println(F(" events)"));
#endif
    uint32_t ram = getFreeRAM();
    if (ram) { out.print(F("free RAM: ")); out.println(ram); }
}
