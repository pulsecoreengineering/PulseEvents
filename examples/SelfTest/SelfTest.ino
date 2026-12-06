/*
 * SelfTest - checks PulseEvents on your board and prints PASS or FAIL
 *
 * Upload it, open the Serial Monitor at 115200 baud and wait about 10 seconds.
 * The last line says RESULT: PASS or RESULT: FAIL.
 *
 * With no wiring it checks timing, event order, the queue and debounce.
 *
 * For the interrupt test, connect one jumper wire from PWM_PIN to IRQ_PIN (the
 * pins are listed below). The PWM pin then makes edges by itself, so
 * interrupts arrive at random moments while the main loop is busy using the
 * library. That is the case that shows whether events can be lost or mixed up.
 * Without the wire, that test is skipped.
 *
 * On boards with two cores (ESP32, Raspberry Pi Pico) a last test needs no
 * wire: the other core sends 20000 events while the main loop uses the bus.
 */
#include <PulseEvents.h>

// PWM_PIN must support analogWrite(), IRQ_PIN must support attachInterrupt().
// Change them if your board needs other pins.
#if defined(ESP32) && (defined(CONFIG_IDF_TARGET_ESP32S2) || defined(CONFIG_IDF_TARGET_ESP32S3) || \
                       defined(CONFIG_IDF_TARGET_ESP32C3) || defined(CONFIG_IDF_TARGET_ESP32C6) || \
                       defined(CONFIG_IDF_TARGET_ESP32H2))
const uint8_t PWM_PIN = 4, IRQ_PIN = 5;      // ESP32-S2, S3, C3, C6, H2
#elif defined(ESP32)
const uint8_t PWM_PIN = 18, IRQ_PIN = 19;    // classic ESP32: DevKit, WROOM, ESP32-S boards
#elif defined(ESP8266)
const uint8_t PWM_PIN = 14, IRQ_PIN = 12;    // D5 -> D6 on most boards
#elif defined(ARDUINO_ARCH_RP2040)
const uint8_t PWM_PIN = 15, IRQ_PIN = 14;    // GP15 -> GP14
#elif defined(ARDUINO_ARCH_STM32)
const uint8_t PWM_PIN = PA6, IRQ_PIN = PA7;  // STM32F411: PA6 (TIM3 PWM) -> PA7, away from Serial
#define SELFTEST_PIN_NAMES "PA6 to PA7"      // STM32 pin numbers mean nothing printed
#else
const uint8_t PWM_PIN = 9, IRQ_PIN = 2;      // Uno, Nano, Mega, Nano Every
#endif

