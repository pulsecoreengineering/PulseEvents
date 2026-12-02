/*
 * SignalSlotConfig.h - compile-time configuration
 *
 * A preset is chosen automatically, or force one with a -D flag. On AVR the
 * choice follows the chip's SRAM size, so unlisted parts still get one that fits:
 *   -DSS_PRESET_TINY     AVR up to 2.5 KB RAM (Uno, Nano, Pro Mini, Leonardo, ATtiny);
 *                        smaller pools on chips with 1 KB or less
 *   -DSS_PRESET_SMALL    AVR up to 8 KB RAM   (Mega 2560, Nano Every, ATmega644)
 *   -DSS_PRESET_LARGE    bigger AVR, ESP32 / ESP8266 / ARM / host tests
 *
 * To change a setting, use a settings file: copy extras/SignalSlotSettings.h,
 * which lists every setting, next to the SignalSlot folder in your Arduino
 * libraries folder (or onto the include path, e.g. PlatformIO's include/ with
 * -I include) and edit it. A build flag (-DSS_MAX_SLOTS=24) that reaches every
 * file works too. Do not #define them in your sketch before
 * #include <SignalSlot.h>: the library's .cpp is compiled separately and would
 * not see them. The check at the end of this file turns that mistake into a
 * link error.
 * All names carry the SS_ prefix so they cannot collide with your own code.
 *
 * Author: Alex Gabriel Malisa
 */
#ifndef SIGNALSLOT_CONFIG_H
#define SIGNALSLOT_CONFIG_H

// ---------------------------------------------------------------
// Your settings file, read before anything else
// ---------------------------------------------------------------
// The sketch and the library's .cpp both include this header, so both read the
// same file. The path is relative to this file: libraries/SignalSlot/src/../../
// is the libraries folder itself. SS_SETTINGS_FILE tells the Settings example
// that a file was found.
#if defined(__has_include)
  #if __has_include("../../SignalSlotSettings.h")
    #include "../../SignalSlotSettings.h"
    #define SS_SETTINGS_FILE 1
  #elif __has_include(<SignalSlotSettings.h>)
    #include <SignalSlotSettings.h>
    #define SS_SETTINGS_FILE 1
  #endif
#endif

// ---------------------------------------------------------------
// Preset auto-detection
// ---------------------------------------------------------------
#if defined(__AVR__)
  #include <avr/io.h>                    // RAMSTART / RAMEND for this chip
#endif
#if !defined(SS_PRESET_TINY) && !defined(SS_PRESET_SMALL) && !defined(SS_PRESET_LARGE)
  #if defined(__AVR__)
    #if defined(RAMSTART) && defined(RAMEND) && (RAMEND - RAMSTART + 1) > 8192
      #define SS_PRESET_LARGE
    #elif defined(RAMSTART) && defined(RAMEND) && (RAMEND - RAMSTART + 1) > 2560
      #define SS_PRESET_SMALL
    #else
      #define SS_PRESET_TINY                 // up to 2.5 KB, or size unknown
    #endif
  #else
    #define SS_PRESET_LARGE
  #endif
#endif

