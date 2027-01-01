/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 30/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: random-effects terms follow the formula syntax of the R package lme4 (Douglas Bates, Martin Mächler, Ben   *
 * Bolker, Steven Walker; GNU GPL version 2 or later; Bates et al. 2015) and its conventions for the names of nested   *
 * grouping factors; the parser is Phonometrica's own (a recursive-descent parser, which refuses ||).                  *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.6 (Anthropic), based  *
 * on published statistical literature and reference R implementations.                                                *
 * All AI-assisted logic has been manually audited, refactored, and validated against a diverse suite of datasets and  *
 * reference R packages to ensure mathematical accuracy and implementation integrity.                                  *
 * While every effort has been made to ensure reliability, this software is provided without a guarantee of being      *
 * bug-free. In the event that discrepancies or errors are discovered, the author will do his best to address them.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdlib>
#include <string>
#include <algorithm>
#include <phon/statistics/formula.hpp>

namespace phonometrica::stats {

// =====================================================================
// FixedTerm
// =====================================================================

bool FixedTerm::contains(const String &name) const
{
	for (intptr_t i = 0; i < variables.size(); i++)
	{
		if (variables[i] == name) return true;
	}
	return false;
}

// A term is a set of variables: a:b and b:a are the same term (the parser
// never stores a variable twice in a term, so equal sizes and inclusion mean
// equal sets).
bool FixedTerm::operator==(const FixedTerm &other) const
{
	if (variables.size() != other.variables.size()) return false;
	for (intptr_t i = 0; i < variables.size(); i++)
	{
		if (!other.contains(variables[i])) return false;
	}
	return true;
}


// =====================================================================
// Coding of categorical variables (margin rule)
// =====================================================================

std::vector<std::vector<bool>> full_dummy_coding(const Array<FixedTerm> &terms, bool intercept,
                                                 const std::function<bool(const String &)> &is_factor)
{
	const intptr_t nt = terms.size();
	std::vector<std::vector<bool>> full((size_t) nt);
	for (intptr_t t = 0; t < nt; t++) full[(size_t) t].assign((size_t) terms[t].variables.size(), false);

	// R's order of the terms (terms.formula, keep.order = FALSE): by
	// increasing number of variables, in order of appearance within one order.
	std::vector<intptr_t> order((size_t) nt);
	for (intptr_t t = 0; t < nt; t++) order[(size_t) t] = t;
	std::stable_sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) {
		return terms[a].variables.size() < terms[b].variables.size();
	});

	// TermCode: factor f of term T is coded by contrasts if T without f is
	// empty, or is contained in a term that comes before T in that order;
	// otherwise by one indicator column per level.
	for (size_t r = 0; r < order.size(); r++)
	{
		const FixedTerm &term = terms[order[r]];
		for (intptr_t v = 0; v < term.variables.size(); v++)
		{
			if (!is_factor(term.variables[v])) continue;
			if (term.variables.size() == 1) continue; // empty margin
			bool contained = false;
			for (size_t q = 0; q < r && !contained; q++)
			{
				const FixedTerm &prev = terms[order[q]];
				bool all = true;
				for (intptr_t w = 0; w < term.variables.size() && all; w++)
				{
					if (w == v) continue;
					all = prev.contains(term.variables[w]);
				}
				contained = all;
			}
			if (!contained) full[(size_t) order[r]][(size_t) v] = true;
		}
	}

	// model.matrix: without an intercept, the first factor of the first term
	// (in R's order) that contains a factor gets indicator columns.
	if (!intercept)
	{
		for (size_t r = 0; r < order.size(); r++)
		{
			const FixedTerm &term = terms[order[r]];
			bool done = false;
			for (intptr_t v = 0; v < term.variables.size(); v++)
			{
				if (is_factor(term.variables[v]))
				{
					full[(size_t) order[r]][(size_t) v] = true;
					done = true;
					break;
				}
			}
			if (done) break;
		}
	}

	return full;
}


String FactorCoding::reference(const String &variable) const
{
	auto it = reference_levels.find(variable);
	return it != reference_levels.end() ? it->second : String();
}


bool FactorCoding::sum_coded(const String &variable) const
{
	auto it = sum_contrasts.find(variable);
	return it != sum_contrasts.end() ? it->second : default_sum;
}


bool parse_contrasts(const String &name, bool &sum)
{
	sum = name == "sum";
	return sum || name == "treatment";
}


String factor_column_name(const String &variable, const String &level, bool sum_contrast)
{
	String name = variable;
	name.append("[");
	name.append(level);
	if (sum_contrast) name.append("-mean");
	name.append("]");
	return name;
}


Array<FixedTerm> hierarchical_closure(const Array<FixedTerm> &terms)
{
	Array<FixedTerm> out;
	auto add = [&](const FixedTerm &t) {
		for (intptr_t i = 0; i < out.size(); i++)
			if (out[i] == t) return;
		out.append(t);
	};
	for (intptr_t i = 0; i < terms.size(); i++)
	{
		const auto &vars = terms[i].variables;
		intptr_t n = vars.size();
		if (n > 20) { add(terms[i]); continue; }
		// Every non-empty subset, in the order a*b*c expands: a, b, a:b, c, ...
		for (intptr_t mask = 1; mask < (intptr_t(1) << n); mask++)
		{
			FixedTerm t;
			for (intptr_t bit = 0; bit < n; bit++)
				if (mask & (intptr_t(1) << bit)) t.variables.append(vars[bit]);
			add(t);
		}
	}
	// Lower orders first, so that the result reads naturally.
	std::stable_sort(out.begin(), out.end(), [](const FixedTerm &a, const FixedTerm &b) {
		return a.variables.size() < b.variables.size();
	});
	return out;
}

// Quote a variable name if it contains any character outside the formula
// tokenizer's name alphabet ([A-Za-z0-9_.] + Unicode letters), if it starts
// with a digit, or if it is empty. This is the single source of truth used
// by the serialiser below and re-exposed via formula.hpp for the GUI.
String quote_name(const String &name)
{
	auto is_name_start = [](char32_t cp) -> bool {
		if (cp < 0x80) {
			char c = static_cast<char>(cp);
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
		}
		return String::is_letter(cp);
	};

	auto is_name_cont = [](char32_t cp) -> bool {
		if (cp < 0x80) {
			char c = static_cast<char>(cp);
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
			       (c >= '0' && c <= '9') || c == '_' || c == '.';
		}
		return String::is_letter(cp);
	};

	bool needs_quoting = false;

	if (name.empty())
	{
		needs_quoting = true;
	}
	else
	{
		auto it = name.begin();
		auto end = name.end();
		char32_t first = name.next_codepoint(it);
		if (!is_name_start(first)) {
			needs_quoting = true;
		}
		else
		{
			while (it < end)
			{
				char32_t cp = name.next_codepoint(it);
				if (!is_name_cont(cp)) {
					needs_quoting = true;
					break;
				}
			}
		}
	}

	if (!needs_quoting) return name;

	String result("'");
	result.append(name);
	result.append("'");
	return result;
}

