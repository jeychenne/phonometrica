// Phonometrica — a layer given by a script, by number or by label, for every binding that takes a layer
// (annotation.cpp, forced_aligner.cpp, phonetizer.cpp, tagger.cpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SCRIPT_LAYERS_HPP
#define PHONOMETRICA_SCRIPT_LAYERS_HPP

#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>

namespace phonometrica {

// The 0-based index of a layer: a number (1-based, negative from the end; with `allow_end`, one past the last layer
// too, to append) or a label, which must name exactly one layer. Raises a script error that says what is wrong.
intptr_t script_layer_index(Isolate &iso, Annotation &annot, const Variant &layer, bool allow_end = false);

// The same layer as text, for messages: its number or its label in quotes.
String script_layer_name(const Variant &layer);

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_LAYERS_HPP
