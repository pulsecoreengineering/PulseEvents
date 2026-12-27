// Host-side tests for PulseEvents.  Build + run:  make -C test
#include <Arduino.h>
#include <string>
#include <vector>
#include "PulseEvents.h"

uint32_t g_millis = 0;
uint32_t g_micros_step = 0;
uint8_t g_pinLevel[64];
uint8_t g_pinMode[64];
uint16_t g_analogLevel[64];
MockSerial Serial;

int g_fail = 0, g_checks = 0;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
// The suite runs under every preset and feature switch (see matrix.sh); parts that
// need a feature that is compiled out are skipped and say so.
#define SKIPPED(what) printf("  skipped: %s is off\n", what)

enum { SIG_A, SIG_B, SIG_C, SIG_D, SIG_E, SIG_COUNT };

// ---------- helpers ----------
static std::string trace;
static int cntA, cntB, cntC;
static int32_t lastArg;
static std::vector<uint8_t> diagCodes;

static void resetGlobals() {
    trace.clear(); cntA = cntB = cntC = 0; lastArg = -999; diagCodes.clear();
    g_millis = 0; g_micros_step = 0;
}
__attribute__((unused))                              // only the timed features use it
static void advance(PulseEvents& events, uint32_t ms, uint32_t step = 1) {
    for (uint32_t i = 0; i < ms; i += step) { g_millis += step; events.update(); }
}
static void onDiag(uint8_t code, SignalId, uint8_t) { diagCodes.push_back(code); }
static bool sawDiag(uint8_t code) { for (size_t i = 0; i < diagCodes.size(); i++) if (diagCodes[i] == code) return true; return false; }

static void slotA()          { cntA++; }
static void slotB()          { cntB++; }
static void slotC()          { cntC++; }
static void slotAArg(Arg a)  { cntA++; lastArg = a.i; }
static void lo()             { trace += "lo,"; }
static void mid()            { trace += "mid,"; }
static void hi()             { trace += "hi,"; }

// ---------- tests ----------
static void test_basic_priority_and_queue() {
    printf("basic: priority order, queued emit\n");
    resetGlobals(); PulseEvents events;
    events.connect(SIG_A, lo, 1);
    events.connect(SIG_A, hi, 9);
    events.connect(SIG_A, mid, 5);
    events.connect(SIG_A, mid, 5);                       // equal priority keeps connect order
    events.emit(SIG_A);
    CHECK(trace.empty());                            // emit() only queues
    CHECK(events.queuedEvents() == 1);
    events.update();
#if PE_ENABLE_PRIORITIES
    CHECK(trace == "hi,mid,mid,lo,");
#else
    CHECK(trace == "lo,hi,mid,mid,");                // no priorities: connect order
#endif
    CHECK(events.queuedEvents() == 0);
}

struct Counter { int total; void onTick(Arg a) { total += a.i; } };
static void ctxSlot(void* c, Arg a) { *static_cast<int*>(c) += a.i; }
static std::vector<int> wildSeen;
static void wildSlot(void*, SignalId id, Arg) { wildSeen.push_back(id); }
static const char* lastStr;
static void strSlot(const char* s) { lastStr = s; }

static void test_payload_ctx_method_wildcard() {
    printf("payload, ctx pointer, member function, wildcard\n");
    resetGlobals(); PulseEvents events; wildSeen.clear();
    int acc = 0; Counter c = {0};
    events.connect(SIG_A, slotAArg);
    events.connectCtx(SIG_B, ctxSlot, &acc);
    events.connectMethod<Counter, &Counter::onTick>(SIG_C, &c);
    events.connectAll(wildSlot);
    events.emit(SIG_A, Arg::Int(-42));
    events.emit(SIG_B, Arg::Int(7));
    events.emit(SIG_C, Arg::Int(3));
    events.emit(SIG_C, Arg::Int(4));
    events.update();
    CHECK(lastArg == -42);
    CHECK(acc == 7);
    CHECK(c.total == 7);
    CHECK(wildSeen.size() == 4);                     // wildcard is told WHICH signal fired
    CHECK(wildSeen[0] == SIG_A && wildSeen[1] == SIG_B && wildSeen[3] == SIG_C);
    Arg f = Arg::Float(2.5f); CHECK(f.f == 2.5f);

    PulseEvents s2; lastStr = nullptr;               // string payload slot
    s2.connectString(SIG_A, strSlot);
    s2.emit(SIG_A, Arg::Str("hi")); s2.update();
    CHECK(lastStr != nullptr && strcmp(lastStr, "hi") == 0);
}

static void test_invalid_ids_and_pool_limits() {
    printf("invalid ids, pool limits\n");
    resetGlobals(); PulseEvents events; events.setDiagnosticsCallback(onDiag);
    CHECK(!events.emit(PE_MAX_SIGNALS));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    CHECK(!events.connect(250, slotA));
    int ok = 0;
    for (int i = 0; i < PE_MAX_SLOTS + 5; i++) if (events.connect(SIG_A, slotA)) ok++;
    CHECK(ok == PE_MAX_SLOTS);
    CHECK(sawDiag(PE_DIAG_POOL_FULL));
}