// R's counterpart of quote_name: backticks around any name that is not a
// syntactic R name in every locale (ASCII letters, digits, '.', '_', not
// starting with a digit or with '.' followed by a digit, and not a reserved
// word). Backticks around a syntactic name are legal, so erring on the side
// of quoting (e.g. names with accented letters) is safe.
String r_quote_name(const String &name)
{
	static const char *reserved[] = {"if", "else", "repeat", "while", "function", "for", "next", "break",
	                                 "TRUE", "FALSE", "NULL", "Inf", "NaN", "NA", "NA_integer_", "NA_real_",
	                                 "NA_complex_", "NA_character_", "in", "..."};
	std::string s(name.data(), static_cast<size_t>(name.size()));
	auto alpha = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
	auto digit = [](char c) { return c >= '0' && c <= '9'; };

	bool syntactic = !s.empty() && (alpha(s[0]) || s[0] == '.') && !(s[0] == '.' && s.size() > 1 && digit(s[1]));
	for (size_t i = 0; syntactic && i < s.size(); i++)
		syntactic = alpha(s[i]) || digit(s[i]) || s[i] == '.' || s[i] == '_';
	for (auto *r : reserved)
		if (syntactic && s == r) syntactic = false;
	if (syntactic && s.size() > 2 && s[0] == '.' && s[1] == '.' &&
	    std::all_of(s.begin() + 2, s.end(), digit))
		syntactic = false;  // ..1, ..2
	if (syntactic) return name;

	std::string out = "`";
	for (char c : s)
	{
		if (c == '`' || c == '\\') out += '\\';
		out += c;
	}
	out += "`";
	return String(out.c_str(), static_cast<intptr_t>(out.size()));
}

String FixedTerm::to_string() const
{
	return to_string(quote_name);
}

String FixedTerm::to_string(NameQuoter quote) const
{
	String result;
	for (intptr_t i = 0; i < variables.size(); i++)
	{
		if (i > 0) result.append(":");
		result.append(quote(variables[i]));
	}
	return result;
}


// Helper: append a list of FixedTerms to `result`, writing the singletons
// {a} and {b} followed at once by the interaction a:b (variables in that
// order) as the compact "a * b", which the parser expands back into the
// same three terms in the same order. Nothing else is collapsed: the fit
// builds the columns of the design in the order of the terms and of the
// variables within an interaction, and the stored formula (model.formula)
// is parsed again to rebuild that design (DesignLayout, predict.cpp), so
// parsing what this writes must give the terms exactly as they were, in
// the same order. Collapsing a + x + g + a:x into a * x + g, or
// x + a + a:x (or a + x + x:a) into a * x, reorders the columns. Three-way
// and higher interactions stay in colon notation. Used by both the
// fixed-effects serialiser and the random-slope serialiser, so that `a*b`
// round-trips identically in both contexts.
//
// `need_plus`: in/out. If true on entry, emits " + " before the first
// term. Set to true on exit if any terms were emitted.
static void append_term_array(String &result,
                              const Array<FixedTerm> &terms,
                              bool &need_plus,
                              NameQuoter quote_name = phonometrica::stats::quote_name)
{
	const intptr_t n = terms.size();
	for (intptr_t i = 0; i < n; i++)
	{
		if (need_plus) result.append(" + ");
		need_plus = true;
		if (i + 2 < n && terms[i].variables.size() == 1 && terms[i + 1].variables.size() == 1 &&
		    terms[i + 2].variables.size() == 2 && terms[i + 2].variables[0] == terms[i].variables[0] &&
		    terms[i + 2].variables[1] == terms[i + 1].variables[0])
		{
			result.append(quote_name(terms[i].variables[0]));
			result.append(" * ");
			result.append(quote_name(terms[i + 1].variables[0]));
			i += 2;
			continue;
		}
		result.append(terms[i].to_string(quote_name));
	}
}


// =====================================================================
// SmoothTerm
// =====================================================================

Array<String> SmoothTerm::covariates() const
{
	if (is_tensor()) return margins;
	Array<String> v;
	v.append(variable);
	return v;
}

// The k of a te() term: "k=6" when every margin has the same dimension,
// "k=c(5, 8)" otherwise.
static String tensor_k_string(const Array<intptr_t> &ks, const char *eq)
{
	bool same = true;
	for (intptr_t i = 1; i < ks.size(); i++) same = same && ks[i] == ks[0];
	String result("k");
	result.append(eq);
	if (same && ks.size() > 0)
	{
		result.append(std::to_string(ks[0]));
		return result;
	}
	result.append("c(");
	for (intptr_t i = 0; i < ks.size(); i++)
	{
		if (i > 0) result.append(", ");
		result.append(std::to_string(ks[i]));
	}
	result.append(")");
	return result;
}

String SmoothTerm::to_string() const
{
	if (is_tensor())
	{
		String result(head());
		for (intptr_t i = 0; i < margins.size(); i++)
		{
			if (i > 0) result.append(", ");
			result.append(quote_name(margins[i]));
		}
		if (!by.empty())
		{
			result.append(", by=");
			result.append(quote_name(by));
		}
		bool all_default = true;
		for (intptr_t i = 0; i < margin_k.size(); i++) all_default = all_default && margin_k[i] == 5;
		if (!all_default)
		{
			result.append(", ");
			result.append(tensor_k_string(margin_k, "="));
		}
		result.append(")");
		return result;
	}

	String result("s(");
	result.append(quote_name(variable));
	if (is_factor_smooth())
	{
		result.append(", ");
		result.append(quote_name(factor));
	}
	if (!by.empty())
	{
		result.append(", by=");
		result.append(quote_name(by));
	}
	if (basis != "cr")
	{
		result.append(", bs=");
		result.append(basis);
	}
	if (k != default_k())
	{
		result.append(", k=");
		result.append(std::to_string(k));
	}
	if (is_factor_smooth() && m > 0)
	{
		result.append(", m=");
		result.append(std::to_string(m));
	}
	if (is_factor_smooth() && !xt.empty())
	{
		result.append(", xt=");
		result.append(xt);
	}
	result.append(")");
	return result;
}

String SmoothTerm::fs_version() const
{
	if (xt == "cr") return "cr";
	if (xt == "tp" || m == 1) return "tp1";
	return default_random_smooth_version();
}

intptr_t SmoothTerm::default_k() const
{
	return (is_factor_smooth() && fs_version() == "tp1") ? 9 : 10;
}

