// Phonometrica engine — string standard library (architecture §12).
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// Ported from the old engine's func_string.hpp against the typed registration API.
// Two shapes appear: non-mutating queries/derivations take the string by `const
// String &` and return a new value; in-place mutators take it by `String &` (a `ref`
// parameter that writes back — the old engine's REF-marked functions), matching the
// field-tested `trim(s)` / `append(s, x)` semantics. Positions are 1-based graphemes,
// as everywhere in the engine; `find` returns 0 when the needle is absent.

#include <cmath>
#include <phon/engine/lib/lib.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/isolate.hpp> // Isolate::raise (to_int/to_float)

namespace phonometrica {

namespace {

// The position a negative index stands for: -1 is the last character.
int64_t from_end(int64_t pos, intptr_t length)
{
	return pos < 0 ? pos + length + 1 : pos;
}

} // namespace

void register_string_lib()
{
	// --- non-mutating queries and derivations ---
	register_function("find", [](const String &s, const String &needle) { return s.find(needle); });
	register_function("find", [](const String &s, const String &needle, int64_t from) {
		return s.find(needle, from_end(from, s.length()));
	});
	// find_back(s, needle [, from]): the last occurrence, or the last one that starts at or before `from`.
	register_function("find_back", [](const String &s, const String &needle) { return s.rfind(needle); });
	register_function("find_back", [](const String &s, const String &needle, int64_t from) {
		return s.rfind(needle, from_end(from, s.length()));
	});
	register_function("count", [](const String &s, const String &needle) { return s.count(needle); });
	register_function("contains", [](const String &s, const String &needle) { return s.contains(needle); });
	register_function("starts_with",
	                  [](const String &s, const String &prefix) { return s.starts_with(prefix); });
	register_function("ends_with",
	                  [](const String &s, const String &suffix) { return s.ends_with(suffix); });
	register_function("is_empty", [](const String &s) { return s.empty(); });
	register_function("to_upper", [](const String &s) { return s.to_upper(); });
	register_function("to_lower", [](const String &s) { return s.to_lower(); });
	register_function("left", [](const String &s, int64_t n) { return s.left(n); });
	register_function("right", [](const String &s, int64_t n) { return s.right(n); });
	register_function("char", [](const String &s, int64_t i) { return String(s.at(i)); });
	register_function("slice", [](const String &s, int64_t from) { return String(s.mid(from)); });
	// slice(s, from, to): the characters from the position `from` to the position `to`, both included. Each position
	// counts from the end if it is negative, as in s[from:to]; the part of the range that is outside the text is left
	// out, and a range that ends before it starts is empty. (The number of characters was calculated before the
	// positions were resolved, and a negative number of them meant "to the end": slice("abcd", 2, -2) gave "bcd", and
	// slice("abcd", 3, 1) gave "cd".)
	register_function("slice", [](const String &s, int64_t from, int64_t to) {
		const intptr_t n = s.length();
		int64_t first = from_end(from, n), last = from_end(to, n);
		if (first < 1)
			first = 1;
		if (last > n)
			last = n;
		if (last < first)
			return String();
		return String(s.mid(static_cast<intptr_t>(first), static_cast<intptr_t>(last - first + 1)));
	});

	// split(s, sep) -> List of the pieces between occurrences of `sep`. A leading,
	// trailing, or doubled separator yields an empty field, so split/join round-trip.
	// The separator is looked for in the bytes of the text, from the end of the last occurrence, and each piece is the
	// exact text between two occurrences: as String::split does for the application, as split(s, regex) does, and as
	// count() and replace() find their text. A separator can therefore be a part of a character (the letter of a
	// letter with a combining mark, the line feed of "\r\n"); the rest of the character stays in the pieces. The
	// occurrences were looked for with find(), which gives the position of the *character*, and the whole character
	// was then left out: split("ãb", "a") lost the tilde, and split("a\r\nb", "\n") the carriage return. Each
	// find() also counted the characters from the start of the text.
	register_function("split", [](const String &s, const String &sep) {
		List out;
		if (sep.empty())
		{
			out.append(Variant::make(s));
			return out;
		}
		const Substring text = s.view(), needle = sep.view();
		size_t start = 0;
		for (;;)
		{
			const size_t hit = text.find(needle, start);
			if (hit == Substring::npos)
			{
				// The rest of the text: empty if the text is empty or ends with the separator.
				out.append(Variant::make(String(text.substr(start))));
				return out;
			}
			out.append(Variant::make(String(text.substr(start, hit - start))));
			start = hit + needle.size();
		}
	});

	// --- conversions ---
	// to_int / to_float parse the whole string; an unparseable string raises a [Value error]
	// rather than yielding a silent 0. The empty string is one, although String::to_int and
	// String::to_float accept it (their callers in the application rely on it for empty cells).
	register_function("to_int", [](Isolate &iso, const String &s) -> int64_t {
		bool ok = false;
		intptr_t v = s.to_int(&ok);
		if (!ok || s.empty())
			iso.raise(String("[Value error] cannot convert '") + s + "' to Integer", 0);
		if (!Value::is_int_range(v)) // a number beyond 64 bits gives the nearest end of their range
			iso.raise(String("[Value error] cannot convert '") + s + "' to Integer: out of range", 0);
		return static_cast<int64_t>(v);
	});
	register_function("to_float", [](Isolate &iso, const String &s) -> double {
		bool ok = false;
		double v = s.to_float(&ok);
		if (!ok || s.empty())
			iso.raise(String("[Value error] cannot convert '") + s + "' to Float", 0);
		return v;
	});
	// Numbers: to_int truncates towards zero (as Python's int()), so that a Float computed for an index can be used
	// as one; to_float makes a Float of any number. An Integer argument selects the Integer method.
	register_function("to_int", [](Isolate &iso, double x) -> int64_t {
		if (!std::isfinite(x))
			iso.raise(String::format("[Value error] cannot convert %g to Integer", x), 0);
		if (std::trunc(x) > double(Value::INT_MAX_VALUE) || std::trunc(x) < double(Value::INT_MIN_VALUE))
			iso.raise(String("[Value error] cannot convert ") + String::convert(x) + " to Integer: out of range", 0);
		return static_cast<int64_t>(std::trunc(x));
	});
	register_function("to_int", [](int64_t n) -> int64_t { return n; });
	register_function("to_float", [](double x) -> double { return x; });
	// to_string(x, ndigits): a number with `ndigits` digits after the decimal point (0 to 17), rounded; interpolation
	// and to_string(x) write numbers in full.
	register_function("to_string", [](Isolate &iso, double x, int64_t ndigits) -> String {
		if (ndigits < 0 || ndigits > 17) iso.raise(String("[Value error] to_string: ndigits must be between 0 and 17"), 0);
		if (std::isnan(x)) return String("nan");
		return String::format("%.*f", int(ndigits), x);
	});
	register_function("to_float", [](int64_t n) -> double { return static_cast<double>(n); });

	// --- in-place mutators: the `String &` parameter writes back to the caller ---
	register_function("append", [](String &s, const String &suffix) { s.append(suffix); });
	register_function("prepend", [](String &s, const String &prefix) { s.prepend(prefix); });
	register_function("trim", [](String &s) { s.trim(); });
	register_function("ltrim", [](String &s) { s.ltrim(); });
	register_function("rtrim", [](String &s) { s.rtrim(); });
	register_function("reverse", [](String &s) { s = s.reverse(); });
	register_function("replace", [](String &s, const String &before, const String &after) {
		s.replace(before, after);
	});
	register_function("remove", [](String &s, const String &what) { s.remove(what); });
}

} // namespace phonometrica