static void test_scheduler_reuse_and_handles() {
    printf("scheduler: slot reuse, stale handles\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
    int scheduled = 0;
    for (int i = 0; i < 100; i++) {                  // 6x more one-shots than the table size
        SchedHandle h = events.schedule(SIG_A, 10);
        if (h != PE_INVALID_HANDLE) scheduled++;
        advance(events, 10);
    }
    CHECK(scheduled == 100);
    CHECK(cntA == 100);

    SchedHandle h1 = events.schedule(SIG_B, 5);
    advance(events, 5);                                  // fires, frees the entry
    SchedHandle h2 = events.schedule(SIG_B, 500);        // reuses the same entry
    CHECK(!events.cancel(h1));                           // stale handle must NOT cancel h2's entry
    CHECK(events.cancel(h2));
    CHECK(!events.cancel(h2));

    resetGlobals(); PulseEvents s2; s2.connect(SIG_A, slotA);
    s2.schedule(SIG_A, 100, Arg(), true, 100);
    advance(s2, 350);
    CHECK(cntA == 3);                                // repeating, drift-free
    CHECK(s2.cancelAll(SIG_A) == 1);
    advance(s2, 500);
    CHECK(cntA == 3);
#else
    SKIPPED("scheduling");
#endif
}

static void test_handle_reuse() {
    printf("schedule handles stay unique across many reuses of one entry\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
    SchedHandle first = events.schedule(SIG_A, 1);
    advance(events, 1);                                  // it fires and its entry is free again
    bool clash = false;
    for (int i = 0; i < 300; i++) {                  // an 8-bit generation repeats after 256
        SchedHandle h = events.schedule(SIG_A, 1);
        if (h == first || h == PE_INVALID_HANDLE) clash = true;
        advance(events, 1);
    }
    CHECK(!clash);
    SchedHandle live = events.schedule(SIG_A, 1000);
    CHECK(!events.cancel(first));                        // the old handle must not stop the live one
    CHECK(events.cancel(live));
    CHECK(cntA == 301);
#else
    SKIPPED("scheduling");
#endif
}

static void test_scheduler_full() {
    printf("scheduler: a full table is reported\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events; events.setDiagnosticsCallback(onDiag);
    for (int i = 0; i < PE_MAX_SCHEDULED; i++) CHECK(events.schedule(SIG_A, 1000) != PE_INVALID_HANDLE);
    CHECK(events.schedule(SIG_A, 1000) == PE_INVALID_HANDLE);
    CHECK(sawDiag(PE_DIAG_SCHED_FULL));
#else
    SKIPPED("scheduling");
#endif
}

static void test_millis_rollover() {
    printf("millis() rollover (49-day wrap)\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
    g_millis = 0xFFFFFF00u;                          // 256 ms before the wrap
    events.schedule(SIG_A, 0x200);                       // due = 0x100 after wrap
    uint32_t start = g_millis;
    int guard = 0;
    while (cntA == 0 && guard++ < 2000) { g_millis += 1; events.update(); }
    CHECK(cntA == 1);
    CHECK((uint32_t)(g_millis - start) == 0x200);    // fired exactly on time, not instantly / never

    // repeating across the wrap
    resetGlobals(); PulseEvents s2; s2.connect(SIG_A, slotA);
    g_millis = 0xFFFFFF80u;
    s2.schedule(SIG_A, 50, Arg(), true, 50);
    advance(s2, 400);
    CHECK(cntA == 8);
#else
    SKIPPED("scheduling");
#endif

#if PE_ENABLE_CONSTRAINTS
    // throttle across the wrap
    resetGlobals(); PulseEvents s3; s3.connect(SIG_A, slotA); s3.setThrottle(SIG_A, 100);
    g_millis = 0xFFFFFFC0u;
    s3.emit(SIG_A); s3.update();
    CHECK(cntA == 1);
    g_millis += 50; s3.emit(SIG_A); s3.update();     // 50 ms later, across the wrap
    CHECK(cntA == 1);
    g_millis += 60; s3.emit(SIG_A); s3.update();
    CHECK(cntA == 2);
#else
    SKIPPED("throttle");
#endif
}

static void test_long_intervals() {
    printf("repeat intervals and dependency timeouts longer than 65 s\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
    events.schedule(SIG_A, 1000, Arg(), true, 300000UL);     // 1 s, then every 5 minutes
    advance(events, 301000, 1000);
    CHECK(cntA == 2);                                // at 1 s and 301 s
    advance(events, 300000, 1000);
    CHECK(cntA == 3);
#else
    SKIPPED("scheduling");
#endif

#if PE_ENABLE_DEPENDENCIES
    resetGlobals(); PulseEvents s2; s2.connect(SIG_A, slotA); s2.connect(SIG_B, slotB);
    s2.addEventDependency(SIG_B, SIG_A, 120000UL);   // 2 minute window
    s2.emit(SIG_A); s2.update();
    g_millis = 100000; s2.emit(SIG_B); s2.update();
    CHECK(cntB == 1);                                // still inside the 2 minute window
    g_millis = 121000; s2.emit(SIG_B); s2.update();
    CHECK(cntB == 1);                                // expired on time
#else
    SKIPPED("dependencies");
#endif
}

static void test_throttle_boot_and_debounce() {
    printf("throttle (first emit passes at boot) + true trailing debounce\n");
#if PE_ENABLE_CONSTRAINTS
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
    events.setThrottle(SIG_A, 1000);
    g_millis = 0;
    events.emit(SIG_A); events.update();
    CHECK(cntA == 1);                                // first emit after boot passes the throttle
    g_millis = 500; events.emit(SIG_A); events.update();
    CHECK(cntA == 1);
    CHECK(events.getBlockedCount(SIG_A) == 1);
    g_millis = 1000; events.emit(SIG_A); events.update();
    CHECK(cntA == 2);
#else
    SKIPPED("throttle");
#endif

#if PE_ENABLE_DEBOUNCING
    resetGlobals(); PulseEvents d; d.connect(SIG_A, slotAArg);
    d.setDebounce(SIG_A, 100);
    g_millis = 0;  d.emit(SIG_A, Arg::Int(1)); d.update();
    g_millis = 30; d.emit(SIG_A, Arg::Int(2)); d.update();
    g_millis = 60; d.emit(SIG_A, Arg::Int(3)); d.update();
    CHECK(cntA == 0);                                // nothing while the burst is going
    g_millis = 159; d.update(); CHECK(cntA == 0);
    g_millis = 160; d.update();
    CHECK(cntA == 1);                                // exactly one, 100 ms after the LAST event
    CHECK(lastArg == 3);                             // carrying the last payload
#if PE_ENABLE_CONSTRAINTS
    CHECK(d.getBlockedCount(SIG_A) == 2);            // two events were coalesced
#endif
    g_millis = 400; d.update(); CHECK(cntA == 1);
#else
    SKIPPED("debounce");
#endif
}

static bool g_condOK = false;
__attribute__((unused)) static bool condFn() { return g_condOK; }

static void test_condition_and_state_dependency() {
    printf("condition gate + state dependency\n");
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA); events.connect(SIG_B, slotB);
#if PE_ENABLE_CONSTRAINTS
    events.setCondition(SIG_A, condFn);
#endif
#if PE_ENABLE_DEPENDENCIES
    events.addStateDependency(SIG_B, condFn);
#endif
    const int gatedA = PE_ENABLE_CONSTRAINTS, gatedB = PE_ENABLE_DEPENDENCIES;   // off: events pass
    g_condOK = false;
    events.emit(SIG_A); events.emit(SIG_B); events.update();
    CHECK(cntA == 1 - gatedA && cntB == 1 - gatedB);
    g_condOK = true;
    events.emit(SIG_A); events.emit(SIG_B); events.update();
    CHECK(cntA == 2 - gatedA && cntB == 2 - gatedB);
}

static void test_dependencies() {
    printf("dependencies: consume, timeout, blocked-doesn't-count, manual satisfy\n");
#if PE_ENABLE_DEPENDENCIES
    // consume
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA); events.connect(SIG_B, slotB);
    CHECK(events.addEventDependency(SIG_B, SIG_A, 0, true));
    events.emit(SIG_B); events.update(); CHECK(cntB == 0);   // prerequisite missing
    events.emit(SIG_A); events.update(); CHECK(cntA == 1);
    events.emit(SIG_B); events.update(); CHECK(cntB == 1);   // allowed once...
    events.emit(SIG_B); events.update(); CHECK(cntB == 1);   // ...then used up
    events.emit(SIG_A); events.update();
    events.emit(SIG_B); events.update(); CHECK(cntB == 2);

    // non-consuming (default) stays unlocked
    resetGlobals(); PulseEvents s2; s2.connect(SIG_A, slotA); s2.connect(SIG_B, slotB);
    s2.addEventDependency(SIG_B, SIG_A);
    s2.emit(SIG_A); s2.update();
    for (int i = 0; i < 3; i++) { s2.emit(SIG_B); s2.update(); }
    CHECK(cntB == 3);
    s2.unsatisfyDependency(SIG_A);
    s2.emit(SIG_B); s2.update(); CHECK(cntB == 3);
    s2.satisfyDependency(SIG_A);
    s2.emit(SIG_B); s2.update(); CHECK(cntB == 4);

    // timeout
    resetGlobals(); PulseEvents s3; s3.connect(SIG_A, slotA); s3.connect(SIG_B, slotB);
    s3.addEventDependency(SIG_B, SIG_A, 100);
    g_millis = 10; s3.emit(SIG_A); s3.update();
    g_millis = 60; s3.emit(SIG_B); s3.update(); CHECK(cntB == 1);
    g_millis = 200; s3.emit(SIG_B); s3.update(); CHECK(cntB == 1);   // expired

#if PE_ENABLE_CONSTRAINTS
    // an emission blocked by a rule never counts as the prerequisite happening
    resetGlobals(); PulseEvents s4; s4.connect(SIG_A, slotA); s4.connect(SIG_B, slotB);
    s4.setThrottle(SIG_A, 1000);
    s4.addEventDependency(SIG_B, SIG_A, 100);
    g_millis = 0;   s4.emit(SIG_A); s4.update();                    // fires, t=0
    g_millis = 90;  s4.emit(SIG_A); s4.update();                    // throttled: must not refresh the prerequisite
    CHECK(cntA == 1);
    g_millis = 120; s4.emit(SIG_B); s4.update();
    CHECK(cntB == 0);
#endif

    // hybrid
    resetGlobals(); PulseEvents s5; s5.connect(SIG_A, slotA); s5.connect(SIG_B, slotB);
    s5.addHybridDependency(SIG_B, SIG_A, condFn);
    g_condOK = true;  s5.emit(SIG_B); s5.update(); CHECK(cntB == 0);  // cond ok, prereq missing
    s5.emit(SIG_A); s5.update();
    g_condOK = false; s5.emit(SIG_B); s5.update(); CHECK(cntB == 0);  // prereq ok, cond false
    g_condOK = true;  s5.emit(SIG_B); s5.update(); CHECK(cntB == 1);
#else
    SKIPPED("dependencies");
#endif
}

static void test_blocked_events_dont_trigger_chains() {
    printf("blocked events do not trigger chains / prerequisites\n");
#if PE_ENABLE_CHAINS && PE_ENABLE_CONSTRAINTS
    resetGlobals(); PulseEvents events; events.connect(SIG_B, slotB);
    events.setThrottle(SIG_A, 1000);
    SignalId follow[1] = { SIG_B };
    events.addChain(SIG_A, follow, nullptr, 1);
    g_millis = 0;  events.emit(SIG_A); events.update(); CHECK(cntB == 1);
    g_millis = 10; events.emit(SIG_A); events.update(); CHECK(cntB == 1);   // throttled A -> chain must not run
#else
    SKIPPED("chains or throttle");
#endif
}

static void test_chain_cycles_and_recursion() {
    printf("cycles: chain A->B->A and self-emitting slot are cut off (no stack overflow)\n");
#if PE_ENABLE_CHAINS
    resetGlobals(); PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_A, slotA); events.connect(SIG_B, slotB);
    SignalId toB[1] = { SIG_B }, toA[1] = { SIG_A };
    events.addChain(SIG_A, toB, nullptr, 1);
    events.addChain(SIG_B, toA, nullptr, 1);
    events.emit(SIG_A);
    for (int i = 0; i < 50; i++) events.update();        // would spin forever without the depth guard
    CHECK(cntA + cntB <= 2 * (PE_MAX_CHAIN_DEPTH + 1));
    CHECK(cntA >= 1 && cntB >= 1);
    CHECK(sawDiag(PE_DIAG_CHAIN_DEPTH));
    CHECK(events.queuedEvents() == 0);                   // it terminated
#else
    SKIPPED("chains");
#endif

    // synchronous recursion
    resetGlobals(); PulseEvents s2; s2.setDiagnosticsCallback(onDiag);
    static PulseEvents* pS2; pS2 = &s2;
    struct R { static void self() { cntA++; pS2->emitNow(SIG_A); } };
    s2.connect(SIG_A, R::self);
    s2.emitNow(SIG_A);
    CHECK(cntA == PE_MAX_NESTING + 1);               // the stack guard, not the hop limit
    CHECK(sawDiag(PE_DIAG_CHAIN_DEPTH));
}

static PulseEvents* gSeq;
#if PE_MAX_SIGNALS >= 12
static int seqSteps;
static void seqStep(void* next, Arg) { seqSteps++; if ((intptr_t)next < 12) gSeq->emit((SignalId)(intptr_t)next); }
#endif
static void selfEmit() { cntA++; gSeq->emit(SIG_A); }
static int selfCount;
static void countedSelfEmit() { if (++selfCount < 12) gSeq->emit(SIG_A); }

static void test_long_sequences() {
    printf("long emit sequences run to the end, queued cycles are still cut off\n");
#if PE_MAX_SIGNALS >= 12
    resetGlobals(); PulseEvents events; gSeq = &events; seqSteps = 0; events.setDiagnosticsCallback(onDiag);
    for (intptr_t i = 0; i < 12; i++) events.connectCtx((SignalId)i, seqStep, (void*)(i + 1));
    events.emit(0);
    for (int i = 0; i < 5; i++) events.update();
    CHECK(seqSteps == 12);                           // the nesting limit (8) must not apply to queued hops
    CHECK(!sawDiag(PE_DIAG_CHAIN_DEPTH));
#endif

    resetGlobals(); PulseEvents s1; gSeq = &s1; selfCount = 0; s1.setDiagnosticsCallback(onDiag);
    s1.connect(SIG_A, countedSelfEmit);              // same hop count with one signal
    s1.emit(SIG_A);
    for (int i = 0; i < 5; i++) s1.update();
    CHECK(selfCount == 12);
    CHECK(!sawDiag(PE_DIAG_CHAIN_DEPTH));

    resetGlobals(); PulseEvents s2; gSeq = &s2; s2.setDiagnosticsCallback(onDiag);
    s2.connect(SIG_A, selfEmit);
    s2.emit(SIG_A);
    for (int i = 0; i < 50; i++) s2.update();
    CHECK(cntA == PE_MAX_CHAIN_DEPTH + 1);
    CHECK(sawDiag(PE_DIAG_CHAIN_DEPTH));
    CHECK(s2.queuedEvents() == 0);
}

static void test_delayed_chain() {
    printf("chain with delays\n");
#if PE_ENABLE_CHAINS
    resetGlobals(); PulseEvents events;
    events.connect(SIG_B, slotB); events.connect(SIG_C, slotC);
    SignalId seq[2] = { SIG_B, SIG_C }; uint16_t d[2] = { 0, 100 };
    events.addChain(SIG_A, seq, d, 2);
    events.emit(SIG_A); events.update();
    CHECK(cntB == 1 && cntC == 0);                   // B was queued behind A and drained in the same update (no recursion)
    advance(events, 99); CHECK(cntC == 0);
    advance(events, 2);  CHECK(cntC == 1);
#else
    SKIPPED("chains");
#endif
}

static void test_isr_queue() {
    printf("ISR path: ordering, overflow accounting, update budget\n");
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotAArg);
    for (int i = 0; i < PE_QUEUE_SIZE; i++) CHECK(events.emitFromISR(SIG_A, Arg::Int(i)));
    CHECK(!events.emitFromISR(SIG_A, Arg::Int(99)));     // full
    CHECK(events.droppedEvents() == 1);
    CHECK(events.queuedEvents() == PE_QUEUE_SIZE);
    events.update();                                     // budget limits one update's work
    const int firstBatch = PE_QUEUE_SIZE < PE_MAX_EVENTS_PER_UPDATE ? PE_QUEUE_SIZE : PE_MAX_EVENTS_PER_UPDATE;
    CHECK(cntA == firstBatch);
    CHECK(lastArg == firstBatch - 1);                // FIFO order preserved
    while (events.queuedEvents()) events.update();
    CHECK(cntA == PE_QUEUE_SIZE);
    CHECK(!events.emitFromISR(200));                     // bad id from ISR: rejected, no callback
}

static PulseEvents* gSS;
static void selfDisconnect() { trace += "self,"; gSS->disconnect(SIG_A, selfDisconnect); }
static void addDuringDispatch() { trace += "adder,"; gSS->connect(SIG_A, hi, 9); }
static void disconnectLo() { trace += "first,"; gSS->disconnect(SIG_A, lo); }

static void test_modify_slots_during_dispatch() {
    printf("connect/disconnect from inside a slot is safe\n");
    resetGlobals(); PulseEvents events; gSS = &events;
    events.connect(SIG_A, selfDisconnect, 9);
    events.connect(SIG_A, lo, 1);
    events.emit(SIG_A); events.update();
    CHECK(trace == "self,lo,");                       // later slot still runs, none skipped
    trace.clear();
    events.emit(SIG_A); events.update();
    CHECK(trace == "lo,");

    resetGlobals(); PulseEvents s2; gSS = &s2;
    s2.connect(SIG_A, addDuringDispatch, 5);
    s2.emit(SIG_A); s2.update();
    CHECK(trace == "adder,");                        // new slot waits for the next event
    trace.clear();
    s2.disconnect(SIG_A, addDuringDispatch);         // stop adding more
    s2.emit(SIG_A); s2.update();
    CHECK(trace == "hi,");                           // and it was inserted in priority order

    resetGlobals(); PulseEvents s3; gSS = &s3;
    s3.connect(SIG_A, disconnectLo, 9);
    s3.connect(SIG_A, lo, 1);
    s3.emit(SIG_A); s3.update();
    CHECK(trace == "first,");                        // a slot removed by an earlier slot does not run
}

static PulseEvents* gReset;
static void resetFromSlot() { trace += "reset,"; gReset->reset(); }
static void afterReset()    { trace += "after,"; }

static void test_reset_inside_slot() {
    printf("reset() from inside a slot waits for the event to finish\n");
    resetGlobals(); PulseEvents events; gReset = &events;
    events.connect(SIG_A, resetFromSlot, 9);
    events.connect(SIG_A, afterReset, 1);
    events.connect(SIG_B, slotB);
    events.emit(SIG_A); events.emit(SIG_B);
    events.update();
    CHECK(trace == "reset,after,");                  // the rest of the event still ran
    CHECK(cntB == 0);                                // queued B was cleared with everything else
    CHECK(events.queuedEvents() == 0);
    events.connect(SIG_C, slotC);
    events.emit(SIG_C); events.update();
    CHECK(cntC == 1);                                // the bus still dispatches
    events.emit(SIG_A); events.update();
    CHECK(trace == "reset,after,");                  // connections made before the reset are gone
}

static void test_disconnect_variants() {
    printf("disconnect variants\n");
    resetGlobals(); PulseEvents events;
    int tag = 0;
    events.connect(SIG_A, slotA); events.connect(SIG_A, slotAArg); events.connectCtx(SIG_A, ctxSlot, &tag); events.connect(SIG_B, slotB);
    CHECK(events.disconnect(SIG_A, slotA));
    CHECK(!events.disconnect(SIG_A, slotA));
    CHECK(events.disconnectCtx(SIG_A, ctxSlot, &tag));
    events.emit(SIG_A, Arg::Int(1)); events.update();
    CHECK(cntA == 1);                                // only the Arg slot remains
    CHECK(events.disconnect(SIG_A));
    CHECK(!events.disconnect(SIG_A));
    events.emit(SIG_A); events.emit(SIG_B); events.update();
    CHECK(cntA == 1 && cntB == 1);
}

static void test_recording_playback() {
    printf("recording + NON-BLOCKING playback, payload copied by value\n");
#if PE_ENABLE_RECORDING
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotAArg);
    g_millis = 1000;
    events.startRecording();
    CHECK(events.isRecording());
    { int32_t temp = 11; events.emit(SIG_A, Arg::Int(temp)); temp = 0; }      // source variable goes away
    events.update();
    g_millis = 1100; events.emit(SIG_A, Arg::Int(22)); events.update();
    g_millis = 1250; events.emit(SIG_A, Arg::Int(33)); events.update();
    events.stopRecording();
    CHECK(events.getRecordingCount() == 3);
    CHECK(cntA == 3);

    cntA = 0; lastArg = -999;
    g_millis = 5000;
    CHECK(events.startPlayback(1.0f));
    events.update();                                     // returns immediately: playback never blocks
    CHECK(cntA == 0 || cntA == 1);
    int before = cntA;
    g_millis = 5000; events.update(); CHECK(cntA == before);
    g_millis = 5100; events.update(); events.update(); CHECK(cntA == 2 && lastArg == 22);
    g_millis = 5249; events.update(); events.update(); CHECK(cntA == 2);
    g_millis = 5250; events.update(); events.update(); CHECK(cntA == 3 && lastArg == 33);
    CHECK(!events.isPlaying());
    CHECK(events.getRecordingCount() == 3);              // playback did not re-record itself

    // 2x speed
    cntA = 0; g_millis = 9000;
    events.startPlayback(2.0f);
    g_millis = 9125; events.update(); events.update(); CHECK(cntA == 3);

    // half speed in 1/256 steps: the gaps of 100 and 250 ms become 200 and 500 ms
    cntA = 0; g_millis = 20000;
    CHECK(events.startPlaybackScaled(128));
    events.update();
    g_millis = 20199; events.update(); CHECK(cntA == 1);
    g_millis = 20200; events.update(); events.update(); CHECK(cntA == 2);
    g_millis = 20499; events.update(); CHECK(cntA == 2);
    g_millis = 20500; events.update(); events.update(); CHECK(cntA == 3);

    // 1.5x: 100 and 250 ms become 66 and 166 ms (rounded down, as before)
    cntA = 0; g_millis = 30000;
    CHECK(events.startPlayback(1.5f));
    events.update();
    g_millis = 30066; events.update(); events.update(); CHECK(cntA == 2);
    g_millis = 30165; events.update(); CHECK(cntA == 2);
    g_millis = 30166; events.update(); events.update(); CHECK(cntA == 3);

    CHECK(!events.startPlayback(0.0f));                  // speeds that cannot play
    CHECK(!events.startPlayback(-1.0f));
    CHECK(!events.startPlayback(256.0f));
    CHECK(!events.startPlaybackScaled(0));
#else
    SKIPPED("recording");
#endif
}

#if PE_ENABLE_HOOKS
static bool hookBlocked = false; static int afterCount = 0;
static bool beforeHook(SignalId id, Arg& a) { if (hookBlocked) return false; if (id == SIG_A) a.i *= 2; return true; }
static void afterHook(SignalId, Arg) { afterCount++; }
#endif

static void test_hooks() {
    printf("before/after hooks\n");
#if PE_ENABLE_HOOKS
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotAArg);
    afterCount = 0; hookBlocked = false;
    events.setBeforeHook(beforeHook); events.setAfterHook(afterHook);
    events.emit(SIG_A, Arg::Int(21)); events.update();
    CHECK(lastArg == 42 && afterCount == 1);
    hookBlocked = true;
    events.emit(SIG_A, Arg::Int(1)); events.update();
    CHECK(cntA == 1 && afterCount == 1);
#else
    SKIPPED("hooks");
#endif
}

#if PE_ENABLE_SLOW_WATCH
static void slowSlot() { g_millis += 50; }
#endif

static void test_slow_slot_watch() {
    printf("slow-slot watch (detect-only)\n");
#if PE_ENABLE_SLOW_WATCH
    resetGlobals(); PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_A, slowSlot); events.connect(SIG_B, slotB);
    events.setSlowSlotThreshold(10);
    events.emit(SIG_B); events.update();
    CHECK(!events.wasSlowSlotDetected());
    events.emit(SIG_A); events.update();
    CHECK(events.wasSlowSlotDetected());
    SignalId id; uint32_t ms; events.getLastSlowSlot(id, ms);
    CHECK(id == SIG_A && ms == 50);
    CHECK(sawDiag(PE_DIAG_SLOW_SLOT));
#else
    SKIPPED("slow-slot watch");
#endif
}

static void test_perf_and_info() {
    printf("performance stats, printSystemState, getFreeRAM portability\n");
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
#if PE_ENABLE_PERFORMANCE
    events.enablePerformanceMonitoring(true);
    g_micros_step = 7;
    for (int i = 0; i < 5; i++) { events.emit(SIG_A); events.update(); }
    uint16_t n; uint32_t avg;
    CHECK(events.getStats(SIG_A, n, avg) && n == 5 && avg > 0);
    CHECK(!events.getStats(200, n, avg));
#else
    SKIPPED("performance stats");
#endif
    Print out; events.printSystemState(out);
    CHECK(out.buf.find("slots: 1/") != std::string::npos);
    CHECK(out.buf.find("#0: 1 slot(s)") != std::string::npos);
    CHECK(PulseEvents::getFreeRAM() == 0);            // host: "unknown"
}