String SmoothTerm::to_r_string() const
{
	if (is_tensor())
	{
		String result(head());
		for (intptr_t i = 0; i < margins.size(); i++)
		{
			if (i > 0) result.append(", ");
			result.append(r_quote_name(margins[i]));
		}
		if (!by.empty())
		{
			result.append(", by = ");
			result.append(r_quote_name(by));
		}
		result.append(", bs = \"cr\", k = c(");
		for (intptr_t i = 0; i < margin_k.size(); i++)
		{
			if (i > 0) result.append(", ");
			result.append(std::to_string(margin_k[i]));
		}
		result.append("))");
		return result;
	}

	String result("s(");
	result.append(r_quote_name(variable));
	if (is_factor_smooth())
	{
		result.append(", ");
		result.append(r_quote_name(factor));
	}
	if (!by.empty())
	{
		result.append(", by = ");
		result.append(r_quote_name(by));
	}
	result.append(", bs = \"");
	result.append(basis);
	result.append("\"");
	// The curves of a random smooth, always spelled out: on the cubic
	// regression spline basis, xt = "cr" (mgcv's default for "fs" is "tp"; m is
	// left out: it has no effect with xt = "cr"); on the thin plate basis,
	// m = 1 (mgcv's default is m = 2; the knots, when there are more than 2,000
	// distinct values, are passed by Export to R in the knots argument).
	if (is_factor_smooth())
	{
		auto v = fs_version();
		result.append(v == "tp1" ? ", m = 1" : ", xt = \"cr\"");
	}
	// mgcv ignores k for "re" (the dimension is the number of levels).
	if (basis != "re")
	{
		result.append(", k = ");
		result.append(std::to_string(k));
	}
	result.append(")");
	return result;
}


// =====================================================================
// RandomTerm
// =====================================================================

String RandomTerm::to_string() const
{
	return to_string(quote_name);
}

String RandomTerm::to_string(NameQuoter quote_name) const
{
	String result("(");
	result.append(intercept ? "1" : "0");
	// Either "1" or "0" was always emitted, so any slope must be preceded by " + ".
	bool need_plus = true;
	append_term_array(result, slopes, need_plus, quote_name);
	result.append(" | ");
	if (is_synthetic_group)
	{
		// Split the colon-joined name and quote each component
		// individually so the result reparses as a synthetic group
		// rather than as a literal column name containing colons.
		bool first = true;
		intptr_t start = 0;
		intptr_t n = group.size();
		const char *data = group.data();
		for (intptr_t i = 0; i <= n; i++)
		{
			if (i == n || data[i] == ':')
			{
				String component(data + start, i - start);
				if (!first) result.append(":");
				result.append(quote_name(component));
				first = false;
				start = i + 1;
			}
		}
	}
	else
	{
		result.append(quote_name(group));
	}
	result.append(")");
	return result;
}


// =====================================================================
// Formula
// =====================================================================

String Formula::to_string() const
{
	return to_string(quote_name);
}

String Formula::to_r_string() const
{
	return to_string(r_quote_name);
}

String Formula::to_string(NameQuoter quote_name) const
{
	String result = quote_name(response);
	result.append(" ~ ");

	bool has_terms = !fixed.empty() || !smooth.empty() || !random.empty();

	if (!has_terms)
	{
		// Intercept-only model: emit explicit "1" (or "0" if intercept was
		// removed), followed by the offset if there is one.
		result.append(intercept ? "1" : "0");
		if (!offset.empty())
		{
			result.append(" + offset(");
			result.append(quote_name(offset));
			result.append(")");
		}
		return result;
	}

	if (!intercept)
	{
		result.append("0 + ");
	}

	bool need_plus = false;

	// The fixed terms in their order, a + b + a:b written next to each
	// other as "a * b" (append_term_array): parsing the result gives the
	// same terms in the same order, which the fit and DesignLayout rely on.
	//   a + b + a:b       →  a * b
	//   a + x + g + a:x   →  a + x + g + a:x   (not adjacent: no collapse)
	//   a + b + b:a       →  a + b + b:a       (other variable order)
	//   a:b               →  a:b
	// Three-way and higher interactions stay as colon notation. The same
	// logic is applied to random-slope arrays in RandomTerm::to_string.
	append_term_array(result, fixed, need_plus, quote_name);

	for (intptr_t i = 0; i < smooth.size(); i++)
	{
		if (need_plus) result.append(" + ");
		result.append(quote_name == r_quote_name ? smooth[i].to_r_string() : smooth[i].to_string());
		need_plus = true;
	}

	for (intptr_t i = 0; i < random.size(); i++)
	{
		if (need_plus) result.append(" + ");
		result.append(random[i].to_string(quote_name));
		need_plus = true;
	}

	if (!offset.empty())
	{
		if (need_plus) result.append(" + ");
		result.append("offset(");
		result.append(quote_name(offset));
		result.append(")");
	}

	return result;
}

Array<String> Formula::all_variables() const
{
	Array<String> vars;

	// Helper to add if not already present.
	auto add_unique = [&](const String &v)
	{
		for (intptr_t i = 0; i < vars.size(); i++)
		{
			if (vars[i] == v) return;
		}
		vars.append(v);
	};

	add_unique(response);

	for (intptr_t i = 0; i < fixed.size(); i++)
	{
		auto &ft = fixed[i];
		for (intptr_t j = 0; j < ft.variables.size(); j++) {
			add_unique(ft.variables[j]);
		}
	}

	for (intptr_t i = 0; i < smooth.size(); i++)
	{
		auto cov = smooth[i].covariates();
		for (intptr_t j = 0; j < cov.size(); j++) {
			add_unique(cov[j]);
		}
		// The grouping factor of a random smooth s(x, g, bs=fs).
		if (smooth[i].is_factor_smooth()) {
			add_unique(smooth[i].factor);
		}
		if (!smooth[i].by.empty()) {
			add_unique(smooth[i].by);
		}
	}

	for (intptr_t i = 0; i < random.size(); i++)
	{
		auto &rt = random[i];
		if (rt.is_synthetic_group)
		{
			// Split the colon-joined name and add each component
			// (each is a real column in the data).
			intptr_t start = 0;
			intptr_t n = rt.group.size();
			const char *data = rt.group.data();
			for (intptr_t j = 0; j <= n; j++)
			{
				if (j == n || data[j] == ':')
				{
					if (j > start) {
						add_unique(String(data + start, j - start));
					}
					start = j + 1;
				}
			}
		}
		else
		{
			add_unique(rt.group);
		}
		for (intptr_t j = 0; j < rt.slopes.size(); j++) {
			auto &st = rt.slopes[j];
			for (intptr_t v = 0; v < st.variables.size(); v++) {
				add_unique(st.variables[v]);
			}
		}
	}

	if (!offset.empty()) {
		add_unique(offset);
	}

	return vars;
}


// =====================================================================
// Tokenizer (Unicode-aware via String::next_codepoint / is_letter)
// =====================================================================

namespace {

enum class TokenType
{
	Name,      // identifier (column name)
	Number,    // integer (0, 1 for intercept control; any integer for k= in smooth terms)
	Tilde,     // ~
	Plus,      // +
	Minus,     // -
	Star,      // *
	Slash,     // /  (only valid inside a random-effects term, between grouping factors)
	Colon,     // :
	Pipe,      // |
	LParen,    // (
	RParen,    // )
	Comma,     // ,
	Equals,    // =
	End        // end of input
};

struct Token
{
	TokenType type;
	String text;
	int value = 0;  // for Number tokens: 0 or 1
};


class Tokenizer
{
public:

	explicit Tokenizer(const String &input)
		: m_input(input), m_pos(input.begin()), m_end(input.end())
	{
	}

