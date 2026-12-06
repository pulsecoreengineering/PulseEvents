/*
 * PulseEventsConfig.h - compile-time configuration
 *
 * A preset is chosen automatically, or force one with a -D flag. On AVR the
 * choice follows the chip's SRAM size, so unlisted parts still get one that fits:
 *   -DPE_PRESET_TINY     AVR up to 2.5 KB RAM (Uno, Nano, Pro Mini, Leonardo, ATtiny);
 *                        smaller pools on chips with 1 KB or less
 *   -DPE_PRESET_SMALL    AVR up to 8 KB RAM   (Mega 2560, Nano Every, ATmega644)
 *   -DPE_PRESET_LARGE    bigger AVR, ESP32 / ESP8266 / ARM / host tests
 *
 * To change a setting, use a settings file: copy extras/PulseEventsSettings.h,
 * which lists every setting, next to the PulseEvents folder in your Arduino
 * libraries folder (or onto the include path, e.g. PlatformIO's include/ with
 * -I include) and edit it. A build flag (-DPE_MAX_SLOTS=24) that reaches every
 * file works too. Do not #define them in your sketch before
 * #include <PulseEvents.h>: the library's .cpp is compiled separately and would
 * not see them. The check at the end of this file turns that mistake into a
 * link error.
 * All names carry the PE_ prefix so they cannot collide with your own code.
 *
 * Author: Alex Gabriel Malisa
 */
#ifndef PULSEEVENTS_CONFIG_H
#define PULSEEVENTS_CONFIG_H

// ---------------------------------------------------------------
// Your settings file, read before anything else
// ---------------------------------------------------------------
// The sketch and the library's .cpp both include this header, so both read the
// same file. The path is relative to this file: libraries/PulseEvents/src/../../
// is the libraries folder itself. PE_SETTINGS_FILE tells the Settings example
// that a file was found.
#if defined(__has_include)
  #if __has_include("../../PulseEventsSettings.h")
    #include "../../PulseEventsSettings.h"
    #define PE_SETTINGS_FILE 1
  #elif __has_include(<PulseEventsSettings.h>)
    #include <PulseEventsSettings.h>
    #define PE_SETTINGS_FILE 1
  #endif
#endif

// ---------------------------------------------------------------
// Preset auto-detection
// ---------------------------------------------------------------
#if defined(__AVR__)
  #include <avr/io.h>                    // RAMSTART / RAMEND for this chip
#endif
#if !defined(PE_PRESET_TINY) && !defined(PE_PRESET_SMALL) && !defined(PE_PRESET_LARGE)
  #if defined(__AVR__)
    #if defined(RAMSTART) && defined(RAMEND) && (RAMEND - RAMSTART + 1) > 8192
      #define PE_PRESET_LARGE
    #elif defined(RAMSTART) && defined(RAMEND) && (RAMEND - RAMSTART + 1) > 2560
      #define PE_PRESET_SMALL
    #else
      #define PE_PRESET_TINY                 // up to 2.5 KB, or size unknown
    #endif
  #else
    #define PE_PRESET_LARGE
  #endif
#endif