// ---------------------------------------------------------------
// Preset defaults (features: 1 = on, 0 = off)
// ---------------------------------------------------------------
#if defined(SS_PRESET_TINY)
  #define SS_DEF_PRIORITIES      1
  #define SS_DEF_CONSTRAINTS     1
  #define SS_DEF_DEBOUNCING      1
  #define SS_DEF_DEPENDENCIES    1
  #define SS_DEF_SCHEDULING      1
  #define SS_DEF_CHAINS          0
  #define SS_DEF_RECORDING       0
  #define SS_DEF_PERFORMANCE     0
  #define SS_DEF_SLOW_WATCH      0
  #define SS_DEF_HOOKS           0
  #define SS_DEF_WATCHDOGS       1
  #define SS_DEF_INPUTS          1
  #define SS_DEF_TRACE           1
  #define SS_DEF_URGENT          0
  #define SS_DEF_SEQUENCES       0
  #define SS_DEF_COMMANDS        0
  #define SS_DEF_PLC_TIMERS      0

  #if defined(__AVR__) && defined(RAMSTART) && defined(RAMEND) && (RAMEND - RAMSTART + 1) <= 1024
    // 1 KB of RAM or less (ATtiny85, ATtiny84, ATmega8): smaller pools and no
    // last-fired record, so most of the RAM is left for the sketch
    #define SS_DEF_LAST_FIRED      0
    #define SS_DEF_KEYPADS         0
    #define SS_DEF_MAX_SIGNALS        8
    #define SS_DEF_MAX_SLOTS          8
    #define SS_DEF_QUEUE_SIZE         4
    #define SS_DEF_MAX_SCHEDULED      2
    #define SS_DEF_MAX_DEBOUNCE       2
    #define SS_DEF_MAX_DEPENDENCIES   2
    #define SS_DEF_MAX_CHAINS         1
    #define SS_DEF_MAX_CHAIN_LEN      3
    #define SS_DEF_MAX_RECORDING      4
    #define SS_DEF_MAX_WATCHDOGS      1
    #define SS_DEF_MAX_INPUTS         2
    #define SS_DEF_MAX_KEYS           2
    #define SS_DEF_URGENT_QUEUE_SIZE  2
    #define SS_DEF_MAX_SEQUENCES      2
    #define SS_DEF_MAX_COMMANDS       4
    #define SS_DEF_COMMAND_LINE       16
    #define SS_DEF_MAX_PLC_TIMERS     2
    #define SS_DEF_MAX_KEYPADS        1
  #else
    #define SS_DEF_LAST_FIRED      1
    #define SS_DEF_KEYPADS         1
    #define SS_DEF_MAX_SIGNALS        8
    #define SS_DEF_MAX_SLOTS          12
    #define SS_DEF_QUEUE_SIZE         6
    #define SS_DEF_MAX_SCHEDULED      4
    #define SS_DEF_MAX_DEBOUNCE       3
    #define SS_DEF_MAX_DEPENDENCIES   4
    #define SS_DEF_MAX_CHAINS         2
    #define SS_DEF_MAX_CHAIN_LEN      3
    #define SS_DEF_MAX_RECORDING      8
    #define SS_DEF_MAX_WATCHDOGS      2
    #define SS_DEF_MAX_INPUTS         3
    #define SS_DEF_MAX_KEYS           4
    #define SS_DEF_URGENT_QUEUE_SIZE  2
    #define SS_DEF_MAX_SEQUENCES      2
    #define SS_DEF_MAX_COMMANDS       4
    #define SS_DEF_COMMAND_LINE       32
    #define SS_DEF_MAX_PLC_TIMERS     2
    #define SS_DEF_MAX_KEYPADS        1
  #endif
#elif defined(SS_PRESET_SMALL)
  #define SS_DEF_PRIORITIES      1
  #define SS_DEF_CONSTRAINTS     1
  #define SS_DEF_DEBOUNCING      1
  #define SS_DEF_DEPENDENCIES    1
  #define SS_DEF_SCHEDULING      1
  #define SS_DEF_CHAINS          1
  #define SS_DEF_RECORDING       1
  #define SS_DEF_PERFORMANCE     0
  #define SS_DEF_SLOW_WATCH      1
  #define SS_DEF_HOOKS           1
  #define SS_DEF_WATCHDOGS       1
  #define SS_DEF_INPUTS          1
  #define SS_DEF_TRACE           1
  #define SS_DEF_URGENT          1
  #define SS_DEF_SEQUENCES       1
  #define SS_DEF_COMMANDS        1
  #define SS_DEF_PLC_TIMERS      1
  #define SS_DEF_KEYPADS         1
  #define SS_DEF_LAST_FIRED      1

  #define SS_DEF_MAX_SIGNALS        16
  #define SS_DEF_MAX_SLOTS          32
  #define SS_DEF_QUEUE_SIZE         16
  #define SS_DEF_MAX_SCHEDULED      8
  #define SS_DEF_MAX_DEBOUNCE       6
  #define SS_DEF_MAX_DEPENDENCIES   12
  #define SS_DEF_MAX_CHAINS         6
  #define SS_DEF_MAX_CHAIN_LEN      4
  #define SS_DEF_MAX_RECORDING      24
  #define SS_DEF_MAX_WATCHDOGS      4
  #define SS_DEF_MAX_INPUTS         4
  #define SS_DEF_MAX_KEYS           8
  #define SS_DEF_URGENT_QUEUE_SIZE  4
  #define SS_DEF_MAX_SEQUENCES      4
  #define SS_DEF_MAX_COMMANDS       8
  #define SS_DEF_COMMAND_LINE       64
  #define SS_DEF_MAX_PLC_TIMERS     4
  #define SS_DEF_MAX_KEYPADS        1
