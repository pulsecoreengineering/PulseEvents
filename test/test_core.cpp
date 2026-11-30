// Host-side tests for SignalSlot.  Build + run:  make -C test
#include <Arduino.h>
#include <string>
#include <vector>
#include "SignalSlot.h"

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
static void advance(SignalSlot& ss, uint32_t ms, uint32_t step = 1) {
    for (uint32_t i = 0; i < ms; i += step) { g_millis += step; ss.update(); }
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
    resetGlobals(); SignalSlot ss;
    ss.connect(SIG_A, lo, 1);
    ss.connect(SIG_A, hi, 9);
    ss.connect(SIG_A, mid, 5);
    ss.connect(SIG_A, mid, 5);                       // equal priority keeps connect order
    ss.emit(SIG_A);
    CHECK(trace.empty());                            // emit() only queues
    CHECK(ss.queuedEvents() == 1);
    ss.update();
#if SS_ENABLE_PRIORITIES
    CHECK(trace == "hi,mid,mid,lo,");
#else
    CHECK(trace == "lo,hi,mid,mid,");                // no priorities: connect order
#endif
    CHECK(ss.queuedEvents() == 0);
}

struct Counter { int total; void onTick(Arg a) { total += a.i; } };
static void ctxSlot(void* c, Arg a) { *static_cast<int*>(c) += a.i; }
static std::vector<int> wildSeen;
static void wildSlot(void*, SignalId id, Arg) { wildSeen.push_back(id); }
static const char* lastStr;
static void strSlot(const char* s) { lastStr = s; }

static void test_payload_ctx_method_wildcard() {
    printf("payload, ctx pointer, member function, wildcard\n");
    resetGlobals(); SignalSlot ss; wildSeen.clear();
    int acc = 0; Counter c = {0};
    ss.connect(SIG_A, slotAArg);
    ss.connectCtx(SIG_B, ctxSlot, &acc);
    ss.connectMethod<Counter, &Counter::onTick>(SIG_C, &c);
    ss.connectAll(wildSlot);
    ss.emit(SIG_A, Arg::Int(-42));
    ss.emit(SIG_B, Arg::Int(7));
    ss.emit(SIG_C, Arg::Int(3));
    ss.emit(SIG_C, Arg::Int(4));
    ss.update();
    CHECK(lastArg == -42);
    CHECK(acc == 7);
    CHECK(c.total == 7);
    CHECK(wildSeen.size() == 4);                     // wildcard is told WHICH signal fired
    CHECK(wildSeen[0] == SIG_A && wildSeen[1] == SIG_B && wildSeen[3] == SIG_C);
    Arg f = Arg::Float(2.5f); CHECK(f.f == 2.5f);

    SignalSlot s2; lastStr = nullptr;               // string payload slot
    s2.connectString(SIG_A, strSlot);
    s2.emit(SIG_A, Arg::Str("hi")); s2.update();
    CHECK(lastStr != nullptr && strcmp(lastStr, "hi") == 0);
}

static void test_invalid_ids_and_pool_limits() {
    printf("invalid ids, pool limits\n");
    resetGlobals(); SignalSlot ss; ss.setDiagnosticsCallback(onDiag);
    CHECK(!ss.emit(SS_MAX_SIGNALS));
    CHECK(sawDiag(SS_DIAG_BAD_SIGNAL));
    CHECK(!ss.connect(250, slotA));
    int ok = 0;
    for (int i = 0; i < SS_MAX_SLOTS + 5; i++) if (ss.connect(SIG_A, slotA)) ok++;
    CHECK(ok == SS_MAX_SLOTS);
    CHECK(sawDiag(SS_DIAG_POOL_FULL));
}

static void test_scheduler_reuse_and_handles() {
    printf("scheduler: slot reuse, stale handles\n");
#if SS_ENABLE_SCHEDULING
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
    int scheduled = 0;
    for (int i = 0; i < 100; i++) {                  // 6x more one-shots than the table size
        SchedHandle h = ss.schedule(SIG_A, 10);
        if (h != SS_INVALID_HANDLE) scheduled++;
        advance(ss, 10);
    }
    CHECK(scheduled == 100);
    CHECK(cntA == 100);

    SchedHandle h1 = ss.schedule(SIG_B, 5);
    advance(ss, 5);                                  // fires, frees the entry
    SchedHandle h2 = ss.schedule(SIG_B, 500);        // reuses the same entry
    CHECK(!ss.cancel(h1));                           // stale handle must NOT cancel h2's entry
    CHECK(ss.cancel(h2));
    CHECK(!ss.cancel(h2));

    resetGlobals(); SignalSlot s2; s2.connect(SIG_A, slotA);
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
#if SS_ENABLE_SCHEDULING
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
    SchedHandle first = ss.schedule(SIG_A, 1);
    advance(ss, 1);                                  // it fires and its entry is free again
    bool clash = false;
    for (int i = 0; i < 300; i++) {                  // an 8-bit generation repeats after 256
        SchedHandle h = ss.schedule(SIG_A, 1);
        if (h == first || h == SS_INVALID_HANDLE) clash = true;
        advance(ss, 1);
    }
    CHECK(!clash);
    SchedHandle live = ss.schedule(SIG_A, 1000);
    CHECK(!ss.cancel(first));                        // the old handle must not stop the live one
    CHECK(ss.cancel(live));
    CHECK(cntA == 301);
#else
    SKIPPED("scheduling");
#endif
}

static void test_scheduler_full() {
    printf("scheduler: a full table is reported\n");
#if SS_ENABLE_SCHEDULING
    resetGlobals(); SignalSlot ss; ss.setDiagnosticsCallback(onDiag);
    for (int i = 0; i < SS_MAX_SCHEDULED; i++) CHECK(ss.schedule(SIG_A, 1000) != SS_INVALID_HANDLE);
    CHECK(ss.schedule(SIG_A, 1000) == SS_INVALID_HANDLE);
    CHECK(sawDiag(SS_DIAG_SCHED_FULL));
#else
    SKIPPED("scheduling");
#endif
}

static void test_millis_rollover() {
    printf("millis() rollover (49-day wrap)\n");
#if SS_ENABLE_SCHEDULING
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
    g_millis = 0xFFFFFF00u;                          // 256 ms before the wrap
    ss.schedule(SIG_A, 0x200);                       // due = 0x100 after wrap
    uint32_t start = g_millis;
    int guard = 0;
    while (cntA == 0 && guard++ < 2000) { g_millis += 1; ss.update(); }
    CHECK(cntA == 1);
    CHECK((uint32_t)(g_millis - start) == 0x200);    // fired exactly on time, not instantly / never

    // repeating across the wrap
    resetGlobals(); SignalSlot s2; s2.connect(SIG_A, slotA);
    g_millis = 0xFFFFFF80u;
    s2.schedule(SIG_A, 50, Arg(), true, 50);
    advance(s2, 400);
    CHECK(cntA == 8);
#else
    SKIPPED("scheduling");
#endif

#if SS_ENABLE_CONSTRAINTS
    // throttle across the wrap
    resetGlobals(); SignalSlot s3; s3.connect(SIG_A, slotA); s3.setThrottle(SIG_A, 100);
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
#if SS_ENABLE_SCHEDULING
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
    ss.schedule(SIG_A, 1000, Arg(), true, 300000UL);     // 1 s, then every 5 minutes
    advance(ss, 301000, 1000);
    CHECK(cntA == 2);                                // at 1 s and 301 s
    advance(ss, 300000, 1000);
    CHECK(cntA == 3);
#else
    SKIPPED("scheduling");
#endif

#if SS_ENABLE_DEPENDENCIES
    resetGlobals(); SignalSlot s2; s2.connect(SIG_A, slotA); s2.connect(SIG_B, slotB);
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
#if SS_ENABLE_CONSTRAINTS
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
    ss.setThrottle(SIG_A, 1000);
    g_millis = 0;
    ss.emit(SIG_A); ss.update();
    CHECK(cntA == 1);                                // first emit after boot passes the throttle
    g_millis = 500; ss.emit(SIG_A); ss.update();
    CHECK(cntA == 1);
    CHECK(ss.getBlockedCount(SIG_A) == 1);
    g_millis = 1000; ss.emit(SIG_A); ss.update();
    CHECK(cntA == 2);
#else
    SKIPPED("throttle");
#endif

#if SS_ENABLE_DEBOUNCING
    resetGlobals(); SignalSlot d; d.connect(SIG_A, slotAArg);
    d.setDebounce(SIG_A, 100);
    g_millis = 0;  d.emit(SIG_A, Arg::Int(1)); d.update();
    g_millis = 30; d.emit(SIG_A, Arg::Int(2)); d.update();
    g_millis = 60; d.emit(SIG_A, Arg::Int(3)); d.update();
    CHECK(cntA == 0);                                // nothing while the burst is going
    g_millis = 159; d.update(); CHECK(cntA == 0);
    g_millis = 160; d.update();
    CHECK(cntA == 1);                                // exactly one, 100 ms after the LAST event
    CHECK(lastArg == 3);                             // carrying the last payload
#if SS_ENABLE_CONSTRAINTS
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
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA); ss.connect(SIG_B, slotB);
#if SS_ENABLE_CONSTRAINTS
    ss.setCondition(SIG_A, condFn);
