/*
 * SignalSlot.cpp - implementation
 * Author: Alex Gabriel Malisa
 */
#include "SignalSlot.h"
#include <string.h>

// ---------------------------------------------------------------
// Portable critical section (used ONLY around the event queue)
// ---------------------------------------------------------------
// The Raspberry Pi Pico core ships the pico-sdk; its hardware spinlocks can keep
// the second core out of the queue, which masking interrupts alone cannot.
#if defined(ARDUINO_ARCH_RP2040) && defined(__has_include)
  #if __has_include(<hardware/sync.h>)
    #define SS_RP2040_SPINLOCK 1
  #endif
#endif

#if defined(__AVR__)                    // classic AVR and megaAVR (Nano Every) alike
  #include <avr/io.h>
  #include <avr/interrupt.h>
  #define SS_CRIT_VAR   uint8_t ssSreg_
  #define SS_ENTER()    do { ssSreg_ = SREG; cli(); } while (0)
  // The barrier keeps the compiler from moving queue writes past the SREG
  // restore (a volatile store alone does not order normal memory accesses).
  #define SS_EXIT()     do { __asm__ volatile("" ::: "memory"); SREG = ssSreg_; } while (0)
#elif defined(ESP32)
  static portMUX_TYPE ssMux_ = portMUX_INITIALIZER_UNLOCKED;
  #define SS_CRIT_VAR   uint8_t ssDummy_ = 0; (void)ssDummy_
  #define SS_ENTER()    portENTER_CRITICAL_SAFE(&ssMux_)
  #define SS_EXIT()     portEXIT_CRITICAL_SAFE(&ssMux_)
#elif defined(SS_RP2040_SPINLOCK)
  // RP2040 / RP2350: either core may emit. Taking the hardware spinlock keeps the
  // other core out and masks interrupts on this one; the saved state goes back on
  // release, so this is also correct inside an ISR. A striped lock may be shared
  // with the SDK, which is safe: it is held only for a few instructions here and
  // never taken twice by the same code.
  #include <hardware/sync.h>
  #define SS_SPINLOCK   spin_lock_instance(PICO_SPINLOCK_ID_STRIPED_FIRST)
  #define SS_CRIT_VAR   uint32_t ssIrq_
  #define SS_ENTER()    do { ssIrq_ = spin_lock_blocking(SS_SPINLOCK); } while (0)
  #define SS_EXIT()     spin_unlock(SS_SPINLOCK, ssIrq_)
#elif defined(__ARM_ARCH_6M__) || defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || \
      defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8M_BASE__)
  // Other Cortex-M (SAMD, STM32, nRF...): save/restore PRIMASK, so this is also
  // correct when called from inside an ISR (plain interrupts() would re-enable them)
  #define SS_CRIT_VAR   uint32_t ssPrimask_
  #define SS_ENTER()    do { __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(ssPrimask_) :: "memory"); } while (0)
  #define SS_EXIT()     do { __asm__ volatile("msr primask, %0" :: "r"(ssPrimask_) : "memory"); } while (0)
#else
  // Generic fallback. NOTE: interrupts() re-enables unconditionally, so on a
  // platform not listed above, avoid nesting emitFromISR inside other critical sections.
  #define SS_CRIT_VAR   uint8_t ssDummy_ = 0; (void)ssDummy_
  #define SS_ENTER()    noInterrupts()
  #define SS_EXIT()     interrupts()
#endif

// Saturating blocked-event counter
#if SS_ENABLE_CONSTRAINTS || SS_ENABLE_PERFORMANCE
  #define SS_BUMP_BLOCKED(id) do { if (meta[id].blocked < 255) meta[id].blocked++; } while (0)
#else
  #define SS_BUMP_BLOCKED(id) do { } while (0)
#endif

// ---------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------
// update() and emitNow() (inline in SignalSlot.h) call check(), which exists
// only for the settings this file was compiled with, so a sketch built with
// other settings fails to link.
template <int A, int B, int C, int D, int E, int F, int G, int H, int I, int J, int K, int L,
          int M, int N, int O, int P, int Q, int R, int S, int T, int U, int V, int W, int X>
void SignalSlot_settings_differ_from_library<A, B, C, D, E, F, G, H, I, J, K, L,
                                             M, N, O, P, Q, R, S, T, U, V, W, X>::check() {}
template struct SignalSlot_settings_differ_from_library<
    SS_ENABLE_PRIORITIES, SS_ENABLE_CONSTRAINTS, SS_ENABLE_DEBOUNCING, SS_ENABLE_DEPENDENCIES,
    SS_ENABLE_SCHEDULING, SS_ENABLE_CHAINS, SS_ENABLE_RECORDING, SS_ENABLE_PERFORMANCE,
    SS_ENABLE_SLOW_WATCH, SS_ENABLE_HOOKS, SS_ENABLE_WATCHDOGS, SS_ENABLE_INPUTS, SS_ENABLE_WIDE_ARG,
    SS_MAX_SIGNALS, SS_MAX_SLOTS, SS_QUEUE_SIZE, SS_MAX_SCHEDULED, SS_MAX_DEBOUNCE,
    SS_MAX_DEPENDENCIES, SS_MAX_CHAINS, SS_MAX_CHAIN_LEN, SS_MAX_RECORDING, SS_MAX_WATCHDOGS, SS_MAX_INPUTS>;

bool SignalSlot::begin() { return true; }   // no hardware to initialise; kept for API familiarity

void SignalSlot::reset() {
    // Clearing mid-dispatch would zero dispatchLevel under the running fire(),
    // which then wraps it to 255 and update() never dispatches again.
    if (dispatchLevel) { resetPending = true; return; }
    init();
}

