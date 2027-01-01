// Phonometrica — standard exceptions.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Provides the formatted `error(...)` helpers (a formatted std::runtime_error via utils::format, '%' placeholders) on
// top of the engine's types. Script errors are the engine's RuntimeError (vm/isolate.hpp), deliberately absent here: a
// TU that catches engine errors includes <phon/runtime.hpp> itself; this header stays light because it is included from
// many TUs that only need the throw helper.

#ifndef PHONOMETRICA_ERROR_HPP
#define PHONOMETRICA_ERROR_HPP

// Mirror the old header's standard includes — several TUs get <vector> and
// friends transitively from here.
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <phon/string.hpp>
#include <phon/utils/print.hpp>

namespace phonometrica {

template<typename T, typename... Args>
std::runtime_error error(const char *fmt, const T &value, Args... args)
{
	auto msg = utils::format(fmt, value, args...);
	return std::runtime_error(msg);
}

static inline
std::runtime_error error(const std::string &msg)
{
	return std::runtime_error(msg);
}

static inline
std::runtime_error error(const char *msg)
{
	return std::runtime_error(msg);
}

static inline
std::runtime_error error(const String &msg)
{
	return std::runtime_error(std::string(msg.data(), static_cast<size_t>(msg.size())));
}

} // namespace phonometrica

#endif // PHONOMETRICA_ERROR_HPP