#endif
#if SS_ENABLE_DEPENDENCIES
    ss.addStateDependency(SIG_B, condFn);
#endif
    const int gatedA = SS_ENABLE_CONSTRAINTS, gatedB = SS_ENABLE_DEPENDENCIES;   // off: events pass
    g_condOK = false;
    ss.emit(SIG_A); ss.emit(SIG_B); ss.update();
    CHECK(cntA == 1 - gatedA && cntB == 1 - gatedB);
    g_condOK = true;
    ss.emit(SIG_A); ss.emit(SIG_B); ss.update();
    CHECK(cntA == 2 - gatedA && cntB == 2 - gatedB);
}

static void test_dependencies() {
    printf("dependencies: consume, timeout, blocked-doesn't-count, manual satisfy\n");
#if SS_ENABLE_DEPENDENCIES
    // consume
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA); ss.connect(SIG_B, slotB);
    CHECK(ss.addEventDependency(SIG_B, SIG_A, 0, true));
    ss.emit(SIG_B); ss.update(); CHECK(cntB == 0);   // prerequisite missing
    ss.emit(SIG_A); ss.update(); CHECK(cntA == 1);
    ss.emit(SIG_B); ss.update(); CHECK(cntB == 1);   // allowed once...
    ss.emit(SIG_B); ss.update(); CHECK(cntB == 1);   // ...then used up
    ss.emit(SIG_A); ss.update();
    ss.emit(SIG_B); ss.update(); CHECK(cntB == 2);

    // non-consuming (default) stays unlocked
    resetGlobals(); SignalSlot s2; s2.connect(SIG_A, slotA); s2.connect(SIG_B, slotB);
    s2.addEventDependency(SIG_B, SIG_A);
    s2.emit(SIG_A); s2.update();
    for (int i = 0; i < 3; i++) { s2.emit(SIG_B); s2.update(); }
    CHECK(cntB == 3);
    s2.unsatisfyDependency(SIG_A);
    s2.emit(SIG_B); s2.update(); CHECK(cntB == 3);
    s2.satisfyDependency(SIG_A);
    s2.emit(SIG_B); s2.update(); CHECK(cntB == 4);

    // timeout
    resetGlobals(); SignalSlot s3; s3.connect(SIG_A, slotA); s3.connect(SIG_B, slotB);
    s3.addEventDependency(SIG_B, SIG_A, 100);
    g_millis = 10; s3.emit(SIG_A); s3.update();
    g_millis = 60; s3.emit(SIG_B); s3.update(); CHECK(cntB == 1);
    g_millis = 200; s3.emit(SIG_B); s3.update(); CHECK(cntB == 1);   // expired

#if SS_ENABLE_CONSTRAINTS
    // an emission blocked by a rule never counts as the prerequisite happening
    resetGlobals(); SignalSlot s4; s4.connect(SIG_A, slotA); s4.connect(SIG_B, slotB);
    s4.setThrottle(SIG_A, 1000);
    s4.addEventDependency(SIG_B, SIG_A, 100);
    g_millis = 0;   s4.emit(SIG_A); s4.update();                    // fires, t=0
    g_millis = 90;  s4.emit(SIG_A); s4.update();                    // throttled: must not refresh the prerequisite
    CHECK(cntA == 1);
    g_millis = 120; s4.emit(SIG_B); s4.update();
    CHECK(cntB == 0);
#endif

    // hybrid
    resetGlobals(); SignalSlot s5; s5.connect(SIG_A, slotA); s5.connect(SIG_B, slotB);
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
#if SS_ENABLE_CHAINS && SS_ENABLE_CONSTRAINTS
    resetGlobals(); SignalSlot ss; ss.connect(SIG_B, slotB);
    ss.setThrottle(SIG_A, 1000);
    SignalId follow[1] = { SIG_B };
    ss.addChain(SIG_A, follow, nullptr, 1);
    g_millis = 0;  ss.emit(SIG_A); ss.update(); CHECK(cntB == 1);
    g_millis = 10; ss.emit(SIG_A); ss.update(); CHECK(cntB == 1);   // throttled A -> chain must not run
#else
    SKIPPED("chains or throttle");
#endif
}

static void test_chain_cycles_and_recursion() {
    printf("cycles: chain A->B->A and self-emitting slot are cut off (no stack overflow)\n");
#if SS_ENABLE_CHAINS
    resetGlobals(); SignalSlot ss; ss.setDiagnosticsCallback(onDiag);
    ss.connect(SIG_A, slotA); ss.connect(SIG_B, slotB);
    SignalId toB[1] = { SIG_B }, toA[1] = { SIG_A };
    ss.addChain(SIG_A, toB, nullptr, 1);
    ss.addChain(SIG_B, toA, nullptr, 1);
    ss.emit(SIG_A);
    for (int i = 0; i < 50; i++) ss.update();        // would spin forever without the depth guard
    CHECK(cntA + cntB <= 2 * (SS_MAX_CHAIN_DEPTH + 1));
    CHECK(cntA >= 1 && cntB >= 1);
    CHECK(sawDiag(SS_DIAG_CHAIN_DEPTH));
    CHECK(ss.queuedEvents() == 0);                   // it terminated
#else
    SKIPPED("chains");
#endif

    // synchronous recursion
    resetGlobals(); SignalSlot s2; s2.setDiagnosticsCallback(onDiag);
    static SignalSlot* pS2; pS2 = &s2;
    struct R { static void self() { cntA++; pS2->emitNow(SIG_A); } };
    s2.connect(SIG_A, R::self);
    s2.emitNow(SIG_A);
    CHECK(cntA == SS_MAX_NESTING + 1);               // the stack guard, not the hop limit
    CHECK(sawDiag(SS_DIAG_CHAIN_DEPTH));
}

static SignalSlot* gSeq;
#if SS_MAX_SIGNALS >= 12
static int seqSteps;
static void seqStep(void* next, Arg) { seqSteps++; if ((intptr_t)next < 12) gSeq->emit((SignalId)(intptr_t)next); }
#endif
static void selfEmit() { cntA++; gSeq->emit(SIG_A); }
static int selfCount;
static void countedSelfEmit() { if (++selfCount < 12) gSeq->emit(SIG_A); }

static void test_long_sequences() {
    printf("long emit sequences run to the end, queued cycles are still cut off\n");
#if SS_MAX_SIGNALS >= 12
    resetGlobals(); SignalSlot ss; gSeq = &ss; seqSteps = 0; ss.setDiagnosticsCallback(onDiag);
    for (intptr_t i = 0; i < 12; i++) ss.connectCtx((SignalId)i, seqStep, (void*)(i + 1));
    ss.emit(0);
    for (int i = 0; i < 5; i++) ss.update();
    CHECK(seqSteps == 12);                           // the nesting limit (8) must not apply to queued hops
    CHECK(!sawDiag(SS_DIAG_CHAIN_DEPTH));
#endif

    resetGlobals(); SignalSlot s1; gSeq = &s1; selfCount = 0; s1.setDiagnosticsCallback(onDiag);
    s1.connect(SIG_A, countedSelfEmit);              // same hop count with one signal
    s1.emit(SIG_A);
    for (int i = 0; i < 5; i++) s1.update();
    CHECK(selfCount == 12);
    CHECK(!sawDiag(SS_DIAG_CHAIN_DEPTH));

    resetGlobals(); SignalSlot s2; gSeq = &s2; s2.setDiagnosticsCallback(onDiag);
    s2.connect(SIG_A, selfEmit);
    s2.emit(SIG_A);
    for (int i = 0; i < 50; i++) s2.update();
    CHECK(cntA == SS_MAX_CHAIN_DEPTH + 1);
    CHECK(sawDiag(SS_DIAG_CHAIN_DEPTH));
    CHECK(s2.queuedEvents() == 0);
}