#if PE_ENABLE_WATCHDOGS
static int faults; static uint32_t faultArg, faultAt;
static void onFault(Arg a) { faults++; faultArg = a.u; faultAt = g_millis; }
#endif

static void test_watchdogs() {
    printf("watchdog: B must follow A in time, heartbeat, fault once\n");
#if PE_ENABLE_WATCHDOGS
    // A starts the wait, B in time stops it
    resetGlobals(); faults = 0; PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_C, onFault);
    CHECK(events.addWatchdog(SIG_A, SIG_B, 100, SIG_C));
    CHECK(!events.isWatchdogArmed(SIG_B));
    events.emit(SIG_A); events.update();
    CHECK(events.isWatchdogArmed(SIG_B));
    advance(events, 50);
    events.emit(SIG_B); events.update();
    CHECK(!events.isWatchdogArmed(SIG_B));
    advance(events, 200);
    CHECK(faults == 0);

    // A without B: one fault, 100 ms after A, carrying B's id
    events.emit(SIG_A); events.update();
    uint32_t armedAt = g_millis;
    advance(events, 99); CHECK(faults == 0);
    advance(events, 1);  CHECK(faults == 1);
    CHECK(faultArg == SIG_B && faultAt - armedAt == 100);
    CHECK(sawDiag(PE_DIAG_WATCHDOG));
    advance(events, 500); CHECK(faults == 1);           // fires once, then waits for the next A
    events.emit(SIG_B); events.update();                     // a late B does nothing
    CHECK(faults == 1 && !events.isWatchdogArmed(SIG_B));

    // heartbeat: trigger == expected
    resetGlobals(); faults = 0; PulseEvents hb;
    hb.connect(SIG_C, onFault);
    hb.addWatchdog(SIG_A, SIG_A, 100, SIG_C);
    for (int i = 0; i < 10; i++) { hb.emit(SIG_A); hb.update(); advance(hb, 60); }
    CHECK(faults == 0);                              // beats every 60 ms keep it quiet
    uint32_t lastBeat = g_millis - 60;
    advance(hb, 60);
    CHECK(faults == 1 && faultAt - lastBeat == 100); // the missing beat is reported once
    advance(hb, 500); CHECK(faults == 1);

    // manual arm/disarm, e.g. expect a first heartbeat after boot
    resetGlobals(); faults = 0; PulseEvents m;
    m.connect(SIG_C, onFault);
    m.addWatchdog(SIG_A, SIG_B, 100, SIG_C);
    m.armWatchdog(SIG_B);
    CHECK(m.isWatchdogArmed(SIG_B));
    m.disarmWatchdog(SIG_B);
    advance(m, 300); CHECK(faults == 0);
    m.armWatchdog(SIG_B);
    advance(m, 100); CHECK(faults == 1);

#if PE_ENABLE_CONSTRAINTS
    // a trigger blocked by a rule does not start the wait
    resetGlobals(); faults = 0; PulseEvents b;
    b.connect(SIG_C, onFault);
    b.addWatchdog(SIG_A, SIG_B, 100, SIG_C);
    b.setCondition(SIG_A, condFn); g_condOK = false;
    b.emit(SIG_A); b.update();
    advance(b, 300);
    CHECK(faults == 0 && !b.isWatchdogArmed(SIG_B));
#endif

    // queue full at the deadline: the fault waits for room instead of being lost
    resetGlobals(); faults = 0; PulseEvents q;
    q.connect(SIG_C, onFault);
    q.addWatchdog(SIG_A, SIG_B, 10, SIG_C);
    q.emit(SIG_A); q.update();
    g_millis += 10;
    for (int i = 0; i < PE_QUEUE_SIZE; i++) q.emitFromISR(SIG_D);
    q.update();                                      // deadline passed, queue was full
    CHECK(faults == 0 && q.isWatchdogArmed(SIG_B));
    while (q.queuedEvents()) q.update();             // the fault queues behind the others
    q.update();
    CHECK(faults == 1 && !q.isWatchdogArmed(SIG_B));

    // deadline across the 49-day millis() wrap
    resetGlobals(); faults = 0; PulseEvents w;
    w.connect(SIG_C, onFault);
    w.addWatchdog(SIG_A, SIG_B, 100, SIG_C);
    g_millis = 0xFFFFFFC0u;
    w.emit(SIG_A); w.update();
    advance(w, 99); CHECK(faults == 0);
    advance(w, 1);  CHECK(faults == 1);

    // bad arguments and a full table
    resetGlobals(); PulseEvents f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.addWatchdog(SIG_A, SIG_B, 0, SIG_C));
    CHECK(!f.addWatchdog(PE_MAX_SIGNALS, SIG_B, 10, SIG_C));
    for (int i = 0; i < PE_MAX_WATCHDOGS; i++) CHECK(f.addWatchdog(SIG_A, SIG_B, 10, SIG_C));
    CHECK(!f.addWatchdog(SIG_A, SIG_B, 10, SIG_C));
    CHECK(sawDiag(PE_DIAG_POOL_FULL));
#else
    SKIPPED("watchdogs");
#endif
}

static void test_ms_until_next() {
    printf("msUntilNext: time until the next timed work\n");
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA);
    CHECK(events.msUntilNext() == PE_NO_DEADLINE);       // nothing pending
    events.emit(SIG_A);
    CHECK(events.msUntilNext() == 0);                    // queued: update now
    events.update();
#if PE_ENABLE_SCHEDULING
    events.schedule(SIG_A, 500); events.schedule(SIG_B, 200);
    CHECK(events.msUntilNext() == 200);                  // the nearest one
    g_millis += 150; CHECK(events.msUntilNext() == 50);
    g_millis += 100; CHECK(events.msUntilNext() == 0);   // overdue: update now
    events.update();
    CHECK(events.msUntilNext() == 250);                  // SIG_A at 500, now 250
    events.cancelAll(SIG_A);
    CHECK(events.msUntilNext() == PE_NO_DEADLINE);
#endif
#if PE_ENABLE_DEBOUNCING
    events.setDebounce(SIG_C, 30);
    events.emit(SIG_C); events.update();                     // waiting in the debounce
    CHECK(events.msUntilNext() == 30);
    g_millis += 30; events.update();
    CHECK(events.msUntilNext() == PE_NO_DEADLINE);
#endif
#if PE_ENABLE_WATCHDOGS
    events.addWatchdog(SIG_D, SIG_E, 1000, SIG_C);
    events.emit(SIG_D); events.update();
    CHECK(events.msUntilNext() == 1000);
    events.disarmWatchdog(SIG_E);
    CHECK(events.msUntilNext() == PE_NO_DEADLINE);
#endif
#if PE_ENABLE_RECORDING
    g_millis = 10000; events.startRecording();
    events.emit(SIG_A); events.update();
    g_millis += 100; events.emit(SIG_A); events.update();
    events.stopRecording();
    g_millis += 1000; events.startPlayback(1.0f);
    CHECK(events.msUntilNext() == 0);                    // first recorded event is due at once
    events.update();
    CHECK(events.msUntilNext() == 100);
    g_millis += 40; CHECK(events.msUntilNext() == 60);
    events.stopPlayback();
    CHECK(events.msUntilNext() == PE_NO_DEADLINE);
#endif
}

static PulseEvents* gOnce;
static void onceReEmits() { cntA++; gOnce->emitNow(SIG_A); }

static void test_handles_once_mute() {
    printf("slot handles, connectOnce, mute\n");
    resetGlobals(); PulseEvents events;
    SlotHandle h1 = events.connect(SIG_A, slotA);
    SlotHandle h2 = events.connect(SIG_A, slotAArg);
    CHECK(h1 != PE_NO_SLOT && h2 != PE_NO_SLOT && h1 != h2);
    CHECK(events.disconnectSlot(h1));
    CHECK(!events.disconnectSlot(h1));                   // already gone
    CHECK(!events.disconnectSlot(PE_NO_SLOT));
    events.emit(SIG_A, Arg::Int(5)); events.update();
    CHECK(cntA == 1 && lastArg == 5);                // only the Arg slot ran
    CHECK(events.connect(PE_MAX_SIGNALS, slotA) == PE_NO_SLOT);

    // a handle still finds its slot after other slots moved around it
    SlotHandle h3 = events.connect(SIG_B, slotB, 1);
    events.connect(SIG_B, slotC, 9);                     // inserted in front of it
    events.disconnect(SIG_A);                            // removed behind it
    CHECK(events.disconnectSlot(h3));
    events.emit(SIG_B); events.update();
    CHECK(cntB == 0 && cntC == 1);

    // connectOnce runs once, then is gone
    resetGlobals(); PulseEvents o;
    CHECK(o.connectOnce(SIG_A, slotA) != PE_NO_SLOT);
    o.connect(SIG_A, slotB);
    for (int i = 0; i < 3; i++) { o.emit(SIG_A); o.update(); }
    CHECK(cntA == 1 && cntB == 3);
    o.connectOnce(SIG_C, slotAArg);
    o.emit(SIG_C, Arg::Int(9)); o.emit(SIG_C, Arg::Int(10)); o.update();
    CHECK(cntA == 2 && lastArg == 9);                // the second event finds it gone

    // a once slot that emits its own signal synchronously still runs once
    resetGlobals(); PulseEvents r; gOnce = &r;
    r.connectOnce(SIG_A, onceReEmits);
    r.emitNow(SIG_A);
    CHECK(cntA == 1);

    // a once slot can be cancelled by its handle before it fires
    resetGlobals(); PulseEvents c;
    SlotHandle hc = c.connectOnce(SIG_A, slotA);
    CHECK(c.disconnectSlot(hc));
    c.emit(SIG_A); c.update();
    CHECK(cntA == 0);

    // mute: events are accepted but nothing fires until unmute
    resetGlobals(); PulseEvents m; m.connect(SIG_A, slotA); m.connect(SIG_B, slotB);
    m.mute(SIG_A);
    CHECK(m.isMuted(SIG_A) && !m.isMuted(SIG_B));
    CHECK(m.emit(SIG_A));
    m.emit(SIG_B); m.update();
    m.emitNow(SIG_A);
    CHECK(cntA == 0 && cntB == 1);
#if PE_ENABLE_CONSTRAINTS
    CHECK(m.getBlockedCount(SIG_A) == 2);
#endif
    Print out; m.printSystemState(out);
    CHECK(out.buf.find("muted") != std::string::npos);
    m.unmute(SIG_A);
    m.emit(SIG_A); m.update();
    CHECK(cntA == 1 && !m.isMuted(SIG_A));
    m.mute(PE_MAX_SIGNALS);                          // out of range: ignored
    CHECK(!m.isMuted(PE_MAX_SIGNALS));
}

static void test_latest_only() {
    printf("keep only the latest event of a signal\n");
    resetGlobals(); PulseEvents events; wildSeen.clear();
    events.connect(SIG_A, slotAArg); events.connect(SIG_B, slotB);
    events.setLatestOnly(SIG_A);
    CHECK(events.isLatestOnly(SIG_A) && !events.isLatestOnly(SIG_B));
    for (int i = 1; i <= 20; i++) CHECK(events.emitFromISR(SIG_A, Arg::Int(i)));   // far more than fit
    events.emit(SIG_B);
    CHECK(events.queuedEvents() == 2 && events.droppedEvents() == 0);
    events.update();
    CHECK(cntA == 1 && lastArg == 20 && cntB == 1);  // one event, newest value

    // the waiting event keeps its place in the queue
    resetGlobals(); PulseEvents o; wildSeen.clear();
    o.connectAll(wildSlot);
    o.connect(SIG_A, slotAArg);
    o.setLatestOnly(SIG_A);
    o.emit(SIG_B); o.emit(SIG_A, Arg::Int(1)); o.emit(SIG_C); o.emit(SIG_A, Arg::Int(2));
    o.update();
    CHECK(wildSeen.size() == 3 && wildSeen[0] == SIG_B && wildSeen[1] == SIG_A && wildSeen[2] == SIG_C);
    CHECK(cntA == 1 && lastArg == 2);

    // once it has been handled, the next event queues normally
    o.emit(SIG_A, Arg::Int(3)); o.update();
    CHECK(cntA == 2 && lastArg == 3);

    // switched off, every event queues again
    o.setLatestOnly(SIG_A, false);
    o.emit(SIG_A, Arg::Int(4)); o.emit(SIG_A, Arg::Int(5)); o.update();
    CHECK(cntA == 4 && lastArg == 5);
}

#if PE_ENABLE_INPUTS
static int clicks, longs, doubles; static uint32_t lastPinArg, lastInputAt;
static void onClick(Arg a)  { clicks++;  lastPinArg = a.u; lastInputAt = g_millis; }
static void onLong(Arg a)   { longs++;   lastPinArg = a.u; lastInputAt = g_millis; }
static void onDouble(Arg a) { doubles++; lastPinArg = a.u; lastInputAt = g_millis; }
static void setPin(uint8_t p, int level) { g_pinLevel[p] = (uint8_t)level; }
static void resetInputs() { clicks = longs = doubles = 0; lastPinArg = lastInputAt = 0; memset(g_pinLevel, HIGH, sizeof(g_pinLevel)); }
#endif