// Every member's starting value is zero: defaults that are not zero (the slow-slot
// limit, the button timings) are filled in when first needed. That keeps a
// global object in .bss, with no copy of it in flash and no constructor to run.
void SignalSlot::init() {
    memset((void*)this, 0, sizeof(*this));
}

void SignalSlot::diag(uint8_t code, SignalId id, uint8_t detail) {
    if (diagFn) diagFn(code, id, detail);
}

// ---------------------------------------------------------------
// Slot pool
// ---------------------------------------------------------------
SlotHandle SignalSlot::addSlot(Slot& s, uint8_t prio) {
    if (s.fn.plain == nullptr) return SS_NO_SLOT;
    if (s.sig != SS_ANY && s.sig >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, s.sig, 0); return SS_NO_SLOT; }
    if (slotCount >= SS_MAX_SLOTS) { diag(SS_DIAG_POOL_FULL, s.sig, 0); return SS_NO_SLOT; }

    // Pick the next handle number that no live slot uses. There are at most 250
    // slots and 255 numbers, so this always ends.
    for (;;) {
        if (++lastUid == SS_NO_SLOT) lastUid = 1;
        bool used = false;
        for (uint8_t j = 0; j < slotCount; j++) {
            if (slots[j].uid == lastUid && slots[j].sig != SS_NONE) { used = true; break; }
        }
        if (!used) break;
    }
    s.uid = lastUid;

    Slot ns = s;
#if SS_ENABLE_PRIORITIES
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
#if SS_ENABLE_PRIORITIES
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

void SignalSlot::normalizeSlots() {
    uint8_t w = 0;
    for (uint8_t r = 0; r < slotCount; r++) {
        if (slots[r].sig != SS_NONE) {
            if (w != r) slots[w] = slots[r];
            w++;
        }
    }
    slotCount = w;
#if SS_ENABLE_PRIORITIES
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

SlotHandle SignalSlot::connect(SignalRef id, void (*fn)(), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.plain = fn; s.kind = K_PLAIN; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle SignalSlot::connect(SignalRef id, void (*fn)(Arg), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withArg = fn; s.kind = K_ARG; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle SignalSlot::connectCtx(SignalRef id, void (*fn)(void*, Arg), void* ctx, uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withCtx = fn; s.ctx = ctx; s.kind = K_CTX; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle SignalSlot::connectString(SignalRef id, void (*fn)(const char*), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withStr = fn; s.kind = K_STR; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle SignalSlot::connectAll(void (*fn)(void*, SignalId, Arg), void* ctx, uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.full = fn; s.ctx = ctx; s.kind = K_FULL; s.sig = SS_ANY;
    return addSlot(s, prio);
}
SlotHandle SignalSlot::connectOnce(SignalRef id, void (*fn)(), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.plain = fn; s.kind = K_PLAIN | K_ONCE; s.sig = id;
    return addSlot(s, prio);
}
SlotHandle SignalSlot::connectOnce(SignalRef id, void (*fn)(Arg), uint8_t prio) {
    Slot s; memset((void*)&s, 0, sizeof(s));
    s.fn.withArg = fn; s.kind = K_ARG | K_ONCE; s.sig = id;
    return addSlot(s, prio);
}

bool SignalSlot::disconnect(SignalRef id) {
    if (id == SS_NONE) return false;
    bool any = false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id) { slots[i].sig = SS_NONE; any = true; }
    }
    if (any) { slotsDirty = true; if (!dispatchLevel) normalizeSlots(); }
    return any;
}
bool SignalSlot::disconnect(SignalRef id, void (*fn)()) {
    if (id == SS_NONE) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id && (slots[i].kind & K_TYPE) == K_PLAIN && slots[i].fn.plain == fn) {
            slots[i].sig = SS_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}
bool SignalSlot::disconnect(SignalRef id, void (*fn)(Arg)) {
    if (id == SS_NONE) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id && (slots[i].kind & K_TYPE) == K_ARG && slots[i].fn.withArg == fn) {
            slots[i].sig = SS_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}
bool SignalSlot::disconnectCtx(SignalRef id, void (*fn)(void*, Arg), void* ctx) {
    if (id == SS_NONE) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].sig == id && (slots[i].kind & K_TYPE) == K_CTX && slots[i].fn.withCtx == fn && slots[i].ctx == ctx) {
            slots[i].sig = SS_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}

bool SignalSlot::disconnectSlot(SlotHandle h) {
    if (h == SS_NO_SLOT) return false;
    for (uint8_t i = 0; i < slotCount; i++) {
        if (slots[i].uid == h && slots[i].sig != SS_NONE) {
            slots[i].sig = SS_NONE; slotsDirty = true;
            if (!dispatchLevel) normalizeSlots();
            return true;
        }
    }
    return false;
}

void SignalSlot::mute(SignalRef id) {
    if (id < SS_MAX_SIGNALS) muteBits[id >> 3] = (uint8_t)(muteBits[id >> 3] | (1u << (id & 7)));
}
void SignalSlot::unmute(SignalRef id) {
    if (id < SS_MAX_SIGNALS) muteBits[id >> 3] = (uint8_t)(muteBits[id >> 3] & ~(1u << (id & 7)));
}
bool SignalSlot::isMuted(SignalRef id) const {
    return id < SS_MAX_SIGNALS && (muteBits[id >> 3] & (1u << (id & 7))) != 0;
}

void SignalSlot::setLatestOnly(SignalRef id, bool on) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return; }
    if (on) latestBits[id >> 3] = (uint8_t)(latestBits[id >> 3] | (1u << (id & 7)));
    else    latestBits[id >> 3] = (uint8_t)(latestBits[id >> 3] & ~(1u << (id & 7)));
}
bool SignalSlot::isLatestOnly(SignalRef id) const {
    return id < SS_MAX_SIGNALS && (latestBits[id >> 3] & (1u << (id & 7))) != 0;
}

