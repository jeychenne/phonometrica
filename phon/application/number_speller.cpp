/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 15/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header. The interpreter follows ICU's (i18n/nfrule.cpp, nfrs.cpp, nfsubs.cpp), whose behaviour defines *
 * what the rules mean:                                                                                                *
 *                                                                                                                     *
 * - A rule "base: text;" applies to the numbers from its base value up to the next rule's. Its divisor is the largest *
 *   power of its radix (10, or the one given as "base/radix") not above the base value. A rule with a modulus         *
 *   substitution whose base value is not a multiple of its divisor is not used for multiples of the divisor: the     *
 *   rule before it is ("rollback": "101: cent >>;" is not used for 200).                                              *
 * - In the text, "<<" is the number divided by the divisor, ">>" the remainder, "==" the number itself, each spelled  *
 *   out with the rule set named between the marks ("<%spellout-cardinal<"), or the rule's own set if none is named,   *
 *   or written with digits ("=#,##0="). ">>>" spells out the remainder with the rule just before this one.            *
 * - "$(cardinal,one{...}other{...})$" is chosen with the plural rules of the locale, for the number divided by the    *
 *   divisor.                                                                                                          *
 * - "x.x:" spells out decimals: "<<" is the integral part, ">>" the fractional digits one by one (separated by        *
 *   spaces; not with ">>>"). "0.x:" is used instead for numbers below 1, "-x:" for negative numbers.                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <map>
#include <stdexcept>
#include <phon/application/number_speller.hpp>

#define MINIZ_HEADER_FILE_ONLY
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <phon/third_party/zip/miniz.h>

// The data file, embedded by cmake/EmbedFile.cmake.
extern const unsigned char phon_number_rules_data[];
extern const std::size_t phon_number_rules_data_size;

namespace phonometrica {

namespace {

constexpr int recursion_limit = 64;

// ---------------------------------------------------------------------------------------------------------------------
// Embedded data

struct LocaleData
{
	std::string_view rules, cardinal, ordinal, decimal;
};

std::string decompress_data()
{
	const unsigned char *data = phon_number_rules_data;
	const size_t size = phon_number_rules_data_size;
	if (size < 4)
		throw std::runtime_error("the rules that spell out numbers are missing");

	const size_t length = size_t(data[0]) | size_t(data[1]) << 8 | size_t(data[2]) << 16 | size_t(data[3]) << 24;
	std::string text(length, '\0');
	mz_ulong out_length = mz_ulong(length);
	if (mz_uncompress(reinterpret_cast<unsigned char *>(text.data()), &out_length, data + 4, mz_ulong(size - 4)) !=
	        MZ_OK || out_length != length)
		throw std::runtime_error("the rules that spell out numbers are damaged");

	return text;
}

// Index of the data: "@locale NAME" starts a locale, "@cardinal"/"@ordinal" lines give its plural rules, the other
// lines up to the next locale are its rules. Lines starting with '#' are comments.
const std::map<std::string, LocaleData, std::less<>> &locale_data()
{
	static const std::string text = decompress_data();
	static const std::map<std::string, LocaleData, std::less<>> index = [] {
		std::map<std::string, LocaleData, std::less<>> result;
		std::string_view all(text);
		LocaleData *current = nullptr;
		size_t rules_start = 0;

		auto close = [&](size_t end) {
			if (current) current->rules = all.substr(rules_start, end - rules_start);
		};

		size_t pos = 0;
		while (pos < all.size())
		{
			size_t eol = all.find('\n', pos);
			if (eol == std::string_view::npos) eol = all.size();
			std::string_view line = all.substr(pos, eol - pos);
			const size_t next = std::min(eol + 1, all.size());

			if (line.substr(0, 8) == "@locale ")
			{
				close(pos);
				current = &result[std::string(line.substr(8))];
				rules_start = next;
			}
			else if (current && line.substr(0, 10) == "@cardinal ")
			{
				current->cardinal = line.substr(10);
				rules_start = next;
			}
			else if (current && line.substr(0, 9) == "@ordinal ")
			{
				current->ordinal = line.substr(9);
				rules_start = next;
			}
			else if (current && line.substr(0, 9) == "@decimal ")
			{
				current->decimal = line.substr(9);
				rules_start = next;
			}
			else if (!current)
			{
				rules_start = next;  // header comments
			}
			pos = next;
		}
		close(all.size());
		return result;
	}();
	return index;
}

// ---------------------------------------------------------------------------------------------------------------------
// Plural rules, for integers: "one: i in 1..1 and v in 0..0; few: n mod 10 in 2..4 and n mod 100 not in 12..14; other:"

class PluralRules
{
public:
	PluralRules() = default;