static void test_inputs() {
    printf("inputs: watched pins and buttons (debounce, click, long press, double click)\n");
#if PE_ENABLE_INPUTS
    // A level change counts once it has held for 30 ms; one update is needed to
    // notice it, so the event comes 31 ms after the pin settles.
    resetGlobals(); resetInputs(); PulseEvents events;
    events.connect(SIG_A, slotAArg);
    CHECK(events.watchPin(3, SIG_A));
    advance(events, 100); CHECK(cntA == 0);              // no event for the level it started at
    setPin(3, LOW); advance(events, 3); setPin(3, HIGH); advance(events, 3); setPin(3, LOW);   // bounce
    uint32_t settled = g_millis;
    advance(events, 30); CHECK(cntA == 0);
    advance(events, 1);  CHECK(cntA == 1 && lastArg == LOW && g_millis - settled == 31);
    setPin(3, HIGH); advance(events, 31);
    CHECK(cntA == 2 && lastArg == HIGH);
    setPin(3, LOW); advance(events, 10); setPin(3, HIGH); advance(events, 100);
    CHECK(cntA == 2);                                // a 10 ms glitch is ignored
    CHECK(!events.watchPin(4, PE_MAX_SIGNALS));

    // click and long press
    resetGlobals(); resetInputs(); PulseEvents b;
    b.connect(SIG_A, onClick); b.connect(SIG_B, onLong); b.connect(SIG_C, onDouble);
    CHECK(b.addButton(5, SIG_A, SIG_B));
    CHECK(g_pinMode[5] == INPUT_PULLUP);
    setPin(5, LOW); advance(b, 100); setPin(5, HIGH);
    uint32_t released = g_millis;
    advance(b, 30); CHECK(clicks == 0);
    advance(b, 1);  CHECK(clicks == 1 && lastPinArg == 5 && g_millis - released == 31);
    setPin(5, LOW);
    uint32_t pressed = g_millis;
    advance(b, 830); CHECK(longs == 0);
    advance(b, 1);   CHECK(longs == 1 && g_millis - pressed == 831);   // 31 + 800, still held
    advance(b, 1000); CHECK(longs == 1);             // once per press
    setPin(5, HIGH); advance(b, 100);
    CHECK(clicks == 1);                              // the release after a long press is not a click
    b.setButtonTiming(5, 200, 100);
    setPin(5, LOW); advance(b, 20); setPin(5, HIGH);
    released = g_millis;
    advance(b, 6); CHECK(clicks == 2 && g_millis - released == 6);     // 5 ms debounce now

    // double click
    resetGlobals(); resetInputs(); PulseEvents d;
    d.connect(SIG_A, onClick); d.connect(SIG_C, onDouble);
    d.addButton(6, SIG_A, PE_NONE, SIG_C);
    setPin(6, LOW); advance(d, 60); setPin(6, HIGH); advance(d, 60);
    setPin(6, LOW); advance(d, 60); setPin(6, HIGH); advance(d, 1000);
    CHECK(doubles == 1 && clicks == 0);              // two quick presses: one double, no click
    setPin(6, LOW); advance(d, 60); setPin(6, HIGH);
    uint32_t rel = g_millis;
    advance(d, 331); CHECK(clicks == 0);             // waits out the 300 ms window...
    advance(d, 1);   CHECK(clicks == 1 && g_millis - rel == 332);   // ...then it is a click
    setPin(6, LOW); advance(d, 60); setPin(6, HIGH); advance(d, 500);
    setPin(6, LOW); advance(d, 60); setPin(6, HIGH); advance(d, 500);
    CHECK(clicks == 3 && doubles == 1);              // too far apart: two clicks

    // update() called too rarely to see the window end: the late press still
    // produces the pending click first, then counts as a new press
    setPin(6, LOW); advance(d, 60); setPin(6, HIGH); advance(d, 40);   // waiting for a second press
    setPin(6, LOW); advance(d, 1);
    g_millis += 400; d.update();
    CHECK(clicks == 4 && doubles == 1);
    setPin(6, HIGH); advance(d, 500);
    CHECK(clicks == 5);

    // limits, and msUntilNext() keeps the pins polled
    resetGlobals(); resetInputs(); PulseEvents f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.addButton(7, PE_MAX_SIGNALS));
    CHECK(f.msUntilNext() == PE_NO_DEADLINE);
    for (int i = 0; i < PE_MAX_INPUTS; i++) CHECK(f.watchPin((uint8_t)(10 + i), SIG_A));
    CHECK(!f.addButton(7, SIG_A));
    CHECK(sawDiag(PE_DIAG_POOL_FULL));
    CHECK(f.msUntilNext() == PE_INPUT_POLL_MS);
#else
    SKIPPED("inputs");
#endif
}

#if PE_ENABLE_INPUTS
static int highs, lows; static uint32_t lastReading;
static void onHigh(Arg a) { highs++; lastReading = a.u; }
static void onLow(Arg a)  { lows++;  lastReading = a.u; }
static void resetAnalog() { highs = lows = 0; lastReading = 0; memset(g_analogLevel, 0, sizeof(g_analogLevel)); }
#endif

static void test_analog() {
    printf("analog pins: two levels with a gap, an average, change tracking\n");
#if PE_ENABLE_INPUTS
    resetGlobals(); resetInputs(); resetAnalog();
    PulseEvents events; events.connect(SIG_A, onHigh); events.connect(SIG_B, onLow);
    g_analogLevel[A0] = 750;                         // between the levels at the start
    CHECK(events.watchAnalog(A0, SIG_A, 800, SIG_B, 700));
    advance(events, 1000); CHECK(highs == 0 && lows == 0);
    // Read every 10 ms; each reading moves the average 1/8 of the way: 768, 785, 799, 812
    g_analogLevel[A0] = 900;
    advance(events, 30); CHECK(highs == 0);
    advance(events, 10); CHECK(highs == 1 && lastReading == 812);
    advance(events, 1000); CHECK(highs == 1);            // still above: no repeat
    for (int i = 0; i < 50; i++) { g_analogLevel[A0] = (uint16_t)(i & 1 ? 790 : 810); advance(events, 10); }
    CHECK(highs == 1 && lows == 0);                  // wobbling around 800 fires nothing
    g_analogLevel[A0] = 600; advance(events, 300);
    CHECK(lows == 1 && lastReading < 700 && highs == 1);
    advance(events, 500);                                // settled at 600
    g_analogLevel[A0] = 1023; advance(events, 10);       // one wild reading: 600 + 423 / 8 = 652
    g_analogLevel[A0] = 600;  advance(events, 300);
    CHECK(highs == 1 && lows == 1);

    // Already above at the start: told at the first reading
    resetGlobals(); resetAnalog(); PulseEvents b; b.connect(SIG_A, onHigh); b.connect(SIG_B, onLow);
    g_analogLevel[A1] = 900;
    b.watchAnalog(A1, SIG_A, 800, SIG_B, 700);
    advance(b, 9);  CHECK(highs == 0);
    advance(b, 1);  CHECK(highs == 1 && lastReading == 900);

    // No signal for the low side: falling below is still noted, so the next rise fires
    resetGlobals(); resetAnalog(); PulseEvents c; c.connect(SIG_A, onHigh);
    g_analogLevel[A2] = 100;
    c.watchAnalog(A2, SIG_A, 800, PE_NONE, 700);
    advance(c, 100); CHECK(highs == 0);
    g_analogLevel[A2] = 1000; advance(c, 300); CHECK(highs == 1);
    g_analogLevel[A2] = 100;  advance(c, 300); CHECK(highs == 1);
    g_analogLevel[A2] = 1000; advance(c, 300); CHECK(highs == 2);

    // Queue full when the level is crossed: tried again at the next reading
    resetGlobals(); resetAnalog(); PulseEvents q; q.setDiagnosticsCallback(onDiag); q.connect(SIG_A, onHigh);
    g_analogLevel[A3] = 900;
    q.watchAnalog(A3, SIG_A, 800, PE_NONE, 700);
    for (int i = 0; i < PE_QUEUE_SIZE; i++) q.emit(SIG_C);   // nobody listens to SIG_C
    diagCodes.clear();
    g_millis = 10; q.update();
    CHECK(sawDiag(PE_DIAG_QUEUE_FULL) && highs == 0);
    advance(q, 30);  CHECK(highs == 1);
    advance(q, 200); CHECK(highs == 1);

    // trackAnalog: the first reading, then each move of minChange or more
    resetGlobals(); resetAnalog(); PulseEvents t; t.connect(SIG_A, onHigh);
    g_analogLevel[A0] = 500;
    CHECK(t.trackAnalog(A0, SIG_A, 20));
    advance(t, 10); CHECK(highs == 1 && lastReading == 500);
    g_analogLevel[A0] = 510; advance(t, 500); CHECK(highs == 1);   // moved by less than 20
    g_analogLevel[A0] = 600; advance(t, 500);
    CHECK(highs >= 3 && lastReading >= 580 && lastReading <= 600);
    int sent = highs;
    g_analogLevel[A0] = 400; advance(t, 500);
    CHECK(highs > sent && lastReading >= 400 && lastReading <= 420);   // and down again
    PulseEvents t0; t0.connect(SIG_B, onLow);         // minChange 0 counts as 1: every change
    g_analogLevel[A1] = 100; t0.trackAnalog(A1, SIG_B, 0);
    advance(t0, 10); g_analogLevel[A1] = 108; advance(t0, 10);
    CHECK(lows == 2 && lastReading == 101);

    // Pins and analog pins on one bus leave each other alone
    resetGlobals(); resetInputs(); resetAnalog(); PulseEvents m;
    m.connect(SIG_A, onHigh); m.connect(SIG_C, slotC);
    g_analogLevel[3] = 1000;                         // a digital pin's analog value is never read
    m.watchPin(3, SIG_C);
    m.watchAnalog(A0, SIG_A, 800, PE_NONE, 700);
    setPin(A0, LOW); advance(m, 100);                // an analog pin's digital level is never read
    CHECK(cntC == 0 && highs == 0);
    setPin(3, LOW); advance(m, 40);
    CHECK(cntC == 1 && highs == 0);

    // Limits
    resetGlobals(); diagCodes.clear(); PulseEvents f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.watchAnalog(A0, SIG_A, 700, SIG_B, 800));          // levels the wrong way round
    CHECK(!f.watchAnalog(A0, PE_MAX_SIGNALS, 800, SIG_B, 700));
    CHECK(!f.watchAnalog(A0, SIG_A, 800, PE_MAX_SIGNALS, 700));
    CHECK(!f.trackAnalog(A0, PE_MAX_SIGNALS, 5));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    CHECK(f.msUntilNext() == PE_NO_DEADLINE);
    CHECK(f.watchAnalog(A0, SIG_A, 800, SIG_B, 800));           // equal levels are allowed
    for (int i = 1; i < PE_MAX_INPUTS; i++) CHECK(f.trackAnalog((uint8_t)(A0 + i), SIG_A, 5));
    CHECK(!f.trackAnalog(A1, SIG_A, 5));
    CHECK(sawDiag(PE_DIAG_POOL_FULL));
    CHECK(f.msUntilNext() == PE_INPUT_POLL_MS);
#else
    SKIPPED("inputs");
#endif
}

#if PE_ENABLE_INPUTS
static int turns, turnSum;
static void onTurn(Arg a) { turns++; turnSum += a.i; }
static void encTo(PulseEvents& events, uint8_t a, uint8_t b, int av, int bv) { setPin(a, av); setPin(b, bv); events.update(); }
// One click of an encoder resting with both pins HIGH. Forward: pin A changes first.
static void clickForward(PulseEvents& events, uint8_t a, uint8_t b) {
    encTo(events, a, b, 0, 1); encTo(events, a, b, 0, 0); encTo(events, a, b, 1, 0); encTo(events, a, b, 1, 1);
}
static void clickBack(PulseEvents& events, uint8_t a, uint8_t b) {
    encTo(events, a, b, 1, 0); encTo(events, a, b, 0, 0); encTo(events, a, b, 0, 1); encTo(events, a, b, 1, 1);
}
#endif

static void test_encoder() {
    printf("rotary encoder: one event per click, direction in the value\n");
#if PE_ENABLE_INPUTS
    resetGlobals(); resetInputs(); turns = turnSum = 0;
    PulseEvents e; e.connect(SIG_A, onTurn);
    CHECK(e.addEncoder(20, 21, SIG_A));
    CHECK(g_pinMode[20] == INPUT_PULLUP && g_pinMode[21] == INPUT_PULLUP);
    for (int i = 0; i < 3; i++) clickForward(e, 20, 21);
    CHECK(turns == 3 && turnSum == 3);
    clickBack(e, 20, 21); clickBack(e, 20, 21);
    CHECK(turns == 5 && turnSum == 1);
    encTo(e, 20, 21, 0, 1); encTo(e, 20, 21, 1, 1);           // half a click and back
    CHECK(turns == 5);
    encTo(e, 20, 21, 0, 1); encTo(e, 20, 21, 1, 1); encTo(e, 20, 21, 0, 1);   // a bouncing contact
    encTo(e, 20, 21, 0, 0); encTo(e, 20, 21, 1, 0); encTo(e, 20, 21, 1, 1);
    CHECK(turns == 6 && turnSum == 2);
    encTo(e, 20, 21, 0, 1); encTo(e, 20, 21, 1, 0); encTo(e, 20, 21, 1, 1);   // a step missed (00)
    CHECK(turns == 7 && turnSum == 3);
    e.update(); CHECK(turns == 7);                   // no change: nothing

    // 2 changes per click: both rest positions count
    resetGlobals(); resetInputs(); turns = turnSum = 0;
    PulseEvents h; h.connect(SIG_B, onTurn);
    CHECK(h.addEncoder(22, 23, SIG_B, 2));
    clickForward(h, 22, 23);
    CHECK(turns == 2 && turnSum == 2);
    // 1 change per click: every change counts
    PulseEvents o; o.connect(SIG_C, onTurn);
    CHECK(o.addEncoder(24, 25, SIG_C, 1));
    clickBack(o, 24, 25);
    CHECK(turns == 6 && turnSum == -2);

    // Limits; a full queue drops the click and says so
    resetGlobals(); resetInputs(); diagCodes.clear(); turns = 0;
    PulseEvents f; f.setDiagnosticsCallback(onDiag); f.connect(SIG_A, onTurn);
    CHECK(!f.addEncoder(20, 21, SIG_A, 3));
    CHECK(!f.addEncoder(20, 21, SIG_A, 0));
    CHECK(!f.addEncoder(20, 21, PE_MAX_SIGNALS));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    CHECK(f.addEncoder(20, 21, SIG_A));
    for (int i = 0; i < PE_QUEUE_SIZE; i++) f.emit(SIG_C);
    encTo(f, 20, 21, 0, 1); encTo(f, 20, 21, 0, 0); encTo(f, 20, 21, 1, 0);
    for (int i = 0; i < PE_QUEUE_SIZE; i++) f.emit(SIG_C);
    diagCodes.clear();
    encTo(f, 20, 21, 1, 1);
    CHECK(sawDiag(PE_DIAG_QUEUE_FULL));
    for (int i = 1; i < PE_MAX_INPUTS; i++) CHECK(f.watchPin((uint8_t)(30 + i), SIG_B));
    CHECK(!f.addEncoder(26, 27, SIG_A));
    CHECK(sawDiag(PE_DIAG_POOL_FULL));
#else
    SKIPPED("inputs");
#endif
}

static void test_repeat_and_pressed_high() {
    printf("repeat buttons, and buttons that read HIGH when pressed\n");
#if PE_ENABLE_INPUTS
    resetGlobals(); resetInputs();
    PulseEvents r; r.connect(SIG_A, onClick);
    CHECK(r.addRepeatButton(8, SIG_A));
    CHECK(g_pinMode[8] == INPUT_PULLUP);
    setPin(8, LOW);
    advance(r, 31);  CHECK(clicks == 1 && lastPinArg == 8);    // at once (after the debounce)
    advance(r, 499); CHECK(clicks == 1);
    advance(r, 1);   CHECK(clicks == 2);                       // held 500 ms: repeats start
    advance(r, 150); CHECK(clicks == 3);                       // then every 150 ms
    advance(r, 300); CHECK(clicks == 5);
    setPin(8, HIGH); advance(r, 1000);
    CHECK(clicks == 5);                                        // let go: it stops, no release event
    r.setRepeatTiming(200, 0);                                 // 0: no repeats, just the press
    setPin(8, LOW); advance(r, 1000);
    CHECK(clicks == 6);
    setPin(8, HIGH); advance(r, 100);

    // Wired to 3.3 V: rests LOW, reads HIGH when pressed
    resetGlobals(); resetInputs(); setPin(9, LOW);
    PulseEvents p; p.connect(SIG_A, onClick); p.connect(SIG_B, onLong);
    p.addButton(9, SIG_A, SIG_B);
    CHECK(p.setPressedLevel(9, HIGH));
    CHECK(g_pinMode[9] == INPUT_PULLDOWN);
    advance(p, 2000); CHECK(clicks == 0 && longs == 0);       // resting LOW is not a press
    setPin(9, HIGH); advance(p, 100); setPin(9, LOW); advance(p, 31);
    CHECK(clicks == 1);
    setPin(9, HIGH); advance(p, 900); CHECK(longs == 1);
    setPin(9, LOW); advance(p, 100); CHECK(clicks == 1);       // the release after a long press
    // a repeat button wired the same way
    p.addRepeatButton(11, SIG_A); setPin(11, LOW);
    CHECK(p.setPressedLevel(11, HIGH));
    advance(p, 100); CHECK(clicks == 1);
    setPin(11, HIGH); advance(p, 31); CHECK(clicks == 2);
    setPin(11, LOW); advance(p, 100);
    // back to the normal wiring, and pins that are not buttons
    CHECK(p.setPressedLevel(9, LOW) && g_pinMode[9] == INPUT_PULLUP);
    p.watchPin(10, SIG_C);
    CHECK(!p.setPressedLevel(10, HIGH));                       // watchPin is not a button
    CHECK(!p.setPressedLevel(12, HIGH));                       // nothing on that pin

    // Limits
    resetGlobals(); diagCodes.clear(); PulseEvents f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.addRepeatButton(8, PE_MAX_SIGNALS));
    for (int i = 0; i < PE_MAX_INPUTS; i++) CHECK(f.addRepeatButton((uint8_t)(30 + i), SIG_A));
    CHECK(!f.addRepeatButton(8, SIG_A));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL) && sawDiag(PE_DIAG_POOL_FULL));