// ---------------------------------------------------------------
// Event queue (ring buffer, protected by a short critical section)
// ---------------------------------------------------------------
bool SS_ISR_ATTR SignalSlot::enqueue(SignalId id, const Arg& arg, uint8_t depth) {   // reached from ISRs
    SS_CRIT_VAR;
    bool ok = false;
    SS_ENTER();
    if (id < SS_MAX_SIGNALS && (latestBits[id >> 3] & (1u << (id & 7)))) {   // keep only the latest
        uint8_t idx = qHead;
        for (uint8_t n = 0; n < qCount; n++) {
            if (queue[idx].id == id) { queue[idx].arg = arg; ok = true; break; }
            if (++idx >= SS_QUEUE_SIZE) idx = 0;
        }
    }
    if (ok) {
        // replaced the waiting event's payload: nothing else to do
    } else if (qCount < SS_QUEUE_SIZE) {
        queue[qTail].arg = arg;
        queue[qTail].id = id;
        queue[qTail].depth = depth;
        if (++qTail >= SS_QUEUE_SIZE) qTail = 0;
        qCount++;
        if (qCount > qPeak) qPeak = qCount;
        ok = true;
    } else {
        if (dropped < 0xFFFF) dropped++;
    }
    SS_EXIT();
    return ok;
}

bool SignalSlot::dequeue(Event& out) {
    SS_CRIT_VAR;
    bool ok = false;
    SS_ENTER();
    if (qCount > 0) {
        out = queue[qHead];
        if (++qHead >= SS_QUEUE_SIZE) qHead = 0;
        qCount--;
        ok = true;
    }
    SS_EXIT();
    return ok;
}

// The counter is 16-bit and written by ISRs: on 8-bit AVR a plain read takes
// two instructions and can catch an ISR between them.
uint16_t SignalSlot::droppedEvents() const {
    SS_CRIT_VAR;
    SS_ENTER();
    uint16_t d = dropped;
    SS_EXIT();
    return d;
}

void SignalSlot::resetPeaks() {
    SS_CRIT_VAR;
    SS_ENTER();
    qPeak = qCount;                               // emitFromISR also updates it
    SS_EXIT();
    slotPeak = slotCount;
#if SS_ENABLE_SCHEDULING
    schedPeak = activeScheduled();
#endif
}

// ---------------------------------------------------------------
// Emitting
// ---------------------------------------------------------------
bool SignalSlot::emit(SignalRef id, Arg arg) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return false; }
    uint8_t depth = dispatchLevel ? (uint8_t)(curDepth + 1) : 0;
    if (!enqueue(id, arg, depth)) { diag(SS_DIAG_QUEUE_FULL, id, 0); return false; }
    return true;
}

bool SS_ISR_ATTR SignalSlot::emitFromISR(SignalRef id, Arg arg) {
    if (id >= SS_MAX_SIGNALS) return false;       // no diagnostics callback from ISR context
    return enqueue(id, arg, 0);                   // drop is counted in droppedEvents()
}

bool SignalSlot::runEmitNow(SignalId id, Arg arg) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return false; }
    // Only synchronous nesting grows the stack, so it gets its own, tighter limit.
    if (dispatchLevel > SS_MAX_NESTING) { diag(SS_DIAG_CHAIN_DEPTH, id, dispatchLevel); return false; }
    process(id, arg, dispatchLevel ? (uint8_t)(curDepth + 1) : 0, false);
    return true;                                  // true = id valid (rules may still have blocked it)
}

void SignalSlot::runUpdate() {
    if (dispatchLevel) return;                    // not re-entrant
    uint32_t now = SS_MILLIS();
    (void)now;                                    // unused when every timed feature is off
#if SS_ENABLE_SCHEDULING
    serviceScheduler(now);
#endif
#if SS_ENABLE_DEBOUNCING
    serviceDebounce(now);
#endif
#if SS_ENABLE_RECORDING
    servicePlayback(now);
#endif
#if SS_ENABLE_WATCHDOGS
    serviceWatchdogs(now);
#endif
#if SS_ENABLE_INPUTS
    if (inputPoll) inputPoll(*this, now);
#endif
    uint8_t budget = SS_MAX_EVENTS_PER_UPDATE;
    Event e;
    while (budget && dequeue(e)) {
        budget--;
        process(e.id, e.arg, e.depth, false);
    }
}

// Time left until `due`, 0 if it has passed (rollover-safe).
static inline uint32_t ssTimeLeft(uint32_t due, uint32_t now) {
    int32_t d = (int32_t)(due - now);
    return d > 0 ? (uint32_t)d : 0;
}

uint32_t SignalSlot::msUntilNext() const {
    if (qCount) return 0;                         // queued events: work to do now
    uint32_t now = SS_MILLIS();
    uint32_t next = SS_NO_DEADLINE;
    (void)now;                                    // unused when every timed feature is off
#if SS_ENABLE_SCHEDULING
    for (uint8_t i = 0; i < SS_MAX_SCHEDULED; i++) {
        if (sched[i].flags & SCHED_ACTIVE) { uint32_t w = ssTimeLeft(sched[i].due, now); if (w < next) next = w; }
    }
#endif
#if SS_ENABLE_DEBOUNCING
    for (uint8_t i = 0; i < debCount; i++) {
        if (deb[i].pending) { uint32_t w = ssTimeLeft(deb[i].due, now); if (w < next) next = w; }
    }
#endif
#if SS_ENABLE_WATCHDOGS
    for (uint8_t i = 0; i < dogCount; i++) {
        if (dogs[i].armed) { uint32_t w = ssTimeLeft(dogs[i].deadline, now); if (w < next) next = w; }
    }
#endif
#if SS_ENABLE_RECORDING
    if (playing && playIdx < recCount) {          // same timeline as servicePlayback()
        uint32_t target  = playbackTime(rec[playIdx].t);
        uint32_t elapsed = now - playStart;
        uint32_t w = target > elapsed ? target - elapsed : 0;
        if (w < next) next = w;
    }
#endif
#if SS_ENABLE_INPUTS
    if (inputCount && next > SS_INPUT_POLL_MS) next = SS_INPUT_POLL_MS;   // pins need reading
#endif
    return next;
}