static void test_delayed_chain() {
    printf("chain with delays\n");
#if SS_ENABLE_CHAINS
    resetGlobals(); SignalSlot ss;
    ss.connect(SIG_B, slotB); ss.connect(SIG_C, slotC);
    SignalId seq[2] = { SIG_B, SIG_C }; uint16_t d[2] = { 0, 100 };
    ss.addChain(SIG_A, seq, d, 2);
    ss.emit(SIG_A); ss.update();
    CHECK(cntB == 1 && cntC == 0);                   // B was queued behind A and drained in the same update (no recursion)
    advance(ss, 99); CHECK(cntC == 0);
    advance(ss, 2);  CHECK(cntC == 1);
#else
    SKIPPED("chains");
#endif
}

static void test_isr_queue() {
    printf("ISR path: ordering, overflow accounting, update budget\n");
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotAArg);
    for (int i = 0; i < SS_QUEUE_SIZE; i++) CHECK(ss.emitFromISR(SIG_A, Arg::Int(i)));
    CHECK(!ss.emitFromISR(SIG_A, Arg::Int(99)));     // full
    CHECK(ss.droppedEvents() == 1);
    CHECK(ss.queuedEvents() == SS_QUEUE_SIZE);
    ss.update();                                     // budget limits one update's work
    const int firstBatch = SS_QUEUE_SIZE < SS_MAX_EVENTS_PER_UPDATE ? SS_QUEUE_SIZE : SS_MAX_EVENTS_PER_UPDATE;
    CHECK(cntA == firstBatch);
    CHECK(lastArg == firstBatch - 1);                // FIFO order preserved
    while (ss.queuedEvents()) ss.update();
    CHECK(cntA == SS_QUEUE_SIZE);
    CHECK(!ss.emitFromISR(200));                     // bad id from ISR: rejected, no callback
}

static SignalSlot* gSS;
static void selfDisconnect() { trace += "self,"; gSS->disconnect(SIG_A, selfDisconnect); }
static void addDuringDispatch() { trace += "adder,"; gSS->connect(SIG_A, hi, 9); }
static void disconnectLo() { trace += "first,"; gSS->disconnect(SIG_A, lo); }

static void test_modify_slots_during_dispatch() {
    printf("connect/disconnect from inside a slot is safe\n");
    resetGlobals(); SignalSlot ss; gSS = &ss;
    ss.connect(SIG_A, selfDisconnect, 9);
    ss.connect(SIG_A, lo, 1);
    ss.emit(SIG_A); ss.update();
    CHECK(trace == "self,lo,");                       // later slot still runs, none skipped
    trace.clear();
    ss.emit(SIG_A); ss.update();
    CHECK(trace == "lo,");

    resetGlobals(); SignalSlot s2; gSS = &s2;
    s2.connect(SIG_A, addDuringDispatch, 5);
    s2.emit(SIG_A); s2.update();
    CHECK(trace == "adder,");                        // new slot waits for the next event
    trace.clear();
    s2.disconnect(SIG_A, addDuringDispatch);         // stop adding more
    s2.emit(SIG_A); s2.update();
    CHECK(trace == "hi,");                           // and it was inserted in priority order

    resetGlobals(); SignalSlot s3; gSS = &s3;
    s3.connect(SIG_A, disconnectLo, 9);
    s3.connect(SIG_A, lo, 1);
    s3.emit(SIG_A); s3.update();
    CHECK(trace == "first,");                        // a slot removed by an earlier slot does not run
}

static SignalSlot* gReset;
static void resetFromSlot() { trace += "reset,"; gReset->reset(); }
static void afterReset()    { trace += "after,"; }

static void test_reset_inside_slot() {
    printf("reset() from inside a slot waits for the event to finish\n");
    resetGlobals(); SignalSlot ss; gReset = &ss;
    ss.connect(SIG_A, resetFromSlot, 9);
    ss.connect(SIG_A, afterReset, 1);
    ss.connect(SIG_B, slotB);
    ss.emit(SIG_A); ss.emit(SIG_B);
    ss.update();
    CHECK(trace == "reset,after,");                  // the rest of the event still ran
    CHECK(cntB == 0);                                // queued B was cleared with everything else
    CHECK(ss.queuedEvents() == 0);
    ss.connect(SIG_C, slotC);
    ss.emit(SIG_C); ss.update();
    CHECK(cntC == 1);                                // the bus still dispatches
    ss.emit(SIG_A); ss.update();
    CHECK(trace == "reset,after,");                  // connections made before the reset are gone
}

static void test_disconnect_variants() {
    printf("disconnect variants\n");
    resetGlobals(); SignalSlot ss;
    int tag = 0;
    ss.connect(SIG_A, slotA); ss.connect(SIG_A, slotAArg); ss.connectCtx(SIG_A, ctxSlot, &tag); ss.connect(SIG_B, slotB);
    CHECK(ss.disconnect(SIG_A, slotA));
    CHECK(!ss.disconnect(SIG_A, slotA));
    CHECK(ss.disconnectCtx(SIG_A, ctxSlot, &tag));
    ss.emit(SIG_A, Arg::Int(1)); ss.update();
    CHECK(cntA == 1);                                // only the Arg slot remains
    CHECK(ss.disconnect(SIG_A));
    CHECK(!ss.disconnect(SIG_A));
    ss.emit(SIG_A); ss.emit(SIG_B); ss.update();
    CHECK(cntA == 1 && cntB == 1);
}

static void test_recording_playback() {
    printf("recording + NON-BLOCKING playback, payload copied by value\n");
#if SS_ENABLE_RECORDING
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotAArg);
    g_millis = 1000;
    ss.startRecording();
    CHECK(ss.isRecording());
    { int32_t temp = 11; ss.emit(SIG_A, Arg::Int(temp)); temp = 0; }      // source variable goes away
    ss.update();
    g_millis = 1100; ss.emit(SIG_A, Arg::Int(22)); ss.update();
    g_millis = 1250; ss.emit(SIG_A, Arg::Int(33)); ss.update();
    ss.stopRecording();
    CHECK(ss.getRecordingCount() == 3);
    CHECK(cntA == 3);

    cntA = 0; lastArg = -999;
    g_millis = 5000;
    CHECK(ss.startPlayback(1.0f));
    ss.update();                                     // returns immediately: playback never blocks
    CHECK(cntA == 0 || cntA == 1);
    int before = cntA;
    g_millis = 5000; ss.update(); CHECK(cntA == before);
    g_millis = 5100; ss.update(); ss.update(); CHECK(cntA == 2 && lastArg == 22);
    g_millis = 5249; ss.update(); ss.update(); CHECK(cntA == 2);
    g_millis = 5250; ss.update(); ss.update(); CHECK(cntA == 3 && lastArg == 33);
    CHECK(!ss.isPlaying());
    CHECK(ss.getRecordingCount() == 3);              // playback did not re-record itself

    // 2x speed
    cntA = 0; g_millis = 9000;
    ss.startPlayback(2.0f);
    g_millis = 9125; ss.update(); ss.update(); CHECK(cntA == 3);

    // half speed in 1/256 steps: the gaps of 100 and 250 ms become 200 and 500 ms
    cntA = 0; g_millis = 20000;
    CHECK(ss.startPlaybackScaled(128));
    ss.update();
    g_millis = 20199; ss.update(); CHECK(cntA == 1);
    g_millis = 20200; ss.update(); ss.update(); CHECK(cntA == 2);
    g_millis = 20499; ss.update(); CHECK(cntA == 2);
    g_millis = 20500; ss.update(); ss.update(); CHECK(cntA == 3);

    // 1.5x: 100 and 250 ms become 66 and 166 ms (rounded down, as before)
    cntA = 0; g_millis = 30000;
    CHECK(ss.startPlayback(1.5f));
    ss.update();
    g_millis = 30066; ss.update(); ss.update(); CHECK(cntA == 2);
    g_millis = 30165; ss.update(); CHECK(cntA == 2);
    g_millis = 30166; ss.update(); ss.update(); CHECK(cntA == 3);

    CHECK(!ss.startPlayback(0.0f));                  // speeds that cannot play
    CHECK(!ss.startPlayback(-1.0f));
    CHECK(!ss.startPlayback(256.0f));
    CHECK(!ss.startPlaybackScaled(0));
#else
    SKIPPED("recording");
#endif
}

#if SS_ENABLE_HOOKS
static bool hookBlocked = false; static int afterCount = 0;
static bool beforeHook(SignalId id, Arg& a) { if (hookBlocked) return false; if (id == SIG_A) a.i *= 2; return true; }
static void afterHook(SignalId, Arg) { afterCount++; }
#endif

static void test_hooks() {
    printf("before/after hooks\n");
#if SS_ENABLE_HOOKS
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotAArg);
    afterCount = 0; hookBlocked = false;
    ss.setBeforeHook(beforeHook); ss.setAfterHook(afterHook);
    ss.emit(SIG_A, Arg::Int(21)); ss.update();
    CHECK(lastArg == 42 && afterCount == 1);
    hookBlocked = true;
    ss.emit(SIG_A, Arg::Int(1)); ss.update();
    CHECK(cntA == 1 && afterCount == 1);
