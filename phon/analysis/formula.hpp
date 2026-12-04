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
 * Purpose: symbolic representation of a model formula (R-style syntax).                                               *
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

#ifndef PHONOMETRICA_FORMULA_HPP
#define PHONOMETRICA_FORMULA_HPP

#include <algorithm>
#include <phon/string.hpp>
#include <phon/array.hpp>

namespace phonometrica::stats {

// Wrap a column/variable name in single quotes if it contains any character
// that the formula tokenizer would not accept as part of a name token (i.e.
// anything outside [A-Za-z0-9_.] and Unicode letters), or if it starts with a
// digit, or if it is empty. Names that are already valid identifiers in the
// tokenizer's sense are returned unchanged. This is the single source of
// truth for "needs quoting" used by both the formula serialiser and the GUI
// variable selector.
String quote_name(const String &name);

// The R counterpart: wrap a name in backticks unless it is a syntactic R
// name (ASCII letters, digits, '.' and '_'; not a reserved word). Used by
// Formula::to_r_string() for the "Export to R" script.
String r_quote_name(const String &name);

// Name-quoting policy for the formula serialisers.
using NameQuoter = String (*)(const String &);


// A single fixed-effects term, also reused as a random-slope term.
// Simple term:      variables = {"vowel"}
// Interaction term: variables = {"vowel", "context"}  (represents vowel:context)
struct FixedTerm
{
	Array<String> variables;

	FixedTerm() = default;

	// Convenience constructor for a single-variable (main-effect) term.
	explicit FixedTerm(const String &name) { variables.append(name); }

	bool operator==(const FixedTerm &other) const;

	// True if this is an interaction (two or more variables).
	bool is_interaction() const { return variables.size() > 1; }

	// String representation: "vowel" or "vowel:context"
	String to_string() const;
	String to_string(NameQuoter quote) const;
};


// A smooth term: s(variable) or s(variable, k=15) or s(variable, by=factor),
// or a tensor product smooth te(x, z) of cubic regression spline margins, or
// its pure interaction ti(x, z) (main effects excluded).
// Represents a penalized regression spline of a numeric covariate (or, for
// te(), of several).
// When 'by' is non-empty, a separate smooth is fitted for each level of the factor.
struct SmoothTerm
{
	String variable;           // covariate name, e.g. "duration"; for te(), the
	                           // margins joined with ',' ("duration,age"), a label
	String by;                 // by-variable (factor), e.g. "speaker" (empty if none)
	String basis = "cr";       // "cr" (cubic regression spline, default), "re"
	                           // (random effect), "te" (tensor product of "cr" margins)
	                           // or "ti" (tensor product interaction, centred margins)
	intptr_t k = 10;           // basis dimension (number of knots, default 10); unused for te()
	Array<String> margins;     // te(): margin covariates, in formula order (empty for s())
	Array<intptr_t> margin_k;  // te(): basis dimension of each margin (default 5, as mgcv)

	bool operator==(const SmoothTerm &other) const
	{
		return variable == other.variable && by == other.by && basis == other.basis && k == other.k
		       && std::equal(margins.begin(), margins.end(), other.margins.begin(), other.margins.end())
		       && std::equal(margin_k.begin(), margin_k.end(), other.margin_k.begin(), other.margin_k.end());
	}

	bool has_by() const { return !by.empty(); }

	bool is_tensor() const { return basis == "te" || basis == "ti"; }

	// Opening of the term: "s(", "te(" or "ti(".
	String head() const { return is_tensor() ? basis + "(" : String("s("); }

	// The covariates the smooth is a function of: the margins of a te(), the
	// variable of an s().
	Array<String> covariates() const;

	// String representation: "s(duration)" or "s(duration, k=15)" or "s(duration, by=speaker)",
	// "te(duration, age)" or "te(duration, age, k=c(5, 6))"
	String to_string() const;

