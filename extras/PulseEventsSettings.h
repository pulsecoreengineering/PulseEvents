/*
 * PulseEventsSettings.h - your settings for PulseEvents
 *
 * PulseEvents picks its sizes and features from your board. You only need this
 * file to change them. Every setting is listed below, switched off with // in
 * front. To change one, delete the // and change the number.
 *
 * Where this file goes
 *
 *   Arduino IDE: copy it into your Arduino libraries folder, NEXT TO the
 *   PulseEvents folder, not inside it:
 *
 *     Documents/Arduino/libraries/PulseEventsSettings.h   <- this file
 *     Documents/Arduino/libraries/PulseEvents/            <- the library
 *
 *   It then applies to every sketch you build, and it stays when you install
 *   a new version of the library.
 *
 *   PlatformIO: copy it into your project's include folder and add this line
 *   to platformio.ini:
 *
 *     build_flags = -I include
 *
 * To check that your changes took effect, upload the Settings example. It
 * prints the settings in use and whether this file was found.
 *
 * Do not #define these in your sketch instead. The library is compiled on its
 * own and would not see them, and the build stops with an error naming
 * PulseEvents_settings_differ_from_library.
 *
 * Each line shows the default for the three presets:
 *   TINY   AVR with up to 2.5 KB of RAM: Uno, Nano, Pro Mini, Leonardo
 *          (on chips with 1 KB or less, such as the ATtiny85, the numbers in
 *          brackets)
 *   SMALL  AVR with up to 8 KB of RAM: Mega 2560, Nano Every
 *   LARGE  everything else: ESP32, ESP8266, Pico, STM32, bigger AVR
 */
#ifndef SIGNALSLOT_SETTINGS_H
#define SIGNALSLOT_SETTINGS_H

// ---------------------------------------------------------------
// Preset: choose all the defaults at once (normally picked from the board)
// ---------------------------------------------------------------
// #define PE_PRESET_TINY
// #define PE_PRESET_SMALL
// #define PE_PRESET_LARGE

// ---------------------------------------------------------------
// Features: 1 = on, 0 = off.                                   TINY  SMALL  LARGE
// A feature that is off takes no RAM and no flash.
// ---------------------------------------------------------------
// #define PE_ENABLE_PRIORITIES    1  // slot priorities            1     1      1
// #define PE_ENABLE_CONSTRAINTS   1  // throttle and condition     1     1      1
// #define PE_ENABLE_DEBOUNCING    1  // setDebounce()              1     1      1
// #define PE_ENABLE_DEPENDENCIES  1  // "only after" rules         1     1      1
// #define PE_ENABLE_SCHEDULING    1  // every, after, schedule     1     1      1
// #define PE_ENABLE_CHAINS        1  // chains (need scheduling)   0     1      1
// #define PE_ENABLE_RECORDING     1  // record and play back       0     1      1
// #define PE_ENABLE_PERFORMANCE   1  // per-signal timing stats    0     0      1
// #define PE_ENABLE_SLOW_WATCH    1  // report slow slots          0     1      1
// #define PE_ENABLE_HOOKS         1  // before/after hooks         0     1      1
// #define PE_ENABLE_WATCHDOGS     1  // watchdogs                  1     1      1
// #define PE_ENABLE_INPUTS        1  // buttons, pins, analog,     1     1      1
//                                    //   encoders, keys
// #define PE_ENABLE_TRACE         1  // traceTo()                  1     1      1
// #define PE_ENABLE_LAST_FIRED    1  // msSince, lastValue,        1 (0) 1      1
//                                    //   setChangesOnly
// #define PE_ENABLE_URGENT        1  // setUrgent(): urgent        0     1      1
//                                    //   signals go first
// #define PE_ENABLE_SEQUENCES     1  // sequences: PE_AWAIT and    0     1      1
//                                    //   the other waits
// #define PE_ENABLE_COMMANDS      1  // onCommand(): commands      0     1      1
//                                    //   with numbers (needs inputs)
// #define PE_ENABLE_PLC_TIMERS    1  // onDelay, offDelay, pulse   0     1      1
// #define PE_ENABLE_KEYPADS       1  // addKeypad() (needs         1 (0) 1      1
//                                    //   inputs)
// #define PE_ENABLE_WIDE_ARG      1  // 8-byte value: Arg::Long,   0     0      0
//                                    //   Arg::Double, Arg::Pair

// ---------------------------------------------------------------
// Sizes: how many of each fit at once.                         TINY    SMALL  LARGE
// Bigger numbers use more RAM. The Diagnostics example shows
// the peaks, which tell you what your sketch really needs.
// ---------------------------------------------------------------
// #define PE_MAX_SIGNALS         8  // signals (1 to 250)         8 (8)   16     32
// #define PE_MAX_SLOTS          12  // slots, all signals         12 (8)  32     64
// #define PE_QUEUE_SIZE          6  // events waiting             6 (4)   16     32
// #define PE_MAX_SCHEDULED       4  // timers running at once     4 (2)   8      16
// #define PE_MAX_DEBOUNCE        3  // signals with debounce      3 (2)   6      12
// #define PE_MAX_DEPENDENCIES    4  // "only after" rules         4 (2)   12     24
// #define PE_MAX_CHAINS          2  // chains                     2 (1)   6      12
// #define PE_MAX_CHAIN_LEN       3  // steps in one chain         3 (3)   4      5
// #define PE_MAX_RECORDING       8  // events kept by recording   8 (4)   24     64
// #define PE_MAX_WATCHDOGS       2  // watchdogs                  2 (1)   4      8
// #define PE_MAX_INPUTS          3  // buttons, pins, analog      3 (2)   4      8
//                                   //   pins and encoders
// #define PE_MAX_KEYS            4  // keys for onKey()           4 (2)   8      16
// #define PE_URGENT_QUEUE_SIZE   2  // urgent events waiting      2 (2)   4      4
// #define PE_MAX_SEQUENCES       2  // sequences started          2 (2)   4      8
// #define PE_MAX_COMMANDS        4  // commands for onCommand()   4 (4)   8      16
// #define PE_COMMAND_LINE       32  // longest command line,     32 (16)  64     96
//                                   //   in characters
// #define PE_MAX_PLC_TIMERS      2  // PLC timers                 2 (2)   4      8
// #define PE_MAX_KEYPADS         1  // keypads (1 to 8)           1 (1)   1      2

// ---------------------------------------------------------------
// Timing and limits (the same on every board)
// ---------------------------------------------------------------
// #define PE_INPUT_POLL_MS          10  // ms between analog readings
// #define PE_DEFAULT_PRIORITY        5  // priority when connect() is given none
// #define PE_MAX_CHAIN_DEPTH        32  // A emits B emits A...: steps before it is stopped
// #define PE_MAX_NESTING             8  // emitNow() inside emitNow(): levels allowed
// #define PE_MAX_EVENTS_PER_UPDATE  16  // events handled by one update()
// #define PE_SEQ_MAX_WAIT            4  // signals one PE_AWAIT can name (1 to 8)

// ---------------------------------------------------------------
// Clock: replace millis() and micros(), for example with an RTOS tick
// ---------------------------------------------------------------
// #define PE_MILLIS() millis()
// #define PE_MICROS() micros()

#endif // SIGNALSLOT_SETTINGS_H
