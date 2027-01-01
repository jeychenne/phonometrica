// Phonometrica engine — Regex + Match implementation (PCRE2 with JIT).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/types/regex.hpp>
#include <phon/engine/base/definitions.hpp>

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace phonometrica {

namespace {

constexpr uint32_t ERROR_BUFFER_SIZE = 256;

String pcre_error_message(int code)
{
	PCRE2_UCHAR buffer[ERROR_BUFFER_SIZE];
	int n = pcre2_get_error_message(code, buffer, ERROR_BUFFER_SIZE);
	if (n < 0)
		return String("unknown error");
	return String(reinterpret_cast<const char *>(buffer), n);
}

} // namespace

// --- Match --------------------------------------------------------------------

Match::Match(String subject, int total_groups, int rc, const PCRE2_SIZE *ovector)
    : m_subject(std::move(subject)), m_total_groups(total_groups)
{
	m_starts.reserve(static_cast<size_t>(total_groups));
	m_ends.reserve(static_cast<size_t>(total_groups));
	for (int i = 0; i < total_groups; ++i)
	{
		// A group beyond the highest participating one (i >= rc) has an undefined ovector
		// entry, so treat it as not participating; likewise an explicit PCRE2_UNSET pair.
		PCRE2_SIZE s = ovector[2 * i];
		PCRE2_SIZE e = ovector[2 * i + 1];
		if (i >= rc || s == PCRE2_UNSET)
		{
			s = PCRE2_UNSET;
			e = PCRE2_UNSET;
		}
		m_starts.push_back(s);
		m_ends.push_back(e);
	}
}

String Match::group(int n) const
{
	PHON_ASSERT(in_range(n) && group_is_set(n));
	PCRE2_SIZE s = m_starts[static_cast<size_t>(n)];
	PCRE2_SIZE e = m_ends[static_cast<size_t>(n)];
	return String(m_subject.data() + s, static_cast<intptr_t>(e - s));
}

intptr_t Match::group_start(int n) const
{
	PHON_ASSERT(in_range(n));
	PCRE2_SIZE s = m_starts[static_cast<size_t>(n)];
	if (s == PCRE2_UNSET)
		return 0;
	return m_subject.distance(m_subject.begin(), m_subject.begin() + s) + 1;
}

intptr_t Match::group_end(int n) const
{
	PHON_ASSERT(in_range(n));
	PCRE2_SIZE e = m_ends[static_cast<size_t>(n)];
	if (e == PCRE2_UNSET)
		return 0;
	return m_subject.distance(m_subject.begin(), m_subject.begin() + e) + 1;
}

intptr_t Match::group_byte_start(int n) const
{
	PHON_ASSERT(in_range(n) && group_is_set(n));
	return static_cast<intptr_t>(m_starts[static_cast<size_t>(n)]);
}

intptr_t Match::group_byte_end(int n) const
{
	PHON_ASSERT(in_range(n) && group_is_set(n));
	return static_cast<intptr_t>(m_ends[static_cast<size_t>(n)]);
}

// --- String::replace(Regex) ----------------------------------------------------
//
// Defined here (not string.cpp) so the String layer stays PCRE2-free. The first `ntimes` matches (-1 = all), with
// the group syntax of Match::expand ($1, ${n}, $0, $$). The old %% / %1 placeholders are gone (2026-12-19).

String &String::replace(const Regex &pattern, const String &after, intptr_t ntimes)
{
	*this = pattern.substitute(*this, after, ntimes);
	return *this;
}

// --- Regex --------------------------------------------------------------------

void Regex::compile()
{
	int error_code = 0;
	PCRE2_SIZE error_offset = 0;
	// \w, \s, \b and the POSIX classes follow Unicode, so that "é" and "ʃ" are letters. \d still means 0-9: the digits
	// it matches are usually converted to a number.
	auto *context = pcre2_compile_context_create(nullptr);
	pcre2_set_compile_extra_options(context, PCRE2_EXTRA_ASCII_BSD);
	// PCRE2_NO_AUTO_POSSESS: this optimization does not know that \w includes the combining marks (e.g. the tilde of
	// "ɔ̃") and the connectors such as "‿". It makes the repeat of "\w+̃" possessive, so that nothing is ever found.
	// Still the case in PCRE2 10.50 (check_char_prop, case PT_WORD, in pcre2_auto_possess.c).
	m_code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(m_pattern.data()),
	                       static_cast<PCRE2_SIZE>(m_pattern.size()),
	                       static_cast<uint32_t>(m_flags) | PCRE2_UTF | PCRE2_UCP | PCRE2_NO_AUTO_POSSESS,
	                       &error_code, &error_offset, context);
	pcre2_compile_context_free(context);
	if (!m_code)
	{
		String msg = pcre_error_message(error_code);
		throw std::runtime_error("invalid regular expression at position " +
		                         std::to_string(error_offset + 1) + ": " +
		                         std::string(msg.data(), static_cast<size_t>(msg.size())));
	}
	int cc = 0;
	pcre2_pattern_info(m_code, PCRE2_INFO_CAPTURECOUNT, &cc);
	m_capture_count = cc;
	// JIT-compile for speed; matching falls back to the interpreter if this fails.
	m_jit = (pcre2_jit_compile(m_code, PCRE2_JIT_COMPLETE) == 0);
}