	Token next()
	{
		skip_whitespace();

		if (m_pos >= m_end) {
			return { TokenType::End, "", 0 };
		}

		// Peek at the leading byte. All operator tokens and digits are ASCII,
		// so a single-byte check is safe: UTF-8 continuation bytes are always >= 0x80,
		// and multi-byte leading bytes are also >= 0x80.
		unsigned char lead = static_cast<unsigned char>(*m_pos);

		if (lead < 0x80)
		{
			char c = static_cast<char>(lead);

			switch (c)
			{
			case '~': m_pos++; return { TokenType::Tilde, "~", 0 };
			case '+': m_pos++; return { TokenType::Plus, "+", 0 };
			case '-': m_pos++; return { TokenType::Minus, "-", 0 };
			case '*': m_pos++; return { TokenType::Star, "*", 0 };
			case '/': m_pos++; return { TokenType::Slash, "/", 0 };
			case ':': m_pos++; return { TokenType::Colon, ":", 0 };
			case '|': m_pos++; return { TokenType::Pipe, "|", 0 };
			case '(': m_pos++; return { TokenType::LParen, "(", 0 };
			case ')': m_pos++; return { TokenType::RParen, ")", 0 };
			case ',': m_pos++; return { TokenType::Comma, ",", 0 };
			case '=': m_pos++; return { TokenType::Equals, "=", 0 };
			default:
				break;
			}

			// Quoted name: 'name with spaces' or "name with spaces"
			if (c == '\'' || c == '"')
			{
				char quote = c;
				m_pos++; // skip opening quote
				const char *start = m_pos;
				while (m_pos < m_end && *m_pos != quote) {
					m_pos++;
				}
				if (m_pos >= m_end) {
					throw error("Unterminated quoted name in formula");
				}
				String name(start, m_pos - start);
				m_pos++; // skip closing quote
				return { TokenType::Name, std::move(name), 0 };
			}

			// Integer: one or more ASCII digits.
			if (c >= '0' && c <= '9')
			{
				const char *start = m_pos;
				while (m_pos < m_end && *m_pos >= '0' && *m_pos <= '9') {
					m_pos++;
				}
				String num_str(start, m_pos - start);
				int value = std::atoi(std::string(start, m_pos - start).c_str());
				return { TokenType::Number, std::move(num_str), value };
			}

			// ASCII letter or underscore: start of a name.
			if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_')
			{
				return scan_name();
			}

			// Unrecognized ASCII character.
			throw error("Unexpected character '%' in formula", String(m_pos, 1));
		}

		// Non-ASCII leading byte: must be the start of a Unicode letter for a name.
		// Decode the codepoint to check.
		auto saved = m_pos;
		char32_t cp = m_input.next_codepoint(m_pos);

		if (String::is_letter(cp))
		{
			// Put the iterator back and let scan_name() handle the whole name.
			m_pos = saved;
			return scan_name();
		}

		// Not a letter — error.
		m_pos = saved;
		String bad_char(cp, 1);
		throw error("Unexpected character '%' in formula", bad_char);
	}

private:

	// Scan a name token. The caller has verified that the current position
	// starts with a valid name-start character (Unicode letter, ASCII letter, or '_').
	// Name characters: Unicode letters, ASCII digits, '_', '.'
	Token scan_name()
	{
		const char *start = m_pos;

		while (m_pos < m_end)
		{
			auto before = m_pos;
			unsigned char lead = static_cast<unsigned char>(*m_pos);

			if (lead < 0x80)
			{
				// ASCII range: allow [a-zA-Z0-9_.]
				char c = static_cast<char>(lead);
				if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
				    (c >= '0' && c <= '9') || c == '_' || c == '.')
				{
					m_pos++;
					continue;
				}
				break; // ASCII but not a name character
			}
			else
			{
				// Multi-byte: decode and check if it's a Unicode letter.
				char32_t cp = m_input.next_codepoint(m_pos);
				if (String::is_letter(cp)) {
					continue; // m_pos already advanced by next_codepoint
				}
				m_pos = before; // not a letter, put back
				break;
			}
		}

		return { TokenType::Name, String(start, m_pos - start), 0 };
	}

	void skip_whitespace()
	{
		while (m_pos < m_end)
		{
			unsigned char ch = static_cast<unsigned char>(*m_pos);
			if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
				m_pos++;
			} else {
				break;
			}
		}
	}

	const String &m_input;
	const char *m_pos;
	const char *m_end;
};


// =====================================================================
// Parser
// =====================================================================

class FormulaParser
{
public:

	explicit FormulaParser(const String &text)
		: m_tokenizer(text)
	{
		advance();
	}

	Formula parse()
	{
		Formula f;

		// Response
		if (m_current.type == TokenType::Tilde) {
			throw error("The formula has no response: write it before '~' (e.g. F1 ~ vowel)");
		}
		expect(TokenType::Name, "Expected response variable name");
		f.response = m_current.text;
		advance();

		// Tilde
		if (m_current.type == TokenType::LParen) {
			throw error("The response must be a column name: functions such as %() are not supported in "
			            "formulas. Compute the transformed variable as a new column of the table", f.response);
		}
		expect(TokenType::Tilde, "Expected '~' after response variable");
		advance();

		// Right-hand side
		parse_rhs(f);

		if (m_current.type != TokenType::End) {
			throw unexpected_token("in formula");
		}

		check_response_not_predictor(f);

		return f;
	}

private:

	void advance()
	{
		m_current = m_tokenizer.next();
	}

	void expect(TokenType type, const char *msg)
	{
		if (m_current.type != type) {
			throw error(msg);
		}
	}

	// An error for the current token, with a hint for the constructs that R
	// accepts and Phonometrica does not.
	std::runtime_error unexpected_token(const char *where)
	{
		switch (m_current.type)
		{
		case TokenType::End:
			return error("Incomplete formula: a term is missing at the end");
		case TokenType::Slash:
			return error("'/' (nesting) is not supported in the fixed part of a formula: write a + a:b "
			             "instead of a/b");
		case TokenType::Pipe:
			return error("'|' can only appear inside a random-effects term in parentheses, e.g. (1 | speaker)");
		case TokenType::Name:
			return error("Unexpected name '%' %: terms are separated by '+' (put a name that contains spaces "
			             "in quotes, e.g. 'my var')", m_current.text, where);
		case TokenType::Number:
			return error("Unexpected number '%' %", m_current.text, where);
		case TokenType::LParen:
			return error("Unexpected '(' %: parentheses are only used for random-effects terms such as "
			             "(1 | speaker)", where);
		default:
			return error("Unexpected '%' %", m_current.text, where);
		}
	}

	// R's terms.formula drops the response from the right-hand side (with a
	// warning); a model of a variable on itself is always a mistake, so refuse.
	static void check_response_not_predictor(const Formula &f)
	{
		auto refuse = [&](const char *where) {
			throw error("The response '%' also appears on the right-hand side of the formula (%): a variable "
			            "cannot be a predictor of itself", f.response, where);
		};
		for (intptr_t i = 0; i < f.fixed.size(); i++)
			if (f.fixed[i].contains(f.response)) refuse("fixed effects");
		for (intptr_t i = 0; i < f.smooth.size(); i++)
		{
			auto cov = f.smooth[i].covariates();
			for (intptr_t j = 0; j < cov.size(); j++)
				if (cov[j] == f.response) refuse("smooth term");
			if (f.smooth[i].by == f.response) refuse("smooth term");
		}
		for (intptr_t i = 0; i < f.random.size(); i++)
		{
			auto &rt = f.random[i];
			for (intptr_t j = 0; j < rt.slopes.size(); j++)
				if (rt.slopes[j].contains(f.response)) refuse("random effects");
			Formula tmp;
			tmp.random.append(rt);
			auto vars = tmp.all_variables();
			for (intptr_t j = 0; j < vars.size(); j++)
				if (vars[j] == f.response) refuse("random effects");
		}
		if (f.offset == f.response) refuse("offset");
	}