#else
    SKIPPED("inputs");
#endif
}

static void test_keys() {
    printf("keys typed into Serial emit signals\n");
#if PE_ENABLE_INPUTS
    resetGlobals(); Serial.in.clear();
    PulseEvents k; k.connect(SIG_A, slotAArg); k.connect(SIG_B, slotB); k.connect(SIG_C, slotC);
    CHECK(k.onKey(Serial, 'r', SIG_A));
    CHECK(k.onKey(Serial, 0, SIG_B));                // every other key
    CHECK(k.msUntilNext() == PE_INPUT_POLL_MS);      // keys need reading
    Serial.in = "r"; k.update();
    CHECK(cntA == 1 && lastArg == 'r');
    Serial.in = "xy\r\n"; k.update();
    CHECK(cntB == 2);                                // line endings are not keys
    CHECK(k.onKey(Serial, 'r', SIG_C));              // mapped again: the new signal
    Serial.in = "r"; k.update();
    CHECK(cntC == 1 && cntA == 1);
    Serial.in = std::string(12, 'x'); k.update();
    CHECK(Serial.in.size() == 4);                    // a few keys per update, the rest next time
    k.update(); CHECK(Serial.in.empty());

    resetGlobals(); diagCodes.clear(); PulseEvents f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.onKey(Serial, 'r', PE_MAX_SIGNALS));
    for (int i = 0; i < PE_MAX_KEYS; i++) CHECK(f.onKey(Serial, (char)('a' + i), SIG_A));
    CHECK(!f.onKey(Serial, '!', SIG_A));
    CHECK(f.onKey(Serial, 'a', SIG_B));              // remapping needs no new place
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL) && sawDiag(PE_DIAG_POOL_FULL));
    for (int i = 0; i < PE_QUEUE_SIZE; i++) f.emit(SIG_C);
    diagCodes.clear();
    Serial.in = "a"; f.update();
    CHECK(sawDiag(PE_DIAG_QUEUE_FULL));
    Serial.in.clear();
#else
    SKIPPED("inputs");
#endif
}

static void test_every_after() {
    printf("every() and after(): short forms of schedule()\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events; events.connect(SIG_A, slotA); events.connect(SIG_B, slotAArg);
    CHECK(events.every(100, SIG_A) != PE_INVALID_HANDLE);
    CHECK(events.after(250, SIG_B, Arg::Int(4)) != PE_INVALID_HANDLE);
    advance(events, 99); CHECK(cntA == 0);
    advance(events, 1);  CHECK(cntA == 1);
    advance(events, 400); CHECK(cntA == 6 && lastArg == 4);
    advance(events, 1000); CHECK(cntA == 16);                      // after() fired once only
    CHECK(events.every(10, PE_MAX_SIGNALS) == PE_INVALID_HANDLE);
#else
    SKIPPED("scheduling");
#endif
}

#if PE_ENABLE_TRACE
static Print* traceSink;
static void printingSlot() { traceSink->print("slot\n"); }
static const char* traceName(SignalId id) { return id == SIG_A ? "BUTTON" : nullptr; }
__attribute__((unused)) static bool alwaysNo() { return false; }
__attribute__((unused)) static bool hookNo(SignalId, Arg&) { return false; }
#endif

static void test_trace() {
    printf("trace: a line per event, with the rule that stopped it\n");
#if PE_ENABLE_TRACE
    resetGlobals(); Print out; traceSink = &out;
    PulseEvents events; events.connect(SIG_A, printingSlot); events.connect(SIG_B, slotB);
    events.emit(SIG_A); events.update();
    CHECK(out.buf == "slot\n");                     // no trace lines until traceTo()
    out.buf.clear();
    events.traceTo(out); events.setNameResolver(traceName);
    g_millis = 1200; events.emit(SIG_A, Arg::Int(2)); events.update();
    CHECK(out.buf == "1200 ms  BUTTON (2)\nslot\n");  // the line comes before the slots' output
    out.buf.clear();
    events.emit(SIG_B, Arg::Int(-5)); events.update();
    CHECK(out.buf == "1200 ms  #1 (-5)\n");
    out.buf.clear();
    events.mute(SIG_B); events.emit(SIG_B); events.update(); events.unmute(SIG_B);
    CHECK(out.buf == "1200 ms  #1 (0)  blocked: muted\n");
    out.buf.clear();
#if PE_ENABLE_CONSTRAINTS
    events.setThrottle(SIG_B, 100);
    events.emit(SIG_B); events.update();
    CHECK(out.buf.find("blocked: throttle") != std::string::npos);
    events.setThrottle(SIG_B, 0); events.setCondition(SIG_B, alwaysNo);
    events.emit(SIG_B); events.update();
    CHECK(out.buf.find("blocked: condition") != std::string::npos);
    events.setCondition(SIG_B, nullptr);
#endif
#if PE_ENABLE_DEBOUNCING
    events.setDebounce(SIG_C, 50);
    events.emit(SIG_C, Arg::Int(9)); events.update();
    CHECK(out.buf.find("#2 (9)  waiting: debounce") != std::string::npos);
#endif
#if PE_ENABLE_DEPENDENCIES
    events.addEventDependency(SIG_D, SIG_E);
    events.emit(SIG_D); events.update();
    CHECK(out.buf.find("#3 (0)  blocked: dependency") != std::string::npos);
#endif
#if PE_ENABLE_HOOKS
    events.setBeforeHook(hookNo);
    events.emit(SIG_B); events.update();
    CHECK(out.buf.find("blocked: hook") != std::string::npos);
    events.setBeforeHook(nullptr);
#endif
#if PE_ENABLE_LAST_FIRED
    events.setChangesOnly(SIG_A);
    events.emit(SIG_A, Arg::Int(2)); events.update();
    CHECK(out.buf.find("BUTTON (2)  blocked: unchanged") != std::string::npos);
#endif
    out.buf.clear();
    events.traceOff();
    events.emit(SIG_A, Arg::Int(3)); events.update();
    CHECK(out.buf == "slot\n");
#else
    SKIPPED("trace");
#endif
}

static void test_last_fired() {
    printf("last fired: time since, last value, changes only\n");
#if PE_ENABLE_LAST_FIRED
    resetGlobals(); diagCodes.clear(); PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_A, slotAArg); events.connect(SIG_B, slotB);
    CHECK(events.msSince(SIG_A) == PE_NEVER && events.lastValue(SIG_A).i == 0);
    g_millis = 100; events.emit(SIG_A, Arg::Int(7)); events.update();
    g_millis = 350;
    CHECK(events.msSince(SIG_A) == 250 && events.lastValue(SIG_A).i == 7);
    CHECK(events.msSince(SIG_B) == PE_NEVER);
    CHECK(events.msSince(PE_MAX_SIGNALS) == PE_NEVER && events.lastValue(PE_MAX_SIGNALS).i == 0);

    events.setChangesOnly(SIG_A);
    CHECK(events.isChangesOnly(SIG_A) && !events.isChangesOnly(SIG_B) && !events.isChangesOnly(PE_MAX_SIGNALS));
    events.emit(SIG_A, Arg::Int(7)); events.update(); CHECK(cntA == 1);     // same value: dropped
    CHECK(events.msSince(SIG_A) == 250);                                // and it did not count as firing
    events.emit(SIG_A, Arg::Int(8)); events.update(); CHECK(cntA == 2);
    events.emit(SIG_A, Arg::Int(7)); events.update(); CHECK(cntA == 3);     // differs from the last one
#if PE_ENABLE_CONSTRAINTS
    CHECK(events.getBlockedCount(SIG_A) == 1);
#endif
    events.setChangesOnly(SIG_A, false);
    events.emit(SIG_A, Arg::Int(7)); events.update(); CHECK(cntA == 4);
    events.setChangesOnly(SIG_B);                        // the first event always passes
    events.emit(SIG_B); events.update(); events.emit(SIG_B); events.update();
    CHECK(cntB == 1);
    events.setChangesOnly(PE_MAX_SIGNALS, true);
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
#if PE_ENABLE_CONSTRAINTS
    // The throttle reads the same record of when a signal last fired
    events.setThrottle(SIG_A, 100);
    events.emit(SIG_A, Arg::Int(1)); events.update(); CHECK(cntA == 4);
    g_millis += 100; events.emit(SIG_A, Arg::Int(1)); events.update(); CHECK(cntA == 5);
#endif
    events.reset();
    CHECK(events.msSince(SIG_A) == PE_NEVER && !events.isChangesOnly(SIG_B));
#else
    SKIPPED("last fired");
#endif
}

// ---------- urgent lane ----------
#if PE_ENABLE_URGENT
static void urgentSlot() { trace += "U,"; }
static void normalSlot(Arg a) { trace += "n" + std::to_string(a.i) + ","; }
static PulseEvents* urgentBus;
static void normalEmitsUrgent(Arg a) {
    trace += "n" + std::to_string(a.i) + ",";
    if (a.i == 1) urgentBus->emit(SIG_B);
}
#endif

static void test_urgent() {
    printf("urgent lane: urgent events go first and have places of their own\n");
#if PE_ENABLE_URGENT
    resetGlobals(); diagCodes.clear();
    PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_A, normalSlot); events.connect(SIG_B, urgentSlot);
    CHECK(!events.isUrgent(SIG_B));
    events.setUrgent(SIG_B);
    CHECK(events.isUrgent(SIG_B) && !events.isUrgent(SIG_A) && !events.isUrgent(PE_MAX_SIGNALS));
    for (int i = 0; i < PE_QUEUE_SIZE; i++) CHECK(events.emit(SIG_A, Arg::Int(i)));
    CHECK(!events.emit(SIG_A, Arg::Int(99)));            // the normal queue is full...
    CHECK(events.emit(SIG_B));                            // ...and the urgent one still has room
    CHECK(events.queuedUrgent() == 1 && events.queuedEvents() == PE_QUEUE_SIZE + 1);
    CHECK(events.msUntilNext() == 0);
    events.update();
    if (trace.compare(0, 5, "U,n0,") != 0) printf("    trace: %s\n", trace.substr(0, 40).c_str());
    CHECK(trace.compare(0, 5, "U,n0,") == 0);         // ahead of every normal event
    while (events.queuedEvents()) events.update();

    // emitted while normal events wait: it goes before the next one
    resetGlobals(); PulseEvents u2; urgentBus = &u2;
    u2.connect(SIG_A, normalEmitsUrgent); u2.connect(SIG_B, urgentSlot); u2.setUrgent(SIG_B);
    u2.emit(SIG_A, Arg::Int(1)); u2.emit(SIG_A, Arg::Int(2)); u2.emit(SIG_A, Arg::Int(3));
    u2.update();
    CHECK(trace == "n1,U,n2,n3,");
    resetGlobals();                                   // from an interrupt
    u2.emit(SIG_A, Arg::Int(5)); u2.emitFromISR(SIG_B);
    u2.update();
    CHECK(trace == "U,n5,");
#if PE_ENABLE_SCHEDULING
    resetGlobals();                                   // from a timer
    u2.after(10, SIG_B); u2.emit(SIG_A, Arg::Int(6));
    g_millis = 10; u2.update();
    CHECK(trace == "U,n6,");
#endif

    // its own limit, latest-only inside it, peaks
    resetGlobals(); diagCodes.clear();
    PulseEvents u3; u3.setDiagnosticsCallback(onDiag); u3.connect(SIG_B, slotAArg); u3.setUrgent(SIG_B);
    for (int i = 0; i < PE_URGENT_QUEUE_SIZE; i++) CHECK(u3.emit(SIG_B, Arg::Int(i)));
    CHECK(!u3.emit(SIG_B) && sawDiag(PE_DIAG_QUEUE_FULL) && u3.droppedEvents() == 1);
    CHECK(u3.peakUrgent() == PE_URGENT_QUEUE_SIZE && u3.peakQueued() == 0);
    u3.update();
    CHECK(cntA == PE_URGENT_QUEUE_SIZE);
    u3.resetPeaks(); CHECK(u3.peakUrgent() == 0);
    u3.setLatestOnly(SIG_B);
    u3.emit(SIG_B, Arg::Int(1)); u3.emitFromISR(SIG_B, Arg::Int(2)); u3.emit(SIG_B, Arg::Int(3));
    CHECK(u3.queuedUrgent() == 1);
    u3.update(); CHECK(lastArg == 3);
    u3.setUrgent(SIG_B, false); u3.emit(SIG_B);
    CHECK(u3.queuedUrgent() == 0 && u3.queuedEvents() == 1);
    u3.setUrgent(PE_MAX_SIGNALS); CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    Print out; u3.printSystemState(out);
    CHECK(out.buf.find("urgent queue: 0/") != std::string::npos);
#else
    SKIPPED("urgent lane");
#endif
}