#else
    SKIPPED("hooks");
#endif
}

#if SS_ENABLE_SLOW_WATCH
static void slowSlot() { g_millis += 50; }
#endif

static void test_slow_slot_watch() {
    printf("slow-slot watch (detect-only)\n");
#if SS_ENABLE_SLOW_WATCH
    resetGlobals(); SignalSlot ss; ss.setDiagnosticsCallback(onDiag);
    ss.connect(SIG_A, slowSlot); ss.connect(SIG_B, slotB);
    ss.setSlowSlotThreshold(10);
    ss.emit(SIG_B); ss.update();
    CHECK(!ss.wasSlowSlotDetected());
    ss.emit(SIG_A); ss.update();
    CHECK(ss.wasSlowSlotDetected());
    SignalId id; uint32_t ms; ss.getLastSlowSlot(id, ms);
    CHECK(id == SIG_A && ms == 50);
    CHECK(sawDiag(SS_DIAG_SLOW_SLOT));
#else
    SKIPPED("slow-slot watch");
#endif
}

static void test_perf_and_info() {
    printf("performance stats, printSystemState, getFreeRAM portability\n");
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
#if SS_ENABLE_PERFORMANCE
    ss.enablePerformanceMonitoring(true);
    g_micros_step = 7;
    for (int i = 0; i < 5; i++) { ss.emit(SIG_A); ss.update(); }
    uint16_t n; uint32_t avg;
    CHECK(ss.getStats(SIG_A, n, avg) && n == 5 && avg > 0);
    CHECK(!ss.getStats(200, n, avg));
#else
    SKIPPED("performance stats");
#endif
    Print out; ss.printSystemState(out);
    CHECK(out.buf.find("slots: 1/") != std::string::npos);
    CHECK(out.buf.find("#0: 1 slot(s)") != std::string::npos);
    CHECK(SignalSlot::getFreeRAM() == 0);            // host: "unknown"
}

#if SS_ENABLE_WATCHDOGS
static int faults; static uint32_t faultArg, faultAt;
static void onFault(Arg a) { faults++; faultArg = a.u; faultAt = g_millis; }
#endif

static void test_watchdogs() {
    printf("watchdog: B must follow A in time, heartbeat, fault once\n");
#if SS_ENABLE_WATCHDOGS
    // A starts the wait, B in time stops it
    resetGlobals(); faults = 0; SignalSlot ss; ss.setDiagnosticsCallback(onDiag);
    ss.connect(SIG_C, onFault);
    CHECK(ss.addWatchdog(SIG_A, SIG_B, 100, SIG_C));
    CHECK(!ss.isWatchdogArmed(SIG_B));
    ss.emit(SIG_A); ss.update();
    CHECK(ss.isWatchdogArmed(SIG_B));
    advance(ss, 50);
    ss.emit(SIG_B); ss.update();
    CHECK(!ss.isWatchdogArmed(SIG_B));
    advance(ss, 200);
    CHECK(faults == 0);

    // A without B: one fault, 100 ms after A, carrying B's id
    ss.emit(SIG_A); ss.update();
    uint32_t armedAt = g_millis;
    advance(ss, 99); CHECK(faults == 0);
    advance(ss, 1);  CHECK(faults == 1);
    CHECK(faultArg == SIG_B && faultAt - armedAt == 100);
    CHECK(sawDiag(SS_DIAG_WATCHDOG));
    advance(ss, 500); CHECK(faults == 1);           // fires once, then waits for the next A
    ss.emit(SIG_B); ss.update();                     // a late B does nothing
    CHECK(faults == 1 && !ss.isWatchdogArmed(SIG_B));

    // heartbeat: trigger == expected
    resetGlobals(); faults = 0; SignalSlot hb;
    hb.connect(SIG_C, onFault);
    hb.addWatchdog(SIG_A, SIG_A, 100, SIG_C);
    for (int i = 0; i < 10; i++) { hb.emit(SIG_A); hb.update(); advance(hb, 60); }
    CHECK(faults == 0);                              // beats every 60 ms keep it quiet
    uint32_t lastBeat = g_millis - 60;
    advance(hb, 60);
    CHECK(faults == 1 && faultAt - lastBeat == 100); // the missing beat is reported once
    advance(hb, 500); CHECK(faults == 1);

    // manual arm/disarm, e.g. expect a first heartbeat after boot
    resetGlobals(); faults = 0; SignalSlot m;
    m.connect(SIG_C, onFault);
    m.addWatchdog(SIG_A, SIG_B, 100, SIG_C);
    m.armWatchdog(SIG_B);
    CHECK(m.isWatchdogArmed(SIG_B));
    m.disarmWatchdog(SIG_B);
    advance(m, 300); CHECK(faults == 0);
    m.armWatchdog(SIG_B);
    advance(m, 100); CHECK(faults == 1);

#if SS_ENABLE_CONSTRAINTS
    // a trigger blocked by a rule does not start the wait
    resetGlobals(); faults = 0; SignalSlot b;
    b.connect(SIG_C, onFault);
    b.addWatchdog(SIG_A, SIG_B, 100, SIG_C);
    b.setCondition(SIG_A, condFn); g_condOK = false;
    b.emit(SIG_A); b.update();
    advance(b, 300);
    CHECK(faults == 0 && !b.isWatchdogArmed(SIG_B));
#endif

    // queue full at the deadline: the fault waits for room instead of being lost
    resetGlobals(); faults = 0; SignalSlot q;
    q.connect(SIG_C, onFault);
    q.addWatchdog(SIG_A, SIG_B, 10, SIG_C);
    q.emit(SIG_A); q.update();
    g_millis += 10;
    for (int i = 0; i < SS_QUEUE_SIZE; i++) q.emitFromISR(SIG_D);
    q.update();                                      // deadline passed, queue was full
    CHECK(faults == 0 && q.isWatchdogArmed(SIG_B));
    while (q.queuedEvents()) q.update();             // the fault queues behind the others
    q.update();
    CHECK(faults == 1 && !q.isWatchdogArmed(SIG_B));

    // deadline across the 49-day millis() wrap
    resetGlobals(); faults = 0; SignalSlot w;
    w.connect(SIG_C, onFault);
    w.addWatchdog(SIG_A, SIG_B, 100, SIG_C);
    g_millis = 0xFFFFFFC0u;
    w.emit(SIG_A); w.update();
    advance(w, 99); CHECK(faults == 0);
    advance(w, 1);  CHECK(faults == 1);

    // bad arguments and a full table
    resetGlobals(); SignalSlot f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.addWatchdog(SIG_A, SIG_B, 0, SIG_C));
    CHECK(!f.addWatchdog(SS_MAX_SIGNALS, SIG_B, 10, SIG_C));
    for (int i = 0; i < SS_MAX_WATCHDOGS; i++) CHECK(f.addWatchdog(SIG_A, SIG_B, 10, SIG_C));
    CHECK(!f.addWatchdog(SIG_A, SIG_B, 10, SIG_C));
    CHECK(sawDiag(SS_DIAG_POOL_FULL));
#else
    SKIPPED("watchdogs");
#endif
}

static void test_ms_until_next() {
    printf("msUntilNext: time until the next timed work\n");
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA);
    CHECK(ss.msUntilNext() == SS_NO_DEADLINE);       // nothing pending
    ss.emit(SIG_A);
    CHECK(ss.msUntilNext() == 0);                    // queued: update now
    ss.update();
#if SS_ENABLE_SCHEDULING
    ss.schedule(SIG_A, 500); ss.schedule(SIG_B, 200);
    CHECK(ss.msUntilNext() == 200);                  // the nearest one
    g_millis += 150; CHECK(ss.msUntilNext() == 50);
    g_millis += 100; CHECK(ss.msUntilNext() == 0);   // overdue: update now
    ss.update();
    CHECK(ss.msUntilNext() == 250);                  // SIG_A at 500, now 250
    ss.cancelAll(SIG_A);
    CHECK(ss.msUntilNext() == SS_NO_DEADLINE);
#endif
#if SS_ENABLE_DEBOUNCING
    ss.setDebounce(SIG_C, 30);
    ss.emit(SIG_C); ss.update();                     // waiting in the debounce
    CHECK(ss.msUntilNext() == 30);
    g_millis += 30; ss.update();
    CHECK(ss.msUntilNext() == SS_NO_DEADLINE);
#endif
#if SS_ENABLE_WATCHDOGS
    ss.addWatchdog(SIG_D, SIG_E, 1000, SIG_C);
    ss.emit(SIG_D); ss.update();
    CHECK(ss.msUntilNext() == 1000);
    ss.disarmWatchdog(SIG_E);
    CHECK(ss.msUntilNext() == SS_NO_DEADLINE);
