// Phonometrica — run another program from a script (run_process).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_PROCESS_HPP
#define PHONOMETRICA_PROCESS_HPP

#include <phon/runtime.hpp>

namespace phonometrica {

// Register run_process(program, args [, options]).
void initialize_process_natives(Runtime &rt);

} // namespace phonometrica

#endif // PHONOMETRICA_PROCESS_HPP