#else // SS_PRESET_LARGE
  #define SS_DEF_PRIORITIES      1
  #define SS_DEF_CONSTRAINTS     1
  #define SS_DEF_DEBOUNCING      1
  #define SS_DEF_DEPENDENCIES    1
  #define SS_DEF_SCHEDULING      1
  #define SS_DEF_CHAINS          1
  #define SS_DEF_RECORDING       1
  #define SS_DEF_PERFORMANCE     1
  #define SS_DEF_SLOW_WATCH      1
  #define SS_DEF_HOOKS           1
  #define SS_DEF_WATCHDOGS       1
  #define SS_DEF_INPUTS          1
  #define SS_DEF_TRACE           1
  #define SS_DEF_URGENT          1
  #define SS_DEF_SEQUENCES       1
  #define SS_DEF_COMMANDS        1
  #define SS_DEF_PLC_TIMERS      1
  #define SS_DEF_KEYPADS         1
  #define SS_DEF_LAST_FIRED      1

  #define SS_DEF_MAX_SIGNALS        32
  #define SS_DEF_MAX_SLOTS          64
  #define SS_DEF_QUEUE_SIZE         32
  #define SS_DEF_MAX_SCHEDULED      16
  #define SS_DEF_MAX_DEBOUNCE       12
  #define SS_DEF_MAX_DEPENDENCIES   24
  #define SS_DEF_MAX_CHAINS         12
  #define SS_DEF_MAX_CHAIN_LEN      5
  #define SS_DEF_MAX_RECORDING      64
  #define SS_DEF_MAX_WATCHDOGS      8
  #define SS_DEF_MAX_INPUTS         8
  #define SS_DEF_MAX_KEYS           16
  #define SS_DEF_URGENT_QUEUE_SIZE  4
  #define SS_DEF_MAX_SEQUENCES      8
  #define SS_DEF_MAX_COMMANDS       16
  #define SS_DEF_COMMAND_LINE       96
  #define SS_DEF_MAX_PLC_TIMERS     8
  #define SS_DEF_MAX_KEYPADS        2
#endif

// ---------------------------------------------------------------
// Final values (user overrides win)
// ---------------------------------------------------------------
#ifndef SS_ENABLE_PRIORITIES
  #define SS_ENABLE_PRIORITIES   SS_DEF_PRIORITIES    // slot priority ordering
#endif
#ifndef SS_ENABLE_CONSTRAINTS
  #define SS_ENABLE_CONSTRAINTS  SS_DEF_CONSTRAINTS   // throttle + condition gate
#endif
#ifndef SS_ENABLE_DEBOUNCING
  #define SS_ENABLE_DEBOUNCING   SS_DEF_DEBOUNCING    // true trailing-edge debounce
#endif
#ifndef SS_ENABLE_DEPENDENCIES
  #define SS_ENABLE_DEPENDENCIES SS_DEF_DEPENDENCIES  // "X only after Y" rules
#endif
#ifndef SS_ENABLE_SCHEDULING
  #define SS_ENABLE_SCHEDULING   SS_DEF_SCHEDULING    // delayed / repeating emits
#endif
#ifndef SS_ENABLE_CHAINS
  #define SS_ENABLE_CHAINS       SS_DEF_CHAINS        // trigger -> follow-up signals
#endif
#ifndef SS_ENABLE_RECORDING
  #define SS_ENABLE_RECORDING    SS_DEF_RECORDING     // record + non-blocking playback
#endif
#ifndef SS_ENABLE_PERFORMANCE
  #define SS_ENABLE_PERFORMANCE  SS_DEF_PERFORMANCE   // per-signal timing stats
#endif
#ifndef SS_ENABLE_SLOW_WATCH
  #define SS_ENABLE_SLOW_WATCH   SS_DEF_SLOW_WATCH    // report slots that run long
#endif
#ifndef SS_ENABLE_HOOKS
  #define SS_ENABLE_HOOKS        SS_DEF_HOOKS         // before/after-fire hooks
#endif
#ifndef SS_ENABLE_WIDE_ARG
  #define SS_ENABLE_WIDE_ARG     0                    // 8-byte payload: Arg::Long, Double, Pair
