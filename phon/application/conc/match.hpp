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
 * Created: 01/02/2021                                                                                                 *
 *                                                                                                                     *
 * Purpose: a QueryMatch represents a line of concordance. Each match has one or more targets: For simple queries with *
 * a single constraint, there is a single target; for complex queries with two or more constraints, the match contains *
 * a linked list of targets.                                                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_MATCH_HPP
#define PHONOMETRICA_MATCH_HPP

#include <vector>
#include <phon/application/annotation.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/utils/xml.hpp>

namespace phonometrica {

class QueryMatch final
{
public:

	struct Target
	{
		Target(double start_time, double end_time, String value, intptr_t layer, intptr_t offset, bool is_ref);

		double start_time;

		double end_time;

		// Matched text.
		String value;

		// Index of the layer in which the match was found.
		int layer;

		// Offset where the match occurred in the event.
		int offset;

		// Does this target come from a reference constraint?
		bool is_reference;

		// Next target in a complex query (null in a simple query).
		std::unique_ptr<Target> next;

		bool operator==(const Target &other) const;
		bool operator!=(const Target &other) const;
		bool operator<(const Target &other) const;
	};

	QueryMatch() = default;

	QueryMatch(const QueryMatch &other);

	QueryMatch(const Handle<Annotation> &annot, std::unique_ptr<Target> t);

	double get_start_time(intptr_t i) const;

	double get_end_time(intptr_t i) const;

	intptr_t get_layer(intptr_t i) const;

	intptr_t get_offset(intptr_t i) const;

	String get_value(intptr_t i) const;

	const Handle<Annotation> &annotation() const;

	Target & last_target();

	Target *reference_target() const;

	/// 1-based position of the reference target in the target chain (as used by get_value() etc.), or 0 if there is none.
	intptr_t reference_index() const;

	/// Serialize this match as a <Match> node under `root`. If any target's
	/// stored start_time no longer maps to an event on its layer (e.g. because
	/// the annotation was edited since the query was run), that target is
	/// written with the placeholder event index 1 rather than silently saving
	/// an invalid index 0. Returns the number of stale targets, so callers can
	/// surface a single aggregate warning after iterating over many matches.
	int to_xml(xml_node root) const;

	bool valid();

	void append(std::unique_ptr<Target> next);

	bool operator==(const QueryMatch &other) const;
	bool operator!=(const QueryMatch &other) const;
	bool operator<(const QueryMatch &other) const;

	bool update(intptr_t target, bool &modified);

	Handle<Bookmark> to_bookmark(intptr_t target, const String &title, const String &notes, std::pair<String, String> context) const;

	Target *get(intptr_t i) const;

	// Optional acoustic measurement data (empty for text-only queries).
	// Filled by FormantQuery::measure_match() and read by Concordance::get_cell().
	std::vector<double> measurements;

	// Measurement points kept in the concordance: 0-based, ascending. Empty if all of them are, which is the case
	// unless the concordance is a selection of rows in long layout (see Concordance::subset()). The fields of the other
	// points are NaN in `measurements`, whose layout does not change.
	std::vector<int> points;

protected:

	// Annotation in which the match was found.
	Handle<Annotation> m_annot;

	// First (and possibly unique) target.
	std::unique_ptr<Target> m_target;
};

using AutoMatch = std::unique_ptr<QueryMatch>;


struct MatchLess
{
	bool operator()(const AutoMatch &lhs, const AutoMatch &rhs) const
	{
		return *lhs < *rhs;
	}
};

} // namespace phonometrica

#endif // PHONOMETRICA_MATCH_HPP