// ---------------------------------------------------------------
// Preset defaults (features: 1 = on, 0 = off)
// ---------------------------------------------------------------
#if defined(PE_PRESET_TINY)
  #define PE_DEF_PRIORITIES      1
  #define PE_DEF_CONSTRAINTS     1
  #define PE_DEF_DEBOUNCING      1
  #define PE_DEF_DEPENDENCIES    1
  #define PE_DEF_SCHEDULING      1
  #define PE_DEF_CHAINS          0
  #define PE_DEF_RECORDING       0
  #define PE_DEF_PERFORMANCE     0
  #define PE_DEF_SLOW_WATCH      0
  #define PE_DEF_HOOKS           0
  #define PE_DEF_WATCHDOGS       1
  #define PE_DEF_INPUTS          1
  #define PE_DEF_TRACE           1
  #define PE_DEF_URGENT          0
  #define PE_DEF_SEQUENCES       0
  #define PE_DEF_COMMANDS        0
  #define PE_DEF_PLC_TIMERS      0

  #if defined(__AVR__) && defined(RAMSTART) && defined(RAMEND) && (RAMEND - RAMSTART + 1) <= 1024
    // 1 KB of RAM or less (ATtiny85, ATtiny84, ATmega8): smaller pools and no
    // last-fired record, so most of the RAM is left for the sketch
    #define PE_DEF_LAST_FIRED      0
    #define PE_DEF_KEYPADS         0
    #define PE_DEF_MAX_SIGNALS        8
    #define PE_DEF_MAX_SLOTS          8
    #define PE_DEF_QUEUE_SIZE         4
    #define PE_DEF_MAX_SCHEDULED      2
    #define PE_DEF_MAX_DEBOUNCE       2
    #define PE_DEF_MAX_DEPENDENCIES   2
    #define PE_DEF_MAX_CHAINS         1
    #define PE_DEF_MAX_CHAIN_LEN      3
    #define PE_DEF_MAX_RECORDING      4
    #define PE_DEF_MAX_WATCHDOGS      1
    #define PE_DEF_MAX_INPUTS         2
    #define PE_DEF_MAX_KEYS           2
    #define PE_DEF_URGENT_QUEUE_SIZE  2
    #define PE_DEF_MAX_SEQUENCES      2
    #define PE_DEF_MAX_COMMANDS       4
    #define PE_DEF_COMMAND_LINE       16
    #define PE_DEF_MAX_PLC_TIMERS     2
    #define PE_DEF_MAX_KEYPADS        1
  #else
    #define PE_DEF_LAST_FIRED      1
    #define PE_DEF_KEYPADS         1
    #define PE_DEF_MAX_SIGNALS        8
    #define PE_DEF_MAX_SLOTS          12
    #define PE_DEF_QUEUE_SIZE         6
    #define PE_DEF_MAX_SCHEDULED      4
    #define PE_DEF_MAX_DEBOUNCE       3
    #define PE_DEF_MAX_DEPENDENCIES   4
    #define PE_DEF_MAX_CHAINS         2
    #define PE_DEF_MAX_CHAIN_LEN      3
    #define PE_DEF_MAX_RECORDING      8
    #define PE_DEF_MAX_WATCHDOGS      2
    #define PE_DEF_MAX_INPUTS         3
    #define PE_DEF_MAX_KEYS           4
    #define PE_DEF_URGENT_QUEUE_SIZE  2
    #define PE_DEF_MAX_SEQUENCES      2
    #define PE_DEF_MAX_COMMANDS       4
    #define PE_DEF_COMMAND_LINE       32
    #define PE_DEF_MAX_PLC_TIMERS     2
    #define PE_DEF_MAX_KEYPADS        1
  #endif
#elif defined(PE_PRESET_SMALL)
  #define PE_DEF_PRIORITIES      1
  #define PE_DEF_CONSTRAINTS     1
  #define PE_DEF_DEBOUNCING      1
  #define PE_DEF_DEPENDENCIES    1
  #define PE_DEF_SCHEDULING      1
  #define PE_DEF_CHAINS          1
  #define PE_DEF_RECORDING       1
  #define PE_DEF_PERFORMANCE     0
  #define PE_DEF_SLOW_WATCH      1
  #define PE_DEF_HOOKS           1
  #define PE_DEF_WATCHDOGS       1
  #define PE_DEF_INPUTS          1
  #define PE_DEF_TRACE           1
  #define PE_DEF_URGENT          1
  #define PE_DEF_SEQUENCES       1
  #define PE_DEF_COMMANDS        1
  #define PE_DEF_PLC_TIMERS      1
  #define PE_DEF_KEYPADS         1
  #define PE_DEF_LAST_FIRED      1

  #define PE_DEF_MAX_SIGNALS        16
  #define PE_DEF_MAX_SLOTS          32
  #define PE_DEF_QUEUE_SIZE         16
  #define PE_DEF_MAX_SCHEDULED      8
  #define PE_DEF_MAX_DEBOUNCE       6
  #define PE_DEF_MAX_DEPENDENCIES   12
  #define PE_DEF_MAX_CHAINS         6
  #define PE_DEF_MAX_CHAIN_LEN      4
  #define PE_DEF_MAX_RECORDING      24
  #define PE_DEF_MAX_WATCHDOGS      4
  #define PE_DEF_MAX_INPUTS         4
  #define PE_DEF_MAX_KEYS           8
  #define PE_DEF_URGENT_QUEUE_SIZE  4
  #define PE_DEF_MAX_SEQUENCES      4
  #define PE_DEF_MAX_COMMANDS       8
  #define PE_DEF_COMMAND_LINE       64
  #define PE_DEF_MAX_PLC_TIMERS     4
  #define PE_DEF_MAX_KEYPADS        1