#endif
#ifndef SS_ENABLE_INPUTS
  #define SS_ENABLE_INPUTS       SS_DEF_INPUTS        // pins, buttons, analog pins, encoders, keys
#endif
#ifndef SS_ENABLE_TRACE
  #define SS_ENABLE_TRACE        SS_DEF_TRACE         // traceTo(): print each event as it happens
#endif
#ifndef SS_ENABLE_LAST_FIRED
  #define SS_ENABLE_LAST_FIRED   SS_DEF_LAST_FIRED    // msSince(), lastValue(), setChangesOnly()
#endif
#ifndef SS_ENABLE_URGENT
  #define SS_ENABLE_URGENT       SS_DEF_URGENT        // setUrgent(): a separate queue handled first
#endif
#ifndef SS_ENABLE_SEQUENCES
  #define SS_ENABLE_SEQUENCES    SS_DEF_SEQUENCES     // steps that wait for signals or time
#endif
#ifndef SS_ENABLE_PLC_TIMERS                         // onDelay(), offDelay(), pulse()
  #define SS_ENABLE_PLC_TIMERS SS_DEF_PLC_TIMERS
#endif
#ifndef SS_ENABLE_KEYPADS                            // addKeypad(): row and column keypads
  #if SS_DEF_KEYPADS && SS_ENABLE_INPUTS             // they use the inputs' timing, so off with them
    #define SS_ENABLE_KEYPADS    1
  #else
    #define SS_ENABLE_KEYPADS    0
  #endif
#endif
#ifndef SS_ENABLE_COMMANDS                           // onCommand(): line commands with arguments
  #if SS_DEF_COMMANDS && SS_ENABLE_INPUTS            // they share the key reader, so off with the inputs
    #define SS_ENABLE_COMMANDS   1
  #else
    #define SS_ENABLE_COMMANDS   0
  #endif
#endif
#ifndef SS_ENABLE_WATCHDOGS
  #define SS_ENABLE_WATCHDOGS    SS_DEF_WATCHDOGS     // "B must follow A within N ms"
#endif

#ifndef SS_MAX_SIGNALS
  #define SS_MAX_SIGNALS       SS_DEF_MAX_SIGNALS      // valid ids are 0..SS_MAX_SIGNALS-1
#endif
#ifndef SS_MAX_SLOTS
  #define SS_MAX_SLOTS         SS_DEF_MAX_SLOTS        // total slots, shared by all signals
#endif
#ifndef SS_QUEUE_SIZE
  #define SS_QUEUE_SIZE        SS_DEF_QUEUE_SIZE       // pending events (ISR-safe ring buffer)
#endif
#ifndef SS_MAX_SCHEDULED
  #define SS_MAX_SCHEDULED     SS_DEF_MAX_SCHEDULED
#endif
#ifndef SS_MAX_DEBOUNCE
  #define SS_MAX_DEBOUNCE      SS_DEF_MAX_DEBOUNCE
#endif
#ifndef SS_MAX_DEPENDENCIES
  #define SS_MAX_DEPENDENCIES  SS_DEF_MAX_DEPENDENCIES
#endif
#ifndef SS_MAX_CHAINS
  #define SS_MAX_CHAINS        SS_DEF_MAX_CHAINS
#endif
#ifndef SS_MAX_CHAIN_LEN
  #define SS_MAX_CHAIN_LEN     SS_DEF_MAX_CHAIN_LEN
#endif
#ifndef SS_MAX_RECORDING
  #define SS_MAX_RECORDING     SS_DEF_MAX_RECORDING
#endif
#ifndef SS_MAX_WATCHDOGS
  #define SS_MAX_WATCHDOGS     SS_DEF_MAX_WATCHDOGS
#endif
#ifndef SS_MAX_INPUTS
  #define SS_MAX_INPUTS        SS_DEF_MAX_INPUTS       // pins, buttons, analog pins and encoders
#endif
#ifndef SS_MAX_KEYS
  #define SS_MAX_KEYS          SS_DEF_MAX_KEYS         // keys mapped with onKey()
#endif
#ifndef SS_URGENT_QUEUE_SIZE
  #define SS_URGENT_QUEUE_SIZE SS_DEF_URGENT_QUEUE_SIZE   // urgent events waiting at once
