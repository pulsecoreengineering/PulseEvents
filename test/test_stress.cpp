// Randomized stress test. Each seed runs a few thousand random operations,
// many of them from inside slots, under ASan and UBSan. It checks that nothing
// crashes or corrupts memory, that the queue never holds more than its size,
// and that the bus still dispatches when the run is over. Seeds are fixed, so a
// failure always reproduces.
#include <Arduino.h>
#include <stdio.h>
#include "PulseEvents.h"

extern uint32_t g_millis;
extern uint8_t g_pinLevel[64];
extern uint16_t g_analogLevel[64];
extern int g_fail, g_checks;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

namespace {

uint32_t rngState;
uint32_t rnd(uint32_t n) { rngState = rngState * 1664525u + 1013904223u; return (rngState >> 8) % n; }

PulseEvents* S;
bool quiet;                       // true: slots stop taking random actions
unsigned fires;
SchedHandle handles[8];
#if PE_ENABLE_TRACE
Print sink;                       // trace lines go here and are thrown away
#endif
SlotHandle slotHandles[8];

SignalId anyId() { return (SignalId)rnd(PE_MAX_SIGNALS + 2); }   // includes invalid ids
uint8_t anyPrio() { return (uint8_t)rnd(10); }

void act(bool inSlot);
PEChannel<uint32_t, 4> stressChan;
PEMailbox<uint32_t> stressBox;
#if PE_ENABLE_SEQUENCES
// A sequence that waits for random things, forever, and sometimes acts itself.
void stressSteps(PESequence& s) {
    PE_BEGIN(s);
    for (;;) {
        PE_AWAIT(s, 1 + rnd(200), anyId(), anyId());
        if (!quiet && rnd(3) == 0) act(true);
        PE_AWAIT_ALL(s, 1 + rnd(300), anyId(), anyId());
        PE_DELAY(s, rnd(50));
        PE_WAIT_UNTIL(s, rnd(100), rnd(5) == 0);
        if (rnd(10) == 0) PE_EXIT(s);
    }
    PE_END(s);
}
PESequence stressSeqs[2] = { PESequence(stressSteps), PESequence(stressSteps) };
#endif
#if PE_ENABLE_KEYPADS
const uint8_t stressRows[2] = { 10, 11 }, stressCols[2] = { 12, 13 };
#endif
void slotPlain()                     { fires++; if (!quiet && rnd(4) == 0) act(true); }
void slotArg(Arg)                    { fires++; if (!quiet && rnd(4) == 0) act(true); }
void slotCtx(void*, Arg)             { fires++; if (!quiet && rnd(4) == 0) act(true); }
void slotAll(void*, SignalId, Arg)   { fires++; }
__attribute__((unused)) bool coin()  { return rnd(2) == 0; }

void act(bool inSlot) {
    switch (rnd(28)) {
        case 0:  S->emit(anyId(), Arg::Int((int32_t)rnd(1000))); break;
        case 1:  S->emitNow(anyId()); break;
        case 2:  S->emitFromISR(anyId(), Arg::Uint(rnd(1000))); break;
        case 3:  slotHandles[rnd(8)] = S->connect(anyId(), slotPlain, anyPrio()); break;
        case 4:  S->connect(anyId(), slotArg, anyPrio()); break;
        case 5:  S->connectCtx(anyId(), slotCtx, nullptr, anyPrio()); break;
        case 6:  if (rnd(8) == 0) S->connectAll(slotAll); else S->disconnect(anyId(), slotPlain); break;
        case 7:  S->disconnect(anyId()); break;
#if PE_ENABLE_SCHEDULING
        case 8:  handles[rnd(8)] = S->schedule(anyId(), rnd(500), Arg(), rnd(4) == 0, rnd(300)); break;
        case 9:  if (rnd(2)) S->cancel(handles[rnd(8)]); else S->cancelAll(anyId()); break;
#endif
#if PE_ENABLE_CONSTRAINTS
        case 10: if (rnd(2)) S->setThrottle(anyId(), (uint16_t)rnd(200)); else S->setCondition(anyId(), rnd(3) ? nullptr : coin); break;
#endif
#if PE_ENABLE_DEBOUNCING
        case 11: S->setDebounce(anyId(), (uint16_t)rnd(150)); break;
#endif
#if PE_ENABLE_DEPENDENCIES
        case 12: switch (rnd(4)) {
                     case 0:  S->addEventDependency(anyId(), anyId(), rnd(300), rnd(2) == 0); break;
                     case 1:  S->addStateDependency(anyId(), coin); break;
                     case 2:  S->satisfyDependency(anyId()); break;
                     default: S->unsatisfyDependency(anyId()); break;
                 }
                 break;
#endif
#if PE_ENABLE_CHAINS
        case 13: { SignalId seq[2] = { anyId(), anyId() }; uint16_t d[2] = { 0, (uint16_t)rnd(200) };
                   S->addChain(anyId(), seq, rnd(2) ? d : nullptr, (uint8_t)(1 + rnd(2))); }
                 break;
#endif
#if PE_ENABLE_RECORDING
        case 14: switch (rnd(4)) {
                     case 0:  S->startRecording(); break;
                     case 1:  S->stopRecording(); break;
                     case 2:  S->startPlayback(rnd(2) ? 1.0f : 3.0f); break;
                     default: S->stopPlayback(); break;
                 }
                 break;
#endif
        // reset() is rare from loop() so state can build up, common from inside a slot
        case 15: if (rnd(inSlot ? 6 : 60) == 0) S->reset(); else S->update(); break;
        case 17: switch (rnd(4)) {
                     case 0:  slotHandles[rnd(8)] = S->connectOnce(anyId(), slotPlain, anyPrio()); break;
                     case 1:  S->disconnectSlot(slotHandles[rnd(8)]); break;
                     case 2:  S->mute(anyId()); break;
                     default: S->unmute(anyId()); break;
                 }
                 break;
        case 18: S->setLatestOnly(anyId(), rnd(2) == 0); break;
#if PE_ENABLE_INPUTS
        case 19: switch (rnd(9)) {
                     case 0:  S->addButton((uint8_t)rnd(8), anyId(), rnd(2) ? anyId() : PE_NONE, rnd(2) ? anyId() : PE_NONE); break;
                     case 1:  S->watchPin((uint8_t)rnd(8), anyId()); break;
                     case 2:  S->addRepeatButton((uint8_t)rnd(8), anyId()); break;
                     case 3:  S->setPressedLevel((uint8_t)rnd(8), rnd(2) ? HIGH : LOW); break;
                     case 4:  S->watchAnalog((uint8_t)rnd(8), anyId(), (uint16_t)rnd(1024), rnd(2) ? anyId() : PE_NONE, (uint16_t)rnd(1024)); break;
                     case 5:  S->trackAnalog((uint8_t)rnd(8), anyId(), (uint16_t)rnd(50)); break;
                     case 6:  S->addEncoder((uint8_t)rnd(8), (uint8_t)rnd(8), anyId(), (uint8_t)rnd(5)); break;
                     case 7:  S->onKey(Serial, (char)("abc\0"[rnd(4)]), anyId()); break;
                     default: S->setButtonTiming((uint16_t)rnd(50), (uint16_t)rnd(900), (uint16_t)rnd(400));
                              S->setRepeatTiming((uint16_t)rnd(600), (uint16_t)rnd(200)); break;
                 }
                 break;
#endif
#if PE_ENABLE_SCHEDULING
        case 20: handles[rnd(8)] = rnd(2) ? S->every(1 + rnd(300), anyId()) : S->after(rnd(300), anyId()); break;
#endif
#if PE_ENABLE_URGENT
        case 22: S->setUrgent(anyId(), rnd(3) != 0); break;
#endif
#if PE_ENABLE_SCHEDULING
        case 23: switch (rnd(4)) {
                     case 0:  S->restart(handles[rnd(8)]); break;
                     case 1:  S->setPeriod(handles[rnd(8)], rnd(300)); break;
                     case 2:  (void)S->remaining(handles[rnd(8)]); break;
                     default: handles[rnd(8)] = S->repeat((uint16_t)rnd(5), rnd(200), anyId()); break;
                 }
                 break;
#endif
#if PE_ENABLE_SEQUENCES
        case 24: if (rnd(3)) S->startSequence(stressSeqs[rnd(2)]); else S->stopSequence(stressSeqs[rnd(2)]); break;
#endif
        case 25: switch (rnd(6)) {
                     case 0:  stressChan.push(rnd(1000)); break;
                     case 1:  { uint32_t v; stressChan.pop(v); } break;
                     case 2:  stressBox.write(rnd(1000)); break;
                     case 3:  { uint32_t v; stressBox.read(v); } break;
#if PE_ENABLE_COMMANDS
                     case 4:  S->onCommand(Serial, rnd(2) ? "ab" : "x", anyId()); break;
                     default: S->onUnknownCommand(anyId()); break;
#else
                     default: stressChan.clear(); break;
#endif
                 }
                 break;
#if PE_ENABLE_PLC_TIMERS
        case 26: switch (rnd(5)) {
                     case 0:  S->onDelay(coin() ? anyId() : PE_NONE, 1 + rnd(200), anyId(), coin() ? anyId() : PE_NONE); break;
                     case 1:  S->offDelay(anyId(), 1 + rnd(200), anyId(), anyId()); break;
                     case 2:  S->pulse(anyId(), 1 + rnd(200), anyId(), coin() ? anyId() : PE_NONE); break;
                     case 3:  S->setPlcInput(anyId(), coin()); break;
                     default: (void)S->isPlcOn(anyId()); break;
                 }
                 break;
#endif
#if PE_ENABLE_KEYPADS
        case 27: if (rnd(8) == 0) S->addKeypad(stressRows, 2, stressCols, 2, "abcd", anyId(), coin() ? anyId() : PE_NONE);
                 else mockKeypad(stressRows[rnd(2)], stressCols[rnd(2)], coin());
                 break;
#endif
        case 21: switch (rnd(3)) {
#if PE_ENABLE_LAST_FIRED
                     case 0:  S->setChangesOnly(anyId(), rnd(2) == 0); (void)S->msSince(anyId()); break;
#endif
#if PE_ENABLE_TRACE
                     case 1:  if (rnd(2)) S->traceTo(sink); else S->traceOff(); break;
#endif
                     default: break;
                 }
                 break;
#if PE_ENABLE_WATCHDOGS
        case 16: switch (rnd(3)) {
                     case 0:  S->addWatchdog(anyId(), anyId(), 1 + rnd(300), anyId()); break;
                     case 1:  S->armWatchdog(anyId()); break;
                     default: S->disarmWatchdog(anyId()); break;
                 }
                 break;
#endif
        default: break;
    }
}

}  // namespace