#else // PE_PRESET_LARGE
  #define PE_DEF_PRIORITIES      1
  #define PE_DEF_CONSTRAINTS     1
  #define PE_DEF_DEBOUNCING      1
  #define PE_DEF_DEPENDENCIES    1
  #define PE_DEF_SCHEDULING      1
  #define PE_DEF_CHAINS          1
  #define PE_DEF_RECORDING       1
  #define PE_DEF_PERFORMANCE     1
  #define PE_DEF_SLOW_WATCH      1
  #define PE_DEF_HOOKS           1
  #define PE_DEF_WATCHDOGS       1
  #define PE_DEF_INPUTS          1
  #define PE_DEF_TRACE           1
  #define PE_DEF_URGENT          1
  #define PE_DEF_SEQUENCES       1
  #define PE_DEF_COMMANDS        1
  #define PE_DEF_PLC_TIMERS      1
  #define PE_DEF_KEYPADS         1
  #define PE_DEF_LAST_FIRED      1

  #define PE_DEF_MAX_SIGNALS        32
  #define PE_DEF_MAX_SLOTS          64
  #define PE_DEF_QUEUE_SIZE         32
  #define PE_DEF_MAX_SCHEDULED      16
  #define PE_DEF_MAX_DEBOUNCE       12
  #define PE_DEF_MAX_DEPENDENCIES   24
  #define PE_DEF_MAX_CHAINS         12
  #define PE_DEF_MAX_CHAIN_LEN      5
  #define PE_DEF_MAX_RECORDING      64
  #define PE_DEF_MAX_WATCHDOGS      8
  #define PE_DEF_MAX_INPUTS         8
  #define PE_DEF_MAX_KEYS           16
  #define PE_DEF_URGENT_QUEUE_SIZE  4
  #define PE_DEF_MAX_SEQUENCES      8
  #define PE_DEF_MAX_COMMANDS       16
  #define PE_DEF_COMMAND_LINE       96
  #define PE_DEF_MAX_PLC_TIMERS     8
  #define PE_DEF_MAX_KEYPADS        2
#endif

// ---------------------------------------------------------------
// Final values (user overrides win)
// ---------------------------------------------------------------
#ifndef PE_ENABLE_PRIORITIES
  #define PE_ENABLE_PRIORITIES   PE_DEF_PRIORITIES    // slot priority ordering
#endif
#ifndef PE_ENABLE_CONSTRAINTS
  #define PE_ENABLE_CONSTRAINTS  PE_DEF_CONSTRAINTS   // throttle + condition gate
#endif
#ifndef PE_ENABLE_DEBOUNCING
  #define PE_ENABLE_DEBOUNCING   PE_DEF_DEBOUNCING    // true trailing-edge debounce
#endif
#ifndef PE_ENABLE_DEPENDENCIES
  #define PE_ENABLE_DEPENDENCIES PE_DEF_DEPENDENCIES  // "X only after Y" rules
#endif
#ifndef PE_ENABLE_SCHEDULING
  #define PE_ENABLE_SCHEDULING   PE_DEF_SCHEDULING    // delayed / repeating emits
#endif
#ifndef PE_ENABLE_CHAINS
  #define PE_ENABLE_CHAINS       PE_DEF_CHAINS        // trigger -> follow-up signals
#endif
#ifndef PE_ENABLE_RECORDING
  #define PE_ENABLE_RECORDING    PE_DEF_RECORDING     // record + non-blocking playback
#endif
#ifndef PE_ENABLE_PERFORMANCE
  #define PE_ENABLE_PERFORMANCE  PE_DEF_PERFORMANCE   // per-signal timing stats
#endif
#ifndef PE_ENABLE_SLOW_WATCH
  #define PE_ENABLE_SLOW_WATCH   PE_DEF_SLOW_WATCH    // report slots that run long
#endif
#ifndef PE_ENABLE_HOOKS
  #define PE_ENABLE_HOOKS        PE_DEF_HOOKS         // before/after-fire hooks
#endif
#ifndef PE_ENABLE_WIDE_ARG
  #define PE_ENABLE_WIDE_ARG     0                    // 8-byte payload: Arg::Long, Double, Pair