// ---------- timer control ----------
static void test_timer_control() {
    printf("timers: restart, new period, time left, repeat N times\n");
#if PE_ENABLE_SCHEDULING
    resetGlobals(); PulseEvents events;
    events.connect(SIG_A, slotA); events.connect(SIG_B, slotB); events.connect(SIG_C, slotC);
    SchedHandle h = events.every(100, SIG_A);
    CHECK(events.remaining(h) == 100);
    advance(events, 60); CHECK(events.remaining(h) == 40);
    CHECK(events.restart(h) && events.remaining(h) == 100);
    advance(events, 99); CHECK(cntA == 0);
    advance(events, 1);  CHECK(cntA == 1);               // 100 ms after the restart
    CHECK(events.setPeriod(h, 30));
    advance(events, 30); CHECK(cntA == 2);
    advance(events, 60); CHECK(cntA == 4);               // every 30 ms now

    SchedHandle o = events.after(200, SIG_B);
    advance(events, 150); CHECK(events.restart(o));          // a one-shot waits its delay again
    advance(events, 199); CHECK(cntB == 0);
    advance(events, 1);   CHECK(cntB == 1);
    CHECK(!events.restart(o) && events.remaining(o) == PE_NEVER && !events.setPeriod(o, 10));   // finished
    CHECK(events.cancel(h) && !events.restart(h) && events.remaining(h) == PE_NEVER);
    CHECK(!events.restart(PE_INVALID_HANDLE) && events.remaining(PE_INVALID_HANDLE) == PE_NEVER);

    SchedHandle r = events.repeat(3, 50, SIG_C);
    CHECK(r != PE_INVALID_HANDLE && events.remaining(r) == 50);
    advance(events, 49);  CHECK(cntC == 0);
    advance(events, 1);   CHECK(cntC == 1);
    advance(events, 100); CHECK(cntC == 3);
    advance(events, 500); CHECK(cntC == 3 && events.remaining(r) == PE_NEVER);   // done after the third
    CHECK(events.repeat(0, 50, SIG_C) == PE_INVALID_HANDLE && events.repeat(2, 0, SIG_C) == PE_INVALID_HANDLE);

    SchedHandle d = events.after(1000, SIG_B);           // a one-shot gets a new delay
    CHECK(events.setPeriod(d, 20));
    advance(events, 20); CHECK(cntB == 2);
    SchedHandle z = events.every(100, SIG_C);            // a 0 ms interval: once more, then stop
    CHECK(events.setPeriod(z, 0));
    events.update(); CHECK(cntC == 4 && events.remaining(z) == PE_NEVER);
#else
    SKIPPED("scheduling");
#endif
}

// ---------- sequences ----------
#if PE_ENABLE_SEQUENCES
static PulseEvents* seqBus;
static std::string seqLog;
static bool seqFlag;
enum class Step : SignalId { Go = 1, Done = 2 };
static void seqMain(PESequence& s);
static void seqPoll(PESequence& s);
static void seqExit(PESequence& s);
static void seqForever(PESequence& s);
static void seqSelf(PESequence& s);
static void seqEcho(PESequence& s);
static void seqEnum(PESequence& s);
static PESequence mainSeq(seqMain), pollSeq(seqPoll), exitSeq(seqExit), selfSeq(seqSelf), echoSeq(seqEcho), enumSeq(seqEnum);
static PESequence foreverSeqs[] = { PESequence(seqForever), PESequence(seqForever), PESequence(seqForever),
                                    PESequence(seqForever), PESequence(seqForever), PESequence(seqForever),
                                    PESequence(seqForever), PESequence(seqForever), PESequence(seqForever) };
static_assert(PE_MAX_SEQUENCES < 9, "the test needs one more sequence than there are places");

static void seqMain(PESequence& s) {
    PE_BEGIN(s);
    seqLog += "start,";
    PE_AWAIT(s, 1000, SIG_A);
    seqLog += s.timedOut() ? "timeout," : "gotA,";
    PE_DELAY(s, 100);
    seqLog += "delayed,";
    PE_AWAIT(s, PE_FOREVER, SIG_B, SIG_C);
    seqLog += s.signal() == SIG_B ? "B" : "C";
    seqLog += std::to_string(s.arg().i) + ",";
    PE_AWAIT_ALL(s, 500, SIG_D, SIG_E);
    seqLog += s.timedOut() ? "partial," : "all,";
    PE_END(s);
    seqLog += "end,";
}
static void seqPoll(PESequence& s) {
    PE_BEGIN(s);
    PE_WAIT_UNTIL(s, 300, seqFlag);
    seqLog += s.timedOut() ? "late," : "ready,";
    PE_END(s);
}
static void seqExit(PESequence& s) {
    PE_BEGIN(s);
    seqLog += "x1,";
    if (seqFlag) PE_EXIT(s);
    PE_AWAIT(s, PE_FOREVER, SIG_A);
    seqLog += "x2,";
    PE_END(s);
}
static void seqForever(PESequence& s) {
    PE_BEGIN(s);
    PE_AWAIT(s, PE_FOREVER, SIG_E);
    seqLog += "e,";
    PE_END(s);
}
static void seqSelf(PESequence& s) {
    PE_BEGIN(s);
    seqLog += seqBus->startSequence(s) ? "restarted," : "refused,";
    PE_END(s);
}
static void seqEcho(PESequence& s) {             // emits what it waits for, from inside itself
    PE_BEGIN(s);
    PE_AWAIT(s, PE_FOREVER, SIG_A);
    seqBus->emitNow(SIG_A);
    seqLog += "echo,";
    PE_AWAIT(s, PE_FOREVER, SIG_A);
    seqLog += "second,";
    PE_END(s);
}
static void seqEnum(PESequence& s) {
    PE_BEGIN(s);
    PE_AWAIT(s, 100, Step::Go, Step::Done);
    seqLog += s.signal() == static_cast<SignalId>(Step::Done) ? "done," : (s.timedOut() ? "none," : "go,");
    PE_END(s);
}
#endif

static void test_sequences() {
    printf("sequences: wait for signals, any or all of them, a timeout, a condition\n");
#if PE_ENABLE_SEQUENCES
    resetGlobals(); seqLog.clear(); seqFlag = false;
    PulseEvents events; seqBus = &events;
    CHECK(!mainSeq.isRunning());
    CHECK(events.startSequence(mainSeq));
    CHECK(seqLog == "start," && mainSeq.isRunning());
    CHECK(events.msUntilNext() == 1000);                 // its time limit is the next deadline
    advance(events, 100);
    events.emit(SIG_B); events.update();                     // not what it waits for
    CHECK(seqLog == "start,");
    events.emit(SIG_A, Arg::Int(4)); events.update();
    CHECK(seqLog == "start,gotA,");
    advance(events, 99); CHECK(seqLog == "start,gotA,");
    advance(events, 1);  CHECK(seqLog == "start,gotA,delayed,");
    CHECK(events.msUntilNext() == PE_NO_DEADLINE);       // no time limit now
    events.emit(SIG_C, Arg::Int(7)); events.update();
    CHECK(seqLog == "start,gotA,delayed,C7,");
    events.emit(SIG_E); events.update();
    CHECK(seqLog == "start,gotA,delayed,C7,");       // E alone is not all of them
    events.emit(SIG_E); events.emit(SIG_D); events.update();
    CHECK(seqLog == "start,gotA,delayed,C7,all,end," && !mainSeq.isRunning());

    seqLog.clear();                                  // the same with time running out
    CHECK(events.startSequence(mainSeq));
    advance(events, 999); CHECK(seqLog == "start,");
    advance(events, 1);   CHECK(seqLog == "start,timeout," && mainSeq.timedOut());
    advance(events, 100);
    events.emit(SIG_B, Arg::Int(1)); events.update();
    CHECK(seqLog == "start,timeout,delayed,B1,");
    events.emit(SIG_D); events.update();
    advance(events, 500);
    CHECK(seqLog == "start,timeout,delayed,B1,partial,end,");

    seqLog.clear();                                  // starting again goes back to the top
    events.startSequence(mainSeq); events.startSequence(mainSeq);
    CHECK(seqLog == "start,start,");
    events.stopSequence(mainSeq); CHECK(!mainSeq.isRunning());
    events.emit(SIG_A); events.update();
    CHECK(seqLog == "start,start,");                 // stopped: not carried on

    seqLog.clear(); seqFlag = true;                  // a condition that is already true
    events.startSequence(pollSeq);
    CHECK(seqLog == "ready," && !pollSeq.isRunning());
    seqLog.clear(); seqFlag = false;
    events.startSequence(pollSeq);
    CHECK(pollSeq.isRunning() && events.msUntilNext() <= PE_INPUT_POLL_MS);
    advance(events, 50); CHECK(seqLog.empty());
    seqFlag = true; events.update(); CHECK(seqLog == "ready,");
    seqLog.clear(); seqFlag = false;
    events.startSequence(pollSeq);
    advance(events, 300); CHECK(seqLog == "late,");

    events.reset();                                      // frees the places: there may be only 2
    seqLog.clear(); seqFlag = true;                  // PE_EXIT
    events.startSequence(exitSeq);
    CHECK(seqLog == "x1," && !exitSeq.isRunning());
    seqFlag = false;
    events.startSequence(exitSeq); events.emit(SIG_A); events.update();
    CHECK(seqLog == "x1,x1,x2,");

    seqLog.clear();
    events.startSequence(selfSeq);
    CHECK(seqLog == "refused,");                     // not from inside itself

    events.reset();
    seqLog.clear();                                  // emitting what it waits for, from inside
    events.startSequence(echoSeq); events.emit(SIG_A); events.update();
    CHECK(seqLog == "echo," && echoSeq.isRunning());
    events.emit(SIG_A); events.update();
    CHECK(seqLog == "echo,second,");

    seqLog.clear();                                  // enum class signals
    events.startSequence(enumSeq); events.emitNow(Step::Done);
    CHECK(seqLog == "done,");
    events.startSequence(enumSeq); advance(events, 100);
    CHECK(seqLog == "done,none,");

    resetGlobals(); diagCodes.clear();               // places, and reset()
    PulseEvents p; p.setDiagnosticsCallback(onDiag); seqBus = &p;
    for (int i = 0; i < PE_MAX_SEQUENCES; i++) CHECK(p.startSequence(foreverSeqs[i]));
    CHECK(!p.startSequence(foreverSeqs[PE_MAX_SEQUENCES]) && sawDiag(PE_DIAG_POOL_FULL));
    CHECK(p.startSequence(foreverSeqs[0]));          // starting one again needs no new place
    seqLog.clear(); p.emit(SIG_E); p.update();
    CHECK(seqLog.size() == 2u * PE_MAX_SEQUENCES);   // every one of them went on
    p.startSequence(foreverSeqs[1]); p.reset();
    CHECK(!foreverSeqs[1].isRunning());
    PESequence none(nullptr);
    CHECK(!p.startSequence(none));
#else
    SKIPPED("sequences");
#endif
}

// ---------- channels and mailboxes ----------
struct Pos { float x, y, z; uint8_t tool; };
static PEChannel<Pos, 4> rxChannel;
static int rxSum;
static void drainRx() { Pos p; while (rxChannel.pop(p)) rxSum += p.tool; }

static void test_channels() {
    printf("channels and mailboxes: bigger data passed by copy\n");
    PEChannel<Pos, 3> ch;
    CHECK(ch.isEmpty() && ch.capacity() == 3 && ch.count() == 0);
    for (int i = 0; i < 3; i++) { Pos p = { (float)i, 0, 0, (uint8_t)i }; CHECK(ch.push(p)); }
    Pos extra = { 9, 9, 9, 9 };
    CHECK(!ch.push(extra) && ch.dropped() == 1);     // full: refused and counted
    CHECK(ch.count() == 3 && ch.peak() == 3);
    Pos got;
    CHECK(ch.pop(got) && got.tool == 0);             // oldest first
    CHECK(ch.push(extra));                           // wraps around
    CHECK(ch.pop(got) && got.tool == 1);
    CHECK(ch.pop(got) && got.tool == 2);
    CHECK(ch.pop(got) && got.tool == 9 && got.x == 9.0f);
    CHECK(!ch.pop(got) && ch.isEmpty());
    ch.push(extra); ch.clear();
    CHECK(ch.isEmpty() && ch.peak() == 3);

    resetGlobals(); rxSum = 0;                       // with a signal: push and emit, the slot drains
    PulseEvents events; events.connect(SIG_A, drainRx);
    Pos p1 = { 0, 0, 0, 3 }, p2 = { 0, 0, 0, 4 };
    rxChannel.push(p1); events.emitFromISR(SIG_A);
    rxChannel.push(p2); events.emitFromISR(SIG_A);
    events.update();
    CHECK(rxSum == 7 && rxChannel.isEmpty());

    PEMailbox<Pos> box; Pos v = {};
    CHECK(!box.hasValue() && !box.read(v) && box.version() == 0);
    Pos a = { 1.5f, 2, 3, 4 };
    box.write(a);
    CHECK(box.hasValue() && box.read(v) && v.x == 1.5f && v.tool == 4);
    CHECK(!box.read(v));                             // nothing new since
    Pos b = a; b.tool = 5;
    box.write(a); box.write(b);
    CHECK(box.read(v) && v.tool == 5 && box.version() == 3);   // only the latest counts
    uint16_t mine = 0;                               // a second reader keeps its own place
    CHECK(box.read(v, mine) && !box.read(v, mine));
    for (long i = 0; i < 70000; i++) box.write(b);
    CHECK(box.version() != 0);                       // 0 is skipped when the count wraps
}

// ---------- line commands ----------
#if PE_ENABLE_COMMANDS
static std::string cmdText;
static int cmdHits;
static void onMoveCmd(const char* a) { cmdText = a; cmdHits++; }
static void onStopCmd(const char* a) { cmdText = std::string("stop:") + a; cmdHits++; }
static void onUnknownCmd(const char* a) { cmdText = std::string("unknown:") + a; }
static std::string cmdNames[17];
static PulseEvents* cmdBus;
static void resetCmd(const char*) { cmdBus->reset(); }
#endif

