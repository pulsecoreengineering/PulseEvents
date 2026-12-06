/*
 * PlcTimers - a door alarm, a fan that runs on, and a lube pulse
 *
 * Three timers as a PLC has them, each following an input that is on or off:
 *   - onDelay: the alarm goes on once the door has been open for 10 seconds,
 *     and off as soon as it is closed. Opening it for a moment does nothing.
 *   - offDelay: the cooling fan runs while the motor runs, and for 5 seconds
 *     after it stops.
 *   - pulse: each time the motor starts, the lube pump runs for 2 seconds.
 *
 * Wiring (optional): a door switch between pin 4 and GND that is closed while
 * the door is closed (on an ESP32 use pin 18, on an ESP8266 pin 14). The
 * built-in LED shows the alarm.
 * Without wiring, open the Serial Monitor at 115200 baud and type a letter,
 * then press Enter: d opens or closes the door, m starts or stops the motor.
 *
 * PLC timers are off on small boards like the Uno to save memory, and this
 * sketch then only says so; see "Changing a setting" in the README to turn
 * them on. They are on for the Mega, Nano Every and 32-bit boards.
 */
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t DOOR_PIN = 18;
#elif defined(ESP8266)
const uint8_t DOOR_PIN = 14;
#else
const uint8_t DOOR_PIN = 4;
#endif
#ifdef LED_BUILTIN
const uint8_t ALARM_LED = LED_BUILTIN;
#else
const uint8_t ALARM_LED = 13;            // the board names no built-in LED: use yours
#endif

enum Sig : SignalId {
  SIG_DOOR, SIG_MOTOR,                   // the timers' inputs: 1 is on, 0 is off
  SIG_DOOR_PIN, SIG_DOOR_KEY, SIG_MOTOR_KEY,
  SIG_ALARM, SIG_FAN, SIG_LUBE,          // the timers' outputs, also 1 and 0
  SIG_COUNT
};
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
bool doorOpen = false;
bool motorOn = false;

void say(const __FlashStringHelper* what) {
  Serial.print(millis() / 1000.0, 1);
  Serial.print(F(" s  "));
  Serial.println(what);
}

#if PE_ENABLE_PLC_TIMERS
void onAlarm(Arg on) {
  digitalWrite(ALARM_LED, on.i ? HIGH : LOW);
  say(on.i ? F("ALARM: the door has been open for 10 s") : F("alarm off"));
}
void onFan(Arg on)  { say(on.i ? F("fan on") : F("fan off")); }
void onLube(Arg on) { say(on.i ? F("lube pump on") : F("lube pump off")); }

void setDoor(bool open) {
  doorOpen = open;
  events.emit(SIG_DOOR, Arg::Int(open));
  say(open ? F("door open") : F("door closed"));
}

void onDoorPin(Arg level) { setDoor(level.i == HIGH); }   // the switch opens with the door
void onDoorKey()          { setDoor(!doorOpen); }         // d: the same without a switch

void onMotorKey() {                      // m: start or stop the motor
  motorOn = !motorOn;
  events.emit(SIG_MOTOR, Arg::Int(motorOn));
  say(motorOn ? F("motor started") : F("motor stopped"));
}
#endif

void setup() {
  Serial.begin(115200);
#if PE_ENABLE_PLC_TIMERS
  pinMode(ALARM_LED, OUTPUT);
  pinMode(DOOR_PIN, INPUT_PULLUP);
  events.connect(SIG_ALARM, onAlarm);
  events.connect(SIG_FAN, onFan);
  events.connect(SIG_LUBE, onLube);
  events.connect(SIG_DOOR_PIN, onDoorPin);
  events.connect(SIG_DOOR_KEY, onDoorKey);
  events.connect(SIG_MOTOR_KEY, onMotorKey);

  // The same signal for on and off: it carries 1 when the output turns on
  // and 0 when it turns off, so one slot handles both.
  events.onDelay(SIG_DOOR, 10000, SIG_ALARM, SIG_ALARM);
  events.offDelay(SIG_MOTOR, 5000, SIG_FAN, SIG_FAN);
  events.pulse(SIG_MOTOR, 2000, SIG_LUBE, SIG_LUBE);

  events.watchPin(DOOR_PIN, SIG_DOOR_PIN);
  events.onKey(Serial, 'd', SIG_DOOR_KEY);
  events.onKey(Serial, 'm', SIG_MOTOR_KEY);
  Serial.println(F("Type d (door) or m (motor) and press Enter."));
#else
  Serial.println(F("PLC timers are turned off on this board: set PE_ENABLE_PLC_TIMERS to 1 (see the README)."));
#endif
}

void loop() {
  events.update();
}