#endif
#ifndef SS_MAX_SEQUENCES
  #define SS_MAX_SEQUENCES     SS_DEF_MAX_SEQUENCES    // sequences started at least once
#endif
#ifndef SS_SEQ_MAX_WAIT
  #define SS_SEQ_MAX_WAIT      4                       // signals one SS_AWAIT can name
#endif
#ifndef SS_MAX_COMMANDS
  #define SS_MAX_COMMANDS      SS_DEF_MAX_COMMANDS     // commands registered with onCommand()
#endif
#ifndef SS_COMMAND_LINE
  #define SS_COMMAND_LINE      SS_DEF_COMMAND_LINE     // longest command line, in characters
#endif
#ifndef SS_MAX_PLC_TIMERS
  #define SS_MAX_PLC_TIMERS    SS_DEF_MAX_PLC_TIMERS   // on-delay, off-delay and pulse timers
#endif
#ifndef SS_MAX_KEYPADS
  #define SS_MAX_KEYPADS       SS_DEF_MAX_KEYPADS      // keypads added with addKeypad()
#endif
#ifndef SS_INPUT_POLL_MS
  #define SS_INPUT_POLL_MS     10                      // analog read interval; msUntilNext() cap with inputs
#endif

#ifndef SS_DEFAULT_PRIORITY
  #define SS_DEFAULT_PRIORITY  5                       // higher runs first
#endif
#ifndef SS_MAX_CHAIN_DEPTH
  #define SS_MAX_CHAIN_DEPTH   32                      // emit->emit->... hops before a cycle is cut off
#endif
#ifndef SS_MAX_NESTING
  #define SS_MAX_NESTING       8                       // emitNow() recursion depth (stack guard)
#endif
#ifndef SS_MAX_EVENTS_PER_UPDATE
  #define SS_MAX_EVENTS_PER_UPDATE 16                  // keeps update() from starving loop()
#endif

// Time source - override to use a different clock
#ifndef SS_MILLIS
  #define SS_MILLIS() millis()
#endif
#ifndef SS_MICROS
  #define SS_MICROS() micros()
#endif

// ---------------------------------------------------------------
// Sanity checks (fail at compile time, not in the field)
// ---------------------------------------------------------------
#if SS_MAX_SIGNALS < 1 || SS_MAX_SIGNALS > 250
  #error "SS_MAX_SIGNALS must be 1..250 (ids 0xFE/0xFF are reserved)"
#endif
#if SS_MAX_SLOTS > 250 || SS_QUEUE_SIZE > 250 || SS_MAX_SCHEDULED > 250 || SS_MAX_WATCHDOGS > 250 || \
    SS_MAX_INPUTS > 250 || SS_MAX_KEYS > 250
  #error "SS_MAX_SLOTS, SS_QUEUE_SIZE, SS_MAX_SCHEDULED, SS_MAX_WATCHDOGS, SS_MAX_INPUTS and SS_MAX_KEYS must be <= 250"
#endif
#if SS_MAX_INPUTS < 1 || SS_MAX_KEYS < 1
  #error "SS_MAX_INPUTS and SS_MAX_KEYS must be at least 1 (turn inputs off with SS_ENABLE_INPUTS 0)"
#endif
#if SS_URGENT_QUEUE_SIZE < 1 || SS_URGENT_QUEUE_SIZE > 250 || SS_MAX_SEQUENCES < 1 || SS_MAX_SEQUENCES > 250
  #error "SS_URGENT_QUEUE_SIZE and SS_MAX_SEQUENCES must be 1..250"
#endif
#if SS_SEQ_MAX_WAIT < 1 || SS_SEQ_MAX_WAIT > 8
  #error "SS_SEQ_MAX_WAIT must be 1..8"
#endif
#if SS_MAX_COMMANDS < 1 || SS_MAX_COMMANDS > 250 || SS_COMMAND_LINE < 8 || SS_COMMAND_LINE > 250
  #error "SS_MAX_COMMANDS must be 1..250 and SS_COMMAND_LINE 8..250"
#endif
#if SS_MAX_PLC_TIMERS < 1 || SS_MAX_PLC_TIMERS > 250 || SS_MAX_KEYPADS < 1 || SS_MAX_KEYPADS > 8
  #error "SS_MAX_PLC_TIMERS must be 1..250 and SS_MAX_KEYPADS 1..8"