int Regex::parse_flags(const String &options)
{
	int flags = None;
	// The flags string is ASCII: split on '|' into tokens and OR in each recognised name.
	std::string_view text(options.data(), static_cast<size_t>(options.size()));
	size_t pos = 0;
	while (pos <= text.size())
	{
		size_t bar = text.find('|', pos);
		std::string_view s = text.substr(pos, (bar == std::string_view::npos ? text.size() : bar) - pos);
		while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
		while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
		if (s == "caseless")
			flags |= Caseless;
		else if (s == "multiline")
			flags |= Multiline;
		else if (s == "dotall")
			flags |= DotAll;
		else if (s == "extended")
			flags |= Extended;
		else if (s == "anchored")
			flags |= Anchored;
		else if (s == "dollar_endonly")
			flags |= DollarEndOnly;
		else if (s == "ungreedy")
			flags |= Ungreedy;
		else if (!s.empty())
		{
			throw std::runtime_error("unknown flag \"" + std::string(s) + "\": the flags are caseless, multiline, dotall, "
			                         "extended, anchored, dollar_endonly and ungreedy, separated by |");
		}
		if (bar == std::string_view::npos)
			break;
		pos = bar + 1;
	}
	return flags;
}

Regex::Regex(const String &pattern) : Regex(pattern, None) {}

Regex::Regex(const String &pattern, int flags) : m_pattern(pattern), m_flags(flags)
{
	compile();
}

Regex::Regex(const String &pattern, const String &flags)
    : Regex(pattern, parse_flags(flags))
{
}

Regex::Regex(const Regex &other) : m_pattern(other.m_pattern), m_flags(other.m_flags)
{
	// Recompile from the pattern that already compiled once — this cannot fail.
	compile();
}

Regex::Regex(Regex &&other) noexcept
    : m_code(other.m_code), m_pattern(std::move(other.m_pattern)), m_flags(other.m_flags),
      m_capture_count(other.m_capture_count), m_jit(other.m_jit)
{
	other.m_code = nullptr;
}

Regex::~Regex()
{
	if (m_code)
		pcre2_code_free(m_code);
}

Match Regex::match(const String &subject, intptr_t from, String *error) const
{
	pcre2_match_data *md = pcre2_match_data_create(static_cast<uint32_t>(m_capture_count + 1),
	                                               nullptr);
	// Each match owns its match data, so the same Regex matches concurrently from many
	// threads without shared mutable state.
	int rc;
	auto *sptr = reinterpret_cast<PCRE2_SPTR>(subject.data());
	auto len = static_cast<PCRE2_SIZE>(subject.size());
	auto start = static_cast<PCRE2_SIZE>(from);
	if (m_jit)
		rc = pcre2_jit_match(m_code, sptr, len, start, 0, md, nullptr);
	else
		rc = pcre2_match(m_code, sptr, len, start, 0, md, nullptr);

	Match result;
	if (rc > 0)
	{
		const PCRE2_SIZE *ovector = pcre2_get_ovector_pointer(md);
		result = Match(subject, m_capture_count + 1, rc, ovector);
	}
	else if (rc < 0 && rc != PCRE2_ERROR_NOMATCH && rc != PCRE2_ERROR_PARTIAL)
	{
		// A genuine error (not simply "no match"): report it if the caller wants.
		if (error)
			*error = pcre_error_message(rc);
	}
	pcre2_match_data_free(md);
	return result;
}