void run_stress_tests() {
    printf("stress: random operations, also from inside slots\n");
    const int seeds = 30, steps = 4000;
    int overfull = 0, wedged = 0, badPeak = 0, badNext = 0;
    for (int seed = 1; seed <= seeds; seed++) {
        rngState = (uint32_t)seed * 2654435761u;
        PulseEvents bus; S = &bus; quiet = false; fires = 0; g_millis = 0;
        for (int i = 0; i < 8; i++) g_pinLevel[i] = HIGH;  // the same start whatever ran before
        for (int i = 0; i < 8; i++) { handles[i] = PE_INVALID_HANDLE; slotHandles[i] = PE_NO_SLOT; }
        for (int step = 0; step < steps; step++) {
            act(false);
            if (rnd(3) == 0) g_pinLevel[rnd(8)] ^= 1;     // pins bounce and change at random
            if (rnd(4) == 0) g_analogLevel[rnd(8)] = (uint16_t)rnd(1024);
            if (rnd(4) == 0) Serial.in += "abcx\r\n 1"[rnd(8)];   // keys and command lines arrive
#if PE_ENABLE_TRACE
            sink.buf.clear();
#endif
            g_millis += rnd(20);
            bus.update();
#if PE_ENABLE_URGENT
            uint8_t normal = (uint8_t)(bus.queuedEvents() - bus.queuedUrgent());
            if (bus.queuedUrgent() > PE_URGENT_QUEUE_SIZE || bus.peakUrgent() > PE_URGENT_QUEUE_SIZE) overfull++;
#else
            uint8_t normal = bus.queuedEvents();
#endif
            if (normal > PE_QUEUE_SIZE) overfull++;
            if (bus.peakQueued() > PE_QUEUE_SIZE || bus.peakQueued() < normal) badPeak++;
            if (bus.peakSlots() > PE_MAX_SLOTS) badPeak++;
            if (bus.queuedEvents() && bus.msUntilNext() != 0) badNext++;   // queued means now
        }
        // The bus must still dispatch: with slots quiet and timers stopped, one more
        // event has to leave the queue. A bus stuck mid-dispatch keeps it forever.
        quiet = true;
        Serial.in.clear();
        bus.emit(0);
        // let go of every button and key: a repeat button held down keeps the queue full by design
        for (int i = 0; i < 8; i++) g_pinLevel[i] = HIGH;
#if PE_ENABLE_KEYPADS
        mockKeyCount() = 0;
#endif
        for (int round = 0; round < 500 && bus.queuedEvents(); round++) {
#if PE_ENABLE_SCHEDULING
            for (int id = 0; id < PE_MAX_SIGNALS; id++) bus.cancelAll((SignalId)id);
#endif
#if PE_ENABLE_RECORDING
            bus.stopPlayback();
#endif
#if PE_ENABLE_WATCHDOGS
            for (int id = 0; id < PE_MAX_SIGNALS; id++) bus.disarmWatchdog((SignalId)id);
#endif
            g_millis += 10;
            bus.update();
        }
        if (bus.queuedEvents()) { wedged++; printf("  seed %d: queue never drained\n", seed); }
        // And after a reset, a fresh slot on a fresh event fires.
        bus.reset();
        unsigned before = fires;
        bus.connect(0, slotPlain);
        bus.emit(0);
        bus.update();
        if (fires != before + 1) { wedged++; printf("  seed %d: no dispatch after reset\n", seed); }
    }
    CHECK(overfull == 0);
    CHECK(badPeak == 0);
    CHECK(badNext == 0);
    CHECK(wedged == 0);
    printf("  %d seeds x %d steps\n", seeds, steps);
}
