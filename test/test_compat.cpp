// Tests the v3-style string API shim, using the scenarios from the original sketch.
#include <Arduino.h>
#include <string>
#include "SignalSlotCompat.h"

extern uint32_t g_millis;
extern uint32_t g_micros_step;
extern int g_fail, g_checks;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static std::string out;
static void onStart() { out += "start,"; }
static void onIdle()  { out += "idle,"; }
static void onTempParam(const char* v) { out += "temp="; out += v; out += ","; }
static void readTemp() { SS.emitWithParameters("display", "23.5"); }

static AdvancedSignalSlot ss;

void run_compat_tests() {
    printf("compat: v3 string API\n");
    out.clear(); g_millis = 0;
    SignalSlotManager::initialize(&ss);
    CHECK(ss.begin());

    // dependency like machineCallbacks.cpp: idle requires start (timeout arg is now a real number)
    SS.connect("start", onStart);
    SS.connect("idle", onIdle);
    CHECK(SS.addEventDependency("idle", "start"));
    SS.emit("idle");
    CHECK(out.empty());                                  // blocked: start hasn't fired
    SS.emit("start");
    SS.emit("idle");
    CHECK(out == "start,idle,");

    // same name from a different pointer must resolve to the same id
    char dyn[] = "start";
    CHECK(ss.idOf(dyn) == ss.idOf("start"));

    // parameterised slot + nested emit from a slot (sync, like v3)
    out.clear();
    SS.connect("read-temp", readTemp);
    SS.connectParameterized("display", onTempParam);
    SS.emit("read-temp");
    CHECK(out == "temp=23.5,");

    // scheduled repeating emit + legacy "debounce" (throttle)
    out.clear(); int n = 0;
    static int* pn; pn = &n;
    struct T { static void tick() { (*pn)++; } };
    SS.connect("tick", T::tick);
    CHECK(SS.scheduleEmission("tick", 100, true, 100));
    for (int i = 0; i < 350; i++) { g_millis++; SS.processScheduledEmissions(); }
    CHECK(n == 3);

    // legacy setSignalConstraints
    int m = 0; static int* pm; pm = &m;
    struct U { static void bump() { (*pm)++; } };
    SS.connect("limited", U::bump);
    SS.setSignalConstraints("limited", 1000);
    g_millis = 10000; SS.emit("limited"); SS.emit("limited");
    CHECK(m == 1);

    // priorities
    out.clear();
    SS.connectWithPriority("prio", onIdle, 1);
    SS.connectWithPriority("prio", onStart, 9);
    SS.emit("prio");
    CHECK(out == "start,idle,");

    CHECK(SS.disconnectSlot("prio", onStart));
    out.clear(); SS.emit("prio"); CHECK(out == "idle,");
    CHECK(SS.disconnect("prio"));
}