	explicit PluralRules(std::string_view text)
	{
		size_t pos = 0;
		while (pos < text.size())
		{
			size_t end = text.find(';', pos);
			if (end == std::string_view::npos) end = text.size();
			std::string_view rule = text.substr(pos, end - pos);
			size_t colon = rule.find(':');
			if (colon != std::string_view::npos)
				m_rules.emplace_back(trim(rule.substr(0, colon)), tokenize(rule.substr(colon + 1)));
			pos = end + 1;
		}
	}

	// The plural category of `n`: "one", "few", etc., or "other".
	std::string select(int64_t n) const
	{
		for (auto &[keyword, tokens] : m_rules)
		{
			if (!tokens.empty() && matches(tokens, n))
				return keyword;
		}
		return "other";
	}

private:
	std::vector<std::pair<std::string, std::vector<std::string>>> m_rules;

	static std::string trim(std::string_view s)
	{
		while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
		while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
		return std::string(s);
	}

	static std::vector<std::string> tokenize(std::string_view s)
	{
		std::vector<std::string> tokens;
		size_t i = 0;
		while (i < s.size())
		{
			if (s[i] == ' ') { i++; continue; }
			size_t j = i;
			while (j < s.size() && s[j] != ' ') j++;
			tokens.emplace_back(s.substr(i, j - i));
			i = j;
		}
		return tokens;
	}

	// Operands of an integer: n and i are the number, the others (visible fraction digits, exponent) are 0.
	static int64_t operand(const std::string &name, int64_t n)
	{
		return (name == "n" || name == "i") ? n : 0;
	}

	// "2..4,7" contains `value`?
	static bool in_ranges(const std::string &ranges, int64_t value)
	{
		size_t pos = 0;
		while (pos <= ranges.size())
		{
			size_t end = ranges.find(',', pos);
			if (end == std::string::npos) end = ranges.size();
			std::string range = ranges.substr(pos, end - pos);
			size_t dots = range.find("..");
			int64_t lo = std::stoll(range.substr(0, dots));
			int64_t hi = dots == std::string::npos ? lo : std::stoll(range.substr(dots + 2));
			if (value >= lo && value <= hi) return true;
			pos = end + 1;
		}
		return false;
	}

	// condition := relation (("and" | "or") relation)*, "and" binding tighter.
	// relation  := operand ["mod"|"%" value] ("in" | "not in" | "=" | "!=" | "is" | "is not" | "within" |
	//              "not within") ranges
	static bool matches(const std::vector<std::string> &t, int64_t n)
	{
		bool any = false, all = true;
		size_t i = 0;
		while (i < t.size())
		{
			int64_t value = operand(t[i++], n);
			if (i < t.size() && (t[i] == "mod" || t[i] == "%"))
			{
				int64_t m = std::stoll(t[i + 1]);
				value = m ? value % m : value;
				i += 2;
			}
			bool negate = false;
			if (i < t.size() && t[i] == "not") { negate = true; i++; }
			if (i >= t.size()) break;
			std::string op = t[i++];
			if (op == "is" && i < t.size() && t[i] == "not") { negate = !negate; i++; }
			if (op == "!=") negate = !negate;
			bool result = i < t.size() && in_ranges(t[i++], value);
			if (negate) result = !result;

			all = all && result;
			if (i >= t.size() || t[i] == "or")
			{
				any = any || all;
				all = true;
			}
			if (i < t.size()) i++;  // "and" or "or"
		}
		return any;
	}
};

// ---------------------------------------------------------------------------------------------------------------------
// Rules

enum class SubKind { Multiplier, Modulus, Same, Integral, Fractional, Absolute };

struct Substitution
{
	SubKind kind;
	size_t pos = 0;           // in the rule's text, once the substitutions are taken out of it
	int rule_set = -1;        // set that spells out the value; -1 for digits
	bool digits = false;      // written with digits ("=#,##0=")
	int predecessor = -1;     // ">>>": index of the rule (in the same set) that spells out the remainder
	bool by_digits = false;   // fractional part spelled out digit by digit
	bool spaces = true;       // ... separated by spaces
};

struct Plural
{
	size_t start = 0, end = 0;  // "$(" ... ")$" in the rule's text
	bool ordinal = false;
	std::vector<std::pair<std::string, std::string>> forms;  // keyword (or "=N") -> text
};

enum class RuleKind { Normal, Negative, Improper, Proper, Master, Other };

struct Rule
{
	RuleKind kind = RuleKind::Normal;
	int64_t base = 0;
	int64_t radix = 10;
	int exponent = 0;
	int64_t divisor = 1;
	std::string text;
	std::vector<Substitution> subs;  // at most 2, in the order of their positions
	bool has_plural = false;
	Plural plural;

