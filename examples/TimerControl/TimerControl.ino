/*
 * TimerControl - change, restart and check timers while they run
 *
 * The built-in LED blinks. Open the Serial Monitor at 115200 baud and type a
 * key, then press Enter:
 *
 *   +   blink twice as fast       (setPeriod: a new time for a running timer)
 *   -   blink half as fast
 *   b   three short beeps         (repeat: a timer that fires 3 times)
 *   ?   time until the screen goes off   (remaining)
 *
 * Every key also counts as activity and restarts a 10 second timer
 * (restart). With no key for 10 seconds the sketch prints "Screen off", as a
 * display would go dark; the next key wakes it. No wiring needed.
 */
#include <SignalSlot.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // the board names no built-in LED: use yours
#endif

enum Sig : SignalId { SIG_TOGGLE, SIG_FASTER, SIG_SLOWER, SIG_BEEPS, SIG_BEEP, SIG_ASK, SIG_IDLE, SIG_COUNT };
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

SignalSlot ss;
SchedHandle blinkTimer = SS_INVALID_HANDLE;
SchedHandle idleTimer = SS_INVALID_HANDLE;
uint32_t blinkMs = 1000;
bool ledOn = false;
bool screenOn = true;

void activity() {
  if (!screenOn) {
    screenOn = true;
    Serial.println(F("Screen on"));
  }
  // restart() fails once the timer has fired, because a one-shot timer is
  // then finished: start a new one.
  if (!ss.restart(idleTimer)) idleTimer = ss.after(10000, SIG_IDLE);
}

void setBlink(uint32_t ms) {
  blinkMs = ms;
  ss.setPeriod(blinkTimer, blinkMs);
  Serial.print(F("Blinking every "));
  Serial.print((unsigned long)blinkMs);
  Serial.println(F(" ms"));
}

void onToggle() {
  ledOn = !ledOn;
  digitalWrite(LED_PIN, ledOn ? HIGH : LOW);
}

void onFaster() {
  activity();
  if (blinkMs > 125) setBlink(blinkMs / 2);
}

void onSlower() {
  activity();
  if (blinkMs < 4000) setBlink(blinkMs * 2);
}

void onBeeps() {
  activity();
  ss.repeat(3, 150, SIG_BEEP);           // 3 times, 150 ms apart
}

void onBeep() {
  Serial.println(F("beep"));             // or tone() on a buzzer pin
}

void onAsk() {
  uint32_t left = ss.remaining(idleTimer);   // before activity() restarts it
  if (left == SS_NEVER) {
    Serial.println(F("The screen is off."));
  } else {
    Serial.print(F("Screen off in "));
    Serial.print((unsigned long)left);
    Serial.println(F(" ms"));
  }
  activity();
}

void onIdle() {
  screenOn = false;
  Serial.println(F("Screen off"));
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  ss.connect(SIG_TOGGLE, onToggle);
  ss.connect(SIG_FASTER, onFaster);
  ss.connect(SIG_SLOWER, onSlower);
  ss.connect(SIG_BEEPS, onBeeps);
  ss.connect(SIG_BEEP, onBeep);
  ss.connect(SIG_ASK, onAsk);
  ss.connect(SIG_IDLE, onIdle);

  ss.onKey(Serial, '+', SIG_FASTER);
  ss.onKey(Serial, '-', SIG_SLOWER);
  ss.onKey(Serial, 'b', SIG_BEEPS);
  ss.onKey(Serial, '?', SIG_ASK);

  blinkTimer = ss.every(blinkMs, SIG_TOGGLE);
  idleTimer = ss.after(10000, SIG_IDLE);
  Serial.println(F("Type +, -, b or ?"));
}

void loop() {
  ss.update();
}
