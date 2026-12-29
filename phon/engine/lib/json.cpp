// Phonometrica engine — JSON standard library (architecture §12).
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// Two flat-global functions mirroring the old engine's json module:
//   to_json(value[, indent])  serialize a value to a JSON string. With a positive
//                             `indent` the output is pretty-printed (that many spaces
//                             per nesting level); otherwise it is compact.
//   from_json(str)            parse a JSON document into a value (null/Boolean/Integer/
//                             Float/String/List/Table).
// The mapping is the natural one: JSON object -> Table (string keys), array -> List,
// number -> Integer when it has no fraction/exponent and fits, else Float. Positions in
// error messages are 1-based grapheme columns, as everywhere in the engine.

#include <phon/engine/lib/lib.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/interpreter.hpp>
#include <phon/engine/vm/isolate.hpp>

#include <phon/third_party/fast_float/fast_float.h>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unordered_set>

namespace phonometrica {

namespace {

// Arrays and objects inside one another, beyond which a text is refused and a value is not written: the parser and the
// writer call themselves once per level, and a text of 200 000 brackets overflowed the stack of the process.
constexpr int MAX_DEPTH = 1000;

bool is_string_v(Value v) { return v.is_cell() && class_of(v) == CID_STRING; }
bool is_list_v(Value v) { return v.is_cell() && class_of(v) == CID_LIST; }
bool is_table_v(Value v) { return v.is_cell() && class_of(v) == CID_TABLE; }

// --- serialization ----------------------------------------------------------

// Append `str` as a quoted, escaped JSON string literal.
void write_quoted(String &out, const String &str)
{
	out.append('"');
	auto it = str.begin();
	auto end = str.end();
	while (it != end)
	{
		char32_t c = str.next_codepoint(it);
		switch (c)
		{
			case '"': out.append(Substring("\\\"")); break;
			case '\\': out.append(Substring("\\\\")); break;
			case '\b': out.append(Substring("\\b")); break;
			case '\f': out.append(Substring("\\f")); break;
			case '\n': out.append(Substring("\\n")); break;
			case '\r': out.append(Substring("\\r")); break;
			case '\t': out.append(Substring("\\t")); break;
			default:
				if (c < 0x20)
				{
					// Other control characters must be escaped as \u00XX.
					static const char *hex = "0123456789abcdef";
					char buf[6] = {'\\', 'u', '0', '0', 0, 0};
					buf[4] = hex[(c >> 4) & 0xf];
					buf[5] = hex[c & 0xf];
					out.append(Substring(buf, 6));
				}
				else
				{
					out.append(c); // pass printable Unicode through as UTF-8
				}
				break;
		}
	}
	out.append('"');
}

// Append a finite Float so that reading the text gives the same Float back: with 15 significant digits if they are
// enough, as String::convert() writes it (and as to_json always wrote it), else with 16 or 17. Fifteen digits are not
// always enough: 1.0000000000000002 was written "1", and the largest Float as a number that reads back as infinity.
// to_chars and fast_float do not depend on the locale of the process, so the decimal separator is always a dot.
void write_float(String &out, double d)
{
	char buf[40];
	for (int precision = 15; precision <= 17; ++precision)
	{
		auto res = std::to_chars(buf, buf + sizeof buf, d, std::chars_format::general, precision);
		double back = 0;
		auto read = fast_float::from_chars(buf, res.ptr, back);
		if ((read.ec == std::errc() && back == d) || precision == 17)
		{
			out.append(Substring(buf, static_cast<size_t>(res.ptr - buf)));
			return;
		}
	}
}

void write_indent(String &out, int indent, int depth)
{
	out.append('\n');
	for (int i = 0; i < indent * depth; ++i)
		out.append(' ');
}

void serialize(Isolate &iso, String &out, Value v, int indent, int depth);

void serialize_list(Isolate &iso, String &out, const List &l, int indent, int depth)
{
	if (l.size() == 0)
	{
		out.append(Substring("[]"));
		return;
	}
	out.append('[');
	for (intptr_t i = 1; i <= l.size(); ++i)
	{
		if (i > 1)
			out.append(indent > 0 ? Substring(",") : Substring(", "));
		if (indent > 0)
			write_indent(out, indent, depth + 1);
		serialize(iso, out, l.get(i).value(), indent, depth + 1);
	}
	if (indent > 0)
		write_indent(out, indent, depth);
	out.append(']');
}

void serialize_table(Isolate &iso, String &out, const Table &t, int indent, int depth)
{
	List keys = t.keys();
	if (keys.size() == 0)
	{
		out.append(Substring("{}"));
		return;
	}
	// JSON keys are always strings; a non-string key is emitted by its text form. Two keys of the table can then have
	// the same name (1 and "1", true and "true"): the object would have this name twice, and reading it back would
	// keep one of the two values, whichever comes last. This is refused. Texts are different keys of the table by
	// themselves, so the names are only compared if a key is not a text.
	bool only_texts = true;
	for (intptr_t i = 1; i <= keys.size(); ++i)
		only_texts = only_texts && is_string_v(keys.get(i).value());
	std::unordered_set<std::string> names;
	out.append('{');
	for (intptr_t i = 1; i <= keys.size(); ++i)
	{
		if (i > 1)
			out.append(indent > 0 ? Substring(",") : Substring(", "));
		if (indent > 0)
			write_indent(out, indent, depth + 1);
		Variant key = keys.get(i);
		const String name = is_string_v(key.value()) ? String::from_value(key.value()) : stringify(key.value());
		if (!only_texts && !names.insert(std::string(name.data(), static_cast<size_t>(name.size()))).second)
			iso.raise(String("[JSON error] Two keys of a Table have the same name in JSON: \"") + name.view() + "\"", 0);
		write_quoted(out, name);
		out.append(indent > 0 ? Substring(": ") : Substring(":"));
		serialize(iso, out, t.get(key).value(), indent, depth + 1);
	}
	if (indent > 0)
		write_indent(out, indent, depth);
	out.append('}');
}

void serialize(Isolate &iso, String &out, Value v, int indent, int depth)
{
	// The same limit as the parser: a value that is written can be read back.
	if (depth >= MAX_DEPTH && (is_list_v(v) || is_table_v(v)))
		iso.raise(String("[JSON error] Cannot serialize values that are nested more than ") + String::convert(intptr_t(MAX_DEPTH)).view() +
		              " levels deep",
		          0);
	if (v.is_null())
	{
		out.append(Substring("null"));
	}
	else if (v.is_bool())
	{
		out.append(v.as_bool() ? Substring("true") : Substring("false"));
	}
	else if (v.is_int())
	{
		out.append(String::convert(static_cast<intptr_t>(v.as_int())).view());
	}
	else if (v.is_double())
	{
		double d = v.as_double();
		if (!std::isfinite(d))
			iso.raise(String("[JSON error] Cannot serialize a non-finite number to JSON"), 0);
		write_float(out, d);
	}
	else if (is_string_v(v))
	{
		write_quoted(out, String::from_value(v));
	}
	else if (is_list_v(v))
	{
		serialize_list(iso, out, List::from_value(v), indent, depth);
	}
	else if (is_table_v(v))
	{
		serialize_table(iso, out, Table::from_value(v), indent, depth);
	}
	else
	{
		Class *c = get_class(class_of(v));
		String msg("[JSON error] Cannot serialize a value of type ");
		msg.append(c && c->name ? Substring(c->name) : Substring("Object"));
		msg.append(Substring(" to JSON"));
		iso.raise(std::move(msg), 0);
	}
}

// --- parsing ----------------------------------------------------------------

// Recursive-descent parser over the UTF-8 bytes of the source. Everything is byte-wise
// until a string literal, whose escapes decode to codepoints; unescaped multi-byte UTF-8
// is copied through verbatim. Errors carry a 1-based grapheme column.
struct Parser
{
	Isolate &iso;
	const String &src;
	const char *p;
	const char *end;
	int depth = 0; // arrays and objects that are open

