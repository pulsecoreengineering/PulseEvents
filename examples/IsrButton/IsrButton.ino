/*
 * IsrButton - emit from an interrupt, debounce, and call an object's method
 *
 * Wiring: button between pin 2 and GND (internal pull-up used).
 *
 * The ISR only calls emitFromISR() (a few microseconds, no Serial, no rules).
 * Debouncing happens later, in update(), on the main loop - so a noisy
 * contact can never run your slots in interrupt context.
 */
#include <PulseEvents.h>

enum Sig : SignalId { SIG_BUTTON, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // board defines no built-in LED (e.g. generic ESP32): use yours
#endif

struct Led {
    uint8_t pin;
    bool    on;
    uint16_t toggles;
    void onButton(Arg) {                      // member function as a slot
        on = !on;
        toggles++;
        digitalWrite(pin, on ? HIGH : LOW);
        Serial.print(F("LED ")); Serial.print(on ? F("on") : F("off"));
        Serial.print(F("  (toggles: ")); Serial.print(toggles); Serial.println(')');
    }
};
Led led = { LED_PIN, false, 0 };

const uint8_t BUTTON_PIN = 2;

void PE_ISR_ATTR buttonISR() {               // PE_ISR_ATTR: IRAM on ESP32/ESP8266, empty elsewhere
    events.emitFromISR(SIG_BUTTON);               // safe in an ISR
}

void setup() {
    Serial.begin(115200);
    pinMode(led.pin, OUTPUT);
    pinMode(BUTTON_PIN, INPUT_PULLUP);

    events.connectMethod<Led, &Led::onButton>(SIG_BUTTON, &led);
    events.setDebounce(SIG_BUTTON, 30);           // fires once, 30 ms after the LAST bounce

    attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), buttonISR, FALLING);
    Serial.println(F("Press the button."));
}

void loop() {
    events.update();
    static uint32_t lastReport = 0;
    if (millis() - lastReport > 5000) {       // watch for overflow in the field
        lastReport = millis();
        if (events.droppedEvents()) { Serial.print(F("dropped events: ")); Serial.println(events.droppedEvents()); }
    }
}