static void test_commands() {
    printf("line commands with arguments\n");
#if PE_ENABLE_COMMANDS
    resetGlobals(); diagCodes.clear(); Serial.in.clear(); cmdText.clear(); cmdHits = 0;
    PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connectString(SIG_A, onMoveCmd); events.connectString(SIG_B, onStopCmd); events.connectString(SIG_C, onUnknownCmd);
    CHECK(events.onCommand(Serial, "move", SIG_A, "move to x y"));
    CHECK(events.onCommand(Serial, F("stop"), SIG_B, F("stop now")));
    CHECK(events.msUntilNext() == PE_INPUT_POLL_MS);     // the stream needs reading
    Serial.in = "MOVE 10 -2.5\n"; events.update();
    CHECK(cmdHits == 1 && cmdText == "10 -2.5");     // names match in any case
    const char* t = cmdText.c_str();
    CHECK(PulseEvents::argCount(t) == 2);
    CHECK(PulseEvents::argInt(t, 0) == 10 && PulseEvents::argFloat(t, 1) == -2.5f);
    CHECK(PulseEvents::argInt(t, 1, -1) == -1);       // not a whole number
    CHECK(PulseEvents::argInt(t, 5, 42) == 42);       // no such part
    CHECK(PulseEvents::argInt("0x1F zz", 0) == 31 && PulseEvents::argInt("0x", 0, 7) == 7);
    CHECK(PulseEvents::argFloat("zz", 0, 1.5f) == 1.5f && PulseEvents::argFloat("", 0, 2.0f) == 2.0f);
    char w[4];
    CHECK(PulseEvents::argWord("alpha beta", 1, w, sizeof(w)) && std::string(w) == "bet");   // cut to fit
    CHECK(!PulseEvents::argWord("alpha", 1, w, sizeof(w)) && !PulseEvents::argWord(nullptr, 0, w, 4));
    CHECK(PulseEvents::argCount(nullptr) == 0 && PulseEvents::argCount("   ") == 0);

    Serial.in = "  stop  \r\n"; events.update();         // spaces, CR LF, no arguments
    CHECK(cmdHits == 2 && cmdText == "stop:");
    Serial.in = "foo bar\n"; events.update();            // unknown, and nobody listens for that
    CHECK(cmdHits == 2 && cmdText == "stop:");
    events.onUnknownCommand(SIG_C);
    Serial.in = "foo bar\n\n\n"; events.update();
    CHECK(cmdText == "unknown:foo bar");
    Serial.in = "mox\bve 3\n"; events.update();          // backspace
    CHECK(cmdHits == 3 && cmdText == "3");

    events.connect(SIG_D, slotAArg);                     // keys stay realtime, even mid-line
    CHECK(events.onKey(Serial, '!', SIG_D));
    Serial.in = "mo!ve 1\n"; events.update();
    CHECK(cntA == 1 && lastArg == '!' && cmdHits == 4 && cmdText == "1");
    events.connect(SIG_E, slotB);                        // with commands, the catch-all key is not used
    CHECK(events.onKey(Serial, 0, SIG_E));
    Serial.in = "xyz\n"; events.update();
    CHECK(cntB == 0 && cmdText == "unknown:xyz");

    Serial.in = std::string(PE_COMMAND_LINE + 5, 'x') + "\nmove 2\n";   // too long: dropped whole
    for (int i = 0; i < 5; i++) events.update();
    CHECK(sawDiag(PE_DIAG_LINE_TOO_LONG) && cmdHits == 5 && cmdText == "2");
    Serial.in = "move 4\nmove 5\nstop\n"; events.update();   // several lines at once
    CHECK(cmdHits == 8 && cmdText == "stop:");

    Print out; events.printCommands(out);
    CHECK(out.buf.find("move") == 0 && out.buf.find("move to x y") != std::string::npos);
    CHECK(out.buf.find("stop now") != std::string::npos);

    resetGlobals(); diagCodes.clear();               // limits
    PulseEvents f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.onCommand(Serial, "", SIG_A) && !f.onCommand(Serial, (const char*)nullptr, SIG_A));
    CHECK(!f.onCommand(Serial, "x", PE_MAX_SIGNALS));
    f.onUnknownCommand(PE_MAX_SIGNALS);
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    for (int i = 0; i < PE_MAX_COMMANDS; i++) { cmdNames[i] = "c" + std::to_string(i); CHECK(f.onCommand(Serial, cmdNames[i].c_str(), SIG_A)); }
    CHECK(!f.onCommand(Serial, "one-more", SIG_A) && sawDiag(PE_DIAG_POOL_FULL));
    Print list; f.printCommands(list);
    CHECK(list.buf.find("c0\n") == 0);               // no help: just the name

    PulseEvents r; cmdBus = &r;                       // a command that resets the bus mid-read
    r.connectString(SIG_A, resetCmd); r.onCommand(Serial, "reset", SIG_A);
    Serial.in = "reset\nreset\n"; r.update();
    CHECK(Serial.in == "reset\n");                  // reading stopped with the bus; no crash
    Serial.in.clear();
#else
    SKIPPED("commands");
#endif
}

// ---------- inputs through a read function ----------
#if PE_ENABLE_INPUTS
static uint8_t expanderPins[8];
static uint16_t expanderAnalog[4];
static int readExpander(uint8_t pin) { return pin >= 100 ? expanderPins[(pin - 100) & 7] : digitalRead(pin); }
static int readExpanderAnalog(uint8_t pin) { return pin >= 200 ? expanderAnalog[(pin - 200) & 3] : analogRead(pin); }
#endif

static void test_input_readers() {
    printf("inputs read through your own function (I/O expanders)\n");
#if PE_ENABLE_INPUTS
    resetGlobals(); resetInputs(); resetAnalog(); turns = turnSum = 0;
    memset(expanderPins, HIGH, sizeof(expanderPins)); memset(g_pinMode, 0, sizeof(g_pinMode));
    PulseEvents events;
    events.setPinReader(readExpander); events.setAnalogReader(readExpanderAnalog);
    events.connect(SIG_A, onClick); events.connect(SIG_B, onHigh); events.connect(SIG_C, onTurn);
    CHECK(events.addButton(101, SIG_A));
    CHECK(g_pinMode[101 & 63] == 0);                 // pinMode() is left to the sketch
    expanderPins[1] = LOW; advance(events, 100); expanderPins[1] = HIGH; advance(events, 40);
    CHECK(clicks == 1 && lastPinArg == 101);
    expanderAnalog[0] = 900;
    CHECK(events.watchAnalog(200, SIG_B, 800, PE_NONE, 700));
    advance(events, 20);
    CHECK(highs == 1 && lastReading == 900);
    CHECK(events.addEncoder(102, 103, SIG_C));
    static const uint8_t forward[4][2] = { { 0, 1 }, { 0, 0 }, { 1, 0 }, { 1, 1 } };
    for (const auto& st : forward) { expanderPins[2] = st[0]; expanderPins[3] = st[1]; events.update(); }
    CHECK(turns == 1 && turnSum == 1);
    CHECK(events.setPressedLevel(101, HIGH) && g_pinMode[101 & 63] == 0);
#else
    SKIPPED("inputs");
#endif
}


// ---------- PLC timers ----------
#if PE_ENABLE_PLC_TIMERS
static std::string plcLog;
static void plcOut(const char* name, Arg a) { plcLog += name; plcLog += std::to_string(a.i) + "@" + std::to_string(g_millis) + ","; }
static void plcB(Arg a) { plcOut("B", a); }
static void plcC(Arg a) { plcOut("C", a); }
static void plcLevel(PulseEvents& events, int on) { events.emit(SIG_A, Arg::Int(on)); events.update(); }
static void plcStart(PulseEvents& events) {
    events.reset(); plcLog.clear(); g_millis = 0;
    events.setDiagnosticsCallback(onDiag);                 // reset() clears it too
    events.connect(SIG_B, plcB); events.connect(SIG_C, plcC);
}
#endif

static void test_plc_timers() {
    printf("PLC timers: on-delay, off-delay, pulse\n");
#if PE_ENABLE_PLC_TIMERS
    resetGlobals(); PulseEvents events; events.setDiagnosticsCallback(onDiag);
    // on-delay: on once the input has stayed on for 100 ms, off at once
    plcStart(events);
    CHECK(events.onDelay(SIG_A, 100, SIG_B, SIG_C));
    plcLevel(events, 1);
    CHECK(events.msUntilNext() == 100);
    advance(events, 99); CHECK(plcLog.empty() && !events.isPlcOn(SIG_B));
    advance(events, 1);  CHECK(plcLog == "B1@100," && events.isPlcOn(SIG_B));
    plcLevel(events, 1); CHECK(plcLog == "B1@100,");                       // on again changes nothing
    plcLevel(events, 0); CHECK(plcLog == "B1@100,C0@100," && !events.isPlcOn(SIG_B));
    plcLevel(events, 1); advance(events, 50); plcLevel(events, 0); advance(events, 200);
    CHECK(plcLog == "B1@100,C0@100,");                                 // too short: never on

    // off-delay: on at once, off once the input has stayed off for 100 ms
    plcStart(events);
    CHECK(events.offDelay(SIG_A, 100, SIG_B, SIG_C));
    plcLevel(events, 1); CHECK(plcLog == "B1@0,");
    plcLevel(events, 0); advance(events, 99); CHECK(plcLog == "B1@0,");
    plcLevel(events, 1); plcLevel(events, 0);                                  // back on in time: the wait starts again
    advance(events, 99); CHECK(plcLog == "B1@0,");
    advance(events, 1);  CHECK(plcLog == "B1@0,C0@199,");

    // pulse: on when the input goes on, off 100 ms later whatever the input does
    plcStart(events);
    CHECK(events.pulse(SIG_A, 100, SIG_B, SIG_C));
    plcLevel(events, 1); CHECK(plcLog == "B1@0,");
    plcLevel(events, 0); plcLevel(events, 1); advance(events, 99); CHECK(plcLog == "B1@0,");
    advance(events, 1);   CHECK(plcLog == "B1@0,C0@100,");
    advance(events, 300); CHECK(plcLog == "B1@0,C0@100,");                 // still on: no second pulse
    plcLevel(events, 0); plcLevel(events, 1); CHECK(plcLog == "B1@0,C0@100,B1@400,");

    // input from a slot; one output signal carrying 1 and 0 feeds another timer
    plcStart(events);
    CHECK(events.onDelay(PE_NONE, 50, SIG_D, SIG_D));
    CHECK(events.offDelay(SIG_D, 30, SIG_B, SIG_C));
    events.setPlcInput(SIG_D, true); advance(events, 50);
    CHECK(plcLog == "B1@50," && events.isPlcOn(SIG_D) && events.isPlcOn(SIG_B));
    events.setPlcInput(SIG_D, false); events.update(); advance(events, 30);
    CHECK(plcLog == "B1@50,C0@80," && !events.isPlcOn(SIG_B));
    CHECK(!events.isPlcOn(SIG_E));                                         // no such timer

    // a full queue holds the output back until there is room
    plcStart(events);
    CHECK(events.pulse(PE_NONE, 10, SIG_B));                               // no outOff
    while (events.queuedEvents() < PE_QUEUE_SIZE) events.emit(SIG_E);
    events.setPlcInput(SIG_B, true);
    CHECK(events.isPlcOn(SIG_B) && plcLog.empty());
    events.update(); CHECK(events.msUntilNext() == 0);                          // still to send
    do events.update(); while (events.queuedEvents());                         // it goes out once there is room
    CHECK(plcLog == "B1@0,");
    advance(events, 20); CHECK(plcLog == "B1@0," && !events.isPlcOn(SIG_B));   // off, with nothing to send

    Print out; events.printSystemState(out);
    CHECK(out.buf.find("plc timers: 1/") != std::string::npos);

    // wrong arguments and a full pool
    plcStart(events); diagCodes.clear();
    CHECK(!events.onDelay(SIG_A, 0, SIG_B) && !events.pulse(SIG_A, 10, 200) && !events.offDelay(200, 10, SIG_B));
    CHECK(!events.onDelay(SIG_A, 10, SIG_B, 200) && !events.onDelay(SIG_A, 0x80000000UL, SIG_B));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    for (int i = 0; i < PE_MAX_PLC_TIMERS; i++) CHECK(events.onDelay(SIG_A, 10, SIG_B));
    CHECK(!events.onDelay(SIG_A, 10, SIG_B) && sawDiag(PE_DIAG_POOL_FULL));
#else
    SKIPPED("PLC timers");
#endif
}

// ---------- keypads ----------
#if PE_ENABLE_KEYPADS
static std::string padLog;
static void padPress(Arg a)   { padLog += (char)a.i; }
static void padRelease(Arg a) { padLog += '^'; padLog += (char)a.i; }
static const uint8_t padRows[4] = { 50, 51, 52, 53 };
static const uint8_t padCols[3] = { 54, 55, 56 };
#endif

static void test_keypads() {
    printf("keypads: rows and columns, debounced, several keys at once\n");
#if PE_ENABLE_KEYPADS
    resetGlobals(); padLog.clear();
    for (uint8_t p = 50; p <= 56; p++) { g_pinLevel[p] = HIGH; g_pinMode[p] = OUTPUT; }
    PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_A, padPress); events.connect(SIG_B, padRelease);
    CHECK(events.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A, SIG_B));
    CHECK(g_pinMode[50] == INPUT_PULLUP && g_pinMode[54] == INPUT);
    CHECK(events.msUntilNext() <= 5);
    mockKeypad(50, 54, true);                                          // 1
    advance(events, 30); CHECK(padLog.empty());                            // not settled for 30 ms yet
    advance(events, 10); CHECK(padLog == "1");
    CHECK(g_pinMode[54] == INPUT && g_pinMode[55] == INPUT);           // columns let go after each scan
    mockKeypad(50, 54, false); advance(events, 10); mockKeypad(50, 54, true); advance(events, 50);
    CHECK(padLog == "1");                                              // a bounce is not a release
    mockKeypad(51, 55, true); mockKeypad(53, 56, true); advance(events, 50);   // 5 and # together
    CHECK(padLog == "15#");
    mockKeypad(50, 54, false); mockKeypad(51, 55, false); mockKeypad(53, 56, false); advance(events, 50);
    CHECK(padLog == "15#^1^5^#");

    PulseEvents quiet;                                                  // no release signal
    quiet.connect(SIG_A, padPress);
    CHECK(quiet.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A));
    padLog.clear();
    mockKeypad(52, 56, true); advance(quiet, 50); mockKeypad(52, 56, false); advance(quiet, 50);
    CHECK(padLog == "9");

    Print out; events.printSystemState(out);
    CHECK(out.buf.find("keypads: 1/") != std::string::npos);

    diagCodes.clear();
    CHECK(!events.addKeypad(padRows, 4, padCols, 3, "123", SIG_A));                  // too few keys
    CHECK(!events.addKeypad(padRows, 0, padCols, 3, "123", SIG_A));
    CHECK(!events.addKeypad(padRows, 4, padCols, 9, "0123456789012345678901234567890123456", SIG_A));   // over 32
    CHECK(!events.addKeypad(nullptr, 4, padCols, 3, "123456789*0#", SIG_A));
    CHECK(!events.addKeypad(padRows, 4, padCols, 3, "123456789*0#", 200));
    CHECK(!events.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A, 200));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    for (int i = 1; i < PE_MAX_KEYPADS; i++) CHECK(events.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A));
    CHECK(!events.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A) && sawDiag(PE_DIAG_POOL_FULL));
#else
    SKIPPED("keypads");
#endif
}

#if PE_ENABLE_KEYPADS
static void padHold(Arg a) { padLog += '!'; padLog += (char)a.i; }
static const uint16_t padLevels[4] = { 1023, 930, 850, 377 };   // A B C *: a pull-down ladder
#endif

