// Phonometrica — the engine's embedding umbrella (forwarding header).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Pulls in Runtime, which transitively exposes Variant, String, Handle and the
// Isolate/RuntimeError types an embedder catches, plus SyntaxError (raised by the
// front end during compilation) so that BOTH script-error types arrive from this
// one header. phon/error.hpp deliberately carries neither — it is the light
// formatted-throw helper, included from TUs that never touch the engine (see its
// own note).

#ifndef PHONOMETRICA_RUNTIME_INC_HPP
#define PHONOMETRICA_RUNTIME_INC_HPP

#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/compile/diagnostic.hpp>

#endif // PHONOMETRICA_RUNTIME_INC_HPP
