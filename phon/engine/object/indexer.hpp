// Phonometrica engine — bracket indexing of registered C++ classes.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHON_ENGINE_OBJECT_INDEXER_HPP
#define PHON_ENGINE_OBJECT_INDEXER_HPP

#include <phon/engine/core/value.hpp>
#include <phon/engine/core/variant.hpp>

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace phonometrica {

class Isolate;
struct Class;

// One of the indices between the brackets of `x[i, a:b]`: a value of any type, which the
// class interprets, or a slice, which the interpreter has already resolved and checked
// against the size of the dimension.
struct IndexAxis
{
	bool is_slice = false;
	bool is_full = false; // the slice `:`, without start, stop or step
	Variant index;        // the value of an index that is not a slice
	int64_t first = 0;    // the positions of a slice: `count` of them from `first` (0-based), by `step`
	int64_t count = 0;
	int64_t step = 1;
};

// The brackets of a registered C++ class (Runtime::add_index): the counterpart of the
// methods get_item and set_item of a class defined in a script, which cannot take slices.
struct ForeignIndexer
{
	std::vector<std::string> axes; // what each dimension counts, in the plural ("rows"), for errors
	std::string usage;             // the error when the number of indices is not that of `axes`
	// The size of a dimension (0-based), only asked for a slice.
	std::function<int64_t(Isolate &, Value obj, int axis)> size;
	std::function<Variant(Isolate &, Value obj, std::span<const IndexAxis>)> get;
	std::function<void(Isolate &, Value obj, std::span<const IndexAxis>, const Variant &value)> set;
};

// Give `c`, a registered C++ class, its indexer. Throws std::runtime_error if it has one.
void set_foreign_indexer(Class *c, ForeignIndexer indexer);

// The indexer of a class or of the nearest ancestor that has one. Null if there is none.
const ForeignIndexer *find_foreign_indexer(const Class *c) noexcept;

} // namespace phonometrica

#endif // PHON_ENGINE_OBJECT_INDEXER_HPP