#endif
#ifndef PE_ENABLE_INPUTS
  #define PE_ENABLE_INPUTS       PE_DEF_INPUTS        // pins, buttons, analog pins, encoders, keys
#endif
#ifndef PE_ENABLE_TRACE
  #define PE_ENABLE_TRACE        PE_DEF_TRACE         // traceTo(): print each event as it happens
#endif
#ifndef PE_ENABLE_LAST_FIRED
  #define PE_ENABLE_LAST_FIRED   PE_DEF_LAST_FIRED    // msSince(), lastValue(), setChangesOnly()
#endif
#ifndef PE_ENABLE_URGENT
  #define PE_ENABLE_URGENT       PE_DEF_URGENT        // setUrgent(): a separate queue handled first
#endif
#ifndef PE_ENABLE_SEQUENCES
  #define PE_ENABLE_SEQUENCES    PE_DEF_SEQUENCES     // steps that wait for signals or time
#endif
#ifndef PE_ENABLE_PLC_TIMERS                         // onDelay(), offDelay(), pulse()
  #define PE_ENABLE_PLC_TIMERS PE_DEF_PLC_TIMERS
#endif
#ifndef PE_ENABLE_KEYPADS                            // addKeypad(): row and column keypads
  #if PE_DEF_KEYPADS && PE_ENABLE_INPUTS             // they use the inputs' timing, so off with them
    #define PE_ENABLE_KEYPADS    1
  #else
    #define PE_ENABLE_KEYPADS    0
  #endif
#endif
#ifndef PE_ENABLE_COMMANDS                           // onCommand(): line commands with arguments
  #if PE_DEF_COMMANDS && PE_ENABLE_INPUTS            // they share the key reader, so off with the inputs
    #define PE_ENABLE_COMMANDS   1
  #else
    #define PE_ENABLE_COMMANDS   0
  #endif
#endif
#ifndef PE_ENABLE_WATCHDOGS
  #define PE_ENABLE_WATCHDOGS    PE_DEF_WATCHDOGS     // "B must follow A within N ms"
#endif

#ifndef PE_MAX_SIGNALS
  #define PE_MAX_SIGNALS       PE_DEF_MAX_SIGNALS      // valid ids are 0..PE_MAX_SIGNALS-1
#endif
#ifndef PE_MAX_SLOTS
  #define PE_MAX_SLOTS         PE_DEF_MAX_SLOTS        // total slots, shared by all signals
#endif
#ifndef PE_QUEUE_SIZE
  #define PE_QUEUE_SIZE        PE_DEF_QUEUE_SIZE       // pending events (ISR-safe ring buffer)
#endif
#ifndef PE_MAX_SCHEDULED
  #define PE_MAX_SCHEDULED     PE_DEF_MAX_SCHEDULED
#endif
#ifndef PE_MAX_DEBOUNCE
  #define PE_MAX_DEBOUNCE      PE_DEF_MAX_DEBOUNCE
#endif
#ifndef PE_MAX_DEPENDENCIES
  #define PE_MAX_DEPENDENCIES  PE_DEF_MAX_DEPENDENCIES
#endif
#ifndef PE_MAX_CHAINS
  #define PE_MAX_CHAINS        PE_DEF_MAX_CHAINS
#endif
#ifndef PE_MAX_CHAIN_LEN
  #define PE_MAX_CHAIN_LEN     PE_DEF_MAX_CHAIN_LEN
#endif
#ifndef PE_MAX_RECORDING
  #define PE_MAX_RECORDING     PE_DEF_MAX_RECORDING
#endif
#ifndef PE_MAX_WATCHDOGS
  #define PE_MAX_WATCHDOGS     PE_DEF_MAX_WATCHDOGS
#endif
#ifndef PE_MAX_INPUTS
  #define PE_MAX_INPUTS        PE_DEF_MAX_INPUTS       // pins, buttons, analog pins and encoders
#endif
#ifndef PE_MAX_KEYS
  #define PE_MAX_KEYS          PE_DEF_MAX_KEYS         // keys mapped with onKey()
#endif
#ifndef PE_URGENT_QUEUE_SIZE
  #define PE_URGENT_QUEUE_SIZE PE_DEF_URGENT_QUEUE_SIZE   // urgent events waiting at once
