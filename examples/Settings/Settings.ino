/*
 * Settings - print the settings PulseEvents is using on this board
 *
 * Upload it and open the Serial Monitor at 115200 baud. It says whether your
 * settings file (PulseEventsSettings.h) was found, which preset is in use, and
 * every size and feature. Type p and press Enter to print it all again.
 *
 * To change a setting, copy extras/PulseEventsSettings.h from the library into
 * your Arduino libraries folder, next to the PulseEvents folder, and edit it.
 * The README explains it under "Changing a setting". No wiring needed.
 */
#include <PulseEvents.h>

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
#if defined(PE_SETTINGS_FILE)
  Serial.println(F("Settings file: PulseEventsSettings.h found"));
#else
  Serial.println(F("Settings file: none found, using the defaults"));
#endif
#if defined(PE_PRESET_TINY)
  Serial.println(F("Preset: TINY"));
#elif defined(PE_PRESET_SMALL)
  Serial.println(F("Preset: SMALL"));
#else
  Serial.println(F("Preset: LARGE"));
#endif

  Serial.println(F("Sizes:"));
  show(F("PE_MAX_SIGNALS"), PE_MAX_SIGNALS);
  show(F("PE_MAX_SLOTS"), PE_MAX_SLOTS);
  show(F("PE_QUEUE_SIZE"), PE_QUEUE_SIZE);
  show(F("PE_MAX_SCHEDULED"), PE_MAX_SCHEDULED);
  show(F("PE_MAX_DEBOUNCE"), PE_MAX_DEBOUNCE);
  show(F("PE_MAX_DEPENDENCIES"), PE_MAX_DEPENDENCIES);
  show(F("PE_MAX_CHAINS"), PE_MAX_CHAINS);
  show(F("PE_MAX_CHAIN_LEN"), PE_MAX_CHAIN_LEN);
  show(F("PE_MAX_RECORDING"), PE_MAX_RECORDING);
  show(F("PE_MAX_WATCHDOGS"), PE_MAX_WATCHDOGS);
  show(F("PE_MAX_INPUTS"), PE_MAX_INPUTS);
  show(F("PE_MAX_KEYS"), PE_MAX_KEYS);
  show(F("PE_URGENT_QUEUE_SIZE"), PE_URGENT_QUEUE_SIZE);
  show(F("PE_MAX_SEQUENCES"), PE_MAX_SEQUENCES);
  show(F("PE_MAX_COMMANDS"), PE_MAX_COMMANDS);
  show(F("PE_COMMAND_LINE"), PE_COMMAND_LINE);
  show(F("PE_MAX_PLC_TIMERS"), PE_MAX_PLC_TIMERS);
  show(F("PE_MAX_KEYPADS"), PE_MAX_KEYPADS);

  Serial.println(F("Features:"));
  feature(F("PE_ENABLE_PRIORITIES"), PE_ENABLE_PRIORITIES);
  feature(F("PE_ENABLE_CONSTRAINTS"), PE_ENABLE_CONSTRAINTS);
  feature(F("PE_ENABLE_DEBOUNCING"), PE_ENABLE_DEBOUNCING);
  feature(F("PE_ENABLE_DEPENDENCIES"), PE_ENABLE_DEPENDENCIES);
  feature(F("PE_ENABLE_SCHEDULING"), PE_ENABLE_SCHEDULING);
  feature(F("PE_ENABLE_CHAINS"), PE_ENABLE_CHAINS);
  feature(F("PE_ENABLE_RECORDING"), PE_ENABLE_RECORDING);
  feature(F("PE_ENABLE_PERFORMANCE"), PE_ENABLE_PERFORMANCE);
  feature(F("PE_ENABLE_SLOW_WATCH"), PE_ENABLE_SLOW_WATCH);
  feature(F("PE_ENABLE_HOOKS"), PE_ENABLE_HOOKS);
  feature(F("PE_ENABLE_WATCHDOGS"), PE_ENABLE_WATCHDOGS);
  feature(F("PE_ENABLE_INPUTS"), PE_ENABLE_INPUTS);
  feature(F("PE_ENABLE_TRACE"), PE_ENABLE_TRACE);
  feature(F("PE_ENABLE_LAST_FIRED"), PE_ENABLE_LAST_FIRED);
  feature(F("PE_ENABLE_URGENT"), PE_ENABLE_URGENT);
  feature(F("PE_ENABLE_SEQUENCES"), PE_ENABLE_SEQUENCES);
  feature(F("PE_ENABLE_COMMANDS"), PE_ENABLE_COMMANDS);
  feature(F("PE_ENABLE_PLC_TIMERS"), PE_ENABLE_PLC_TIMERS);
  feature(F("PE_ENABLE_KEYPADS"), PE_ENABLE_KEYPADS);
  feature(F("PE_ENABLE_WIDE_ARG"), PE_ENABLE_WIDE_ARG);

  Serial.println(F("Timing and limits:"));
  show(F("PE_INPUT_POLL_MS"), PE_INPUT_POLL_MS);
  show(F("PE_DEFAULT_PRIORITY"), PE_DEFAULT_PRIORITY);
  show(F("PE_MAX_CHAIN_DEPTH"), PE_MAX_CHAIN_DEPTH);
  show(F("PE_MAX_NESTING"), PE_MAX_NESTING);
  show(F("PE_MAX_EVENTS_PER_UPDATE"), PE_MAX_EVENTS_PER_UPDATE);
  show(F("PE_SEQ_MAX_WAIT"), PE_SEQ_MAX_WAIT);

  Serial.print(F("A PulseEvents object takes "));
  Serial.print((unsigned)sizeof(PulseEvents));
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
