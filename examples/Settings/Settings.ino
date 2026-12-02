/*
 * Settings - print the settings SignalSlot is using on this board
 *
 * Upload it and open the Serial Monitor at 115200 baud. It says whether your
 * settings file (SignalSlotSettings.h) was found, which preset is in use, and
 * every size and feature. Type p and press Enter to print it all again.
 *
 * To change a setting, copy extras/SignalSlotSettings.h from the library into
 * your Arduino libraries folder, next to the SignalSlot folder, and edit it.
 * The README explains it under "Changing a setting". No wiring needed.
 */
#include <SignalSlot.h>

void show(const __FlashStringHelper* name, long value) {
  Serial.print(F("  "));
  Serial.print(name);
  Serial.print(F(": "));
  Serial.println(value);
}

void feature(const __FlashStringHelper* name, bool on) {
  Serial.print(F("  "));
  Serial.print(name);
  Serial.println(on ? F(": on") : F(": off"));
}

void printSettings() {
#if defined(SS_SETTINGS_FILE)
  Serial.println(F("Settings file: SignalSlotSettings.h found"));
#else
  Serial.println(F("Settings file: none found, using the defaults"));
#endif
#if defined(SS_PRESET_TINY)
  Serial.println(F("Preset: TINY"));
#elif defined(SS_PRESET_SMALL)
  Serial.println(F("Preset: SMALL"));
#else
  Serial.println(F("Preset: LARGE"));
#endif

  Serial.println(F("Sizes:"));
  show(F("SS_MAX_SIGNALS"), SS_MAX_SIGNALS);
  show(F("SS_MAX_SLOTS"), SS_MAX_SLOTS);
  show(F("SS_QUEUE_SIZE"), SS_QUEUE_SIZE);
  show(F("SS_MAX_SCHEDULED"), SS_MAX_SCHEDULED);
  show(F("SS_MAX_DEBOUNCE"), SS_MAX_DEBOUNCE);
  show(F("SS_MAX_DEPENDENCIES"), SS_MAX_DEPENDENCIES);
  show(F("SS_MAX_CHAINS"), SS_MAX_CHAINS);
  show(F("SS_MAX_CHAIN_LEN"), SS_MAX_CHAIN_LEN);
  show(F("SS_MAX_RECORDING"), SS_MAX_RECORDING);
  show(F("SS_MAX_WATCHDOGS"), SS_MAX_WATCHDOGS);
  show(F("SS_MAX_INPUTS"), SS_MAX_INPUTS);
  show(F("SS_MAX_KEYS"), SS_MAX_KEYS);
  show(F("SS_URGENT_QUEUE_SIZE"), SS_URGENT_QUEUE_SIZE);
  show(F("SS_MAX_SEQUENCES"), SS_MAX_SEQUENCES);
  show(F("SS_MAX_COMMANDS"), SS_MAX_COMMANDS);
  show(F("SS_COMMAND_LINE"), SS_COMMAND_LINE);
  show(F("SS_MAX_PLC_TIMERS"), SS_MAX_PLC_TIMERS);
  show(F("SS_MAX_KEYPADS"), SS_MAX_KEYPADS);

  Serial.println(F("Features:"));
  feature(F("SS_ENABLE_PRIORITIES"), SS_ENABLE_PRIORITIES);
  feature(F("SS_ENABLE_CONSTRAINTS"), SS_ENABLE_CONSTRAINTS);
  feature(F("SS_ENABLE_DEBOUNCING"), SS_ENABLE_DEBOUNCING);
  feature(F("SS_ENABLE_DEPENDENCIES"), SS_ENABLE_DEPENDENCIES);
  feature(F("SS_ENABLE_SCHEDULING"), SS_ENABLE_SCHEDULING);
  feature(F("SS_ENABLE_CHAINS"), SS_ENABLE_CHAINS);
  feature(F("SS_ENABLE_RECORDING"), SS_ENABLE_RECORDING);
  feature(F("SS_ENABLE_PERFORMANCE"), SS_ENABLE_PERFORMANCE);
  feature(F("SS_ENABLE_SLOW_WATCH"), SS_ENABLE_SLOW_WATCH);
  feature(F("SS_ENABLE_HOOKS"), SS_ENABLE_HOOKS);
  feature(F("SS_ENABLE_WATCHDOGS"), SS_ENABLE_WATCHDOGS);
  feature(F("SS_ENABLE_INPUTS"), SS_ENABLE_INPUTS);
  feature(F("SS_ENABLE_TRACE"), SS_ENABLE_TRACE);
  feature(F("SS_ENABLE_LAST_FIRED"), SS_ENABLE_LAST_FIRED);
  feature(F("SS_ENABLE_URGENT"), SS_ENABLE_URGENT);
  feature(F("SS_ENABLE_SEQUENCES"), SS_ENABLE_SEQUENCES);
  feature(F("SS_ENABLE_COMMANDS"), SS_ENABLE_COMMANDS);
  feature(F("SS_ENABLE_PLC_TIMERS"), SS_ENABLE_PLC_TIMERS);
  feature(F("SS_ENABLE_KEYPADS"), SS_ENABLE_KEYPADS);
  feature(F("SS_ENABLE_WIDE_ARG"), SS_ENABLE_WIDE_ARG);

  Serial.println(F("Timing and limits:"));
  show(F("SS_INPUT_POLL_MS"), SS_INPUT_POLL_MS);
  show(F("SS_DEFAULT_PRIORITY"), SS_DEFAULT_PRIORITY);
  show(F("SS_MAX_CHAIN_DEPTH"), SS_MAX_CHAIN_DEPTH);
  show(F("SS_MAX_NESTING"), SS_MAX_NESTING);
  show(F("SS_MAX_EVENTS_PER_UPDATE"), SS_MAX_EVENTS_PER_UPDATE);
  show(F("SS_SEQ_MAX_WAIT"), SS_SEQ_MAX_WAIT);

  Serial.print(F("A SignalSlot object takes "));
  Serial.print((unsigned)sizeof(SignalSlot));
  Serial.println(F(" bytes of RAM."));
  Serial.println(F("Type p to print this again."));
}

void setup() {
  Serial.begin(115200);
  printSettings();
}

void loop() {
  if (Serial.read() == 'p') printSettings();
}
