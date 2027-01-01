// Phonometrica — signal processing functions of the script API, which work on arrays of samples.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SIGNAL_FUNCTIONS_HPP
#define PHONOMETRICA_SIGNAL_FUNCTIONS_HPP

#include <phon/runtime.hpp>
#include <phon/application/annotation_ops.hpp>

namespace phonometrica {

void initialize_signal_functions(Runtime &rt);

// Print a warning in the console if samples were clipped in the sound that a script wrote to `path`.
void warn_if_clipped(Isolate &iso, const SoundProcessingReport &report, const String &path);

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_FUNCTIONS_HPP