static void test_keypad_hold_and_analog() {
    printf("keypads: hold, repeat, and one-pin analog keypads\n");
#if PE_ENABLE_KEYPADS
    resetGlobals(); padLog.clear();
    mockKeyCount() = 0;
    for (uint8_t p = 50; p <= 56; p++) { g_pinLevel[p] = HIGH; g_pinMode[p] = OUTPUT; }
    PulseEvents events; events.setDiagnosticsCallback(onDiag);
    events.connect(SIG_A, padPress); events.connect(SIG_B, padRelease); events.connect(SIG_C, padHold);
    CHECK(events.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A, SIG_B, SIG_C));
    mockKeypad(53, 54, true);                                          // * held
    advance(events, 40); CHECK(padLog == "*");
    advance(events, 700); CHECK(padLog == "*");                            // not yet 800 ms
    advance(events, 110); CHECK(padLog == "*!*");
    advance(events, 2000); CHECK(padLog == "*!*");                         // once only
    mockKeypad(53, 54, false); advance(events, 50); CHECK(padLog == "*!*^*");
    padLog.clear();                                                    // a short press: no hold
    mockKeypad(50, 54, true); advance(events, 300); mockKeypad(50, 54, false); advance(events, 1000);
    CHECK(padLog == "1^1");

    CHECK(events.setKeypadRepeat(SIG_A, "28"));
    CHECK(!events.setKeypadRepeat(SIG_D, "28"));                       // no keypad sends SIG_D
    padLog.clear();
    mockKeypad(50, 55, true);                                          // 2 repeats, never holds
    advance(events, 40); CHECK(padLog == "2");
    advance(events, 500); CHECK(padLog == "22");                           // first repeat after 500 ms
    advance(events, 150); CHECK(padLog == "222");                          // then every 150 ms
    advance(events, 300); CHECK(padLog == "22222");
    mockKeypad(50, 55, false); advance(events, 50);
    CHECK(padLog == "22222^2");
    padLog.clear();                                                    // two keys: the last one repeats
    mockKeypad(50, 54, true); advance(events, 100);
    mockKeypad(52, 55, true); advance(events, 40 + 500);
    CHECK(padLog == "188");
    mockKeypad(52, 55, false); advance(events, 1000);                  // 1 is still down, but was not pressed last
    CHECK(padLog == "188^8");
    mockKeypad(50, 54, false); advance(events, 50);
    events.setRepeatTiming(500, 0);                                    // no repeats: only the press
    padLog.clear();
    mockKeypad(50, 55, true); advance(events, 2000); mockKeypad(50, 55, false); advance(events, 50);
    CHECK(padLog == "2^2");
    CHECK(events.setKeypadRepeat(SIG_A, nullptr));                     // repeats off: 2 holds again
    padLog.clear();
    mockKeypad(50, 55, true); advance(events, 900); mockKeypad(50, 55, false); advance(events, 50);
    CHECK(padLog == "2!2^2");

    // one pin: keys A B C * on A0, 0 with no key
    resetGlobals(); padLog.clear();
    PulseEvents one; one.setDiagnosticsCallback(onDiag);
    one.connect(SIG_A, padPress); one.connect(SIG_B, padRelease); one.connect(SIG_C, padHold);
    g_analogLevel[A0] = 0;
    CHECK(one.addAnalogKeypad(A0, "ABC*", padLevels, 0, SIG_A, SIG_B, SIG_C));
    advance(one, 100); CHECK(padLog.empty());
    g_analogLevel[A0] = 935; advance(one, 20);                         // B, a little off its level
    g_analogLevel[A0] = 1000; advance(one, 10);                         // a bounce reads as A
    g_analogLevel[A0] = 925; advance(one, 20); CHECK(padLog.empty());     // not settled yet
    advance(one, 30); CHECK(padLog == "B");
    g_analogLevel[A0] = 3; advance(one, 50); CHECK(padLog == "B^B");
    g_analogLevel[A0] = 380; advance(one, 900); CHECK(padLog == "B^B*!*");
    g_analogLevel[A0] = 0; advance(one, 50);
    CHECK(one.setKeypadRepeat(SIG_A, "A"));
    padLog.clear();
    g_analogLevel[A0] = 1023; advance(one, 40 + 500 + 150); CHECK(padLog == "AAA");
    g_analogLevel[A0] = 0; advance(one, 50); CHECK(padLog == "AAA^A");

    resetGlobals(); padLog.clear();                                    // a pull-up ladder: no key reads 1023
    static const uint16_t upLevels[3] = { 0, 330, 600 };
    PulseEvents up; up.connect(SIG_A, padPress);
    g_analogLevel[A1] = 1023;
    CHECK(up.addAnalogKeypad(A1, "123", upLevels, 1023, SIG_A));
    advance(up, 100); CHECK(padLog.empty());
    g_analogLevel[A1] = 590; advance(up, 50); g_analogLevel[A1] = 1010; advance(up, 50);
    g_analogLevel[A1] = 10; advance(up, 50);
    CHECK(padLog == "31");

    diagCodes.clear();                                                 // what addAnalogKeypad refuses
    CHECK(!one.addAnalogKeypad(A0, "", padLevels, 0, SIG_A));
    CHECK(!one.addAnalogKeypad(A0, nullptr, padLevels, 0, SIG_A));
    CHECK(!one.addAnalogKeypad(A0, "ABC*", nullptr, 0, SIG_A));
    CHECK(!one.addAnalogKeypad(A0, "0123456789012345678901234567890123456", padLevels, 0, SIG_A));
    CHECK(!one.addAnalogKeypad(A0, "ABC*", padLevels, 0, 200));
    CHECK(!one.addAnalogKeypad(A0, "ABC*", padLevels, 0, SIG_A, SIG_B, 200));
    CHECK(!one.addKeypad(padRows, 4, padCols, 3, "123456789*0#", SIG_A, PE_NONE, 200));
    CHECK(sawDiag(PE_DIAG_BAD_SIGNAL));
    for (int i = 1; i < PE_MAX_KEYPADS; i++) CHECK(one.addAnalogKeypad(A0, "ABC*", padLevels, 0, SIG_A));
    CHECK(!one.addAnalogKeypad(A0, "ABC*", padLevels, 0, SIG_A) && sawDiag(PE_DIAG_POOL_FULL));

    resetGlobals(); padLog.clear();                                    // a full queue drops a repeat or hold, with a report
    PulseEvents busy; busy.setDiagnosticsCallback(onDiag); busy.connect(SIG_A, padPress); busy.connect(SIG_C, padHold);
    CHECK(busy.addAnalogKeypad(A0, "ABC*", padLevels, 0, SIG_A, PE_NONE, SIG_C));
    CHECK(busy.setKeypadRepeat(SIG_A, "A"));
    g_analogLevel[A0] = 1023; advance(busy, 40); CHECK(padLog == "A");
    g_millis += 600;                                                   // a repeat is due, but the queue is full
    while (busy.emit(SIG_D)) {}
    diagCodes.clear(); busy.update(); CHECK(sawDiag(PE_DIAG_QUEUE_FULL) && padLog == "A");
    advance(busy, 50); g_analogLevel[A0] = 0; advance(busy, 50);
    g_analogLevel[A0] = 377; advance(busy, 40); CHECK(padLog == "A*");
    g_millis += 900;                                                   // a hold is due, but the queue is full
    while (busy.emit(SIG_D)) {}
    diagCodes.clear(); busy.update(); CHECK(sawDiag(PE_DIAG_QUEUE_FULL) && padLog == "A*");
    g_analogLevel[A0] = 0; g_analogLevel[A1] = 0;                      // leave the pins as the other tests expect
    CHECK(sawDiag(PE_DIAG_QUEUE_FULL));
#else
    SKIPPED("keypads");
#endif
}

#if PE_ENABLE_WIDE_ARG
static Arg lastWide;
static void wideSlot(Arg a) { lastWide = a; cntA++; }
#endif

static void test_wide_arg() {
    printf("8-byte payload (PE_ENABLE_WIDE_ARG)\n");
#if PE_ENABLE_WIDE_ARG
    resetGlobals(); PulseEvents events; events.connect(SIG_A, wideSlot);
    CHECK(sizeof(Arg) == 8);
    CHECK(Arg().ul == 0);                            // all 8 bytes start at zero
    events.emit(SIG_A, Arg::Pair(-7, 123456)); events.update();
    CHECK(lastWide.xy.x == -7 && lastWide.xy.y == 123456);
    events.emitFromISR(SIG_A, Arg::Long(-1234567890123LL)); events.update();
    CHECK(lastWide.l == -1234567890123LL);
    events.emit(SIG_A, Arg::ULong(0xFEDCBA9876543210ULL)); events.update();
    CHECK(lastWide.ul == 0xFEDCBA9876543210ULL);
    events.emit(SIG_A, Arg::Double(2.718281828)); events.update();
    CHECK(lastWide.d == 2.718281828);
#if PE_ENABLE_SCHEDULING
    events.schedule(SIG_A, 10, Arg::Pair(1, 2)); advance(events, 10);
    CHECK(lastWide.xy.x == 1 && lastWide.xy.y == 2);   // a schedule keeps all 8 bytes
#endif
#if PE_ENABLE_DEBOUNCING
    events.setDebounce(SIG_A, 5);
    events.emit(SIG_A, Arg::Long(42)); events.emit(SIG_A, Arg::Long(1LL << 40)); events.update();
    advance(events, 5);
    CHECK(lastWide.l == (1LL << 40));                // so does a debounce
#endif
#else
    SKIPPED("wide payload");
#endif
}

static const char* ramName(SignalId id) { return id == SIG_A ? "alpha" : nullptr; }
static const __FlashStringHelper* flashName(SignalId id) {
    switch (id) {
        case SIG_A: return F("start");
        case SIG_B: return F("stop");
        default:    return nullptr;
    }
}

static void test_names() {
    printf("signal names for printSystemState, in RAM or flash\n");
    resetGlobals(); PulseEvents events;
    events.connect(SIG_A, slotA); events.connect(SIG_B, slotB); events.connect(SIG_C, slotC);
    events.setNameResolver(flashName);
    Print out; events.printSystemState(out);
    CHECK(out.buf.find("start: 1 slot(s)") != std::string::npos);
    CHECK(out.buf.find("stop: 1 slot(s)") != std::string::npos);
    CHECK(out.buf.find("#2: 1 slot(s)") != std::string::npos);    // no name: its number
    events.setNameResolver(ramName);                     // switching back replaces the flash one
    Print out2; events.printSystemState(out2);
    CHECK(out2.buf.find("alpha: 1 slot(s)") != std::string::npos);
    CHECK(out2.buf.find("start") == std::string::npos);
}

enum class Mode : SignalId { Off, On, Fault };
enum class Other : int { Seven = 7 };                // a different underlying type

static void test_enum_class() {
    printf("enum class signal ids work without casts\n");
    resetGlobals(); PulseEvents events;
    CHECK(events.connect(Mode::On, slotA) != PE_NO_SLOT);
    events.emit(Mode::On); events.update();
    events.emitNow(Mode::On);
    CHECK(events.emitFromISR(Mode::On)); events.update();
    CHECK(cntA == 3);
    events.mute(Mode::On); CHECK(events.isMuted(Mode::On)); events.unmute(Mode::On);
#if PE_ENABLE_SCHEDULING
    events.schedule(Mode::On, 10); advance(events, 10);
    CHECK(cntA == 4 && events.cancelAll(Mode::On) == 0);
#endif
#if PE_ENABLE_DEPENDENCIES
    events.connect(Mode::Fault, slotB);
    events.addEventDependency(Mode::Fault, Mode::Off);
    events.emit(Mode::Fault); events.update(); CHECK(cntB == 0);
    events.satisfyDependency(Mode::Off);
    events.emit(Mode::Fault); events.update(); CHECK(cntB == 1);
#endif
#if PE_ENABLE_WATCHDOGS
    CHECK(events.addWatchdog(Mode::On, Mode::Off, 50, Mode::Fault));
#endif
    events.connect(Other::Seven, slotC); events.emit(Other::Seven); events.update();
    CHECK(cntC == 1);
    CHECK(events.disconnect(Mode::On));
    events.connect(3, slotC); events.emit(3); events.update();  // plain numbers still work
    CHECK(cntC == 2);
}

static void test_peaks() {
    printf("usage peaks\n");
    resetGlobals(); PulseEvents events;
    CHECK(events.peakQueued() == 0 && events.peakSlots() == 0);
    events.connect(SIG_A, slotA); events.connect(SIG_B, slotB); events.connect(SIG_C, slotC);
    events.disconnect(SIG_C);
    CHECK(events.peakSlots() == 3);                      // the most at once, not the 2 now
    for (int i = 0; i < 4; i++) events.emit(SIG_A);
    events.update();
    CHECK(events.queuedEvents() == 0 && events.peakQueued() == 4);
#if PE_ENABLE_SCHEDULING
    events.schedule(SIG_A, 10); events.schedule(SIG_A, 20);
    advance(events, 30);
    CHECK(events.peakScheduled() == 2);
#endif
    events.resetPeaks();                                 // measure again from what is in use now
    CHECK(events.peakQueued() == 0 && events.peakSlots() == 2);
#if PE_ENABLE_SCHEDULING
    CHECK(events.peakScheduled() == 0);
#endif
    for (int i = 0; i < PE_QUEUE_SIZE + 2; i++) events.emitFromISR(SIG_A);
    CHECK(events.peakQueued() == PE_QUEUE_SIZE);         // a full queue peaks at its size
    Print out; events.printSystemState(out);
    CHECK(out.buf.find("  peak 2") != std::string::npos);   // slots
}

static void test_remaining_calls() {
    printf("calls no other test reaches (found by the coverage report)\n");
    resetGlobals(); PulseEvents events;
    CHECK(events.begin());
    events.connect(SIG_A, slotAArg); events.connect(SIG_A, slotA);
    CHECK(events.disconnect(SIG_A, slotAArg));           // the variant for slots that take an Arg
    CHECK(!events.disconnect(SIG_A, slotAArg));
    CHECK(!events.disconnectCtx(SIG_A, ctxSlot, nullptr));
    events.emit(SIG_A, Arg::Int(3)); events.update();
    CHECK(cntA == 1 && lastArg == -999);             // only the plain slot was left
#if PE_ENABLE_CONSTRAINTS
    resetGlobals(); PulseEvents c; c.connect(SIG_A, slotA);
    g_condOK = true;
    c.setSignalConstraints(SIG_A, 100, condFn);      // throttle and condition in one call
    c.emit(SIG_A); c.update();
    g_millis = 50;  c.emit(SIG_A); c.update(); CHECK(cntA == 1);    // throttled
    g_condOK = false;
    g_millis = 200; c.emit(SIG_A); c.update(); CHECK(cntA == 1);    // condition false
    g_condOK = true; c.emit(SIG_A); c.update(); CHECK(cntA == 2);
#endif
#if PE_ENABLE_DEPENDENCIES
    resetGlobals(); PulseEvents d;
    d.addEventDependency(SIG_B, SIG_A);
    CHECK(!d.areDependenciesMet(SIG_B));
    d.satisfyDependency(SIG_A);
    CHECK(d.areDependenciesMet(SIG_B));
    CHECK(d.areDependenciesMet(SIG_C));              // no dependencies at all: met
#endif
#if PE_ENABLE_RECORDING
    resetGlobals(); PulseEvents r; r.connect(SIG_A, slotA);
    r.startRecording(); r.emit(SIG_A); r.update(); r.stopRecording();
    CHECK(r.getRecordingCount() == 1);
    r.clearRecording();
    CHECK(r.getRecordingCount() == 0 && !r.isRecording() && !r.startPlayback());
#endif
}

void run_stress_tests();

int main() {
    test_basic_priority_and_queue();
    test_payload_ctx_method_wildcard();
    test_invalid_ids_and_pool_limits();
    test_scheduler_reuse_and_handles();
    test_handle_reuse();
    test_scheduler_full();
    test_millis_rollover();
    test_long_intervals();
    test_throttle_boot_and_debounce();
    test_condition_and_state_dependency();
    test_dependencies();
    test_blocked_events_dont_trigger_chains();
    test_chain_cycles_and_recursion();
    test_long_sequences();
    test_delayed_chain();
    test_isr_queue();
    test_modify_slots_during_dispatch();
    test_reset_inside_slot();
    test_disconnect_variants();
    test_recording_playback();
    test_hooks();
    test_slow_slot_watch();
    test_perf_and_info();
    test_handles_once_mute();
    test_latest_only();
    test_inputs();
    test_analog();
    test_encoder();
    test_repeat_and_pressed_high();
    test_keys();
    test_every_after();
    test_trace();
    test_last_fired();
    test_urgent();
    test_timer_control();
    test_sequences();
    test_channels();
    test_commands();
    test_input_readers();
    test_plc_timers();
    test_keypads();
    test_keypad_hold_and_analog();
    test_watchdogs();
    test_wide_arg();
    test_names();
    test_enum_class();
    test_ms_until_next();
    test_peaks();
    test_remaining_calls();
    run_stress_tests();
    printf("\n%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
