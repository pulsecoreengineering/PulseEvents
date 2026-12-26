#include "PulseEvents.h"
PulseEvents events;
uint32_t millis() { return 0; }
uint32_t micros() { return 0; }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void delayMicroseconds(unsigned int) {}
int digitalRead(uint8_t p) { return (PINB >> (p & 7)) & 1; }   // volatile: keeps the input code honest
int analogRead(uint8_t) { return PINB; }
int HardwareSerial::available() { return PINB; }
int HardwareSerial::read() { return PINB; }
int HardwareSerial::peek() { return PINB; }
HardwareSerial Serial;
static void a() {}
#if PE_ENABLE_KEYPADS
static const uint8_t padRows[4] = { 2, 3, 4, 5 }, padCols[4] = { 6, 7, 8, 9 };
static const uint16_t padLevels[4] = { 1023, 930, 850, 377 };
#endif
#if PE_ENABLE_SEQUENCES
static void steps(PESequence& q) {
    PE_BEGIN(q);
    PE_AWAIT(q, 100, 0, 1);
    PE_DELAY(q, 10);
    PE_END(q);
}
static PESequence seq(steps);
#endif
// 8 KB chips (ATtiny85) cannot hold every feature at once: the 1.2 calls are
// left out of their program, as a real sketch for them would leave most out.
#if FLASHEND >= 0x3FFF
  #define SIZE_ALL 1
#else
  #define SIZE_ALL 0
#endif
#if SIZE_ALL
static PEChannel<uint32_t, 4> chan;
#if PE_ENABLE_INPUTS
static int readPinB(uint8_t p) { return (PINB >> (p & 7)) & 1; }
#endif
#endif
static void b(Arg) {}
__attribute__((unused)) static bool c() { return true; }   // only rule calls use it
int main() {
    events.connect(0, a); events.connect(1, b);
    events.emit(0); events.emitFromISR(1, Arg::Int(1)); events.emitNow(0);
#if PE_ENABLE_CONSTRAINTS
    events.setThrottle(0, 100); events.setCondition(0, c);
#endif
#if PE_ENABLE_DEBOUNCING
    events.setDebounce(1, 50);
#endif
#if PE_ENABLE_DEPENDENCIES
    events.addEventDependency(1, 0, 100, true); events.addStateDependency(0, c); events.satisfyDependency(0);
#endif
#if PE_ENABLE_SCHEDULING
    events.schedule(0, 100, Arg(), true, 100); events.cancelAll(0);
#endif
#if PE_ENABLE_CHAINS
    SignalId s[1] = {1}; events.addChain(0, s, nullptr, 1);
#endif
#if PE_ENABLE_WATCHDOGS
    events.addWatchdog(0, 1, 100, 0); events.armWatchdog(1);
#endif
#if PE_ENABLE_INPUTS
    events.addButton(2, 0, 1, 1); events.watchPin(3, 1); events.addRepeatButton(4, 0); events.setPressedLevel(4, HIGH);
    events.watchAnalog(5, 0, 800, 1, 700); events.trackAnalog(5, 1, 10); events.addEncoder(6, 7, 0);
    events.onKey(Serial, 'r', 0);
#endif
#if PE_ENABLE_SCHEDULING && SIZE_ALL
    SchedHandle h = events.every(1000, 1); events.after(500, 0);
    events.restart(h); events.setPeriod(h, 200); if (events.remaining(h) < 5) events.repeat(3, 100, 0);
#elif PE_ENABLE_SCHEDULING
    events.every(1000, 1); events.after(500, 0);
#endif
#if PE_ENABLE_URGENT
    events.setUrgent(0);
#endif
#if PE_ENABLE_SEQUENCES
    events.startSequence(seq);
#endif
#if PE_ENABLE_COMMANDS
    events.onCommand(Serial, "go", 1);
#endif
#if PE_ENABLE_PLC_TIMERS
    events.onDelay(0, 500, 1, 2); events.offDelay(1, 300, 2); events.pulse(2, 100, 3);
    if (PINB & 2) events.setPlcInput(1, true);
#endif
#if PE_ENABLE_KEYPADS
    events.addKeypad(padRows, 4, padCols, 4, "123A456B789C*0#D", 0, 1, 2);
    events.addAnalogKeypad(14, "ABC*", padLevels, 0, 0, 1, 2);
    events.setKeypadRepeat(0, "AB");
#endif
#if SIZE_ALL
#if PE_ENABLE_INPUTS
    if (PINB & 1) events.setPinReader(readPinB);
#endif
    chan.push(PINB); { uint32_t v; if (chan.pop(v)) events.emit(0, Arg::Uint(v)); }
#endif
#if PE_ENABLE_LAST_FIRED
    events.setChangesOnly(1);
    if (events.msSince(0) < 100) events.emit(1, events.lastValue(0));
#endif
#if PE_ENABLE_RECORDING
    events.startRecording(); events.stopRecording(); events.startPlayback();
#endif
    events.disconnect(0, a);
    for (;;) events.update();
}