#endif
#if SS_ENABLE_RECORDING
    g_millis = 10000; ss.startRecording();
    ss.emit(SIG_A); ss.update();
    g_millis += 100; ss.emit(SIG_A); ss.update();
    ss.stopRecording();
    g_millis += 1000; ss.startPlayback(1.0f);
    CHECK(ss.msUntilNext() == 0);                    // first recorded event is due at once
    ss.update();
    CHECK(ss.msUntilNext() == 100);
    g_millis += 40; CHECK(ss.msUntilNext() == 60);
    ss.stopPlayback();
    CHECK(ss.msUntilNext() == SS_NO_DEADLINE);
#endif
}

static SignalSlot* gOnce;
static void onceReEmits() { cntA++; gOnce->emitNow(SIG_A); }

static void test_handles_once_mute() {
    printf("slot handles, connectOnce, mute\n");
    resetGlobals(); SignalSlot ss;
    SlotHandle h1 = ss.connect(SIG_A, slotA);
    SlotHandle h2 = ss.connect(SIG_A, slotAArg);
    CHECK(h1 != SS_NO_SLOT && h2 != SS_NO_SLOT && h1 != h2);
    CHECK(ss.disconnectSlot(h1));
    CHECK(!ss.disconnectSlot(h1));                   // already gone
    CHECK(!ss.disconnectSlot(SS_NO_SLOT));
    ss.emit(SIG_A, Arg::Int(5)); ss.update();
    CHECK(cntA == 1 && lastArg == 5);                // only the Arg slot ran
    CHECK(ss.connect(SS_MAX_SIGNALS, slotA) == SS_NO_SLOT);

    // a handle still finds its slot after other slots moved around it
    SlotHandle h3 = ss.connect(SIG_B, slotB, 1);
    ss.connect(SIG_B, slotC, 9);                     // inserted in front of it
    ss.disconnect(SIG_A);                            // removed behind it
    CHECK(ss.disconnectSlot(h3));
    ss.emit(SIG_B); ss.update();
    CHECK(cntB == 0 && cntC == 1);

    // connectOnce runs once, then is gone
    resetGlobals(); SignalSlot o;
    CHECK(o.connectOnce(SIG_A, slotA) != SS_NO_SLOT);
    o.connect(SIG_A, slotB);
    for (int i = 0; i < 3; i++) { o.emit(SIG_A); o.update(); }
    CHECK(cntA == 1 && cntB == 3);
    o.connectOnce(SIG_C, slotAArg);
    o.emit(SIG_C, Arg::Int(9)); o.emit(SIG_C, Arg::Int(10)); o.update();
    CHECK(cntA == 2 && lastArg == 9);                // the second event finds it gone

    // a once slot that emits its own signal synchronously still runs once
    resetGlobals(); SignalSlot r; gOnce = &r;
    r.connectOnce(SIG_A, onceReEmits);
    r.emitNow(SIG_A);
    CHECK(cntA == 1);

    // a once slot can be cancelled by its handle before it fires
    resetGlobals(); SignalSlot c;
    SlotHandle hc = c.connectOnce(SIG_A, slotA);
    CHECK(c.disconnectSlot(hc));
    c.emit(SIG_A); c.update();
    CHECK(cntA == 0);

    // mute: events are accepted but nothing fires until unmute
    resetGlobals(); SignalSlot m; m.connect(SIG_A, slotA); m.connect(SIG_B, slotB);
    m.mute(SIG_A);
    CHECK(m.isMuted(SIG_A) && !m.isMuted(SIG_B));
    CHECK(m.emit(SIG_A));
    m.emit(SIG_B); m.update();
    m.emitNow(SIG_A);
    CHECK(cntA == 0 && cntB == 1);
#if SS_ENABLE_CONSTRAINTS
    CHECK(m.getBlockedCount(SIG_A) == 2);
#endif
    Print out; m.printSystemState(out);
    CHECK(out.buf.find("muted") != std::string::npos);
    m.unmute(SIG_A);
    m.emit(SIG_A); m.update();
    CHECK(cntA == 1 && !m.isMuted(SIG_A));
    m.mute(SS_MAX_SIGNALS);                          // out of range: ignored
    CHECK(!m.isMuted(SS_MAX_SIGNALS));
}

static void test_latest_only() {
    printf("keep only the latest event of a signal\n");
    resetGlobals(); SignalSlot ss; wildSeen.clear();
    ss.connect(SIG_A, slotAArg); ss.connect(SIG_B, slotB);
    ss.setLatestOnly(SIG_A);
    CHECK(ss.isLatestOnly(SIG_A) && !ss.isLatestOnly(SIG_B));
    for (int i = 1; i <= 20; i++) CHECK(ss.emitFromISR(SIG_A, Arg::Int(i)));   // far more than fit
    ss.emit(SIG_B);
    CHECK(ss.queuedEvents() == 2 && ss.droppedEvents() == 0);
    ss.update();
    CHECK(cntA == 1 && lastArg == 20 && cntB == 1);  // one event, newest value

    // the waiting event keeps its place in the queue
    resetGlobals(); SignalSlot o; wildSeen.clear();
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

#if SS_ENABLE_INPUTS
static int clicks, longs, doubles; static uint32_t lastPinArg, lastInputAt;
static void onClick(Arg a)  { clicks++;  lastPinArg = a.u; lastInputAt = g_millis; }
static void onLong(Arg a)   { longs++;   lastPinArg = a.u; lastInputAt = g_millis; }
static void onDouble(Arg a) { doubles++; lastPinArg = a.u; lastInputAt = g_millis; }
static void setPin(uint8_t p, int level) { g_pinLevel[p] = (uint8_t)level; }
static void resetInputs() { clicks = longs = doubles = 0; lastPinArg = lastInputAt = 0; memset(g_pinLevel, HIGH, sizeof(g_pinLevel)); }
#endif

static void test_inputs() {
    printf("inputs: watched pins and buttons (debounce, click, long press, double click)\n");
#if SS_ENABLE_INPUTS
    // A level change counts once it has held for 30 ms; one update is needed to
    // notice it, so the event comes 31 ms after the pin settles.
    resetGlobals(); resetInputs(); SignalSlot ss;
    ss.connect(SIG_A, slotAArg);
    CHECK(ss.watchPin(3, SIG_A));
    advance(ss, 100); CHECK(cntA == 0);              // no event for the level it started at
    setPin(3, LOW); advance(ss, 3); setPin(3, HIGH); advance(ss, 3); setPin(3, LOW);   // bounce
    uint32_t settled = g_millis;
    advance(ss, 30); CHECK(cntA == 0);
    advance(ss, 1);  CHECK(cntA == 1 && lastArg == LOW && g_millis - settled == 31);
    setPin(3, HIGH); advance(ss, 31);
    CHECK(cntA == 2 && lastArg == HIGH);
    setPin(3, LOW); advance(ss, 10); setPin(3, HIGH); advance(ss, 100);
    CHECK(cntA == 2);                                // a 10 ms glitch is ignored
    CHECK(!ss.watchPin(4, SS_MAX_SIGNALS));

    // click and long press
    resetGlobals(); resetInputs(); SignalSlot b;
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
    resetGlobals(); resetInputs(); SignalSlot d;
    d.connect(SIG_A, onClick); d.connect(SIG_C, onDouble);
    d.addButton(6, SIG_A, SS_NONE, SIG_C);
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
    resetGlobals(); resetInputs(); SignalSlot f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.addButton(7, SS_MAX_SIGNALS));
    CHECK(f.msUntilNext() == SS_NO_DEADLINE);
    for (int i = 0; i < SS_MAX_INPUTS; i++) CHECK(f.watchPin((uint8_t)(10 + i), SIG_A));
    CHECK(!f.addButton(7, SIG_A));
    CHECK(sawDiag(SS_DIAG_POOL_FULL));
    CHECK(f.msUntilNext() == SS_INPUT_POLL_MS);
#else
    SKIPPED("inputs");
#endif
}

#if SS_ENABLE_INPUTS
static int highs, lows; static uint32_t lastReading;
static void onHigh(Arg a) { highs++; lastReading = a.u; }
static void onLow(Arg a)  { lows++;  lastReading = a.u; }
static void resetAnalog() { highs = lows = 0; lastReading = 0; memset(g_analogLevel, 0, sizeof(g_analogLevel)); }
#endif

