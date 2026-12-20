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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: events of annotations and matches of concordances as script objects (classes Event and QueryMatch), the    *
 * functions that go from one event to another, get_match(), and add_columns(), which adds columns to a concordance    *
 * from a script function that is called for each match. Also runs the script attached to a query.                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_EVENTS_HPP
#define PHONOMETRICA_SCRIPT_EVENTS_HPP

#include <functional>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>

namespace phonometrica {

// An event of an annotation, as a script sees it: the script class "Event". It holds the times and the text that the
// event had when the script got it. Two of them are equal if they stand for the same event.
struct ScriptEvent
{
	ScriptEvent(Handle<Annotation> annot, intptr_t layer, intptr_t index, const Event &event) :
		annotation(std::move(annot)), layer(layer), index(index), start(event.start), end(event.end), text(event.text) {}

	Handle<Annotation> annotation;
	intptr_t layer;  // 0-based
	intptr_t index;  // 0-based; -1 for the target of a match whose event is no longer in the annotation
	double start;
	double end;
	String text;
};

// A match of a concordance, as a script sees it: the script class "QueryMatch".
struct ScriptMatch
{
	Handle<Annotation> annotation;
	std::vector<Handle<ScriptEvent>> targets;
	std::vector<String> texts;  // the text that matched in each target
	intptr_t reference = 0;     // 0-based position of the reference target
};

class Concordance;
class Query;

// The current position (0-based) of an event in its layer. The annotation may have been edited since the script got
// the event: it is then found again by its start time, and it is an error (that names `fn`) if it is no longer there.
intptr_t locate_event(ScriptEvent &e, const char *fn);

// Runs a script on a concordance, which the script gets in the variable `concordance`. If the script fails or is
// stopped, the columns that it added are removed and the error is rethrown: the concordance keeps the columns that it
// had. Runs on the calling thread, which must be the runtime's.
void run_concordance_script(Runtime &rt, const String &path, const Handle<Concordance> &conc);

// The same with the script attached to a query (Query::script_path()), on the concordance that the query produced.
// Does nothing if the query has no script.
void run_query_script(Runtime &rt, const Query &query, const Handle<Concordance> &conc);

// While it lives, add_columns() reports its progress to `report` (rows done, rows in all) instead of printing it, so
// that the interface can show it in a dialog.
class ColumnProgressScope final
{
public:
	explicit ColumnProgressScope(std::function<void(intptr_t, intptr_t)> report);
	~ColumnProgressScope();
	ColumnProgressScope(const ColumnProgressScope &) = delete;
	ColumnProgressScope &operator=(const ColumnProgressScope &) = delete;

private:
	std::function<void(intptr_t, intptr_t)> m_previous;
};

// The classes must be registered before any function that uses them.
void register_script_event_classes(Runtime &rt);

void initialize_script_events(Runtime &rt);

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_EVENTS_HPP