	// The equivalent mgcv term. The basis is always spelled out, because a bare
	// s(x) is a cubic regression spline here but a thin plate spline in mgcv:
	//   s(duration)              → s(duration, bs = "cr", k = 10)
	//   s(duration, by=vowel)    → s(duration, by = vowel, bs = "cr", k = 10)
	//   s(speaker, bs=re)        → s(speaker, bs = "re")
	//   s(speaker, by=x, bs=re)  → s(speaker, by = x, bs = "re")
	//   te(duration, age)        → te(duration, age, bs = "cr", k = c(5, 5))
	//   ti(duration, age)        → ti(duration, age, bs = "cr", k = c(5, 5))
	// With these, mgcv builds the same basis, constraint and penalty (scaled
	// the same way), so the coefficients are directly comparable.
	String to_r_string() const;
};


// A random-effects term: (1 + slope1 + slope2:slope3 | group)
// Slopes may be main effects (single variable) or interactions (multiple
// variables, joined with ':'). The * operator expands at parse time exactly
// as on the fixed side: (1 + a*b | g) → (1 + a + b + a:b | g).
//
// Nested grouping factors are expressed two ways:
//   (slopes | g1:g2)   bare colon — single term, synthetic grouping over the
//                      observed (g1, g2) pairs.  `group` stores the
//                      colon-joined name "g1:g2" *in source order* and
//                      is_synthetic_group=true.
//   (slopes | g1/g2)   slash sugar — expanded at parse time to two terms:
//                      (slopes | g1) + (slopes | g2:g1). Chains follow the
//                      lme4 convention with the inner factor on the LEFT:
//                          g1/g2/g3 → g1, g2:g1, g3:g2:g1
//                      The second/third/... terms use the synthetic-group
//                      representation above.
//
// is_synthetic_group disambiguates a true colon-joined synthetic group from
// a literal column whose name happens to contain a colon (which the user
// would write as ('a:b') in the formula source).
struct RandomTerm
{
	String group;              // grouping factor, e.g. "speaker"
	Array<FixedTerm> slopes;   // random slope terms (each may be main effect or interaction)
	bool intercept = true;     // whether a random intercept is included
	bool is_synthetic_group = false; // true if `group` is a colon-joined synthetic name (e.g. "school:classroom")

	String to_string() const;
	String to_string(NameQuoter quote) const;
};


// A parsed model formula.
// Example: "F1 ~ vowel * context + s(duration) + (1 + vowel | speaker) + (1 | item)"
//
// This is a symbolic description — it knows nothing about data.
// Binding to actual data (resolving column names, building design matrices)
// happens at fit() time.
struct Formula
{
	String response;                // e.g. "F1"
	Array<FixedTerm> fixed;         // fixed-effects terms
	Array<SmoothTerm> smooth;       // smooth (GAM) terms
	Array<RandomTerm> random;       // random-effects terms
	String offset;                  // column name for offset term (empty if none)
	bool intercept = true;          // whether a fixed intercept is included

	// Parse an R-style formula string.
	// Supported syntax:
	//   response ~ term + term + ...
	//   a * b  expands to  a + b + a:b
	//   a : b  is an interaction
	//   - 1  or  + 0  removes the intercept
	//   s(x)                      smooth of x (default k=10, bs="cr")
	//   s(x, k=15)                smooth of x with 15 knots
	//   te(x, z)                  tensor product smooth of x and z (k=5 per margin)
	//   te(x, z, k=c(5, 8))       ... with a basis dimension per margin
	//   ti(x, z)                  interaction of x and z only (with s(x) + s(z))
	//   (1 | group)               random intercept
	//   (1 + slope | group)       random intercept + slope
	//   (0 + slope | group)       random slope only (no intercept)
	//   (1 + a:b | group)         random interaction slope
	//   (1 + a*b | group)         expands to (1 + a + b + a:b | group)
	//   (1 | g1:g2)               nested RE over observed (g1, g2) pairs
	//   (1 | g1/g2)               sugar for (1 | g1) + (1 | g1:g2)
	//   (1 | g1/g2/g3)            sugar for (1|g1) + (1|g1:g2) + (1|g1:g2:g3)
	// Throws on parse error.
	static Formula parse(const String &text);

	// Reconstruct the formula as a string.
	String to_string() const;

	// The same formula in R syntax: identical except that non-syntactic names
	// are quoted with backticks (R) rather than single quotes (Phonometrica).
	// Offsets, interactions, "0 +", random slopes and synthetic groupings
	// ((1 | g2:g1), component order preserved) are already R syntax. Smooth
	// terms become their mgcv equivalent (see SmoothTerm::to_r_string).
	String to_r_string() const;

	// Serialise with a given name-quoting policy.
	String to_string(NameQuoter quote) const;

	// True if the formula has any random-effects terms.
	bool has_random_effects() const { return !random.empty(); }

	// True if the formula has any smooth terms.
	bool has_smooth_terms() const { return !smooth.empty(); }

	// True if the formula includes an offset term.
	bool has_offset() const { return !offset.empty(); }

	// Collect all variable names appearing in the formula (response + all terms).
	// Useful for validating against available columns.
	Array<String> all_variables() const;
};

} // namespace phonometrica::stats

#endif // PHONOMETRICA_FORMULA_HPP