static void test_analog() {
    printf("analog pins: two levels with a gap, an average, change tracking\n");
#if SS_ENABLE_INPUTS
    resetGlobals(); resetInputs(); resetAnalog();
    SignalSlot ss; ss.connect(SIG_A, onHigh); ss.connect(SIG_B, onLow);
    g_analogLevel[A0] = 750;                         // between the levels at the start
    CHECK(ss.watchAnalog(A0, SIG_A, 800, SIG_B, 700));
    advance(ss, 1000); CHECK(highs == 0 && lows == 0);
    // Read every 10 ms; each reading moves the average 1/8 of the way: 768, 785, 799, 812
    g_analogLevel[A0] = 900;
    advance(ss, 30); CHECK(highs == 0);
    advance(ss, 10); CHECK(highs == 1 && lastReading == 812);
    advance(ss, 1000); CHECK(highs == 1);            // still above: no repeat
    for (int i = 0; i < 50; i++) { g_analogLevel[A0] = (uint16_t)(i & 1 ? 790 : 810); advance(ss, 10); }
    CHECK(highs == 1 && lows == 0);                  // wobbling around 800 fires nothing
    g_analogLevel[A0] = 600; advance(ss, 300);
    CHECK(lows == 1 && lastReading < 700 && highs == 1);
    advance(ss, 500);                                // settled at 600
    g_analogLevel[A0] = 1023; advance(ss, 10);       // one wild reading: 600 + 423 / 8 = 652
    g_analogLevel[A0] = 600;  advance(ss, 300);
    CHECK(highs == 1 && lows == 1);

    // Already above at the start: told at the first reading
    resetGlobals(); resetAnalog(); SignalSlot b; b.connect(SIG_A, onHigh); b.connect(SIG_B, onLow);
    g_analogLevel[A1] = 900;
    b.watchAnalog(A1, SIG_A, 800, SIG_B, 700);
    advance(b, 9);  CHECK(highs == 0);
    advance(b, 1);  CHECK(highs == 1 && lastReading == 900);

    // No signal for the low side: falling below is still noted, so the next rise fires
    resetGlobals(); resetAnalog(); SignalSlot c; c.connect(SIG_A, onHigh);
    g_analogLevel[A2] = 100;
    c.watchAnalog(A2, SIG_A, 800, SS_NONE, 700);
    advance(c, 100); CHECK(highs == 0);
    g_analogLevel[A2] = 1000; advance(c, 300); CHECK(highs == 1);
    g_analogLevel[A2] = 100;  advance(c, 300); CHECK(highs == 1);
    g_analogLevel[A2] = 1000; advance(c, 300); CHECK(highs == 2);

    // Queue full when the level is crossed: tried again at the next reading
    resetGlobals(); resetAnalog(); SignalSlot q; q.setDiagnosticsCallback(onDiag); q.connect(SIG_A, onHigh);
    g_analogLevel[A3] = 900;
    q.watchAnalog(A3, SIG_A, 800, SS_NONE, 700);
    for (int i = 0; i < SS_QUEUE_SIZE; i++) q.emit(SIG_C);   // nobody listens to SIG_C
    diagCodes.clear();
    g_millis = 10; q.update();
    CHECK(sawDiag(SS_DIAG_QUEUE_FULL) && highs == 0);
    advance(q, 30);  CHECK(highs == 1);
    advance(q, 200); CHECK(highs == 1);

    // trackAnalog: the first reading, then each move of minChange or more
    resetGlobals(); resetAnalog(); SignalSlot t; t.connect(SIG_A, onHigh);
    g_analogLevel[A0] = 500;
    CHECK(t.trackAnalog(A0, SIG_A, 20));
    advance(t, 10); CHECK(highs == 1 && lastReading == 500);
    g_analogLevel[A0] = 510; advance(t, 500); CHECK(highs == 1);   // moved by less than 20
    g_analogLevel[A0] = 600; advance(t, 500);
    CHECK(highs >= 3 && lastReading >= 580 && lastReading <= 600);
    int sent = highs;
    g_analogLevel[A0] = 400; advance(t, 500);
    CHECK(highs > sent && lastReading >= 400 && lastReading <= 420);   // and down again
    SignalSlot t0; t0.connect(SIG_B, onLow);         // minChange 0 counts as 1: every change
    g_analogLevel[A1] = 100; t0.trackAnalog(A1, SIG_B, 0);
    advance(t0, 10); g_analogLevel[A1] = 108; advance(t0, 10);
    CHECK(lows == 2 && lastReading == 101);

    // Pins and analog pins on one bus leave each other alone
    resetGlobals(); resetInputs(); resetAnalog(); SignalSlot m;
    m.connect(SIG_A, onHigh); m.connect(SIG_C, slotC);
    g_analogLevel[3] = 1000;                         // a digital pin's analog value is never read
    m.watchPin(3, SIG_C);
    m.watchAnalog(A0, SIG_A, 800, SS_NONE, 700);
    setPin(A0, LOW); advance(m, 100);                // an analog pin's digital level is never read
    CHECK(cntC == 0 && highs == 0);
    setPin(3, LOW); advance(m, 40);
    CHECK(cntC == 1 && highs == 0);

    // Limits
    resetGlobals(); diagCodes.clear(); SignalSlot f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.watchAnalog(A0, SIG_A, 700, SIG_B, 800));          // levels the wrong way round
    CHECK(!f.watchAnalog(A0, SS_MAX_SIGNALS, 800, SIG_B, 700));
    CHECK(!f.watchAnalog(A0, SIG_A, 800, SS_MAX_SIGNALS, 700));
    CHECK(!f.trackAnalog(A0, SS_MAX_SIGNALS, 5));
    CHECK(sawDiag(SS_DIAG_BAD_SIGNAL));
    CHECK(f.msUntilNext() == SS_NO_DEADLINE);
    CHECK(f.watchAnalog(A0, SIG_A, 800, SIG_B, 800));           // equal levels are allowed
    for (int i = 1; i < SS_MAX_INPUTS; i++) CHECK(f.trackAnalog((uint8_t)(A0 + i), SIG_A, 5));
    CHECK(!f.trackAnalog(A1, SIG_A, 5));
    CHECK(sawDiag(SS_DIAG_POOL_FULL));
    CHECK(f.msUntilNext() == SS_INPUT_POLL_MS);
#else
    SKIPPED("inputs");
#endif
}

#if SS_ENABLE_INPUTS
static int turns, turnSum;
static void onTurn(Arg a) { turns++; turnSum += a.i; }
static void encTo(SignalSlot& ss, uint8_t a, uint8_t b, int av, int bv) { setPin(a, av); setPin(b, bv); ss.update(); }
// One click of an encoder resting with both pins HIGH. Forward: pin A changes first.
static void clickForward(SignalSlot& ss, uint8_t a, uint8_t b) {
    encTo(ss, a, b, 0, 1); encTo(ss, a, b, 0, 0); encTo(ss, a, b, 1, 0); encTo(ss, a, b, 1, 1);
}
static void clickBack(SignalSlot& ss, uint8_t a, uint8_t b) {
    encTo(ss, a, b, 1, 0); encTo(ss, a, b, 0, 0); encTo(ss, a, b, 0, 1); encTo(ss, a, b, 1, 1);
}
#endif

static void test_encoder() {
    printf("rotary encoder: one event per click, direction in the value\n");
#if SS_ENABLE_INPUTS
    resetGlobals(); resetInputs(); turns = turnSum = 0;
    SignalSlot e; e.connect(SIG_A, onTurn);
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
    SignalSlot h; h.connect(SIG_B, onTurn);
    CHECK(h.addEncoder(22, 23, SIG_B, 2));
    clickForward(h, 22, 23);
    CHECK(turns == 2 && turnSum == 2);
    // 1 change per click: every change counts
    SignalSlot o; o.connect(SIG_C, onTurn);
    CHECK(o.addEncoder(24, 25, SIG_C, 1));
    clickBack(o, 24, 25);
    CHECK(turns == 6 && turnSum == -2);

    // Limits; a full queue drops the click and says so
    resetGlobals(); resetInputs(); diagCodes.clear(); turns = 0;
    SignalSlot f; f.setDiagnosticsCallback(onDiag); f.connect(SIG_A, onTurn);
    CHECK(!f.addEncoder(20, 21, SIG_A, 3));
    CHECK(!f.addEncoder(20, 21, SIG_A, 0));
    CHECK(!f.addEncoder(20, 21, SS_MAX_SIGNALS));
    CHECK(sawDiag(SS_DIAG_BAD_SIGNAL));
    CHECK(f.addEncoder(20, 21, SIG_A));
    for (int i = 0; i < SS_QUEUE_SIZE; i++) f.emit(SIG_C);
    encTo(f, 20, 21, 0, 1); encTo(f, 20, 21, 0, 0); encTo(f, 20, 21, 1, 0);
    for (int i = 0; i < SS_QUEUE_SIZE; i++) f.emit(SIG_C);
    diagCodes.clear();
    encTo(f, 20, 21, 1, 1);
    CHECK(sawDiag(SS_DIAG_QUEUE_FULL));
    for (int i = 1; i < SS_MAX_INPUTS; i++) CHECK(f.watchPin((uint8_t)(30 + i), SIG_B));
    CHECK(!f.addEncoder(26, 27, SIG_A));
    CHECK(sawDiag(SS_DIAG_POOL_FULL));
#else
    SKIPPED("inputs");
#endif
}

