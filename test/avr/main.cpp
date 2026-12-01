#include "SignalSlot.h"
SignalSlot ss;
uint32_t millis() { return 0; }
uint32_t micros() { return 0; }
void pinMode(uint8_t, uint8_t) {}
int digitalRead(uint8_t p) { return (PINB >> (p & 7)) & 1; }   // volatile: keeps the input code honest
int analogRead(uint8_t) { return PINB; }
int HardwareSerial::available() { return PINB; }
int HardwareSerial::read() { return PINB; }
int HardwareSerial::peek() { return PINB; }
HardwareSerial Serial;
static void a() {}
static void b(Arg) {}
__attribute__((unused)) static bool c() { return true; }   // only rule calls use it
int main() {
    ss.connect(0, a); ss.connect(1, b);
    ss.emit(0); ss.emitFromISR(1, Arg::Int(1)); ss.emitNow(0);
#if SS_ENABLE_CONSTRAINTS
    ss.setThrottle(0, 100); ss.setCondition(0, c);
#endif
#if SS_ENABLE_DEBOUNCING
    ss.setDebounce(1, 50);
#endif
#if SS_ENABLE_DEPENDENCIES
    ss.addEventDependency(1, 0, 100, true); ss.addStateDependency(0, c); ss.satisfyDependency(0);
#endif
#if SS_ENABLE_SCHEDULING
    ss.schedule(0, 100, Arg(), true, 100); ss.cancelAll(0);
#endif
#if SS_ENABLE_CHAINS
    SignalId s[1] = {1}; ss.addChain(0, s, nullptr, 1);
#endif
#if SS_ENABLE_WATCHDOGS
    ss.addWatchdog(0, 1, 100, 0); ss.armWatchdog(1);
#endif
#if SS_ENABLE_INPUTS
    ss.addButton(2, 0, 1, 1); ss.watchPin(3, 1); ss.addRepeatButton(4, 0); ss.setPressedLevel(4, HIGH);
    ss.watchAnalog(5, 0, 800, 1, 700); ss.trackAnalog(5, 1, 10); ss.addEncoder(6, 7, 0);
    ss.onKey(Serial, 'r', 0);
#endif
#if SS_ENABLE_SCHEDULING
    ss.every(1000, 1); ss.after(500, 0);
#endif
#if SS_ENABLE_LAST_FIRED
    ss.setChangesOnly(1);
    if (ss.msSince(0) < 100) ss.emit(1, ss.lastValue(0));
#endif
#if SS_ENABLE_RECORDING
    ss.startRecording(); ss.stopRecording(); ss.startPlayback();
#endif
    ss.disconnect(0, a);
    for (;;) ss.update();
}
