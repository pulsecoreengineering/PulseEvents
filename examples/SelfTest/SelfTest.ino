/*
 * SelfTest - checks SignalSlot on your board and prints PASS or FAIL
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
#include <SignalSlot.h>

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
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

SignalSlot ss;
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
    while (millis() - start < ms) { ss.update(); yield(); }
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
#if SS_ENABLE_SCHEDULING
    ss.connect(SIG_TICK, onTick);
    ticks = 0; tickMaxLate = 0;
    tickStart = millis();
    ss.schedule(SIG_TICK, 10, Arg(), true, 10);   // every 10 ms
    runFor(1005);
    ss.cancelAll(SIG_TICK);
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
    ss.connect(SIG_ORDER, onOrder);
    nextExpected = 0; outOfOrder = 0; orderCount = 0;
    for (uint8_t i = 0; i < SS_QUEUE_SIZE; i++) ss.emit(SIG_ORDER, Arg::Uint(i));
    while (ss.queuedEvents()) ss.update();
    report(outOfOrder == 0 && orderCount == SS_QUEUE_SIZE, F("events delivered in order"), orderCount);
}

// ---------- 3. a full queue drops and counts, never corrupts ----------
void testOverflow() {
    uint16_t droppedBefore = ss.droppedEvents();
    uint8_t refused = 0;
    for (uint8_t i = 0; i < SS_QUEUE_SIZE + 3; i++) {
        if (!ss.emit(SIG_ORDER, Arg::Uint(i))) refused++;
    }
    uint16_t dropped = (uint16_t)(ss.droppedEvents() - droppedBefore);
    nextExpected = 0; outOfOrder = 0; orderCount = 0;
    while (ss.queuedEvents()) ss.update();
    report(refused == 3 && dropped == 3 && orderCount == SS_QUEUE_SIZE && outOfOrder == 0,
           F("full queue refuses and counts extra events"), dropped);
}

// ---------- 4. debounce fires once, after the burst ----------
uint8_t debFires;
uint32_t debAt;
void onDebounced() { debFires++; debAt = millis(); }

void testDebounce() {
#if SS_ENABLE_DEBOUNCING
    ss.connect(SIG_DEBOUNCED, onDebounced);
    ss.setDebounce(SIG_DEBOUNCED, 30);
    debFires = 0;
    uint32_t lastEmit = 0;
    for (uint8_t i = 0; i < 5; i++) {               // a "bouncing" input: 5 events, 5 ms apart
        ss.emit(SIG_DEBOUNCED);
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

void SS_ISR_ATTR onPinChange() {
    uint32_t n = isrCalls + 1;                   // no ++ on volatile: deprecated in newer C++
    isrCalls = n;
    if (ss.emitFromISR(SIG_EDGE, Arg::Uint(n))) isrAccepted = isrAccepted + 1;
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
    ss.connect(SIG_EDGE, onEdge);
    ss.connect(SIG_MAIN, onMain);
    edgeDelivered = edgeLast = mainDelivered = mainLast = 0;
    edgeOutOfOrder = mainOutOfOrder = 0;
    isrCalls = isrAccepted = 0;
    uint16_t droppedBefore = ss.droppedEvents();
    uint32_t mainSent = 0, mainAccepted = 0;

    attachInterrupt(digitalPinToInterrupt(IRQ_PIN), onPinChange, CHANGE);
    analogWrite(PWM_PIN, 128);                       // edges now come from the PWM hardware
    uint32_t start = millis();
    while (millis() - start < 3000) {                // main loop hammers the same queue
        if (ss.emit(SIG_MAIN, Arg::Uint(++mainSent))) mainAccepted++;
        ss.update();
        yield();
    }
    analogWrite(PWM_PIN, 0);
    detachInterrupt(digitalPinToInterrupt(IRQ_PIN));
    while (ss.queuedEvents()) ss.update();

    noInterrupts();
    uint32_t calls = isrCalls, accepted = isrAccepted;
    interrupts();
    uint32_t dropped = (uint16_t)(ss.droppedEvents() - droppedBefore);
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
        if (ss.emitFromISR(SIG_OTHER_CORE, Arg::Uint(n))) otherAccepted = otherAccepted + 1;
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
    ss.connect(SIG_OTHER_CORE, onOtherCore);
    ss.disconnect(SIG_MAIN);                      // the interrupt test may have connected it already
    ss.connect(SIG_MAIN, onMain);
    otherDelivered = otherLast = 0; otherOutOfOrder = 0;
    mainDelivered = mainLast = 0; mainOutOfOrder = 0;
    otherSent = otherAccepted = 0;
    uint16_t droppedBefore = ss.droppedEvents();
    uint32_t mainSent = 0, mainAccepted = 0;
#if defined(ESP32)
    xTaskCreatePinnedToCore(otherCoreTask, "ss-other", 4096, nullptr, 1, nullptr, 0);  // loop() runs on core 1
#else
    otherGo = true;
#endif
    uint32_t start = millis();
    while (!otherDone && millis() - start < 10000) {
        if (mainSent < OTHER_CORE_EVENTS && ss.emit(SIG_MAIN, Arg::Uint(mainSent + 1))) mainAccepted++;
        if (mainSent < OTHER_CORE_EVENTS) mainSent++;
        ss.update();
        yield();
    }
    while (ss.queuedEvents()) ss.update();
    uint32_t sent = otherSent, accepted = otherAccepted;
    uint32_t dropped = (uint16_t)(ss.droppedEvents() - droppedBefore);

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
    info(F("sizeof(SignalSlot) bytes"), (long)sizeof(SignalSlot));
    uint32_t ram = SignalSlot::getFreeRAM();
    if (ram) info(F("free RAM bytes"), (long)ram);
    uint32_t start = millis(), count = 0;
    while (millis() - start < 200) {                 // emit + dispatch throughput
        ss.emit(SIG_ORDER, Arg::Uint(count++));
        ss.update();
    }
    info(F("events per second"), (long)(count * 5));
}

void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 3000) {}            // boards with native USB
    delay(500);
    Serial.println(F("SignalSlot self-test"));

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