enum Sig : SignalId { SIG_TICK, SIG_ORDER, SIG_DEBOUNCED, SIG_EDGE, SIG_MAIN, SIG_OTHER_CORE, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
uint8_t passed = 0, failed = 0;

void report(bool ok, const __FlashStringHelper* what, long value) {
    Serial.print(ok ? F("PASS  ") : F("FAIL  "));
    Serial.print(what);
    Serial.print(F(": "));
    Serial.println(value);
    if (ok) passed++; else failed++;
}

void info(const __FlashStringHelper* what, long value) {
    Serial.print(F("INFO  "));
    Serial.print(what);
    Serial.print(F(": "));
    Serial.println(value);
}

// Busy-wait that keeps the bus running (and feeds the ESP8266 watchdog).
void runFor(uint32_t ms) {
    uint32_t start = millis();
    while (millis() - start < ms) { events.update(); yield(); }
}

// ---------- 1. repeating schedule keeps time ----------
uint16_t ticks;
uint32_t tickStart, tickMaxLate;
void onTick() {
    uint32_t due = tickStart + 10UL * (ticks + 1);
    uint32_t late = millis() - due;
    if (late > tickMaxLate) tickMaxLate = late;
    ticks++;
}

void testSchedule() {
#if PE_ENABLE_SCHEDULING
    events.connect(SIG_TICK, onTick);
    ticks = 0; tickMaxLate = 0;
    tickStart = millis();
    events.schedule(SIG_TICK, 10, Arg(), true, 10);   // every 10 ms
    runFor(1005);
    events.cancelAll(SIG_TICK);
    report(ticks >= 99 && ticks <= 101, F("100 ticks of 10 ms in one second"), ticks);
    report(tickMaxLate <= 3, F("worst tick lateness (ms)"), (long)tickMaxLate);
#endif
}

// ---------- 2. events come out in the order they went in ----------
uint32_t nextExpected;
uint8_t outOfOrder, orderCount;
void onOrder(Arg a) {
    if (a.u != nextExpected) outOfOrder++;
    nextExpected = a.u + 1;
    orderCount++;
}

void testOrder() {
    events.connect(SIG_ORDER, onOrder);
    nextExpected = 0; outOfOrder = 0; orderCount = 0;
    for (uint8_t i = 0; i < PE_QUEUE_SIZE; i++) events.emit(SIG_ORDER, Arg::Uint(i));
    while (events.queuedEvents()) events.update();
    report(outOfOrder == 0 && orderCount == PE_QUEUE_SIZE, F("events delivered in order"), orderCount);
}

// ---------- 3. a full queue drops and counts, never corrupts ----------
void testOverflow() {
    uint16_t droppedBefore = events.droppedEvents();
    uint8_t refused = 0;
    for (uint8_t i = 0; i < PE_QUEUE_SIZE + 3; i++) {
        if (!events.emit(SIG_ORDER, Arg::Uint(i))) refused++;
    }
    uint16_t dropped = (uint16_t)(events.droppedEvents() - droppedBefore);
    nextExpected = 0; outOfOrder = 0; orderCount = 0;
    while (events.queuedEvents()) events.update();
    report(refused == 3 && dropped == 3 && orderCount == PE_QUEUE_SIZE && outOfOrder == 0,
           F("full queue refuses and counts extra events"), dropped);
}

// ---------- 4. debounce fires once, after the burst ----------
uint8_t debFires;
uint32_t debAt;
void onDebounced() { debFires++; debAt = millis(); }

void testDebounce() {
#if PE_ENABLE_DEBOUNCING
    events.connect(SIG_DEBOUNCED, onDebounced);
    events.setDebounce(SIG_DEBOUNCED, 30);
    debFires = 0;
    uint32_t lastEmit = 0;
    for (uint8_t i = 0; i < 5; i++) {               // a "bouncing" input: 5 events, 5 ms apart
        events.emit(SIG_DEBOUNCED);
        lastEmit = millis();
        runFor(5);
    }
    runFor(100);
    long wait = (long)(debAt - lastEmit);
    report(debFires == 1, F("debounce fires once for a burst"), debFires);
    report(debFires == 1 && wait >= 30 && wait <= 33, F("debounce delay after the last event (ms)"), wait);
#endif
}

// ---------- 5. interrupts racing the main loop (needs the jumper wire) ----------
volatile uint32_t isrCalls, isrAccepted;
uint32_t edgeDelivered, edgeLast, mainDelivered, mainLast;
uint16_t edgeOutOfOrder, mainOutOfOrder;

void PE_ISR_ATTR onPinChange() {
    uint32_t n = isrCalls + 1;                   // no ++ on volatile: deprecated in newer C++
    isrCalls = n;
    if (events.emitFromISR(SIG_EDGE, Arg::Uint(n))) isrAccepted = isrAccepted + 1;
}
void onEdge(Arg a) { if (a.u <= edgeLast) edgeOutOfOrder++; edgeLast = a.u; edgeDelivered++; }
void onMain(Arg a) { if (a.u <= mainLast) mainOutOfOrder++; mainLast = a.u; mainDelivered++; }

bool jumperPresent() {
    pinMode(IRQ_PIN, INPUT_PULLUP);
    pinMode(PWM_PIN, OUTPUT);
    for (uint8_t i = 0; i < 3; i++) {
        digitalWrite(PWM_PIN, LOW);  delay(2);
        if (digitalRead(IRQ_PIN) != LOW) return false;   // pull-up wins: no wire
        digitalWrite(PWM_PIN, HIGH); delay(2);
        if (digitalRead(IRQ_PIN) != HIGH) return false;
    }
    return true;
}

void testInterrupts() {
    if (!jumperPresent()) {
#ifdef SELFTEST_PIN_NAMES
        Serial.println(F("SKIP  interrupt test: no wire from " SELFTEST_PIN_NAMES));
#else
        Serial.print(F("SKIP  interrupt test: no wire from pin "));
        Serial.print(PWM_PIN); Serial.print(F(" to pin ")); Serial.println(IRQ_PIN);
#endif
        return;
    }
    events.connect(SIG_EDGE, onEdge);
    events.connect(SIG_MAIN, onMain);
    edgeDelivered = edgeLast = mainDelivered = mainLast = 0;
    edgeOutOfOrder = mainOutOfOrder = 0;
    isrCalls = isrAccepted = 0;
    uint16_t droppedBefore = events.droppedEvents();
    uint32_t mainSent = 0, mainAccepted = 0;

    attachInterrupt(digitalPinToInterrupt(IRQ_PIN), onPinChange, CHANGE);
    analogWrite(PWM_PIN, 128);                       // edges now come from the PWM hardware
    uint32_t start = millis();
    while (millis() - start < 3000) {                // main loop hammers the same queue
        if (events.emit(SIG_MAIN, Arg::Uint(++mainSent))) mainAccepted++;
        events.update();
        yield();
    }
    analogWrite(PWM_PIN, 0);
    detachInterrupt(digitalPinToInterrupt(IRQ_PIN));
    while (events.queuedEvents()) events.update();

    noInterrupts();
    uint32_t calls = isrCalls, accepted = isrAccepted;
    interrupts();
    uint32_t dropped = (uint16_t)(events.droppedEvents() - droppedBefore);
    uint32_t expectedDrops = (calls - accepted) + (mainSent - mainAccepted);

    info(F("interrupts in 3 s"), (long)calls);
    report(calls > 1000, F("PWM produced interrupts"), (long)calls);
    report(edgeDelivered == accepted, F("every accepted interrupt event delivered once"), (long)edgeDelivered);
    report(mainDelivered == mainAccepted, F("every accepted main-loop event delivered once"), (long)mainDelivered);
    report(edgeOutOfOrder == 0 && mainOutOfOrder == 0, F("no event out of order"), edgeOutOfOrder + mainOutOfOrder);
    report(dropped == expectedDrops, F("drop counter matches refused events"), (long)dropped);
}

// ---------- 6. the other core (ESP32, Raspberry Pi Pico) ----------
#if defined(ESP32) || (defined(ARDUINO_ARCH_RP2040) && !defined(ARDUINO_ARCH_MBED))
#define SELFTEST_OTHER_CORE 1
const uint32_t OTHER_CORE_EVENTS = 20000;     // few enough that the 16-bit drop counter cannot fill
volatile bool otherGo = false, otherDone = false;
volatile uint32_t otherSent, otherAccepted;
uint32_t otherDelivered, otherLast;
uint16_t otherOutOfOrder;

void onOtherCore(Arg a) { if (a.u <= otherLast) otherOutOfOrder++; otherLast = a.u; otherDelivered++; }

// Runs on the other core and emits as fast as it can.
void otherCoreEmits() {
    for (uint32_t n = 1; n <= OTHER_CORE_EVENTS; n++) {
        otherSent = n;
        if (events.emitFromISR(SIG_OTHER_CORE, Arg::Uint(n))) otherAccepted = otherAccepted + 1;
#if defined(ESP32)
        if ((n & 255) == 0) vTaskDelay(1);    // let that core's idle task run, or its watchdog fires
#endif
    }
    otherDone = true;
}

#if defined(ESP32)
void otherCoreTask(void*) { otherCoreEmits(); vTaskDelete(nullptr); }
#else
void setup1() {}                              // the Pico core runs setup1()/loop1() on core 1
void loop1() { if (otherGo && !otherDone) otherCoreEmits(); }
#endif
#endif

void testOtherCore() {
#if defined(SELFTEST_OTHER_CORE)
    events.connect(SIG_OTHER_CORE, onOtherCore);
    events.disconnect(SIG_MAIN);                      // the interrupt test may have connected it already
    events.connect(SIG_MAIN, onMain);
    otherDelivered = otherLast = 0; otherOutOfOrder = 0;
    mainDelivered = mainLast = 0; mainOutOfOrder = 0;
    otherSent = otherAccepted = 0;
    uint16_t droppedBefore = events.droppedEvents();
    uint32_t mainSent = 0, mainAccepted = 0;
#if defined(ESP32)
    xTaskCreatePinnedToCore(otherCoreTask, "events-other", 4096, nullptr, 1, nullptr, 0);  // loop() runs on core 1
#else
    otherGo = true;
#endif
    uint32_t start = millis();
    while (!otherDone && millis() - start < 10000) {
        if (mainSent < OTHER_CORE_EVENTS && events.emit(SIG_MAIN, Arg::Uint(mainSent + 1))) mainAccepted++;
        if (mainSent < OTHER_CORE_EVENTS) mainSent++;
        events.update();
        yield();
    }
    while (events.queuedEvents()) events.update();
    uint32_t sent = otherSent, accepted = otherAccepted;
    uint32_t dropped = (uint16_t)(events.droppedEvents() - droppedBefore);

    info(F("events sent from the other core"), (long)sent);
    report(otherDone && sent == OTHER_CORE_EVENTS, F("the other core finished"), (long)sent);
    report(otherDelivered == accepted, F("every accepted other-core event delivered once"), (long)otherDelivered);
    report(mainDelivered == mainAccepted, F("every accepted main-loop event delivered once"), (long)mainDelivered);
    report(otherOutOfOrder == 0 && mainOutOfOrder == 0, F("no event out of order"), otherOutOfOrder + mainOutOfOrder);
    report(dropped == (sent - accepted) + (mainSent - mainAccepted), F("drop counter matches refused events"), (long)dropped);
#endif
}

// ---------- info only ----------
void printInfo() {
    info(F("sizeof(PulseEvents) bytes"), (long)sizeof(PulseEvents));
    uint32_t ram = PulseEvents::getFreeRAM();
    if (ram) info(F("free RAM bytes"), (long)ram);
    uint32_t start = millis(), count = 0;
    while (millis() - start < 200) {                 // emit + dispatch throughput
        events.emit(SIG_ORDER, Arg::Uint(count++));
        events.update();
    }
    info(F("events per second"), (long)(count * 5));
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000) {}            // boards with native USB
    delay(500);
    Serial.println(F("PulseEvents self-test"));

    testSchedule();
    testOrder();
    testOverflow();
    testDebounce();
    testInterrupts();
    testOtherCore();
    printInfo();

    Serial.print(failed ? F("RESULT: FAIL (") : F("RESULT: PASS ("));
    Serial.print(failed ? failed : passed);
    Serial.println(failed ? F(" failed)") : F(" passed)"));
}

void loop() {}