#endif
#ifndef PE_MAX_SEQUENCES
  #define PE_MAX_SEQUENCES     PE_DEF_MAX_SEQUENCES    // sequences started at least once
#endif
#ifndef PE_SEQ_MAX_WAIT
  #define PE_SEQ_MAX_WAIT      4                       // signals one PE_AWAIT can name
#endif
#ifndef PE_MAX_COMMANDS
  #define PE_MAX_COMMANDS      PE_DEF_MAX_COMMANDS     // commands registered with onCommand()
#endif
#ifndef PE_COMMAND_LINE
  #define PE_COMMAND_LINE      PE_DEF_COMMAND_LINE     // longest command line, in characters
#endif
#ifndef PE_MAX_PLC_TIMERS
  #define PE_MAX_PLC_TIMERS    PE_DEF_MAX_PLC_TIMERS   // on-delay, off-delay and pulse timers
#endif
#ifndef PE_MAX_KEYPADS
  #define PE_MAX_KEYPADS       PE_DEF_MAX_KEYPADS      // keypads added with addKeypad()
#endif
#ifndef PE_INPUT_POLL_MS
  #define PE_INPUT_POLL_MS     10                      // analog read interval; msUntilNext() cap with inputs
#endif

#ifndef PE_DEFAULT_PRIORITY
  #define PE_DEFAULT_PRIORITY  5                       // higher runs first
#endif
#ifndef PE_MAX_CHAIN_DEPTH
  #define PE_MAX_CHAIN_DEPTH   32                      // emit->emit->... hops before a cycle is cut off
#endif
#ifndef PE_MAX_NESTING
  #define PE_MAX_NESTING       8                       // emitNow() recursion depth (stack guard)
#endif
#ifndef PE_MAX_EVENTS_PER_UPDATE
  #define PE_MAX_EVENTS_PER_UPDATE 16                  // keeps update() from starving loop()
#endif

// Time source - override to use a different clock
#ifndef PE_MILLIS
  #define PE_MILLIS() millis()
#endif
#ifndef PE_MICROS
  #define PE_MICROS() micros()
#endif

// ---------------------------------------------------------------
// Sanity checks (fail at compile time, not in the field)
// ---------------------------------------------------------------
#if PE_MAX_SIGNALS < 1 || PE_MAX_SIGNALS > 250
  #error "PE_MAX_SIGNALS must be 1..250 (ids 0xFE/0xFF are reserved)"
#endif
#if PE_MAX_SLOTS > 250 || PE_QUEUE_SIZE > 250 || PE_MAX_SCHEDULED > 250 || PE_MAX_WATCHDOGS > 250 || \
    PE_MAX_INPUTS > 250 || PE_MAX_KEYS > 250
  #error "PE_MAX_SLOTS, PE_QUEUE_SIZE, PE_MAX_SCHEDULED, PE_MAX_WATCHDOGS, PE_MAX_INPUTS and PE_MAX_KEYS must be <= 250"
#endif
#if PE_MAX_INPUTS < 1 || PE_MAX_KEYS < 1
  #error "PE_MAX_INPUTS and PE_MAX_KEYS must be at least 1 (turn inputs off with PE_ENABLE_INPUTS 0)"
#endif
#if PE_URGENT_QUEUE_SIZE < 1 || PE_URGENT_QUEUE_SIZE > 250 || PE_MAX_SEQUENCES < 1 || PE_MAX_SEQUENCES > 250
  #error "PE_URGENT_QUEUE_SIZE and PE_MAX_SEQUENCES must be 1..250"
#endif
#if PE_SEQ_MAX_WAIT < 1 || PE_SEQ_MAX_WAIT > 8
  #error "PE_SEQ_MAX_WAIT must be 1..8"
#endif
#if PE_MAX_COMMANDS < 1 || PE_MAX_COMMANDS > 250 || PE_COMMAND_LINE < 8 || PE_COMMAND_LINE > 250
  #error "PE_MAX_COMMANDS must be 1..250 and PE_COMMAND_LINE 8..250"
#endif
#if PE_MAX_PLC_TIMERS < 1 || PE_MAX_PLC_TIMERS > 250 || PE_MAX_KEYPADS < 1 || PE_MAX_KEYPADS > 8
  #error "PE_MAX_PLC_TIMERS must be 1..250 and PE_MAX_KEYPADS 1..8"
