// Phonometrica — fill the intervals of a layer with the lines of a text file, one line per interval (e.g. the words of
// a word list after "Find silences").
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Used by the annotation editor and by the Find silences action.

#ifndef PHONOMETRICA_LAYER_FILL_HPP
#define PHONOMETRICA_LAYER_FILL_HPP

#include <phon/string.hpp>
#include <phon/array.hpp>
#include <phon/application/annotation_data.hpp>

namespace phonometrica::layer_fill {

// Which intervals of a layer receive the lines of the text.
enum class Target
{
	Labelled,   // intervals whose text is exactly `label` (e.g. "speech" after Find silences)
	AllExcept,  // all intervals except those whose text is exactly `label` (e.g. the silence label)
	Empty       // intervals with no text
};

// Read a text file (encoding detected from its BOM, UTF-8 otherwise) and return its lines,
// with surrounding white space removed. Empty lines are dropped if `skip_empty` is true.
// Throws if the file cannot be read.
Array<String> read_lines(const String &path, bool skip_empty);

// 0-based indices of the intervals of `layer` that `target` selects, in time order. Instants
// layers have no intervals and yield nothing.
Array<intptr_t> find_targets(const Layer &layer, Target target, const String &label);

} // namespace phonometrica::layer_fill

#endif // PHONOMETRICA_LAYER_FILL_HPP