// ── Substitution and splitting ───────────────────────────────────────────────

namespace {

// Byte length of the UTF-8 sequence that starts with `c` (1 for an invalid lead byte, so that a scan always advances).
intptr_t utf8_length(unsigned char c)
{
	if (c < 0x80) return 1;
	if ((c >> 5) == 0x6) return 2;
	if ((c >> 4) == 0xE) return 3;
	if ((c >> 3) == 0x1E) return 4;
	return 1;
}

String expand_replacement(const Match &m, const String &replacement)
{
	String out;
	const char *p = replacement.data();
	const char *end = p + replacement.size();
	const char *literal = p;
	auto flush = [&](const char *upto) {
		if (upto > literal) out.append(String(literal, intptr_t(upto - literal)).view());
	};
	auto group = [&](int n) {
		if (n >= m.group_count()) {
			throw std::runtime_error("the replacement refers to group " + std::to_string(n) + ", but the pattern has " +
			                         std::to_string(m.group_count() - 1));
		}
		if (m.group_is_set(n)) out.append(m.group(n).view());
	};
	while (p < end)
	{
		if (*p != '$' || p + 1 == end) { ++p; continue; }
		char c = p[1];
		if (c == '$')
		{
			flush(p + 1); // keep one '$'
			p += 2;
			literal = p;
		}
		else if (c >= '0' && c <= '9')
		{
			flush(p);
			group(c - '0');
			p += 2;
			literal = p;
		}
		else if (c == '{')
		{
			const char *q = p + 2;
			int n = 0;
			bool digits = false;
			while (q < end && *q >= '0' && *q <= '9') { n = n * 10 + (*q - '0'); ++q; digits = true; }
			if (digits && q < end && *q == '}')
			{
				flush(p);
				group(n);
				p = q + 1;
				literal = p;
			}
			else ++p;
		}
		else ++p;
	}
	flush(end);
	return out;
}

} // namespace

String Match::expand(const String &replacement) const
{
	return expand_replacement(*this, replacement);
}

String Regex::substitute(const String &subject, const String &replacement, intptr_t limit, intptr_t *count) const
{
	const char *data = subject.data();
	intptr_t size = subject.size(), from = 0, copied = 0, n = 0;
	String out;
	while (from <= size && (limit < 0 || n < limit))
	{
		String err;
		Match m = match(subject, from, &err);
		if (!err.empty()) throw std::runtime_error(std::string(err.data(), size_t(err.size())));
		if (!m.has_match()) break;
		intptr_t start = m.group_byte_start(0), end = m.group_byte_end(0);
		out.append(String(data + copied, start - copied).view());
		out.append(expand_replacement(m, replacement).view());
		copied = end;
		n++;
		if (end == start)
		{
			if (end >= size) break;
			intptr_t len = utf8_length((unsigned char) data[end]);
			out.append(String(data + end, len).view());
			copied = end + len;
			from = end + len;
		}
		else from = end;
	}
	if (count) *count = n;
	if (n == 0) return subject;
	out.append(String(data + copied, size - copied).view());
	return out;
}

std::vector<String> Regex::split(const String &subject) const
{
	const char *data = subject.data();
	intptr_t size = subject.size(), from = 0, piece = 0;
	std::vector<String> out;
	while (from <= size)
	{
		String err;
		Match m = match(subject, from, &err);
		if (!err.empty()) throw std::runtime_error(std::string(err.data(), size_t(err.size())));
		if (!m.has_match()) break;
		intptr_t start = m.group_byte_start(0), end = m.group_byte_end(0);
		if (end == start)
		{
			if (start >= size) break;
			from = start + utf8_length((unsigned char) data[start]);
			continue;
		}
		out.emplace_back(data + piece, start - piece);
		piece = end;
		from = end;
	}
	out.emplace_back(data + piece, size - piece);
	return out;
}

} // namespace phonometrica