#endif
#if PE_ENABLE_KEYPADS && !PE_ENABLE_INPUTS
  #error "PE_ENABLE_KEYPADS needs PE_ENABLE_INPUTS (keypads use the inputs' timing)"
#endif
#if PE_ENABLE_COMMANDS && !PE_ENABLE_INPUTS
  #error "PE_ENABLE_COMMANDS needs PE_ENABLE_INPUTS (commands share the key reader)"
#endif
#if PE_INPUT_POLL_MS < 1 || PE_INPUT_POLL_MS > 60000
  #error "PE_INPUT_POLL_MS must be 1..60000"
#endif
#if PE_MAX_CHAIN_DEPTH > 254 || PE_MAX_NESTING > 254
  #error "PE_MAX_CHAIN_DEPTH and PE_MAX_NESTING must be <= 254"
#endif
#if PE_QUEUE_SIZE < 2
  #error "PE_QUEUE_SIZE must be at least 2"
#endif
#if PE_ENABLE_CHAINS && !PE_ENABLE_SCHEDULING
  #error "PE_ENABLE_CHAINS needs PE_ENABLE_SCHEDULING (chain delays use the scheduler)"
#endif

// ---------------------------------------------------------------
// Settings check
// ---------------------------------------------------------------
// Your sketch and the library's .cpp are compiled separately. If they see
// different sizes, they disagree about the layout of a PulseEvents object and
// memory is corrupted at run time. The settings that change the layout are the
// template arguments below. update() and emitNow() call check(), which the
// library compiles only for its own settings, so a mismatch fails the link with
//   undefined reference to `PulseEvents_settings_differ_from_library<...>::check()'
// (Template arguments, not a pasted macro name: the Arduino builder preprocesses
// sketches with comments kept, which breaks token pasting.)
template <int Priorities, int Constraints, int Debouncing, int Dependencies, int Scheduling,
          int Chains, int Recording, int Performance, int SlowWatch, int Hooks, int Watchdogs, int Inputs, int WideArg,
          int Trace, int LastFired, int Urgent, int Sequences, int Commands,
          int MaxSignals, int MaxSlots, int QueueSize, int MaxScheduled, int MaxDebounce,
          int MaxDependencies, int MaxChains, int MaxChainLen, int MaxRecording, int MaxWatchdogs, int MaxInputs,
          int MaxKeys, int UrgentQueueSize, int MaxSequences, int SeqMaxWait, int MaxCommands, int CommandLine,
          int PlcTimers, int MaxPlcTimers, int Keypads, int MaxKeypads>
struct PulseEvents_settings_differ_from_library {
    static void check();
};
typedef PulseEvents_settings_differ_from_library<
    PE_ENABLE_PRIORITIES, PE_ENABLE_CONSTRAINTS, PE_ENABLE_DEBOUNCING, PE_ENABLE_DEPENDENCIES,
    PE_ENABLE_SCHEDULING, PE_ENABLE_CHAINS, PE_ENABLE_RECORDING, PE_ENABLE_PERFORMANCE,
    PE_ENABLE_SLOW_WATCH, PE_ENABLE_HOOKS, PE_ENABLE_WATCHDOGS, PE_ENABLE_INPUTS, PE_ENABLE_WIDE_ARG,
    PE_ENABLE_TRACE, PE_ENABLE_LAST_FIRED, PE_ENABLE_URGENT, PE_ENABLE_SEQUENCES, PE_ENABLE_COMMANDS,
    PE_MAX_SIGNALS, PE_MAX_SLOTS, PE_QUEUE_SIZE, PE_MAX_SCHEDULED, PE_MAX_DEBOUNCE,
    PE_MAX_DEPENDENCIES, PE_MAX_CHAINS, PE_MAX_CHAIN_LEN, PE_MAX_RECORDING, PE_MAX_WATCHDOGS, PE_MAX_INPUTS,
    PE_MAX_KEYS, PE_URGENT_QUEUE_SIZE, PE_MAX_SEQUENCES, PE_SEQ_MAX_WAIT, PE_MAX_COMMANDS, PE_COMMAND_LINE,
    PE_ENABLE_PLC_TIMERS, PE_MAX_PLC_TIMERS, PE_ENABLE_KEYPADS, PE_MAX_KEYPADS> PESettingsCheck;

#endif // PULSEEVENTS_CONFIG_H