	// Add a fixed term unless the same term (as a set of variables) is
	// already there: duplicates are merged, as in R.
	static void add_term(Array<FixedTerm> &terms, FixedTerm term)
	{
		for (intptr_t i = 0; i < terms.size(); i++)
		{
			if (terms[i] == term) return;
		}
		terms.append(std::move(term));
	}

	// A number in a formula must be 0 or 1, written as such ("00" and "2"
	// are refused: R reports "invalid model formula" for them).
	static bool is_intercept_literal(const Token &tok, bool *one)
	{
		if (tok.type != TokenType::Number) return false;
		if (tok.text == "0") { *one = false; return true; }
		if (tok.text == "1") { *one = true; return true; }
		return false;
	}

	// rhs := ['-'] element (('+' | '-') element)*
	//
	// The intercept follows R: '+ 1' and '- 0' put it in, '+ 0' and '- 1'
	// take it out, and the last one written wins (y ~ 0 + x + 1 has an
	// intercept). Removing any other term with '-' is not supported.
	void parse_rhs(Formula &f)
	{
		bool first = true;
		while (true)
		{
			bool negative = false;
			if (first)
			{
				if (m_current.type == TokenType::End) {
					throw error("Incomplete formula: no term after '~'");
				}
				if (m_current.type == TokenType::Minus)
				{
					negative = true;
					advance();
				}
				else if (m_current.type == TokenType::Plus)
				{
					throw error("A formula cannot start with '+' after '~'");
				}
			}
			else
			{
				if (m_current.type == TokenType::Plus) {
					advance();
				}
				else if (m_current.type == TokenType::Minus) {
					negative = true;
					advance();
				}
				else {
					break;
				}
			}
			first = false;

			if (m_current.type == TokenType::Plus || m_current.type == TokenType::Minus) {
				throw error("Two operators in a row ('%' after '%') in formula", m_current.text, negative ? "-" : "+");
			}
			if (m_current.type == TokenType::End) {
				throw error("Incomplete formula: a term is missing after '%'", negative ? "-" : "+");
			}
			parse_rhs_element(f, negative);
		}
	}

	// rhs_element := '0' | '1' | random_term | smooth_term | offset_term | product
	void parse_rhs_element(Formula &f, bool negative)
	{
		if (m_current.type == TokenType::Number)
		{
			bool one = false;
			if (!is_intercept_literal(m_current, &one)) {
				throw error("'%' is not a valid term: the only numbers allowed in a formula are 0 and 1, "
				            "which remove or keep the intercept", m_current.text);
			}
			String text = m_current.text;
			advance();
			if (m_current.type == TokenType::Star || m_current.type == TokenType::Colon) {
				throw error("'%' cannot be part of an interaction: 0 and 1 only remove or keep the intercept",
				            text);
			}
			// + 1, - 0: intercept; + 0, - 1: no intercept.
			f.intercept = (one != negative);
			return;
		}

		if (negative)
		{
			throw error("Removing a term with '-' is not supported: write the formula without it (only "
			            "'- 1', which removes the intercept, and '- 0' are allowed)");
		}

		// Random effects: (...)
		if (m_current.type == TokenType::LParen)
		{
			parse_random_term(f);
			if (m_current.type == TokenType::Star || m_current.type == TokenType::Colon) {
				throw error("A random-effects term in parentheses cannot be part of an interaction or a "
				            "product ('%' after ')')", m_current.text);
			}
			return;
		}

		if (m_current.type != TokenType::Name) {
			throw unexpected_token("where a term is expected");
		}
		String first = m_current.text;
		advance();

		// Smooth term: s(...), te(...), ti(...)
		if ((first == "s" || first == "te" || first == "ti") && m_current.type == TokenType::LParen)
		{
			parse_smooth_term(f, first);
			reject_product_after_call(first);
			return;
		}

		// Offset term: offset(column_name)
		if (first == "offset" && m_current.type == TokenType::LParen)
		{
			parse_offset_term(f);
			reject_product_after_call(first);
			return;
		}

		auto terms = parse_product(first);
		for (intptr_t i = 0; i < terms.size(); i++) {
			add_term(f.fixed, std::move(terms[i]));
		}
	}

	void reject_product_after_call(const String &name)
	{
		if (m_current.type == TokenType::Star || m_current.type == TokenType::Colon) {
			throw error("%() cannot be part of an interaction or a product ('%' after it)", name, m_current.text);
		}
	}

	// A name followed by '(' that is not s(), te(), ti() or offset().
	void reject_function_call(const String &name)
	{
		if (m_current.type == TokenType::LParen) {
			throw error("Functions such as %() are not supported in formulas: compute the transformed "
			            "variable as a new column of the table", name);
		}
	}

	// interaction := name (':' name)*
	// A set of variables: a repeated variable counts once (x:x is x).
	// Precondition: `first` has been consumed as a Name.
	FixedTerm parse_interaction(const String &first)
	{
		reject_function_call(first);
		FixedTerm t(first);
		while (m_current.type == TokenType::Colon)
		{
			advance();
			if (m_current.type == TokenType::Number) {
				throw error("'%' cannot be part of an interaction: 0 and 1 only remove or keep the intercept",
				            m_current.text);
			}
			if (m_current.type != TokenType::Name) {
				throw unexpected_token("after ':'");
			}
			String name = m_current.text;
			advance();
			reject_function_call(name);
			if (!t.contains(name)) t.variables.append(name);
		}
		return t;
	}

	// product := interaction ('*' interaction)*
	// ':' binds tighter than '*', and A * B = A + B + A:B, applied from left
	// to right:  a*b*c → a, b, a:b, c, a:c, b:c, a:b:c;  x * z:s → x, z:s, x:z:s.
	// Precondition: `first` has been consumed as a Name.
	Array<FixedTerm> parse_product(const String &first)
	{
		Array<FixedTerm> acc;
		acc.append(parse_interaction(first));

		while (m_current.type == TokenType::Star)
		{
			advance();
			if (m_current.type == TokenType::Number) {
				throw error("'%' cannot be part of a product: 0 and 1 only remove or keep the intercept",
				            m_current.text);
			}
			if (m_current.type != TokenType::Name) {
				throw unexpected_token("after '*'");
			}
			String name = m_current.text;
			advance();
			FixedTerm rhs = parse_interaction(name);

			Array<FixedTerm> out = acc;
			add_term(out, rhs);
			for (intptr_t i = 0; i < acc.size(); i++)
			{
				FixedTerm u = acc[i];
				for (intptr_t j = 0; j < rhs.variables.size(); j++)
					if (!u.contains(rhs.variables[j])) u.variables.append(rhs.variables[j]);
				add_term(out, std::move(u));
			}
			acc = std::move(out);
		}

		return acc;
	}

