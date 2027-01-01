// Phonometrica — the engine's hash map (forwarding header).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The engine's type is FlatHashMap; the application refers to the container as Hashmap (see also dictionary.hpp).

#ifndef PHONSCRIPT_HASHMAP_INC_HPP
#define PHONSCRIPT_HASHMAP_INC_HPP

#include <phon/engine/core/flat_hash_map.hpp>

namespace phonometrica {

template<typename K, typename V, typename Hash = Hasher<K>, typename Eq = KeyEqual<K>>
using Hashmap = FlatHashMap<K, V, Hash, Eq>;

} // namespace phonometrica

#endif
