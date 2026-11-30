#include "SignalSlot.h"
SignalSlot ss;
uint32_t millis() { return 0; }
uint32_t micros() { return 0; }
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
#if SS_ENABLE_RECORDING
    ss.startRecording(); ss.stopRecording(); ss.startPlayback();
#endif
    ss.disconnect(0, a);
    for (;;) ss.update();
}