	bool has_modulus() const
	{
		return std::any_of(subs.begin(), subs.end(), [](auto &s) { return s.kind == SubKind::Modulus; });
	}

	// The rule before this one is used for multiples of the divisor if this one's base value is not a multiple.
	bool should_roll_back(int64_t n) const
	{
		return has_modulus() && n % divisor == 0 && base % divisor != 0;
	}
};

struct RuleSet
{
	std::string name;
	std::vector<Rule> rules;  // normal rules, by increasing base value
	int negative = -1, improper = -1, proper = -1, master = -1;
	std::vector<Rule> special;  // rules indexed by the fields above
};

int64_t power(int64_t radix, int exponent)
{
	int64_t r = 1;
	for (int i = 0; i < exponent; i++) r *= radix;
	return r;
}

// Largest e with radix^e <= base.
int expected_exponent(int64_t base, int64_t radix)
{
	if (radix <= 1 || base < 1) return 0;
	int e = 0;
	int64_t p = radix;
	while (p <= base)
	{
		e++;
		if (p > INT64_MAX / radix) break;
		p *= radix;
	}
	return e;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

} // namespace

// ---------------------------------------------------------------------------------------------------------------------

struct NumberSpeller::Impl
{
	std::vector<RuleSet> sets;
	PluralRules cardinal, ordinal;
	char decimal = '.';  // the locale's decimal separator, if it is ASCII

	int find_set(std::string_view name) const
	{
		for (size_t i = 0; i < sets.size(); i++)
			if (sets[i].name == name) return int(i);
		return -1;
	}

	void parse(std::string_view text);
	void parse_rule(RuleSet &set, std::string_view line, std::vector<std::string> &descriptions);
	void link(int set_index, Rule &rule, const std::string &description, int predecessor);