// Pipeline: hook -> debounce -> condition -> throttle -> dependencies -> fire.
// An event that is blocked by a rule does NOT count as having happened:
// it does not satisfy prerequisites, trigger chains, or get recorded.
void SignalSlot::process(SignalId id, Arg arg, uint8_t depth, bool fromDebounce) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return; }
    if (depth > SS_MAX_CHAIN_DEPTH) { diag(SS_DIAG_CHAIN_DEPTH, id, depth); return; }   // cycle guard
    if (isMuted(id)) { SS_BUMP_BLOCKED(id); return; }
    uint32_t now = SS_MILLIS();

#if SS_ENABLE_HOOKS
    if (!fromDebounce && beforeHook && !beforeHook(id, arg)) return;
#endif

#if SS_ENABLE_DEBOUNCING
    if (!fromDebounce) {
        Debounce* d = findDebounce(id);
        if (d && d->quietMs) {
            if (d->pending) SS_BUMP_BLOCKED(id);   // an earlier event of the burst was replaced
            d->arg = arg;
            d->due = now + d->quietMs;
            d->pending = 1;
            return;
        }
    }
#else
    (void)fromDebounce;
#endif

#if SS_ENABLE_CONSTRAINTS
    {
        Meta& m = meta[id];
        if (m.cond && !m.cond()) { SS_BUMP_BLOCKED(id); return; }
        // m.fired makes the very first emit after boot always pass
        if (m.minInterval && m.fired && (uint32_t)(now - m.lastFire) < m.minInterval) {
            SS_BUMP_BLOCKED(id);
            return;
        }
    }
#endif

#if SS_ENABLE_DEPENDENCIES
    if (!checkDependencies(id, now)) { SS_BUMP_BLOCKED(id); return; }
#endif

    fire(id, arg, depth, now);
}

void SignalSlot::fire(SignalId id, Arg arg, uint8_t depth, uint32_t now) {
    (void)now;                                    // unused in a core-only build
#if SS_ENABLE_CONSTRAINTS
    meta[id].lastFire = now;
    meta[id].fired = 1;
#endif

    uint8_t prevDepth = curDepth;
    curDepth = depth;
    dispatchLevel++;

#if SS_ENABLE_PERFORMANCE
    uint32_t perfStart = perfEnabled ? (uint32_t)SS_MICROS() : 0;
#endif

    const uint8_t n = slotCount;                  // slots appended during dispatch wait for the next event
    for (uint8_t i = 0; i < n; i++) {
        const Slot& s = slots[i];
        if (s.sig != id && s.sig != SS_ANY) continue;   // also skips tombstones (SS_NONE)

#if SS_ENABLE_SLOW_WATCH
        uint32_t slotStart = slowLimit() ? (uint32_t)SS_MILLIS() : 0;
#endif
        // connectOnce: remove it before the call, so an emitNow() of the same
        // signal from inside the slot cannot run it a second time.
        if (s.kind & K_ONCE) { slots[i].sig = SS_NONE; slotsDirty = true; }
        switch (s.kind & K_TYPE) {
            case K_PLAIN: s.fn.plain(); break;
            case K_ARG:   s.fn.withArg(arg); break;
            case K_CTX:   s.fn.withCtx(s.ctx, arg); break;
            case K_FULL:  s.fn.full(s.ctx, id, arg); break;
            case K_STR:   s.fn.withStr(arg.s); break;
            default: break;
        }
#if SS_ENABLE_SLOW_WATCH
        if (slowLimit()) {
            uint32_t d = (uint32_t)SS_MILLIS() - slotStart;
            if (d > slowLimit()) {
                slowDetected = true; slowSig = id; slowMs = d;
                diag(SS_DIAG_SLOW_SLOT, id, d > 255 ? 255 : (uint8_t)d);
            }
        }
#endif
    }

#if SS_ENABLE_PERFORMANCE
    if (perfEnabled) {
        meta[id].totalUs += (uint32_t)SS_MICROS() - perfStart;
        if (meta[id].count < 0xFFFF) meta[id].count++;
    }
#endif

    dispatchLevel--;
    curDepth = prevDepth;
    if (dispatchLevel == 0 && resetPending) { init(); return; }   // everything below is cleared state
    if (dispatchLevel == 0 && slotsDirty) normalizeSlots();

#if SS_ENABLE_DEPENDENCIES
    onFiredDependencies(id, now);
#endif
#if SS_ENABLE_WATCHDOGS
    onFiredWatchdogs(id, now);
#endif
#if SS_ENABLE_RECORDING
    recordEvent(id, arg, now);
#endif
#if SS_ENABLE_CHAINS
    triggerChains(id, depth);
#endif
#if SS_ENABLE_HOOKS
    if (afterHook) afterHook(id, arg);
#endif
}

// ---------------------------------------------------------------
// Throttle / condition
// ---------------------------------------------------------------
#if SS_ENABLE_CONSTRAINTS
void SignalSlot::setThrottle(SignalRef id, uint16_t minIntervalMs) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return; }
    meta[id].minInterval = minIntervalMs;
}
void SignalSlot::setCondition(SignalRef id, bool (*cond)()) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return; }
    meta[id].cond = cond;
}
void SignalSlot::setSignalConstraints(SignalRef id, uint16_t minIntervalMs, bool (*cond)()) {
    setThrottle(id, minIntervalMs);
    setCondition(id, cond);
}
uint8_t SignalSlot::getBlockedCount(SignalRef id) const {
    return id < SS_MAX_SIGNALS ? meta[id].blocked : 0;
}
#endif