	// smooth_term := 's' '(' name [',' option]* ')'
	//               | 'te' '(' name (',' name)+ [',' option]* ')'
	// option := 'k' '=' number | 'k' '=' 'c' '(' number (',' number)* ')'
	//         | 'by' '=' name | 'bs' '=' name | 'm' '=' number | 'xt' '=' name
	// (s() takes a second variable, and m and xt, only with bs=fs.)
	//
	// Examples:
	//   s(duration)                → SmoothTerm{"duration", "", "cr", 10}
	//   s(duration, k=15)          → SmoothTerm{"duration", "", "cr", 15}
	//   s(duration, by=speaker)    → SmoothTerm{"duration", "speaker", "cr", 10}
	//   s(speaker, bs=re)          → SmoothTerm{"speaker", "", "re", 10}
	//   s(duration, by=speaker, k=15)
	//   s(time, speaker, bs=fs, k=5, xt=cr)
	//                              → random smooth, variable "time", factor "speaker"
	//   s(time, speaker, bs=fs, k=5, m=1)
	//                              → the same on the thin plate basis (m = 1)
	//   te(duration, age)          → margins {duration, age}, k = 5 each
	//   te(duration, age, k=c(5, 8), by=vowel)
	//
	// ti(...) takes the same arguments as te(...).
	//
	// For te() and ti(), k=N sets every margin's dimension and k=c(...) one
	// per margin; bs may only be cr (the margins' basis, as mgcv's
	// te(bs = "cr")).
	//
	// Precondition: "s", "te" or "ti" (`name`) has been consumed as a Name,
	// current token is LParen.
	void parse_smooth_term(Formula &f, const String &name)
	{
		const bool tensor = name != "s";
		String fn_s = name + "()";
		const char *fn = fn_s.data();
		auto msg = [&](const char *text) -> String {
			// "inside s()" → "inside te()" etc.
			std::string m(text);
			auto pos = m.find("s()");
			if (pos != std::string::npos) m.replace(pos, 3, std::string(fn_s.data(), fn_s.size()));
			return String(m.c_str());
		};
		String m_lparen = "Expected '(' after '" + name + "'";
		expect(TokenType::LParen, m_lparen.data());
		advance();

		// Variable name
		String m_var = msg("Expected variable name inside s()");
		expect(TokenType::Name, m_var.data());
		SmoothTerm st;
		Array<String> vars;
		vars.append(m_current.text);
		advance();
		Array<intptr_t> ks;
		bool seen_option = false;
		bool m_given = false;
		String xt;

		auto read_k = [&](const String &text, double value) -> intptr_t {
			intptr_t k = (intptr_t) value;
			if ((double) k != value) {
				throw error("Expected an integer basis dimension k inside %, got %", fn, text);
			}
			if (k < 3) {
				throw error("Smooth term basis dimension k must be at least 3 (got %)", k);
			}
			return k;
		};

		// Further margins (te()/ti() only) and options: , k=N , by=name , bs=type
		while (m_current.type == TokenType::Comma)
		{
			advance(); // skip comma

			{
				String m_opt = tensor ? msg("Expected a variable or an option name (e.g. 'k', 'by') inside s()")
				                      : msg("Expected option name (e.g. 'k', 'by', 'bs') inside s()");
				expect(TokenType::Name, m_opt.data());
			}
			String option = m_current.text;
			advance();

			if (m_current.type != TokenType::Equals)
			{
				// s() takes a second variable only as a random smooth s(x, g, bs=fs),
				// which is checked once the options have been read.
				if (!tensor && vars.size() >= 2) {
					throw error("s() takes at most two variables, and two only for a random smooth "
					            "s(x, g, bs=fs) (got '%' after '%' and '%')", option, vars[0], vars[1]);
				}
				if (seen_option) {
					throw error("Variable '%' after an option inside %: put the variables first", option, fn_s);
				}
				vars.append(option);
				continue;
			}
			seen_option = true;
			advance();

			if (option == "k")
			{
				ks.clear();
				if (tensor && m_current.type == TokenType::Name && m_current.text == "c")
				{
					advance();
					expect(TokenType::LParen, "Expected '(' after 'c' in k=c(...)");
					advance();
					while (true)
					{
						expect(TokenType::Number, "Expected integer values in k=c(...)");
						ks.append(read_k(m_current.text, m_current.value));
						advance();
						if (m_current.type != TokenType::Comma) break;
						advance();
					}
					expect(TokenType::RParen, "Expected ')' to close k=c(...)");
					advance();
				}
				else
				{
					String m_k = msg("Expected integer value for k= inside s()");
					expect(TokenType::Number, m_k.data());
					ks.append(read_k(m_current.text, m_current.value));
					advance();
				}
			}
			else if (option == "by")
			{
				String m_by = msg("Expected variable name for by= inside s()");
				expect(TokenType::Name, m_by.data());
				st.by = m_current.text;
				advance();
			}
			else if (option == "bs")
			{
				String m_bs = msg("Expected basis type for bs= inside s()");
				expect(TokenType::Name, m_bs.data());
				String bs = m_current.text;
				if (tensor)
				{
					if (bs != "cr") {
						throw error("Unknown margin basis '%' for % (supported: cr)", bs, fn_s);
					}
				}
				else
				{
					if (bs != "cr" && bs != "re" && bs != "fs") {
						throw error("Unknown basis type '%' (supported: cr, re, fs)", bs);
					}
					st.basis = bs;
				}
				advance();
			}
			else if (option == "m" && !tensor)
			{
				// mgcv's penalty order. Accepted for random smooths only: m=1 selects
				// the thin plate version; with xt=cr it has no effect (checked below).
				expect(TokenType::Number, "Expected an integer value for m= inside s()");
				double mv = m_current.value;
				if (!(mv >= 1) || mv != std::floor(mv) || mv > 100) {
					throw error("Expected a positive integer for m= inside s() (got %)", m_current.text);
				}
				st.m = (intptr_t) mv;
				m_given = true;
				advance();
			}
			else if (option == "xt" && !tensor)
			{
				// The basis of the curves of a random smooth: mgcv's xt = "cr" or
				// xt = "tp" (the thin plate version, with m=1 only).
				expect(TokenType::Name, "Expected a basis name for xt= inside s() (xt=cr or xt=tp)");
				xt = m_current.text;
				advance();
			}
			else
			{
				throw error("Unknown smooth term option '%' (supported: k, by, bs%)", option,
				            tensor ? "" : ", and m, xt for a random smooth s(x, g, bs=fs)");
			}
		}

		// Closing paren
		String m_close = msg("Expected ')' to close s()");
		expect(TokenType::RParen, m_close.data());
		advance();

		if (tensor)
		{
			if (vars.size() < 2) {
				throw error("% needs at least two variables (got '%'): use s(%) for a smooth of one "
				            "variable", fn_s, vars[0], vars[0]);
			}
			for (intptr_t i = 0; i < vars.size(); i++) {
				for (intptr_t j = 0; j < i; j++) {
					if (vars[i] == vars[j]) {
						throw error("Variable '%' appears twice in %", vars[i], fn_s);
					}
				}
			}
			if (ks.empty()) ks.append(5);
			if (ks.size() == 1) {
				while (ks.size() < vars.size()) ks.append(ks[0]);
			}
			if (ks.size() != vars.size()) {
				throw error("% has % variables but k=c(...) gives % values", fn_s, vars.size(), ks.size());
			}
			st.basis = name;
			st.margins = vars;
			st.margin_k = ks;
			st.variable = vars[0];
			for (intptr_t i = 1; i < vars.size(); i++)
			{
				st.variable.append(",");
				st.variable.append(vars[i]);
			}
		}
		else
		{
			st.variable = vars[0];
			if (st.is_factor_smooth())
			{
				// mgcv's s(x, g, bs = "fs"): a numeric variable and a factor, in
				// either order (fit() tells them apart from the data).
				if (vars.size() != 2) {
					throw error("A random smooth needs a numeric variable and a factor: s(x, g, bs=fs) (got s(%, "
					            "bs=fs))", vars[0]);
				}
				if (vars[0] == vars[1]) {
					throw error("Variable '%' appears twice in s()", vars[0]);
				}
				st.factor = vars[1];
				if (!xt.empty() && xt != "cr" && xt != "tp") {
					throw error("Unknown basis '%' for the curves of the random smooth s(%, %, bs=fs): use xt=cr "
					            "(cubic regression spline) or xt=tp (thin plate regression spline, the default, with m=1)", xt, vars[0],
					            vars[1]);
				}
				st.xt = xt;
				st.m = m_given ? st.m : 0;
				if (st.xt != "cr" && st.m == 2) {
					throw error("The random smooth s(%, %, bs=fs, m=2) is not available: on the thin plate basis with "
					            "m=2, mgcv chooses the orientation of the two ridges of the straight lines by rounding, "
					            "so that its fit changes with the order of the rows. Use m=1 (or no m, the thin plate "
					            "version with a random intercept: s(%, %, bs=fs)) or xt=cr (the cubic version: s(%, %, "
					            "bs=fs, xt=cr))", vars[0], vars[1], vars[0], vars[1], vars[0], vars[1]);
				}
				if (st.xt != "cr" && st.m > 2) {
					throw error("The random smooth s(%, %, bs=fs, m=%) is not available: only m=1 is available on the "
					            "thin plate basis (with a higher m, mgcv chooses the directions of the ridges of the "
					            "unpenalized polynomials by rounding, as with m=2). Use m=1 (or no m: s(%, %, bs=fs)) or "
					            "xt=cr (the cubic version: s(%, %, bs=fs, xt=cr))", vars[0], vars[1], st.m, vars[0],
					            vars[1], vars[0], vars[1]);
				}
			}
			else
			{
				if (vars.size() > 1) {
					throw error("s() takes a single variable (got '%' after '%'): use te(%, %) for a tensor "
					            "product smooth, or s(%, %, bs=fs) for a random smooth (a curve per level of a "
					            "factor)", vars[1], vars[0], vars[0], vars[1], vars[0], vars[1]);
				}
				if (m_given) {
					throw error("The option m= is accepted only for a random smooth s(x, g, bs=fs), where m=1 selects "
					            "the thin plate version (the cubic regression spline of s(x) has a fixed penalty order)");
				}
				if (!xt.empty()) {
					throw error("The option xt= is accepted only for a random smooth s(x, g, bs=fs), as xt=cr or "
					            "xt=tp");
				}
			}
			if (!ks.empty()) st.k = ks[0];
			else st.k = st.default_k();
		}

		// Check for duplicate smooth on the same variable+by+basis combination.
		for (intptr_t i = 0; i < f.smooth.size(); i++)
		{
			if (f.smooth[i].variable == st.variable && f.smooth[i].by == st.by
			    && f.smooth[i].basis == st.basis && f.smooth[i].factor == st.factor)
			{
				throw error("Duplicate smooth term for variable '%'", st.variable);
			}
		}

		f.smooth.append(std::move(st));
	}

