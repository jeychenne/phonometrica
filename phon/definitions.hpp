// Phonometrica — application-wide definitions (logging, thresholds, run_script, likely/unlikely, largest_integer).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The engine-core definitions (cell/GC declarations, meta::) come from <phon/engine/base/definitions.hpp>, which this
// header includes.

#ifndef PHONOMETRICA_DEFINITIONS_HPP
#define PHONOMETRICA_DEFINITIONS_HPP

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <phon/engine/base/definitions.hpp>

#ifdef __GNUC__
#define likely(x)       __builtin_expect((x),1)
#define unlikely(x)     __builtin_expect((x),0)
#else
#define likely(x)       x
#define unlikely(x)     x
#endif

// File extension
#ifndef PHON_FILE_EXTENSION
#	define PHON_FILE_EXTENSION ".phon"
#endif


#ifdef PHON_EMBED_SCRIPTS
#define run_script(runtime, name) runtime.do_string(Settings::load_script(#name))
#else
#define run_script(rt, name) rt.do_file(Settings::get_std_script(#name))
#endif

namespace phonometrica {

// Largest and smallest integers that can be safely stored in a double.
static constexpr double largest_integer = 9007199254740992;
static constexpr double smallest_integer = -9007199254740992;

} // namespace phonometrica


// If logging is enabled, messages are logged to a file named "phonometrica.log" in the user's home directory.
#if defined(PHON_ENABLE_LOGGING) || defined(PHON_DEBUG)
#define PHON_LOG(...) fprintf(stderr, __VA_ARGS__);
#else
#define PHON_LOG(...);
#endif

#define PHON_MAX_FORMANTS 10
// Voicing thresholds:
//   - RAPT: -0.6 <= T <= 0.7 (default: 0.0)
//   - SWIPE: 0.2 <= T <=> 0.5 (default: 0.3)
//   - REAPER: -0.5 <= T <=> 1.6 (default: 0.9)
//   - Harvest: 0.0 <= T <= 0.2 (default: 0.01)

#define PHON_HARVEST_THRESHOLD_MIN 0.0
#define PHON_HARVEST_THRESHOLD_MAX 0.2
#define PHON_HARVEST_THESHOLD_STEP 0.01
#define PHON_HARVEST_THRESHOLD_DEFAULT 0.01
#define PHON_REAPER_THRESHOLD_MIN -0.5
#define PHON_REAPER_THRESHOLD_MAX 1.6
#define PHON_REAPER_THESHOLD_STEP 0.1
#define PHON_REAPER_THRESHOLD_DEFAULT 0.9
#define PHON_RAPT_THRESHOLD_MIN -0.6
#define PHON_RAPT_THRESHOLD_MAX 0.7
#define PHON_RAPT_THESHOLD_STEP 0.1
#define PHON_RAPT_THRESHOLD_DEFAULT 0.0
#define PHON_SWIPE_THRESHOLD_MIN 0.2
#define PHON_SWIPE_THRESHOLD_MAX 0.5
#define PHON_SWIPE_THESHOLD_STEP 0.05
#define PHON_SWIPE_THRESHOLD_DEFAULT 0.3

#endif // PHONOMETRICA_DEFINITIONS_HPP
