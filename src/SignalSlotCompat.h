/*
 * SignalSlotCompat.h - v3.0 string-name API on top of the v4 id-based core
 *
 * Lets existing sketches written against AdvancedSignalSlot keep compiling:
 *     AdvancedSignalSlot ss;  ss.connect("start", onStart);  ss.emit("start");
 *
 * How it works: each distinct name is interned ONCE (first use) into a small
 * id table; after that everything runs on the fast id-based core. Looking a
 * name up costs a pointer compare, then (if the pointer differs) a strcmp.
 *
 * Differences from v3 you should know about:
 *   - emit()/emitWithParameters() stay synchronous (emitNow) like v3.
 *   - setDebounce("name", ms) keeps its v3 meaning (min interval between
 *     emits, i.e. a throttle). The id-based setDebounce(id, ms) is a TRUE
 *     trailing-edge debounce. Prefer setThrottle()/setDebounce() on ids.
 *   - Names must be string literals (or otherwise outlive the object).
 *     On AVR, if your names live in PROGMEM (as in v3), define
 *     SS_LEGACY_NAMES_IN_FLASH 1 before including this file. Don't mix.
 *   - Each interned name costs sizeof(char*) of RAM (2 bytes on AVR). For the
 *     smallest footprint use SignalSlot with an enum of ids instead.
 *   - Passing a literal 0 as the first argument is ambiguous (null pointer vs
 *     id 0); pass an enum value or a named constant.
 *   - setEventCallback() is accepted and ignored: v3 never invoked it either.
 *     Use setDiagnosticsCallback() instead.
 *   - The v3 licence check has been removed.
 *
 * Author: Alex Gabriel Malisa
 */
#ifndef SIGNALSLOT_COMPAT_H
#define SIGNALSLOT_COMPAT_H

#include "SignalSlot.h"
#include <string.h>

#ifndef SS_LEGACY_NAMES_IN_FLASH
  #define SS_LEGACY_NAMES_IN_FLASH 0
#endif
#if SS_LEGACY_NAMES_IN_FLASH
  #include <avr/pgmspace.h>
#endif

class AdvancedSignalSlot : public SignalSlot {
public:
    AdvancedSignalSlot() : nameCount_(0) { memset((void*)names_, 0, sizeof(names_)); }

    using SignalSlot::connect;
    using SignalSlot::disconnect;
    using SignalSlot::emit;
    using SignalSlot::emitNow;
#if SS_ENABLE_DEPENDENCIES
    using SignalSlot::addEventDependency;
    using SignalSlot::addStateDependency;
    using SignalSlot::addHybridDependency;
    using SignalSlot::satisfyDependency;
    using SignalSlot::unsatisfyDependency;
    using SignalSlot::areDependenciesMet;
#endif
#if SS_ENABLE_DEBOUNCING
    using SignalSlot::setDebounce;
#endif

    // Resolve (or register) a name -> id. SS_NONE if the table is full.
    SignalId idOf(const char* name) {
        for (uint8_t i = 0; i < nameCount_; i++) {
            if (names_[i] == name || same(names_[i], name)) return i;
        }
        if (nameCount_ < SS_MAX_SIGNALS) { names_[nameCount_] = name; return nameCount_++; }
        return SS_NONE;                                   // later calls report SS_DIAG_BAD_SIGNAL
    }

    // ---- connect / disconnect ----
    bool connect(const char* n, void (*fn)())                               { return SignalSlot::connect(idOf(n), fn); }
    bool connectWithPriority(const char* n, void (*fn)(), uint8_t prio)     { return SignalSlot::connect(idOf(n), fn, prio); }
    bool connectParameterized(const char* n, void (*fn)(const char*))       { return SignalSlot::connectString(idOf(n), fn); }
    bool disconnect(const char* n)                                          { return SignalSlot::disconnect(idOf(n)); }
    bool disconnectSlot(const char* n, void (*fn)())                        { return SignalSlot::disconnect(idOf(n), fn); }

    // ---- emit (synchronous, like v3) ----
    void emit(const char* n)                                                { SignalSlot::emitNow(idOf(n)); }
    void emitWithParameters(const char* n, const char* params)              { SignalSlot::emitNow(idOf(n), Arg::Str(params)); }

#if SS_ENABLE_CONSTRAINTS
    void setSignalConstraints(const char* n, uint16_t minInterval, bool (*cond)() = nullptr) {
        SignalSlot::setSignalConstraints(idOf(n), minInterval, cond);
    }
#endif
#if SS_ENABLE_DEBOUNCING
    void setDebounce(const char* n, uint16_t ms)                            { SignalSlot::setThrottle(idOf(n), ms); }   // v3 semantics
    void clearDebounce(const char* n)                                       { SignalSlot::setThrottle(idOf(n), 0); }
#endif
#if SS_ENABLE_SCHEDULING
    bool scheduleEmission(const char* n, unsigned long delayMs, bool repeat = false, uint16_t intervalMs = 0) {
        return SignalSlot::schedule(idOf(n), delayMs, Arg(), repeat, intervalMs) != SS_INVALID_HANDLE;
    }
    void processScheduledEmissions()                                        { SignalSlot::update(); }
#endif
#if SS_ENABLE_DEPENDENCIES
    bool addEventDependency(const char* n, const char* prereq, uint16_t timeoutMs = 0) {
        return SignalSlot::addEventDependency(idOf(n), idOf(prereq), timeoutMs);
    }
    bool addStateDependency(const char* n, bool (*cond)(), const char* /*conditionName*/) {
        return SignalSlot::addStateDependency(idOf(n), cond);
    }
    bool addHybridDependency(const char* n, const char* prereq, bool (*cond)(), const char* /*conditionName*/, uint16_t timeoutMs = 0) {
        return SignalSlot::addHybridDependency(idOf(n), idOf(prereq), cond, timeoutMs);
    }
    void satisfyDependency(const char* prereq)                              { SignalSlot::satisfyDependency(idOf(prereq)); }
    void unsatisfyDependency(const char* prereq)                            { SignalSlot::unsatisfyDependency(idOf(prereq)); }
    bool areDependenciesMet(const char* n)                                  { return SignalSlot::areDependenciesMet(idOf(n)); }
#endif

    // ---- accepted for source compatibility ----
    void enablePrint(bool = true) {}
    void disableOutput() {}
    void setEventCallback(void (*)(const char*, int)) {}

private:
    const char* names_[SS_MAX_SIGNALS];
    uint8_t     nameCount_;

    static bool same(const char* a, const char* b) {
#if SS_LEGACY_NAMES_IN_FLASH
        for (;;) {
            char ca = (char)pgm_read_byte(a++), cb = (char)pgm_read_byte(b++);
            if (ca != cb) return false;
            if (ca == 0) return true;
        }
#else
        return strcmp(a, b) == 0;
#endif
    }
};

// ---- v3 global accessor (optional). Define SS_NO_LEGACY_SS_MACRO to skip the
// ---- `SS` macro, which is a collision-prone name.
class SignalSlotManager {
public:
    static void initialize(AdvancedSignalSlot* ss) { instance() = ss; }
    static AdvancedSignalSlot& get() { return *instance(); }
private:
    static AdvancedSignalSlot*& instance() { static AdvancedSignalSlot* p = nullptr; return p; }
};
#ifndef SS_NO_LEGACY_SS_MACRO
  #define SS SignalSlotManager::get()
#endif

#endif // SIGNALSLOT_COMPAT_H