static void test_repeat_and_pressed_high() {
    printf("repeat buttons, and buttons that read HIGH when pressed\n");
#if SS_ENABLE_INPUTS
    resetGlobals(); resetInputs();
    SignalSlot r; r.connect(SIG_A, onClick);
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
    SignalSlot p; p.connect(SIG_A, onClick); p.connect(SIG_B, onLong);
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
    resetGlobals(); diagCodes.clear(); SignalSlot f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.addRepeatButton(8, SS_MAX_SIGNALS));
    for (int i = 0; i < SS_MAX_INPUTS; i++) CHECK(f.addRepeatButton((uint8_t)(30 + i), SIG_A));
    CHECK(!f.addRepeatButton(8, SIG_A));
    CHECK(sawDiag(SS_DIAG_BAD_SIGNAL) && sawDiag(SS_DIAG_POOL_FULL));
#else
    SKIPPED("inputs");
#endif
}

static void test_keys() {
    printf("keys typed into Serial emit signals\n");
#if SS_ENABLE_INPUTS
    resetGlobals(); Serial.in.clear();
    SignalSlot k; k.connect(SIG_A, slotAArg); k.connect(SIG_B, slotB); k.connect(SIG_C, slotC);
    CHECK(k.onKey(Serial, 'r', SIG_A));
    CHECK(k.onKey(Serial, 0, SIG_B));                // every other key
    CHECK(k.msUntilNext() == SS_INPUT_POLL_MS);      // keys need reading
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

    resetGlobals(); diagCodes.clear(); SignalSlot f; f.setDiagnosticsCallback(onDiag);
    CHECK(!f.onKey(Serial, 'r', SS_MAX_SIGNALS));
    for (int i = 0; i < SS_MAX_KEYS; i++) CHECK(f.onKey(Serial, (char)('a' + i), SIG_A));
    CHECK(!f.onKey(Serial, '!', SIG_A));
    CHECK(f.onKey(Serial, 'a', SIG_B));              // remapping needs no new place
    CHECK(sawDiag(SS_DIAG_BAD_SIGNAL) && sawDiag(SS_DIAG_POOL_FULL));
    for (int i = 0; i < SS_QUEUE_SIZE; i++) f.emit(SIG_C);
    diagCodes.clear();
    Serial.in = "a"; f.update();
    CHECK(sawDiag(SS_DIAG_QUEUE_FULL));
    Serial.in.clear();
#else
    SKIPPED("inputs");
#endif
}

static void test_every_after() {
    printf("every() and after(): short forms of schedule()\n");
#if SS_ENABLE_SCHEDULING
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, slotA); ss.connect(SIG_B, slotAArg);
    CHECK(ss.every(100, SIG_A) != SS_INVALID_HANDLE);
    CHECK(ss.after(250, SIG_B, Arg::Int(4)) != SS_INVALID_HANDLE);
    advance(ss, 99); CHECK(cntA == 0);
    advance(ss, 1);  CHECK(cntA == 1);
    advance(ss, 400); CHECK(cntA == 6 && lastArg == 4);
    advance(ss, 1000); CHECK(cntA == 16);                      // after() fired once only
    CHECK(ss.every(10, SS_MAX_SIGNALS) == SS_INVALID_HANDLE);
#else
    SKIPPED("scheduling");
#endif
}

#if SS_ENABLE_TRACE
static Print* traceSink;
static void printingSlot() { traceSink->print("slot\n"); }
static const char* traceName(SignalId id) { return id == SIG_A ? "BUTTON" : nullptr; }
__attribute__((unused)) static bool alwaysNo() { return false; }
__attribute__((unused)) static bool hookNo(SignalId, Arg&) { return false; }
#endif

static void test_trace() {
    printf("trace: a line per event, with the rule that stopped it\n");
#if SS_ENABLE_TRACE
    resetGlobals(); Print out; traceSink = &out;
    SignalSlot ss; ss.connect(SIG_A, printingSlot); ss.connect(SIG_B, slotB);
    ss.emit(SIG_A); ss.update();
    CHECK(out.buf == "slot\n");                     // no trace lines until traceTo()
    out.buf.clear();
    ss.traceTo(out); ss.setNameResolver(traceName);
    g_millis = 1200; ss.emit(SIG_A, Arg::Int(2)); ss.update();
    CHECK(out.buf == "1200 ms  BUTTON (2)\nslot\n");  // the line comes before the slots' output
    out.buf.clear();
    ss.emit(SIG_B, Arg::Int(-5)); ss.update();
    CHECK(out.buf == "1200 ms  #1 (-5)\n");
    out.buf.clear();
    ss.mute(SIG_B); ss.emit(SIG_B); ss.update(); ss.unmute(SIG_B);
    CHECK(out.buf == "1200 ms  #1 (0)  blocked: muted\n");
    out.buf.clear();
#if SS_ENABLE_CONSTRAINTS
    ss.setThrottle(SIG_B, 100);
    ss.emit(SIG_B); ss.update();
    CHECK(out.buf.find("blocked: throttle") != std::string::npos);
    ss.setThrottle(SIG_B, 0); ss.setCondition(SIG_B, alwaysNo);
    ss.emit(SIG_B); ss.update();
    CHECK(out.buf.find("blocked: condition") != std::string::npos);
    ss.setCondition(SIG_B, nullptr);
#endif
#if SS_ENABLE_DEBOUNCING
    ss.setDebounce(SIG_C, 50);
    ss.emit(SIG_C, Arg::Int(9)); ss.update();
    CHECK(out.buf.find("#2 (9)  waiting: debounce") != std::string::npos);
#endif
#if SS_ENABLE_DEPENDENCIES
    ss.addEventDependency(SIG_D, SIG_E);
    ss.emit(SIG_D); ss.update();
    CHECK(out.buf.find("#3 (0)  blocked: dependency") != std::string::npos);
#endif
#if SS_ENABLE_HOOKS
    ss.setBeforeHook(hookNo);
    ss.emit(SIG_B); ss.update();
    CHECK(out.buf.find("blocked: hook") != std::string::npos);
    ss.setBeforeHook(nullptr);
#endif
#if SS_ENABLE_LAST_FIRED
    ss.setChangesOnly(SIG_A);
    ss.emit(SIG_A, Arg::Int(2)); ss.update();
    CHECK(out.buf.find("BUTTON (2)  blocked: unchanged") != std::string::npos);
#endif
    out.buf.clear();
    ss.traceOff();
    ss.emit(SIG_A, Arg::Int(3)); ss.update();
    CHECK(out.buf == "slot\n");
#else
    SKIPPED("trace");
#endif
}

static void test_last_fired() {
    printf("last fired: time since, last value, changes only\n");
#if SS_ENABLE_LAST_FIRED
    resetGlobals(); diagCodes.clear(); SignalSlot ss; ss.setDiagnosticsCallback(onDiag);
    ss.connect(SIG_A, slotAArg); ss.connect(SIG_B, slotB);
    CHECK(ss.msSince(SIG_A) == SS_NEVER && ss.lastValue(SIG_A).i == 0);
    g_millis = 100; ss.emit(SIG_A, Arg::Int(7)); ss.update();
    g_millis = 350;
    CHECK(ss.msSince(SIG_A) == 250 && ss.lastValue(SIG_A).i == 7);
    CHECK(ss.msSince(SIG_B) == SS_NEVER);
    CHECK(ss.msSince(SS_MAX_SIGNALS) == SS_NEVER && ss.lastValue(SS_MAX_SIGNALS).i == 0);

    ss.setChangesOnly(SIG_A);
    CHECK(ss.isChangesOnly(SIG_A) && !ss.isChangesOnly(SIG_B) && !ss.isChangesOnly(SS_MAX_SIGNALS));
    ss.emit(SIG_A, Arg::Int(7)); ss.update(); CHECK(cntA == 1);     // same value: dropped
    CHECK(ss.msSince(SIG_A) == 250);                                // and it did not count as firing
    ss.emit(SIG_A, Arg::Int(8)); ss.update(); CHECK(cntA == 2);
    ss.emit(SIG_A, Arg::Int(7)); ss.update(); CHECK(cntA == 3);     // differs from the last one
#if SS_ENABLE_CONSTRAINTS
    CHECK(ss.getBlockedCount(SIG_A) == 1);
#endif
    ss.setChangesOnly(SIG_A, false);
    ss.emit(SIG_A, Arg::Int(7)); ss.update(); CHECK(cntA == 4);
    ss.setChangesOnly(SIG_B);                        // the first event always passes
    ss.emit(SIG_B); ss.update(); ss.emit(SIG_B); ss.update();
    CHECK(cntB == 1);
    ss.setChangesOnly(SS_MAX_SIGNALS, true);
    CHECK(sawDiag(SS_DIAG_BAD_SIGNAL));
#if SS_ENABLE_CONSTRAINTS
    // The throttle reads the same record of when a signal last fired
    ss.setThrottle(SIG_A, 100);
    ss.emit(SIG_A, Arg::Int(1)); ss.update(); CHECK(cntA == 4);
    g_millis += 100; ss.emit(SIG_A, Arg::Int(1)); ss.update(); CHECK(cntA == 5);
#endif
    ss.reset();
    CHECK(ss.msSince(SIG_A) == SS_NEVER && !ss.isChangesOnly(SIG_B));
#else
    SKIPPED("last fired");
#endif
}