	// offset_term := 'offset' '(' name ')'
	//
	// Example:
	//   offset(log_duration)  → Formula::offset = "log_duration"
	//
	// Only one offset term is allowed per formula.
	// Precondition: "offset" has been consumed as a Name, current token is LParen.
	void parse_offset_term(Formula &f)
	{
		expect(TokenType::LParen, "Expected '(' after 'offset'");
		advance();

		expect(TokenType::Name, "Expected column name inside offset()");
		String col = m_current.text;
		advance();

		expect(TokenType::RParen, "Expected ')' to close offset()");
		advance();

		if (!f.offset.empty()) {
			throw error("Only one offset() term is allowed per formula");
		}

		f.offset = std::move(col);
	}

	// random_term := '(' random_inner '|' group_spec ')'
	// random_inner := elem ('+' elem)*
	// elem := '0' | '1' | term_chain
	// term_chain := name (('*' | ':') name)*
	// group_spec := name (('/' | ':') name)*
	//
	// '*' on the slope side expands at parse time exactly as on the fixed
	// side, matching lme4 semantics: (1 + a*b | g) → (1 + a + b + a:b | g).
	// Duplicate slope terms are silently dropped: (1 + a + a | g) → (1 + a | g).
	//
	// On the grouping side:
	//   '/' is slash sugar — (slopes | g1/g2) expands to two terms:
	//       (slopes | g1) + (slopes | g2:g1). Chains follow the lme4
	//       convention with the inner factor on the LEFT:
	//           g1/g2/g3 → g1, g2:g1, g3:g2:g1
	//       The same slope list (and intercept flag) is replicated
	//       across all expanded terms.
	//   ':' is a synthetic group — (slopes | g1:g2) is a single term whose
	//       grouping factor is the observed (g1, g2) pairs. is_synthetic_group
	//       is set to true on the resulting RandomTerm and `group` stores the
	//       colon-joined name *in source order*. (Bare colon respects the
	//       user's order; only slash sugar reverses to match lme4.)
	// '/' and ':' may not be mixed in the same group_spec.
	void parse_random_term(Formula &f)
	{
		expect(TokenType::LParen, "Expected '(' for random effects term");
		advance();

		RandomTerm rt;
		rt.intercept = true;

		// The left-hand side of the bar: 0, 1 and products of variables,
		// separated by '+' (or '- 1' / '- 0'), with the same algebra as the
		// fixed part: a*b expands, ':' binds tighter, duplicates merge, and
		// the last 0/1 written decides the intercept.
		auto parentheses_error = [&]() {
			return error("Parentheses are only used for random-effects terms, such as (1 | speaker) or "
			             "(1 + x | speaker), and this one has no '|'. Grouping terms in parentheses, as in "
			             "(a + b) * c or (a + b + c)^2, is not supported: write the terms out (a*c + b*c)");
		};
		bool first_elem = true;
		while (true)
		{
			bool negative = false;
			if (!first_elem)
			{
				if (m_current.type == TokenType::Pipe) break;
				if (m_current.type == TokenType::RParen) throw parentheses_error();
				if (m_current.type == TokenType::Plus) advance();
				else if (m_current.type == TokenType::Minus) { negative = true; advance(); }
				else if (m_current.type == TokenType::End)
					throw error("Unexpected end of formula inside a random-effects term: ')' is missing");
				else
					throw error("Unexpected '%' inside a random-effects term: the terms before '|' are separated "
					            "by '+'", m_current.text);
			}
			else if (m_current.type == TokenType::Minus)
			{
				negative = true;
				advance();
			}
			first_elem = false;

			if (m_current.type == TokenType::Number)
			{
				bool one = false;
				if (!is_intercept_literal(m_current, &one)) {
					throw error("A random-effects term may contain 0, 1 and variable names; found '%'",
					            m_current.text);
				}
				String text = m_current.text;
				advance();
				if (m_current.type == TokenType::Star || m_current.type == TokenType::Colon) {
					throw error("'%' cannot be part of an interaction in a random-effects term", text);
				}
				rt.intercept = (one != negative);
			}
			else if (negative)
			{
				throw error("Removing a term with '-' is not supported in a random-effects term (only '- 1' "
				            "and '- 0' are allowed)");
			}
			else if (m_current.type == TokenType::Name)
			{
				String first = m_current.text;
				advance();
				auto terms = parse_product(first);
				for (intptr_t i = 0; i < terms.size(); i++) {
					add_term(rt.slopes, std::move(terms[i]));
				}
			}
			else if (m_current.type == TokenType::End)
			{
				throw error("Unexpected end of formula inside a random-effects term: ')' is missing");
			}
			else if (m_current.type == TokenType::RParen || m_current.type == TokenType::Pipe)
			{
				if (m_current.type == TokenType::RParen) throw parentheses_error();
				throw error("A random-effects term needs at least 1 (an intercept) or a variable before '|'");
			}
			else if (m_current.type == TokenType::LParen)
			{
				throw error("Unexpected '(' inside a random-effects term: parentheses cannot be nested");
			}
			else
			{
				throw error("Unexpected '%' inside a random-effects term", m_current.text);
			}
		}

		// Pipe separator
		expect(TokenType::Pipe, "Expected '|' in random effects term");
		advance();

		// lme4's double bar (uncorrelated effects) is not supported: say how
		// to write the same model. The types of the columns are not known here,
		// and separate terms are suitable for numeric slopes only: a factor has
		// one column per level in a term without an intercept, and they are
		// correlated (see check_random_terms in fitting.cpp).
		if (m_current.type == TokenType::Pipe)
		{
			advance();
			// The whole grouping factor, with its '/' or ':' if any.
			String g;
			while (m_current.type == TokenType::Name || m_current.type == TokenType::Slash
			       || m_current.type == TokenType::Colon)
			{
				if (m_current.type == TokenType::Name) g.append(quote_name(m_current.text));
				else g.append(m_current.type == TokenType::Slash ? "/" : ":");
				advance();
			}
			if (g.empty()) g = "g";
			String eq;
			bool any = false;
			if (rt.intercept)
			{
				eq.append("(1 | ");
				eq.append(g);
				eq.append(")");
				any = true;
			}
			for (intptr_t i = 0; i < rt.slopes.size(); i++)
			{
				if (any) eq.append(" + ");
				eq.append("(0 + ");
				eq.append(rt.slopes[i].to_string());
				eq.append(" | ");
				eq.append(g);
				eq.append(")");
				any = true;
			}
			if (rt.slopes.empty()) {
				throw error("'||' (uncorrelated random effects) is not supported, and a term without slopes has no "
				            "correlations: use a single '|', as in (1 | %)", g);
			}
			throw error("'||' (uncorrelated random effects) is not supported. If the slopes are numeric, write one "
			            "term per effect: %. This is not suitable for a factor, whose effects are correlated even in "
			            "a term of their own: code its contrasts as numeric columns first, and write each of them in "
			            "its own term", eq);
		}

		// Grouping factor — first name is required.
		expect(TokenType::Name, "Expected grouping variable name after '|'");
		std::vector<String> group_chain;
		group_chain.push_back(m_current.text);
		advance();

		// Optional slash- or colon-separated continuation. The first separator
		// fixes the mode for the rest of this group_spec; mixing is an error.
		TokenType sep_mode = TokenType::End; // sentinel: not yet decided
		while (m_current.type == TokenType::Slash || m_current.type == TokenType::Colon)
		{
			if (sep_mode == TokenType::End) {
				sep_mode = m_current.type;
			} else if (m_current.type != sep_mode) {
				throw error("Cannot mix '/' and ':' in grouping factor specification — use one or the other");
			}
			advance();
			if (m_current.type != TokenType::Name) {
				throw error("Expected grouping variable name after '%' in random effects term",
				            (sep_mode == TokenType::Slash) ? "/" : ":");
			}
			group_chain.push_back(m_current.text);
			advance();
		}

		// Closing paren
		expect(TokenType::RParen, "Expected ')' to close random effects term");
		advance();

		// Emit one or more RandomTerms.
		auto join_with_colon = [](const std::vector<String> &parts, size_t up_to) -> String
		{
			String out = parts[0];
			for (size_t i = 1; i < up_to; i++) {
				out.append(":");
				out.append(parts[i]);
			}
			return out;
		};

		if (sep_mode == TokenType::Slash)
		{
			// lme4/glmmTMB convention: (slopes | g1/g2/g3) →
			//     (slopes | g1) + (slopes | g2:g1) + (slopes | g3:g2:g1)
			// The new factor at depth k is *prepended* to the previously-
			// accumulated synthetic name, not appended. Matching this
			// convention is what makes Phonometrica's ranef-table names
			// agree with glmmTMB's VarCorr() names verbatim — which the
			// validation suite relies on for lookup-by-name.
			for (size_t i = 0; i < group_chain.size(); i++)
			{
				RandomTerm copy;
				copy.intercept = rt.intercept;
				copy.slopes = rt.slopes;             // deep copy
				if (i == 0)
				{
					copy.group = group_chain[0];
					copy.is_synthetic_group = false;
				}
				else
				{
					// inner-most (group_chain[i]) goes on the left;
					// walk back through the chain prepending each ancestor.
					String joined = group_chain[i];
					for (size_t j = i; j > 0; j--) {
						joined.append(":");
						joined.append(group_chain[j - 1]);
					}
					copy.group = joined;
					copy.is_synthetic_group = true;
				}
				f.random.append(std::move(copy));
			}
		}
		else
		{
			// Either a bare name (group_chain.size()==1) or a single
			// colon-joined synthetic group (size() >= 2).
			rt.group = join_with_colon(group_chain, group_chain.size());
			rt.is_synthetic_group = (group_chain.size() > 1);
			f.random.append(std::move(rt));
		}
	}

	Tokenizer m_tokenizer;
	Token m_current;
};

} // anonymous namespace


// =====================================================================
// Public parse entry point
// =====================================================================

Formula Formula::parse(const String &text)
{
	FormulaParser parser(text);
	return parser.parse();
}

} // namespace phonometrica::stats