// ---------------------------------------------------------------
// Debounce (true trailing-edge)
// ---------------------------------------------------------------
#if SS_ENABLE_DEBOUNCING
SignalSlot::Debounce* SignalSlot::findDebounce(SignalId id) {
    for (uint8_t i = 0; i < debCount; i++) if (deb[i].sig == id) return &deb[i];
    return nullptr;
}

bool SignalSlot::setDebounce(SignalRef id, uint16_t quietMs) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return false; }
    Debounce* d = findDebounce(id);
    if (!d) {
        if (quietMs == 0) return true;
        if (debCount >= SS_MAX_DEBOUNCE) { diag(SS_DIAG_POOL_FULL, id, 0); return false; }
        d = &deb[debCount++];
        memset((void*)d, 0, sizeof(*d));
        d->sig = id;
    }
    d->quietMs = quietMs;       // a pending event (if any) still fires when its time comes
    return true;
}

void SignalSlot::serviceDebounce(uint32_t now) {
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
#if SS_ENABLE_DEPENDENCIES
static inline bool depEventPart(uint8_t& flags, uint32_t metAt, uint32_t timeout, uint32_t now, uint8_t metBit) {
    bool met = (flags & metBit) != 0;
    if (met && timeout && (uint32_t)(now - metAt) > timeout) { flags &= (uint8_t)~metBit; met = false; }
    return met;
}

bool SignalSlot::addEventDependency(SignalRef id, SignalRef prereq, uint32_t timeoutMs, bool consume) {
    if (id >= SS_MAX_SIGNALS || prereq >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return false; }
    if (depCount >= SS_MAX_DEPENDENCIES) { diag(SS_DIAG_POOL_FULL, id, 0); return false; }
    Dep& d = deps[depCount++];
    memset((void*)&d, 0, sizeof(d));
    d.sig = id; d.prereq = prereq; d.type = DEP_EVENT; d.timeout = timeoutMs;
    d.flags = consume ? DEP_CONSUME : 0;
    return true;
}

bool SignalSlot::addStateDependency(SignalRef id, bool (*cond)()) {
    if (id >= SS_MAX_SIGNALS || !cond) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return false; }
    if (depCount >= SS_MAX_DEPENDENCIES) { diag(SS_DIAG_POOL_FULL, id, 0); return false; }
    Dep& d = deps[depCount++];
    memset((void*)&d, 0, sizeof(d));
    d.sig = id; d.prereq = SS_NONE; d.type = DEP_STATE; d.cond = cond;
    return true;
}

bool SignalSlot::addHybridDependency(SignalRef id, SignalRef prereq, bool (*cond)(), uint32_t timeoutMs, bool consume) {
    if (id >= SS_MAX_SIGNALS || prereq >= SS_MAX_SIGNALS || !cond) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return false; }
    if (depCount >= SS_MAX_DEPENDENCIES) { diag(SS_DIAG_POOL_FULL, id, 0); return false; }
    Dep& d = deps[depCount++];
    memset((void*)&d, 0, sizeof(d));
    d.sig = id; d.prereq = prereq; d.type = DEP_HYBRID; d.cond = cond; d.timeout = timeoutMs;
    d.flags = consume ? DEP_CONSUME : 0;
    return true;
}

bool SignalSlot::checkDependencies(SignalId id, uint32_t now) {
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

void SignalSlot::onFiredDependencies(SignalId id, uint32_t now) {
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

void SignalSlot::satisfyDependency(SignalRef prereq) {
    uint32_t now = SS_MILLIS();
    for (uint8_t i = 0; i < depCount; i++) {
        if (deps[i].type != DEP_STATE && deps[i].prereq == prereq) { deps[i].flags |= DEP_MET; deps[i].metAt = now; }
    }
}

void SignalSlot::unsatisfyDependency(SignalRef prereq) {
    for (uint8_t i = 0; i < depCount; i++) {
        if (deps[i].type != DEP_STATE && deps[i].prereq == prereq) deps[i].flags &= (uint8_t)~DEP_MET;
    }
}

bool SignalSlot::areDependenciesMet(SignalRef id) {
    return checkDependencies(id, SS_MILLIS());
}
#endif

// ---------------------------------------------------------------
// Scheduler
// ---------------------------------------------------------------
#if SS_ENABLE_SCHEDULING
// A handle is the entry's index in its low bits and, in every bit the index does
// not need, a generation that changes each time the entry is reused. An old
// handle only matches a new schedule after that many reuses of the same entry:
// 16384 with the 4 entries of TINY, 4096 with LARGE's 16.
#if SS_MAX_SCHEDULED <= 2
  #define SS_SCHED_INDEX_BITS 1
#elif SS_MAX_SCHEDULED <= 4
  #define SS_SCHED_INDEX_BITS 2
#elif SS_MAX_SCHEDULED <= 8
  #define SS_SCHED_INDEX_BITS 3
#elif SS_MAX_SCHEDULED <= 16
  #define SS_SCHED_INDEX_BITS 4
#elif SS_MAX_SCHEDULED <= 32
  #define SS_SCHED_INDEX_BITS 5
#elif SS_MAX_SCHEDULED <= 64
  #define SS_SCHED_INDEX_BITS 6
#elif SS_MAX_SCHEDULED <= 128
  #define SS_SCHED_INDEX_BITS 7
#else
  #define SS_SCHED_INDEX_BITS 8
#endif
static const uint16_t SS_SCHED_INDEX_MASK = (uint16_t)((1u << SS_SCHED_INDEX_BITS) - 1);
static const uint16_t SS_SCHED_GEN_MASK   = (uint16_t)((1u << (16 - SS_SCHED_INDEX_BITS)) - 1);

SchedHandle SignalSlot::schedule(SignalRef id, uint32_t delayMs, Arg arg, bool repeat, uint32_t intervalMs) {
    if (id >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, id, 0); return SS_INVALID_HANDLE; }
    for (uint8_t i = 0; i < SS_MAX_SCHEDULED; i++) {
        if (!(sched[i].flags & SCHED_ACTIVE)) {               // finished entries are recycled here
            Sched& s = sched[i];
            s.due = (uint32_t)SS_MILLIS() + delayMs;
            s.arg = arg;
            s.interval = intervalMs;
            s.sig = id;
            s.flags = SCHED_ACTIVE | ((repeat && intervalMs) ? SCHED_REPEAT : 0);
            uint8_t active = activeScheduled();
            if (active > schedPeak) schedPeak = active;
            SchedHandle h;
            do {                                          // SS_INVALID_HANDLE is never handed out
                s.gen = (uint16_t)((s.gen + 1u) & SS_SCHED_GEN_MASK);
                h = (SchedHandle)((s.gen << SS_SCHED_INDEX_BITS) | i);
            } while (h == SS_INVALID_HANDLE);
            return h;
        }
    }
    diag(SS_DIAG_SCHED_FULL, id, 0);
    return SS_INVALID_HANDLE;
}

uint8_t SignalSlot::activeScheduled() const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < SS_MAX_SCHEDULED; i++) if (sched[i].flags & SCHED_ACTIVE) n++;
    return n;
}