#if SS_ENABLE_WIDE_ARG
static Arg lastWide;
static void wideSlot(Arg a) { lastWide = a; cntA++; }
#endif

static void test_wide_arg() {
    printf("8-byte payload (SS_ENABLE_WIDE_ARG)\n");
#if SS_ENABLE_WIDE_ARG
    resetGlobals(); SignalSlot ss; ss.connect(SIG_A, wideSlot);
    CHECK(sizeof(Arg) == 8);
    CHECK(Arg().ul == 0);                            // all 8 bytes start at zero
    ss.emit(SIG_A, Arg::Pair(-7, 123456)); ss.update();
    CHECK(lastWide.xy.x == -7 && lastWide.xy.y == 123456);
    ss.emitFromISR(SIG_A, Arg::Long(-1234567890123LL)); ss.update();
    CHECK(lastWide.l == -1234567890123LL);
    ss.emit(SIG_A, Arg::ULong(0xFEDCBA9876543210ULL)); ss.update();
    CHECK(lastWide.ul == 0xFEDCBA9876543210ULL);
    ss.emit(SIG_A, Arg::Double(2.718281828)); ss.update();
    CHECK(lastWide.d == 2.718281828);
#if SS_ENABLE_SCHEDULING
    ss.schedule(SIG_A, 10, Arg::Pair(1, 2)); advance(ss, 10);
    CHECK(lastWide.xy.x == 1 && lastWide.xy.y == 2);   // a schedule keeps all 8 bytes
#endif
#if SS_ENABLE_DEBOUNCING
    ss.setDebounce(SIG_A, 5);
    ss.emit(SIG_A, Arg::Long(42)); ss.emit(SIG_A, Arg::Long(1LL << 40)); ss.update();
    advance(ss, 5);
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
    resetGlobals(); SignalSlot ss;
    ss.connect(SIG_A, slotA); ss.connect(SIG_B, slotB); ss.connect(SIG_C, slotC);
    ss.setNameResolver(flashName);
    Print out; ss.printSystemState(out);
    CHECK(out.buf.find("start: 1 slot(s)") != std::string::npos);
    CHECK(out.buf.find("stop: 1 slot(s)") != std::string::npos);
    CHECK(out.buf.find("#2: 1 slot(s)") != std::string::npos);    // no name: its number
    ss.setNameResolver(ramName);                     // switching back replaces the flash one
    Print out2; ss.printSystemState(out2);
    CHECK(out2.buf.find("alpha: 1 slot(s)") != std::string::npos);
    CHECK(out2.buf.find("start") == std::string::npos);
}

enum class Mode : SignalId { Off, On, Fault };
enum class Other : int { Seven = 7 };                // a different underlying type

static void test_enum_class() {
    printf("enum class signal ids work without casts\n");
    resetGlobals(); SignalSlot ss;
    CHECK(ss.connect(Mode::On, slotA) != SS_NO_SLOT);
    ss.emit(Mode::On); ss.update();
    ss.emitNow(Mode::On);
    CHECK(ss.emitFromISR(Mode::On)); ss.update();
    CHECK(cntA == 3);
    ss.mute(Mode::On); CHECK(ss.isMuted(Mode::On)); ss.unmute(Mode::On);
#if SS_ENABLE_SCHEDULING
    ss.schedule(Mode::On, 10); advance(ss, 10);
    CHECK(cntA == 4 && ss.cancelAll(Mode::On) == 0);
#endif
#if SS_ENABLE_DEPENDENCIES
    ss.connect(Mode::Fault, slotB);
    ss.addEventDependency(Mode::Fault, Mode::Off);
    ss.emit(Mode::Fault); ss.update(); CHECK(cntB == 0);
    ss.satisfyDependency(Mode::Off);
    ss.emit(Mode::Fault); ss.update(); CHECK(cntB == 1);
#endif
#if SS_ENABLE_WATCHDOGS
    CHECK(ss.addWatchdog(Mode::On, Mode::Off, 50, Mode::Fault));
#endif
    ss.connect(Other::Seven, slotC); ss.emit(Other::Seven); ss.update();
    CHECK(cntC == 1);
    CHECK(ss.disconnect(Mode::On));
    ss.connect(3, slotC); ss.emit(3); ss.update();  // plain numbers still work
    CHECK(cntC == 2);
}

static void test_peaks() {
    printf("usage peaks\n");
    resetGlobals(); SignalSlot ss;
    CHECK(ss.peakQueued() == 0 && ss.peakSlots() == 0);
    ss.connect(SIG_A, slotA); ss.connect(SIG_B, slotB); ss.connect(SIG_C, slotC);
    ss.disconnect(SIG_C);
    CHECK(ss.peakSlots() == 3);                      // the most at once, not the 2 now
    for (int i = 0; i < 4; i++) ss.emit(SIG_A);
    ss.update();
    CHECK(ss.queuedEvents() == 0 && ss.peakQueued() == 4);
#if SS_ENABLE_SCHEDULING
    ss.schedule(SIG_A, 10); ss.schedule(SIG_A, 20);
    advance(ss, 30);
    CHECK(ss.peakScheduled() == 2);
#endif
    ss.resetPeaks();                                 // measure again from what is in use now
    CHECK(ss.peakQueued() == 0 && ss.peakSlots() == 2);
#if SS_ENABLE_SCHEDULING
    CHECK(ss.peakScheduled() == 0);
#endif
    for (int i = 0; i < SS_QUEUE_SIZE + 2; i++) ss.emitFromISR(SIG_A);
    CHECK(ss.peakQueued() == SS_QUEUE_SIZE);         // a full queue peaks at its size
    Print out; ss.printSystemState(out);
    CHECK(out.buf.find("  peak 2") != std::string::npos);   // slots
}

static void test_remaining_calls() {
    printf("calls no other test reaches (found by the coverage report)\n");
    resetGlobals(); SignalSlot ss;
    CHECK(ss.begin());
    ss.connect(SIG_A, slotAArg); ss.connect(SIG_A, slotA);
    CHECK(ss.disconnect(SIG_A, slotAArg));           // the variant for slots that take an Arg
    CHECK(!ss.disconnect(SIG_A, slotAArg));
    CHECK(!ss.disconnectCtx(SIG_A, ctxSlot, nullptr));
    ss.emit(SIG_A, Arg::Int(3)); ss.update();
    CHECK(cntA == 1 && lastArg == -999);             // only the plain slot was left
#if SS_ENABLE_CONSTRAINTS
    resetGlobals(); SignalSlot c; c.connect(SIG_A, slotA);
    g_condOK = true;
    c.setSignalConstraints(SIG_A, 100, condFn);      // throttle and condition in one call
    c.emit(SIG_A); c.update();
    g_millis = 50;  c.emit(SIG_A); c.update(); CHECK(cntA == 1);    // throttled
    g_condOK = false;
    g_millis = 200; c.emit(SIG_A); c.update(); CHECK(cntA == 1);    // condition false
    g_condOK = true; c.emit(SIG_A); c.update(); CHECK(cntA == 2);
#endif
#if SS_ENABLE_DEPENDENCIES
    resetGlobals(); SignalSlot d;
    d.addEventDependency(SIG_B, SIG_A);
    CHECK(!d.areDependenciesMet(SIG_B));
    d.satisfyDependency(SIG_A);
    CHECK(d.areDependenciesMet(SIG_B));
    CHECK(d.areDependenciesMet(SIG_C));              // no dependencies at all: met
#endif
#if SS_ENABLE_RECORDING
    resetGlobals(); SignalSlot r; r.connect(SIG_A, slotA);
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