	Parser(Isolate &i, const String &s) : iso(i), src(s), p(s.data()), end(s.data() + s.size()) {}

	// One more array or object is open, until the end of the scope.
	struct Level
	{
		explicit Level(Parser &parser) : parser(parser)
		{
			if (++parser.depth > MAX_DEPTH)
				parser.fail("Too many arrays and objects inside one another");
		}
		~Level() { --parser.depth; }
		Parser &parser;
	};

	[[noreturn]] void fail(const char *what)
	{
		// Column = grapheme distance from the start to the cursor.
		intptr_t col = src.distance(src.begin(), p) + 1;
		String msg("[JSON error] ");
		msg.append(Substring(what));
		msg.append(Substring(" at position "));
		msg.append(String::convert(col).view());
		iso.raise(std::move(msg), 0);
	}

	void skip_ws()
	{
		while (p != end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'))
			++p;
	}

	char peek() { return p != end ? *p : '\0'; }

	Variant parse_document()
	{
		skip_ws();
		Variant v = parse_value();
		skip_ws();
		if (p != end)
			fail("Trailing characters after JSON value");
		return v;
	}

	Variant parse_value()
	{
		skip_ws();
		if (p == end)
			fail("Unexpected end of input");
		char c = *p;
		switch (c)
		{
			case '{': return parse_object();
			case '[': return parse_array();
			case '"': return Variant::make(parse_string());
			case 't': return parse_keyword("true", Variant(Value::make_bool(true)));
			case 'f': return parse_keyword("false", Variant(Value::make_bool(false)));
			case 'n': return parse_keyword("null", Variant(Value::make_null()));
			default:
				if (c == '-' || (c >= '0' && c <= '9'))
					return parse_number();
				fail("Unexpected character");
		}
	}

	Variant parse_keyword(const char *word, Variant value)
	{
		for (const char *w = word; *w; ++w)
		{
			if (p == end || *p != *w)
				fail("Invalid literal");
			++p;
		}
		return value;
	}

	// number = [ "-" ] int [ "." 1*digit ] [ ("e" / "E") [ "+" / "-" ] 1*digit ], where int is "0" or a digit from 1 to 9
	// followed by digits (RFC 8259, section 6). The digits were taken without counting them and the rest was left to
	// strtod, which accepts more than JSON does: "01", "1." and "-.5" were read as numbers. An error is reported at the
	// first character that the grammar does not allow.
	Variant parse_number()
	{
		const char *start = p;
		bool is_float = false;
		auto digit = [&] { return p != end && *p >= '0' && *p <= '9'; };
		auto digits = [&] {
			if (!digit())
				fail("Invalid number");
			while (digit())
				++p;
		};
		if (peek() == '-')
			++p;
		if (peek() == '0')
		{
			++p;
			if (digit())
				fail("Invalid number"); // a number does not start with a zero, unless it is 0 or 0.5
		}
		else
			digits();
		if (peek() == '.')
		{
			is_float = true;
			++p;
			digits();
		}
		if (peek() == 'e' || peek() == 'E')
		{
			is_float = true;
			++p;
			if (peek() == '+' || peek() == '-')
				++p;
			digits();
		}
		if (!is_float)
		{
			// The engine's Integer is a signed 48-bit NaN-boxed payload; anything wider falls through to a Float below.
			long long n = 0;
			auto res = std::from_chars(start, p, n);
			if (res.ec == std::errc() && res.ptr == p && Value::is_int_range(n))
				return Variant::from_int(static_cast<int64_t>(n));
		}
		// The text is a number of JSON, which fast_float reads whatever the locale of the process. A number too small
		// for a Float is 0, as for any number that a Float cannot hold exactly. One too large would be infinite, which
		// to_json() cannot write back: it is refused, as a value out of range and not as an error of syntax.
		double d = 0;
		auto res = fast_float::from_chars(start, p, d);
		if (res.ec == std::errc::result_out_of_range && std::isinf(d))
		{
			p = start;
			fail("Number too large for a Float");
		}
		if (res.ptr != p || (res.ec != std::errc() && res.ec != std::errc::result_out_of_range))
		{
			p = start;
			fail("Invalid number");
		}
		return Variant::from_double(d);
	}

	// Decode one \uXXXX escape (cursor sits just past the 'u'); returns the code unit.
	uint32_t parse_hex4()
	{
		uint32_t value = 0;
		for (int i = 0; i < 4; ++i)
		{
			if (p == end)
				fail("Incomplete \\u escape");
			char c = *p++;
			value <<= 4;
			if (c >= '0' && c <= '9')
				value |= uint32_t(c - '0');
			else if (c >= 'a' && c <= 'f')
				value |= uint32_t(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F')
				value |= uint32_t(c - 'A' + 10);
			else
				fail("Invalid hex digit in \\u escape");
		}
		return value;
	}

	String parse_string()
	{
		++p; // opening quote
		String out;
		while (true)
		{
			if (p == end)
				fail("Unterminated string");
			char c = *p++;
			if (c == '"')
				break;
			if (c == '\\')
			{
				if (p == end)
					fail("Unterminated escape");
				char e = *p++;
				switch (e)
				{
					case '"': out.append('"'); break;
					case '\\': out.append('\\'); break;
					case '/': out.append('/'); break;
					case 'b': out.append('\b'); break;
					case 'f': out.append('\f'); break;
					case 'n': out.append('\n'); break;
					case 'r': out.append('\r'); break;
					case 't': out.append('\t'); break;
					case 'u':
					{
						uint32_t cp = parse_hex4();
						if (cp >= 0xD800 && cp <= 0xDBFF)
						{
							// High surrogate: must be followed by a low surrogate.
							if (p + 1 >= end || p[0] != '\\' || p[1] != 'u')
								fail("Unpaired surrogate in \\u escape");
							p += 2;
							uint32_t lo = parse_hex4();
							if (lo < 0xDC00 || lo > 0xDFFF)
								fail("Invalid low surrogate in \\u escape");
							cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
						}
						else if (cp >= 0xDC00 && cp <= 0xDFFF)
						{
							fail("Unexpected low surrogate in \\u escape");
						}
						out.append(static_cast<char32_t>(cp));
						break;
					}
					default:
						fail("Invalid escape sequence");
				}
			}
			else if (static_cast<unsigned char>(c) < 0x20)
			{
				// A line end, a tabulation or another control character must be written with an escape (RFC 8259,
				// section 7). They were copied: a string that is not closed at the end of its line ran on.
				--p;
				fail("Control character in a string (write it as \\n, \\t or \\u00XX)");
			}
			else
			{
				// Copy the byte through verbatim (multi-byte UTF-8 passes unchanged).
				out.append(Substring(p - 1, 1));
			}
		}
		return out;
	}

	Variant parse_array()
	{
		Level level(*this);
		++p; // '['
		List list;
		skip_ws();
		if (peek() == ']')
		{
			++p;
			return Variant::make(list);
		}
		while (true)
		{
			list.append(parse_value());
			skip_ws();
			char c = peek();
			if (c == ',')
			{
				++p;
				continue;
			}
			if (c == ']')
			{
				++p;
				break;
			}
			fail("Expected ',' or ']' in array");
		}
		return Variant::make(list);
	}

	Variant parse_object()
	{
		Level level(*this);
		++p; // '{'
		Table table;
		skip_ws();
		if (peek() == '}')
		{
			++p;
			return Variant::make(table);
		}
		while (true)
		{
			skip_ws();
			if (peek() != '"')
				fail("Expected string key in object");
			String key = parse_string();
			skip_ws();
			if (peek() != ':')
				fail("Expected ':' after object key");
			++p;
			Variant value = parse_value();
			table.set(Variant::make(key), value);
			skip_ws();
			char c = peek();
			if (c == ',')
			{
				++p;
				continue;
			}
			if (c == '}')
			{
				++p;
				break;
			}
			fail("Expected ',' or '}' in object");
		}
		return Variant::make(table);
	}
};

} // namespace

String json_text(Isolate &iso, const Variant &value)
{
	String out;
	serialize(iso, out, value.value(), 0, 0);
	return out;
}

Variant json_parse(Isolate &iso, const String &text)
{
	Parser parser(iso, text);
	return parser.parse_document();
}

void register_json_lib()
{
	register_function("to_json", [](Isolate &iso, const Variant &v) {
		String out;
		serialize(iso, out, v.value(), 0, 0);
		return out;
	});
	// to_json(value, indent = n): pretty-printed with n spaces per level (an option, not a positional argument).
	register_function("to_json", [](Isolate &iso, const Variant &v, const Table &options) {
		int64_t indent = 0;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			Variant x = options.get(k);
			if (!k.is<String>() || k.to<String>() != "indent")
				iso.raise(String("[Value error] to_json options: the only key is \"indent\""), 0);
			if (!x.is_int()) iso.raise(String("[Type error] to_json: \"indent\" must be an integer"), 0);
			indent = x.to<int64_t>();
		}
		String out;
		serialize(iso, out, v.value(), indent > 0 ? static_cast<int>(indent) : 0, 0);
		return out;
	});
	register_function("from_json", [](Isolate &iso, const String &text) {
		Parser parser(iso, text);
		return parser.parse_document();
	});
}

} // namespace phonometrica