	bool format_int(int set, int64_t n, std::string &out, int depth) const;
	bool format_frac(int set, int64_t integral, std::string_view fraction, std::string &out, int depth) const;
	bool rule_int(int set, const Rule &rule, int64_t n, std::string &out, int depth) const;
	bool rule_frac(const Rule &rule, int64_t integral, std::string_view fraction, std::string &out, int depth) const;
	std::string plural_text(const Rule &rule, int64_t value) const;
	void append_text(const Rule &rule, size_t from, size_t to, int64_t plural_value, std::string &out) const;
};

// Rule sets are parsed in two passes: the rules of every set first, then the substitutions, which may name sets that
// come later.
void NumberSpeller::Impl::parse(std::string_view text)
{
	struct Pending { std::vector<std::string> descriptions; };
	std::vector<Pending> pending;

	size_t pos = 0;
	while (pos < text.size())
	{
		size_t eol = text.find('\n', pos);
		if (eol == std::string_view::npos) eol = text.size();
		std::string_view line = text.substr(pos, eol - pos);
		pos = eol + 1;
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		if (line.empty() || line[0] == '#') continue;

		if (line[0] == '%' && line.back() == ':')
		{
			sets.emplace_back();
			sets.back().name = std::string(line.substr(0, line.size() - 1));
			pending.emplace_back();
			continue;
		}
		if (sets.empty())
			throw std::invalid_argument("number rules: a rule comes before any rule set");
		parse_rule(sets.back(), line, pending.back().descriptions);
	}

	// Second pass: substitutions. The descriptions were stored in the order of the rules: normal rules first, then
	// the special ones (see parse_rule).
	for (size_t s = 0; s < sets.size(); s++)
	{
		auto &set = sets[s];
		size_t d = 0;
		for (size_t r = 0; r < set.rules.size(); r++)
			link(int(s), set.rules[r], pending[s].descriptions[d++], int(r) - 1);
		for (auto &rule : set.special)
			link(int(s), rule, pending[s].descriptions[d++], -1);
	}
}

// Parse "descriptor: text;" into a rule of `set`, keeping its text for link().
void NumberSpeller::Impl::parse_rule(RuleSet &set, std::string_view line, std::vector<std::string> &descriptions)
{
	if (line.back() == ';') line.remove_suffix(1);

	Rule rule;
	std::string_view body = line;
	size_t colon = line.find(':');
	bool has_descriptor = false;
	if (colon != std::string_view::npos)
	{
		std::string_view d = line.substr(0, colon);
		has_descriptor = !d.empty() && d.find(' ') == std::string_view::npos;
		if (has_descriptor)
		{
			body = line.substr(colon + 1);
			if (d == "-x") rule.kind = RuleKind::Negative;
			else if (d == "x.x" || d == "x,x") rule.kind = RuleKind::Improper;
			else if (d == "0.x" || d == "0,x") rule.kind = RuleKind::Proper;
			else if (d == "x.0" || d == "x,0") rule.kind = RuleKind::Master;
			else if (d == "Inf" || d == "NaN") rule.kind = RuleKind::Other;
			else if (is_digit(d[0]))
			{
				size_t i = 0;
				int64_t base = 0;
				for (; i < d.size() && (is_digit(d[i]) || d[i] == ',' || d[i] == '.'); i++)
					if (is_digit(d[i])) base = base * 10 + (d[i] - '0');
				rule.base = base;
				if (i < d.size() && d[i] == '/')
				{
					int64_t radix = 0;
					for (i++; i < d.size() && is_digit(d[i]); i++) radix = radix * 10 + (d[i] - '0');
					rule.radix = radix;
				}
				rule.exponent = expected_exponent(rule.base, rule.radix);
				for (; i < d.size() && d[i] == '>'; i++) rule.exponent--;
				if (rule.exponent < 0) rule.exponent = 0;
			}
			else
				has_descriptor = false;
		}
	}
	if (!has_descriptor)
	{
		body = line;
		rule.base = set.rules.empty() ? 0 : set.rules.back().base + 1;
		rule.exponent = expected_exponent(rule.base, rule.radix);
	}
	rule.divisor = power(rule.radix, rule.exponent);

	while (!body.empty() && (body.front() == ' ' || body.front() == '\t')) body.remove_prefix(1);
	if (!body.empty() && body.front() == '\'') body.remove_prefix(1);
	std::string description(body);

	if (rule.kind == RuleKind::Normal)
	{
		set.rules.push_back(std::move(rule));
		descriptions.insert(descriptions.begin() + (set.rules.size() - 1), std::move(description));
		return;
	}

	// With two fraction rules of a kind ("x.x" and "x,x"), the first one is used, unless the second one has the
	// locale's decimal separator.
	const int index = int(set.special.size());
	auto choose = [&](int &field) {
		if (field < 0 || line[1] == decimal) field = index;
	};
	switch (rule.kind)
	{
		case RuleKind::Negative: set.negative = index; break;
		case RuleKind::Improper: choose(set.improper); break;
		case RuleKind::Proper:   choose(set.proper); break;
		case RuleKind::Master:   choose(set.master); break;
		default: break;
	}
	set.special.push_back(std::move(rule));
	descriptions.push_back(std::move(description));
}

// Take the substitutions out of `description` (as ICU does: the first two tokens starting with one of the prefixes
// below, each ending at the next occurrence of its first character), then the plural format.
void NumberSpeller::Impl::link(int set_index, Rule &rule, const std::string &description,
                               int predecessor)
{
	static const char *const prefixes[] = { "<<", "<%", "<#", "<0", ">>", ">%", ">#", ">0", "=%", "=#", "=0" };
	std::string text = description;
	const bool fraction_rule = rule.kind == RuleKind::Improper || rule.kind == RuleKind::Proper ||
	                           rule.kind == RuleKind::Master;

	for (int k = 0; k < 2; k++)
	{
		size_t start = std::string::npos;
		for (auto p : prefixes)
			start = std::min(start, text.find(p));
		if (start == std::string::npos) break;

		size_t end;
		if (text.compare(start, 3, ">>>") == 0)
			end = start + 2;
		else
		{
			char c = text[start];
			end = text.find(c, start + 1);
			if (c == '<' && end != std::string::npos && end + 1 < text.size() && text[end + 1] == c)
				end++;
		}
		if (end == std::string::npos) break;

		std::string token = text.substr(start, end + 1 - start);
		text.erase(start, end + 1 - start);

		Substitution sub;
		sub.pos = start;
		const char c = token[0];
		if (c == '<')
			sub.kind = fraction_rule ? SubKind::Integral : SubKind::Multiplier;
		else if (c == '>')
			sub.kind = rule.kind == RuleKind::Negative ? SubKind::Absolute
			         : fraction_rule ? SubKind::Fractional : SubKind::Modulus;
		else
			sub.kind = SubKind::Same;

		std::string inner = token;
		if (inner.size() >= 2 && inner.front() == inner.back())
			inner = inner.substr(1, inner.size() - 2);

		if (inner.empty() || inner == ">")
			sub.rule_set = set_index;
		else if (inner[0] == '%')
		{
			sub.rule_set = find_set(inner);
			if (sub.rule_set < 0)
				throw std::invalid_argument("number rules: unknown rule set " + inner);
		}
		else if (inner[0] == '#' || inner[0] == '0')
			sub.digits = true;
		else
			throw std::invalid_argument("number rules: bad substitution " + token);

		if (token == ">>>" && sub.kind == SubKind::Modulus)
			sub.predecessor = predecessor;
		if (sub.kind == SubKind::Fractional)
		{
			// The digits are separated by spaces, except with ">>>" (Chinese "三点零五").
			sub.by_digits = token == ">>" || token == ">>>" || sub.rule_set == set_index;
			sub.spaces = token != ">>>";
		}
		rule.subs.push_back(sub);
	}

	rule.text = std::move(text);

	size_t ps = rule.text.find("$(");
	size_t pe = ps == std::string::npos ? ps : rule.text.find(")$", ps);
	if (pe != std::string::npos)
	{
		rule.has_plural = true;
		rule.plural.start = ps;
		rule.plural.end = pe + 2;
		std::string_view spec(rule.text);
		spec = spec.substr(ps + 2, pe - ps - 2);
		size_t comma = spec.find(',');
		rule.plural.ordinal = spec.substr(0, comma) == "ordinal";
		spec.remove_prefix(comma == std::string_view::npos ? spec.size() : comma + 1);
		while (!spec.empty())
		{
			size_t open = spec.find('{');
			size_t close = spec.find('}', open);
			if (open == std::string_view::npos || close == std::string_view::npos) break;
			std::string key(spec.substr(0, open));
			key.erase(std::remove(key.begin(), key.end(), ' '), key.end());
			rule.plural.forms.emplace_back(key, std::string(spec.substr(open + 1, close - open - 1)));
			spec.remove_prefix(close + 1);
		}
	}
}

std::string NumberSpeller::Impl::plural_text(const Rule &rule, int64_t value) const
{
	const std::string exact = "=" + std::to_string(value);
	for (auto &[key, text] : rule.plural.forms)
		if (key == exact) return text;
	const std::string category = (rule.plural.ordinal ? ordinal : cardinal).select(value);
	for (auto &[key, text] : rule.plural.forms)
		if (key == category) return text;
	for (auto &[key, text] : rule.plural.forms)
		if (key == "other") return text;
	return {};
}

// The rule's text from `from` to `to`, with the plural format replaced by its form for `plural_value`.
void NumberSpeller::Impl::append_text(const Rule &rule, size_t from, size_t to, int64_t plural_value,
                                      std::string &out) const
{
	if (!rule.has_plural || to <= rule.plural.start || from >= rule.plural.end)
	{
		out.append(rule.text, from, to - from);
		return;
	}
	out.append(rule.text, from, rule.plural.start - from);
	out += plural_text(rule, plural_value);
	if (to > rule.plural.end)
		out.append(rule.text, rule.plural.end, to - rule.plural.end);
}

bool NumberSpeller::Impl::format_int(int set_index, int64_t n, std::string &out, int depth) const
{
	if (depth > recursion_limit) return false;
	const RuleSet &set = sets[size_t(set_index)];

	if (n < 0)
	{
		if (set.negative < 0) return false;
		return rule_int(set_index, set.special[size_t(set.negative)], n, out, depth);
	}

	const auto &rules = set.rules;
	if (rules.empty())
	{
		if (set.master < 0) return false;
		return rule_int(set_index, set.special[size_t(set.master)], n, out, depth);
	}

	// The last rule whose base value is <= n (an exact match is used as is), rolled back if needed.
	size_t lo = 0, hi = rules.size();
	while (lo < hi)
	{
		size_t mid = (lo + hi) / 2;
		if (rules[mid].base == n)
			return rule_int(set_index, rules[mid], n, out, depth);
		if (rules[mid].base > n) hi = mid;
		else lo = mid + 1;
	}
	if (hi == 0) return false;
	const Rule *rule = &rules[hi - 1];
	if (rule->should_roll_back(n))
	{
		if (hi == 1) return false;
		rule = &rules[hi - 2];
	}
	return rule_int(set_index, *rule, n, out, depth);
}

bool NumberSpeller::Impl::rule_int(int set_index, const Rule &rule, int64_t n, std::string &out, int depth) const
{
	const int64_t plural_value = rule.divisor ? n / rule.divisor : n;
	size_t cursor = 0;

	for (auto &sub : rule.subs)
	{
		append_text(rule, cursor, sub.pos, plural_value, out);
		cursor = sub.pos;

		int64_t value;
		switch (sub.kind)
		{
			case SubKind::Multiplier: value = n / rule.divisor; break;
			case SubKind::Modulus:    value = n % rule.divisor; break;
			case SubKind::Absolute:   value = -n; break;
			case SubKind::Same:       value = n; break;
			default:                  return false;  // fraction substitutions only apply to decimals
		}

		if (sub.digits)
			out += std::to_string(value);
		else if (sub.predecessor >= 0)
		{
			if (!rule_int(set_index, sets[size_t(set_index)].rules[size_t(sub.predecessor)], value, out, depth + 1))
				return false;
		}
		else if (!format_int(sub.rule_set, value, out, depth + 1))
			return false;
	}
	append_text(rule, cursor, rule.text.size(), plural_value, out);
	return true;
}

// A decimal number with a non-zero fractional part.
bool NumberSpeller::Impl::format_frac(int set_index, int64_t integral, std::string_view fraction, std::string &out,
                                      int depth) const
{
	if (depth > recursion_limit) return false;
	const RuleSet &set = sets[size_t(set_index)];

	int index = -1;
	if (integral == 0 && set.proper >= 0) index = set.proper;
	else if (set.improper >= 0) index = set.improper;
	else if (set.master >= 0) index = set.master;
	if (index < 0) return false;  // ICU would round the number

	return rule_frac(set.special[size_t(index)], integral, fraction, out, depth);
}

bool NumberSpeller::Impl::rule_frac(const Rule &rule, int64_t integral, std::string_view fraction, std::string &out,
                                    int depth) const
{
	if (rule.has_plural) return false;
	size_t cursor = 0;

	for (auto &sub : rule.subs)
	{
		out.append(rule.text, cursor, sub.pos - cursor);
		cursor = sub.pos;

		switch (sub.kind)
		{
			case SubKind::Integral:
				if (sub.digits) out += std::to_string(integral);
				else if (!format_int(sub.rule_set, integral, out, depth + 1)) return false;
				break;
			case SubKind::Fractional:
				if (sub.digits)
					out.append(fraction);
				else
				{
					if (!sub.by_digits) return false;
					for (size_t i = 0; i < fraction.size(); i++)
					{
						if (i > 0 && sub.spaces) out += ' ';
						if (!format_int(sub.rule_set, fraction[i] - '0', out, depth + 1)) return false;
					}
				}
				break;
			case SubKind::Same:
				if (sub.digits)
				{
					out += std::to_string(integral);
					out += '.';
					out.append(fraction);
				}
				else if (!format_frac(sub.rule_set, integral, fraction, out, depth + 1))
					return false;
				break;
			default:
				return false;
		}
	}
	out.append(rule.text, cursor, rule.text.size() - cursor);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------

std::vector<std::string> NumberSpeller::available_locales()
{
	std::vector<std::string> result;
	for (auto &[name, data] : locale_data())
		result.push_back(name);
	return result;
}

std::vector<std::string> NumberSpeller::locales_of_language(std::string_view language)
{
	// Whisper's codes that differ from CLDR's: Norwegian ("no": also Bokmål, "nb") and Tagalog ("tl": Filipino).
	std::vector<std::string> codes = { std::string(language) };
	if (language == "no") codes.push_back("nb");
	if (language == "tl") codes = { "fil" };

	std::vector<std::string> result;
	for (auto &code : codes)
	{
		// The language itself first (the map is sorted, so "fr" already comes before "fr_BE").
		for (auto &[name, data] : locale_data())
		{
			if (name == code || (name.size() > code.size() && name.compare(0, code.size(), code) == 0 &&
			                     name[code.size()] == '_'))
				result.push_back(name);
		}
	}
	return result;
}

NumberSpeller::NumberSpeller(std::string_view locale) : m_impl(std::make_unique<Impl>())
{
	auto &data = locale_data();
	auto it = data.find(locale);
	if (it == data.end())
		throw std::invalid_argument("no rules to spell out numbers in " + std::string(locale));
	m_impl->cardinal = PluralRules(it->second.cardinal);
	m_impl->ordinal = PluralRules(it->second.ordinal);
	if (it->second.decimal.size() == 1)
		m_impl->decimal = it->second.decimal[0];
	m_impl->parse(it->second.rules);
}

NumberSpeller::NumberSpeller(std::string_view rules, std::string_view cardinal_plurals,
                             std::string_view ordinal_plurals) : m_impl(std::make_unique<Impl>())
{
	m_impl->cardinal = PluralRules(cardinal_plurals);
	m_impl->ordinal = PluralRules(ordinal_plurals);
	m_impl->parse(rules);
}

NumberSpeller::NumberSpeller(NumberSpeller &&) noexcept = default;
NumberSpeller &NumberSpeller::operator=(NumberSpeller &&) noexcept = default;
NumberSpeller::~NumberSpeller() = default;

std::vector<std::string> NumberSpeller::rule_sets() const
{
	std::vector<std::string> result;
	for (auto &set : m_impl->sets)
		if (set.name.compare(0, 10, "%spellout-") == 0)
			result.push_back(set.name);
	return result;
}

std::optional<std::string> NumberSpeller::format(std::string_view rule_set, int64_t n) const
{
	int set = m_impl->find_set(rule_set);
	if (set < 0)
		throw std::invalid_argument("unknown rule set " + std::string(rule_set));
	std::string out;
	if (!m_impl->format_int(set, n, out, 0))
		return std::nullopt;
	return out;
}

std::optional<std::string> NumberSpeller::format_decimal(std::string_view rule_set, int64_t integral,
                                                         std::string_view fraction) const
{
	int set = m_impl->find_set(rule_set);
	if (set < 0)
		throw std::invalid_argument("unknown rule set " + std::string(rule_set));
	if (fraction.empty() || !std::all_of(fraction.begin(), fraction.end(), is_digit))
		return std::nullopt;
	// Trailing zeros are not spelled out (as in ICU, which formats a double); without any other digit, the number is
	// an integer.
	while (!fraction.empty() && fraction.back() == '0') fraction.remove_suffix(1);
	if (fraction.empty())
		return format(rule_set, integral);
	std::string out;
	if (!m_impl->format_frac(set, integral, fraction, out, 0))
		return std::nullopt;
	return out;
}

} // namespace phonometrica