bool SignalSlot::cancel(SchedHandle h) {
    if (h == SS_INVALID_HANDLE) return false;
    uint8_t  idx = (uint8_t)(h & SS_SCHED_INDEX_MASK);
    uint16_t gen = (uint16_t)(h >> SS_SCHED_INDEX_BITS);
    if (idx >= SS_MAX_SCHEDULED) return false;
    if (!(sched[idx].flags & SCHED_ACTIVE) || sched[idx].gen != gen) return false;   // stale handle
    sched[idx].flags = 0;
    return true;
}

uint8_t SignalSlot::cancelAll(SignalRef id) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < SS_MAX_SCHEDULED; i++) {
        if ((sched[i].flags & SCHED_ACTIVE) && sched[i].sig == id) { sched[i].flags = 0; n++; }
    }
    return n;
}

void SignalSlot::serviceScheduler(uint32_t now) {
    for (uint8_t i = 0; i < SS_MAX_SCHEDULED; i++) {
        Sched& s = sched[i];
        if (!(s.flags & SCHED_ACTIVE)) continue;
        if ((int32_t)(now - s.due) < 0) continue;            // rollover-safe compare
        if (!enqueue(s.sig, s.arg, 0)) continue;             // queue full: keep it and retry next update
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
#if SS_ENABLE_CHAINS
bool SignalSlot::addChain(SignalRef trigger, const SignalId* sigs, const uint16_t* delaysMs, uint8_t count) {
    if (trigger >= SS_MAX_SIGNALS || !sigs || count == 0 || count > SS_MAX_CHAIN_LEN) { diag(SS_DIAG_BAD_SIGNAL, trigger, 0); return false; }
    for (uint8_t i = 0; i < count; i++) if (sigs[i] >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, sigs[i], 0); return false; }
    if (chainCount >= SS_MAX_CHAINS) { diag(SS_DIAG_POOL_FULL, trigger, 0); return false; }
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

void SignalSlot::triggerChains(SignalId id, uint8_t depth) {
    for (uint8_t i = 0; i < chainCount; i++) {
        if (chains[i].trigger != id) continue;
        for (uint8_t j = 0; j < chains[i].count; j++) {
            if (chains[i].delays[j] == 0) {
                // Queued (not recursive) and depth-tagged, so A->B->A cycles are cut off
                if (!enqueue(chains[i].sigs[j], Arg(), (uint8_t)(depth + 1))) diag(SS_DIAG_QUEUE_FULL, chains[i].sigs[j], 0);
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
#if SS_ENABLE_RECORDING
void SignalSlot::startRecording() {
    playing = false;
    recording = true;
    recCount = 0;
    recStart = SS_MILLIS();
}
void SignalSlot::stopRecording() { recording = false; }
void SignalSlot::clearRecording() { recording = false; playing = false; recCount = 0; }

void SignalSlot::recordEvent(SignalId id, const Arg& arg, uint32_t now) {
    if (!recording || playing || recCount >= SS_MAX_RECORDING) return;
    rec[recCount].sig = id;
    rec[recCount].arg = arg;                 // payload is copied by value: nothing can dangle
    rec[recCount].t = now - recStart;
    recCount++;
}

bool SignalSlot::startPlaybackScaled(uint16_t speedX256) {
    if (recCount == 0 || speedX256 == 0) return false;
    recording = false;
    playing = true;
    playIdx = 0;
    playSpeedX256 = speedX256;
    playStart = SS_MILLIS();
    return true;
}

// When a recorded time comes up in playback: recordedMs * 256 / speed, split so
// that every step stays within 32 bits and no floating point is needed.
uint32_t SignalSlot::playbackTime(uint32_t recordedMs) const {
    uint32_t s = playSpeedX256;
    return (recordedMs / s) * 256u + ((recordedMs % s) * 256u) / s;
}
void SignalSlot::stopPlayback() { playing = false; }

void SignalSlot::servicePlayback(uint32_t now) {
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
// Inputs: watched pins and buttons, read in update()
// ---------------------------------------------------------------
#if SS_ENABLE_INPUTS
static inline bool ssValidOrNone(SignalId s) { return s < SS_MAX_SIGNALS || s == SS_NONE; }

bool SignalSlot::addInput(uint8_t pin, uint8_t flags, SignalId a, SignalId b, SignalId c) {
    if (inputCount >= SS_MAX_INPUTS) { diag(SS_DIAG_POOL_FULL, a, 0); return false; }
    if (!timingSet) { debounceMs = 30; longPressMs = 800; doubleClickMs = 300; timingSet = true; }
    Input& in = inputs[inputCount++];
    inputPoll = &SignalSlot::pollInputs;
    bool high = digitalRead(pin) == HIGH;          // start from the current level: no event for it
    in.rawSince = SS_MILLIS();
    in.t = 0;
    in.pin = pin;
    in.flags = (uint8_t)(flags | (high ? (IN_RAW | IN_STABLE) : 0));
    in.a = a; in.b = b; in.c = c;
    return true;
}

bool SignalSlot::watchPin(uint8_t pin, SignalRef sig) {
    if (sig >= SS_MAX_SIGNALS) { diag(SS_DIAG_BAD_SIGNAL, sig, 0); return false; }
    return addInput(pin, 0, sig, SS_NONE, SS_NONE);
}

bool SignalSlot::addButton(uint8_t pin, SignalRef onClick, SignalRef onLongPress, SignalRef onDoubleClick) {
    if (!ssValidOrNone(onClick) || !ssValidOrNone(onLongPress) || !ssValidOrNone(onDoubleClick)) {
        diag(SS_DIAG_BAD_SIGNAL, onClick, 0);
        return false;
    }
    if (inputCount >= SS_MAX_INPUTS) { diag(SS_DIAG_POOL_FULL, onClick, 0); return false; }
    pinMode(pin, INPUT_PULLUP);
    return addInput(pin, IN_BUTTON, onClick, onLongPress, onDoubleClick);
}

void SignalSlot::setButtonTiming(uint16_t debounce, uint16_t longPress, uint16_t doubleClick) {
    debounceMs = debounce; longPressMs = longPress; doubleClickMs = doubleClick;
    timingSet = true;
}

void SignalSlot::emitInput(SignalId sig, uint8_t pin) {
    if (sig == SS_NONE) return;
    if (!enqueue(sig, Arg::Uint(pin), 0)) diag(SS_DIAG_QUEUE_FULL, sig, 0);
}

void SignalSlot::serviceInputs(uint32_t now) {
    for (uint8_t i = 0; i < inputCount; i++) {
        Input& in = inputs[i];
        bool high = digitalRead(in.pin) == HIGH;

        // Debounce: a new level must hold for debounceMs before it counts.
        if (high != ((in.flags & IN_RAW) != 0)) { in.flags ^= IN_RAW; in.rawSince = now; }
        bool changed = high != ((in.flags & IN_STABLE) != 0) && (uint32_t)(now - in.rawSince) >= debounceMs;
        if (changed) in.flags ^= IN_STABLE;

        if (!(in.flags & IN_BUTTON)) {                      // watchPin: report the new level
            if (changed && !enqueue(in.a, Arg::Int(high ? HIGH : LOW), 0)) diag(SS_DIAG_QUEUE_FULL, in.a, 0);
            continue;
        }

        bool pressed = !(in.flags & IN_STABLE);            // button to GND: LOW is pressed
        if (changed && pressed) {
            if (in.flags & IN_WAIT_DOUBLE) {
                in.flags &= (uint8_t)~IN_WAIT_DOUBLE;
                if ((uint32_t)(now - in.t) <= doubleClickMs) {
                    emitInput(in.c, in.pin);                // second press in time: a double click
                    in.flags |= IN_SUPPRESS;                // its release is not a click
                } else {
                    emitInput(in.a, in.pin);                // too late: the first was a single click
                }
            }
            in.flags &= (uint8_t)~IN_LONG_SENT;
            in.t = now;                                     // press start, for the long press
        } else if (changed) {                               // released
            if (in.flags & (IN_LONG_SENT | IN_SUPPRESS)) {
                in.flags &= (uint8_t)~(IN_LONG_SENT | IN_SUPPRESS);
            } else if (in.c != SS_NONE) {
                in.flags |= IN_WAIT_DOUBLE;                 // maybe the first of a double click
                in.t = now;
            } else {
                emitInput(in.a, in.pin);                    // a click
            }
        }

        if (pressed && in.b != SS_NONE && !(in.flags & (IN_LONG_SENT | IN_SUPPRESS)) &&
            (uint32_t)(now - in.t) >= longPressMs) {
            in.flags |= IN_LONG_SENT;
            emitInput(in.b, in.pin);                        // still held: a long press
        }
        if (!pressed && (in.flags & IN_WAIT_DOUBLE) && (uint32_t)(now - in.t) > doubleClickMs) {
            in.flags &= (uint8_t)~IN_WAIT_DOUBLE;
            emitInput(in.a, in.pin);                        // no second press came: a single click
        }
    }
}
#endif

// ---------------------------------------------------------------
// Watchdogs
// ---------------------------------------------------------------
#if SS_ENABLE_WATCHDOGS
bool SignalSlot::addWatchdog(SignalRef trigger, SignalRef expected, uint32_t timeoutMs, SignalRef fault) {
    if (trigger >= SS_MAX_SIGNALS || expected >= SS_MAX_SIGNALS || fault >= SS_MAX_SIGNALS) {
        diag(SS_DIAG_BAD_SIGNAL, trigger, 0);
        return false;
    }
    if (timeoutMs == 0 || timeoutMs > 0x7FFFFFFFUL) return false;     // wrap-safe compare limit
    if (dogCount >= SS_MAX_WATCHDOGS) { diag(SS_DIAG_POOL_FULL, trigger, 0); return false; }
    Watchdog& w = dogs[dogCount++];
    w.deadline = 0;
    w.timeout  = timeoutMs;
    w.trigger  = trigger;
    w.expected = expected;
    w.fault    = fault;
    w.armed    = 0;
    return true;
}

void SignalSlot::armWatchdog(SignalRef expected) {
    uint32_t now = SS_MILLIS();
    for (uint8_t i = 0; i < dogCount; i++) {
        if (dogs[i].expected == expected) { dogs[i].armed = 1; dogs[i].deadline = now + dogs[i].timeout; }
    }
}

void SignalSlot::disarmWatchdog(SignalRef expected) {
    for (uint8_t i = 0; i < dogCount; i++) if (dogs[i].expected == expected) dogs[i].armed = 0;
}

bool SignalSlot::isWatchdogArmed(SignalRef expected) const {
    for (uint8_t i = 0; i < dogCount; i++) if (dogs[i].expected == expected && dogs[i].armed) return true;
    return false;
}

// Called after `id` fired. Stop first, then start: with trigger == expected
// (a heartbeat) every fire restarts the wait.
void SignalSlot::onFiredWatchdogs(SignalId id, uint32_t now) {
    for (uint8_t i = 0; i < dogCount; i++) {
        Watchdog& w = dogs[i];
        if (w.expected == id) w.armed = 0;                           // what it waited for happened
        if (w.trigger == id) { w.armed = 1; w.deadline = now + w.timeout; }
    }
}

void SignalSlot::serviceWatchdogs(uint32_t now) {
    for (uint8_t i = 0; i < dogCount; i++) {
        Watchdog& w = dogs[i];
        if (!w.armed || (int32_t)(now - w.deadline) < 0) continue;  // rollover-safe compare
        // Queue full: stay armed and try again next update, so a fault is never lost.
        if (!enqueue(w.fault, Arg::Uint(w.expected), 0)) continue;
        w.armed = 0;
        diag(SS_DIAG_WATCHDOG, w.expected, 0);
    }
}
#endif

// ---------------------------------------------------------------
// Performance stats
// ---------------------------------------------------------------
#if SS_ENABLE_PERFORMANCE
bool SignalSlot::getStats(SignalRef id, uint16_t& fireCount, uint32_t& avgMicros) const {
    if (id >= SS_MAX_SIGNALS) return false;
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
uint32_t SignalSlot::getFreeRAM() {
    int v;
    return (uint16_t)((int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval));
}
#elif defined(ESP32) || defined(ESP8266)
uint32_t SignalSlot::getFreeRAM() { return ESP.getFreeHeap(); }
#else
uint32_t SignalSlot::getFreeRAM() { return 0; }
#endif

void SignalSlot::printName(Print& out, SignalId id) {
    if (flashNameFn) {
        const __FlashStringHelper* fn = flashNameFn(id);
        if (fn) { out.print(fn); return; }
    }
    const char* n = nameFn ? nameFn(id) : nullptr;
    if (n) out.print(n);
    else { out.print('#'); out.print((int)id); }
}

void SignalSlot::printSystemState(Print& out) {
    out.println(F("=== SignalSlot ==="));
    out.print(F("slots: ")); out.print((int)slotCount); out.print('/'); out.print((int)SS_MAX_SLOTS);
    out.print(F("  peak ")); out.println((int)slotPeak);
    out.print(F("queue: ")); out.print((int)qCount); out.print('/'); out.print((int)SS_QUEUE_SIZE);
    out.print(F("  peak ")); out.print((int)qPeak);
    out.print(F("  dropped: ")); out.println((unsigned)droppedEvents());

    for (uint8_t id = 0; id < SS_MAX_SIGNALS; id++) {
        uint8_t c = 0;
        for (uint8_t i = 0; i < slotCount; i++) if (slots[i].sig == id) c++;
        if (!c) continue;
        out.print(F("  ")); printName(out, id);
        out.print(F(": ")); out.print((int)c); out.print(F(" slot(s)"));
        out.println(isMuted(id) ? F("  muted") : F(""));
    }
#if SS_ENABLE_SCHEDULING
    out.print(F("scheduled: ")); out.print((int)activeScheduled()); out.print('/'); out.print((int)SS_MAX_SCHEDULED);
    out.print(F("  peak ")); out.println((int)schedPeak);
#endif
#if SS_ENABLE_DEPENDENCIES
    out.print(F("dependencies: ")); out.println((int)depCount);
#endif
#if SS_ENABLE_DEBOUNCING
    out.print(F("debounce rules: ")); out.println((int)debCount);
#endif
#if SS_ENABLE_CHAINS
    out.print(F("chains: ")); out.println((int)chainCount);
#endif
#if SS_ENABLE_INPUTS
    out.print(F("inputs: ")); out.print((int)inputCount); out.print('/'); out.println((int)SS_MAX_INPUTS);
#endif
#if SS_ENABLE_WATCHDOGS
    { uint8_t armed = 0; for (uint8_t i = 0; i < dogCount; i++) if (dogs[i].armed) armed++;
      out.print(F("watchdogs: ")); out.print((int)dogCount); out.print('/'); out.print((int)SS_MAX_WATCHDOGS);
      out.print(F("  armed ")); out.println((int)armed); }
#endif
#if SS_ENABLE_RECORDING
    out.print(F("recording: ")); out.print(recording ? F("on") : F("off"));
    out.print(F(" (")); out.print((int)recCount); out.println(F(" events)"));
#endif
    uint32_t ram = getFreeRAM();
    if (ram) { out.print(F("free RAM: ")); out.println(ram); }
}
