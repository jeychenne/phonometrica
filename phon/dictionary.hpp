// Phonometrica — hash map whose keys are texts.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_DICTIONARY_HPP
#define PHONOMETRICA_DICTIONARY_HPP

#include <phon/hashmap.hpp>
#include <phon/string.hpp>

namespace phonometrica {

template <typename Val>
using Dictionary = Hashmap<String, Val>;

}

#endif // PHONOMETRICA_DICTIONARY_HPP