#endif
#if SS_ENABLE_KEYPADS && !SS_ENABLE_INPUTS
  #error "SS_ENABLE_KEYPADS needs SS_ENABLE_INPUTS (keypads use the inputs' timing)"
#endif
#if SS_ENABLE_COMMANDS && !SS_ENABLE_INPUTS
  #error "SS_ENABLE_COMMANDS needs SS_ENABLE_INPUTS (commands share the key reader)"
#endif
#if SS_INPUT_POLL_MS < 1 || SS_INPUT_POLL_MS > 60000
  #error "SS_INPUT_POLL_MS must be 1..60000"
#endif
#if SS_MAX_CHAIN_DEPTH > 254 || SS_MAX_NESTING > 254
  #error "SS_MAX_CHAIN_DEPTH and SS_MAX_NESTING must be <= 254"
#endif
#if SS_QUEUE_SIZE < 2
  #error "SS_QUEUE_SIZE must be at least 2"
#endif
#if SS_ENABLE_CHAINS && !SS_ENABLE_SCHEDULING
  #error "SS_ENABLE_CHAINS needs SS_ENABLE_SCHEDULING (chain delays use the scheduler)"
#endif

// ---------------------------------------------------------------
// Settings check
// ---------------------------------------------------------------
// Your sketch and the library's .cpp are compiled separately. If they see
// different sizes, they disagree about the layout of a SignalSlot object and
// memory is corrupted at run time. The settings that change the layout are the
// template arguments below. update() and emitNow() call check(), which the
// library compiles only for its own settings, so a mismatch fails the link with
//   undefined reference to `SignalSlot_settings_differ_from_library<...>::check()'
// (Template arguments, not a pasted macro name: the Arduino builder preprocesses
// sketches with comments kept, which breaks token pasting.)
template <int Priorities, int Constraints, int Debouncing, int Dependencies, int Scheduling,
          int Chains, int Recording, int Performance, int SlowWatch, int Hooks, int Watchdogs, int Inputs, int WideArg,
          int Trace, int LastFired, int Urgent, int Sequences, int Commands,
          int MaxSignals, int MaxSlots, int QueueSize, int MaxScheduled, int MaxDebounce,
          int MaxDependencies, int MaxChains, int MaxChainLen, int MaxRecording, int MaxWatchdogs, int MaxInputs,
          int MaxKeys, int UrgentQueueSize, int MaxSequences, int SeqMaxWait, int MaxCommands, int CommandLine,
          int PlcTimers, int MaxPlcTimers, int Keypads, int MaxKeypads>
struct SignalSlot_settings_differ_from_library {
    static void check();
};
typedef SignalSlot_settings_differ_from_library<
    SS_ENABLE_PRIORITIES, SS_ENABLE_CONSTRAINTS, SS_ENABLE_DEBOUNCING, SS_ENABLE_DEPENDENCIES,
    SS_ENABLE_SCHEDULING, SS_ENABLE_CHAINS, SS_ENABLE_RECORDING, SS_ENABLE_PERFORMANCE,
    SS_ENABLE_SLOW_WATCH, SS_ENABLE_HOOKS, SS_ENABLE_WATCHDOGS, SS_ENABLE_INPUTS, SS_ENABLE_WIDE_ARG,
    SS_ENABLE_TRACE, SS_ENABLE_LAST_FIRED, SS_ENABLE_URGENT, SS_ENABLE_SEQUENCES, SS_ENABLE_COMMANDS,
    SS_MAX_SIGNALS, SS_MAX_SLOTS, SS_QUEUE_SIZE, SS_MAX_SCHEDULED, SS_MAX_DEBOUNCE,
    SS_MAX_DEPENDENCIES, SS_MAX_CHAINS, SS_MAX_CHAIN_LEN, SS_MAX_RECORDING, SS_MAX_WATCHDOGS, SS_MAX_INPUTS,
    SS_MAX_KEYS, SS_URGENT_QUEUE_SIZE, SS_MAX_SEQUENCES, SS_SEQ_MAX_WAIT, SS_MAX_COMMANDS, SS_COMMAND_LINE,
    SS_ENABLE_PLC_TIMERS, SS_MAX_PLC_TIMERS, SS_ENABLE_KEYPADS, SS_MAX_KEYPADS> SSSettingsCheck;

#endif // SIGNALSLOT_CONFIG_H
