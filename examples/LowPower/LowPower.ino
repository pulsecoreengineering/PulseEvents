/*
 * LowPower - sleep while nothing is due
 *
 * The LED flashes briefly every 2 seconds. In between, msUntilNext() says how
 * long nothing will happen, and the board sleeps instead of running loop()
 * over and over. Every 10 seconds it prints how much of that time it slept.
 * Open the Serial Monitor at 115200 baud. No wiring needed.
 *
 * How it sleeps: AVR boards (Uno, Mega, Nano Every, ...) idle until the next
 * interrupt, and millis() causes one about every millisecond. ESP32 boards use
 * light sleep with a timer (on boards with USB built into the chip, such as
 * the ESP32-S3 or C3, the Serial Monitor may disconnect while it sleeps).
 * Other boards wait with delay(): that saves no power but shows the idea.
 */
#include <PulseEvents.h>
#if defined(__AVR__)
  #include <avr/sleep.h>
#elif defined(ESP32)
  #include "esp_sleep.h"
#endif

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // this board has no LED_BUILTIN: use your LED's pin
#endif

enum Sig : SignalId { SIG_LED_ON, SIG_LED_OFF, SIG_REPORT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
uint32_t sleptMs = 0;

void ledOn()  { digitalWrite(LED_PIN, HIGH); events.schedule(SIG_LED_OFF, 50); }
void ledOff() { digitalWrite(LED_PIN, LOW); }

void report() {
  Serial.print(F("Slept "));
  Serial.print(sleptMs);
  Serial.println(F(" ms of the last 10000 ms"));
  sleptMs = 0;
}

void sleepFor(uint32_t ms) {
#if defined(__AVR__) && defined(SLEEP_MODE_IDLE)
  uint32_t start = millis();
  while (millis() - start < ms) {        // each interrupt wakes it; sleep again until time is up
    set_sleep_mode(SLEEP_MODE_IDLE);
    sleep_mode();
  }
#elif defined(ESP32)
  Serial.flush();                        // let Serial finish sending before sleeping
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  esp_light_sleep_start();
#else
  delay(ms);
#endif
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  events.connect(SIG_LED_ON, ledOn);
  events.connect(SIG_LED_OFF, ledOff);
  events.connect(SIG_REPORT, report);
  events.schedule(SIG_LED_ON, 2000, Arg(), true, 2000);     // flash every 2 s
  events.schedule(SIG_REPORT, 10000, Arg(), true, 10000);   // report every 10 s
}

void loop() {
  events.update();
  uint32_t idle = events.msUntilNext();      // how long until anything is due
  if (idle > 1000) idle = 1000;          // wake at least once a second anyway
  if (idle >= 2) {
    uint32_t start = millis();
    sleepFor(idle);
    sleptMs += millis() - start;
  }
}
