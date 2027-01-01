// Phonometrica — a search constraint, used to extract a concordance.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_CONSTRAINT_HPP
#define PHONOMETRICA_CONSTRAINT_HPP

#include <memory>
#include <phon/string.hpp>
#include <phon/utils/xml.hpp>
#include <phon/regex.hpp>

namespace phonometrica {


struct Constraint final
{
	enum class Operator : uint8_t
	{
		Equals,     // exact string
		Contains,   // substring
		Matches,    // regular expression
		None        // invalid operator
	};

	enum class Relation : uint8_t
	{
		Dominance = 0,
		StrictDominance,
		Alignment,
		LeftAlignment,
		RightAlignment,
		Overlap,        // must stay before Precedence: see is_hierarchical()
		Precedence,
		Subsequence,
		None
	};

	Constraint() = default;
	Constraint(const Constraint &other);
	Constraint(Constraint &&other);

	Constraint &operator=(Constraint other) noexcept;

	void swap(Constraint &other) noexcept;

	void to_xml(xml_node root);

	static Relation name_to_relation(std::string_view name);

	static const char *relation_to_name(Relation rel);

	static Operator name_to_operator(std::string_view name);

	static const char *operator_to_name(Operator op);

	bool use_index() const { return layer_index >= 0; }

	void compile();

	static bool is_hierarchical(Relation rel);

	// Search Operator
	Operator op = Operator::None;

	// Relation with the previous constraint, if any.
	Relation relation = Relation::None;

	// Whether the match is case-sensitive.
	bool case_sensitive = false;

	// Layer index: if this is 0, we search everywhere; if it's a valid index, we use it, otherwise we use the layer's name.
	int layer_index = -1;

	// Pattern to match a layer's name against. The name must match the pattern exactly.
	String layer_pattern;

	// Target text or pattern.
	String target;

	// Cached regexes
	std::unique_ptr<Regex> regex, layer_regex;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONSTRAINT_HPP
