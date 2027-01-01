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
 * Created: 26/07/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Headless acceptance test for the query pipeline. It exists mainly to pin the ordering guarantees the       *
 * search loop relies on now that reading files has been separated from scanning them, since those are invisible in    *
 * the concordance a user sees: every annotation is open before any scanning starts, only the sound files behind       *
 * actual matches are read, and they are read before any measurement runs. The parallel search planned on top of this  *
 * breaks silently if any of those stops holding.                                                                      *
 *                                                                                                                     *
 * Usage: test_query <path-to-test/data>                                                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <any>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <cstdint>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/statistics/fitting.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/application/conc/formant_query.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/conc/intensity_query.hpp>
#include <phon/application/conc/pitch_query.hpp>
#include <phon/application/conc/spectral_moments_query.hpp>
#include <phon/application/conc/voice_quality_query.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/conc/query_pool.hpp>
#include <phon/application/project.hpp>
#include <phon/application/property.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-72s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) {
		++g_failures;
	}
}

// One progress event, as the GUI would see it.
struct ProgressEvent
{
	Query::Stage stage;
	int current;
	int total;
};

static const char *stage_name(Query::Stage s)
{
	switch (s)
	{
		case Query::Stage::LoadingAnnotations: return "LoadingAnnotations";
		case Query::Stage::Searching:          return "Searching";
		case Query::Stage::LoadingSounds:      return "LoadingSounds";
		case Query::Stage::Measuring:          return "Measuring";
	}
	return "?";
}

// The order in which stages were entered, with repeats collapsed.
static std::vector<Query::Stage> stage_order(const std::vector<ProgressEvent> &events)
{
	std::vector<Query::Stage> result;
	for (auto &e : events) {
		if (result.empty() || result.back() != e.stage) {
			result.push_back(e.stage);
		}
	}
	return result;
}

static std::string describe(const std::vector<Query::Stage> &stages)
{
	std::string s;
	for (auto stage : stages) {
		if (!s.empty()) s += " -> ";
		s += stage_name(stage);
	}
	return s;
}

// A minimal TextGrid with a single interval tier, one interval per label.
static void write_textgrid(const String &path, const std::vector<std::string> &labels)
{
	double duration = double(labels.size()) * 0.1;
	FILE *f = std::fopen(path.data(), "w");
	if (!f) {
		std::fprintf(stderr, "cannot write %s\n", path.data());
		std::exit(1);
	}
	std::fprintf(f, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n");
	std::fprintf(f, "xmin = 0\nxmax = %f\ntiers? <exists>\nsize = 1\nitem []:\n", duration);
	std::fprintf(f, "    item [1]:\n        class = \"IntervalTier\"\n        name = \"words\"\n");
	std::fprintf(f, "        xmin = 0\n        xmax = %f\n        intervals: size = %d\n",
	             duration, (int) labels.size());
	for (size_t i = 0; i < labels.size(); i++)
	{
		std::fprintf(f, "        intervals [%d]:\n            xmin = %f\n            xmax = %f\n"
		                "            text = \"%s\"\n",
		             (int) i + 1, double(i) * 0.1, double(i + 1) * 0.1, labels[i].c_str());
	}
	std::fclose(f);
}

// A TextGrid whose single tier is a point tier ("TextTier"). Voice quality is the one measurement
// that keeps a counter of matches landing on an *instant* rather than an interval, and that counter
// is the only shared state the measurement phase writes — so exercising it needs point targets.
static void write_point_textgrid(const String &path, const std::vector<std::string> &labels)
{
	double duration = double(labels.size() + 1) * 0.1;
	FILE *f = std::fopen(path.data(), "w");
	if (!f) {
		std::fprintf(stderr, "cannot write %s\n", path.data());
		std::exit(1);
	}
	std::fprintf(f, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n");
	std::fprintf(f, "xmin = 0\nxmax = %f\ntiers? <exists>\nsize = 1\nitem []:\n", duration);
	std::fprintf(f, "    item [1]:\n        class = \"TextTier\"\n        name = \"marks\"\n");
	std::fprintf(f, "        xmin = 0\n        xmax = %f\n        points: size = %d\n",
	             duration, (int) labels.size());
	for (size_t i = 0; i < labels.size(); i++)
	{
		std::fprintf(f, "        points [%d]:\n            number = %f\n            mark = \"%s\"\n",
		             (int) i + 1, double(i + 1) * 0.1, labels[i].c_str());
	}
	std::fclose(f);
}

// A 16-bit mono PCM WAV, written by hand so the test can synthesize a signal whose pitch is known
// analytically without depending on the sound-writing path it is not testing.
static void write_wav(const String &path, const std::vector<double> &samples, int rate)
{
	auto u32 = [](FILE *f, uint32_t v) { std::fwrite(&v, 4, 1, f); };
	auto u16 = [](FILE *f, uint16_t v) { std::fwrite(&v, 2, 1, f); };

	FILE *f = std::fopen(path.data(), "wb");
	if (!f) {
		std::fprintf(stderr, "cannot write %s\n", path.data());
		std::exit(1);
	}
	uint32_t data_bytes = (uint32_t) (samples.size() * 2);
	std::fwrite("RIFF", 1, 4, f); u32(f, 36 + data_bytes); std::fwrite("WAVE", 1, 4, f);
	std::fwrite("fmt ", 1, 4, f); u32(f, 16); u16(f, 1); u16(f, 1);
	u32(f, (uint32_t) rate); u32(f, (uint32_t) rate * 2); u16(f, 2); u16(f, 16);
	std::fwrite("data", 1, 4, f); u32(f, data_bytes);
	for (double s : samples)
	{
		double clipped = s < -1.0 ? -1.0 : (s > 1.0 ? 1.0 : s);
		u16(f, (uint16_t) (int16_t) std::lround(clipped * 30000.0));
	}
	std::fclose(f);
}

// A case-sensitive "contains" constraint is not just a variant worth covering: it is the branch of
// find_target that copies `constraint.target` itself into every match it produces, rather than
// building a fresh string out of the event's text. That copy is a refcount update on a string
// shared by every worker, so it is the case-sensitive path — not the default one — that exercises
// whether compile() froze the pattern.
static Constraint make_constraint(const char *target, bool case_sensitive = false)
{
	Constraint c;
	c.op = Constraint::Operator::Contains;
	c.relation = Constraint::Relation::None;
	c.case_sensitive = case_sensitive;
	c.layer_index = 0; // search every layer
	c.target = target;

	return c;
}

// A TextGrid laid out to probe the hierarchical relations around a single word W = [1.0, 2.0].
// Interval tiers partition time, so the candidate events that would collide are spread over two
// segment tiers; a point tier adds instants on and inside W's boundaries.
//
//   seg1:  p1 [0.8, 1.0] touches W's start   p2 [1.0, 1.3] inside, shares start
//          p3 [1.3, 1.8] strictly inside     p4 [1.8, 2.1] crosses W's end
//   seg2:  p0 [0.8, 1.2] crosses W's start   p5 [2.0, 2.2] touches W's end
//          p6 [1.2, 2.0] inside, shares end
//   pts:   t1 @ 1.0 (on W's start)   t2 @ 1.5 (inside)   t3 @ 2.0 (on W's end)   t4 @ 2.5 (outside)
static void write_relation_textgrid(const String &path)
{
	struct Interval { double start, end; const char *text; };
	auto tier = [](FILE *f, int n, const char *name, const std::vector<Interval> &intervals) {
		std::fprintf(f, "    item [%d]:\n        class = \"IntervalTier\"\n        name = \"%s\"\n", n, name);
		std::fprintf(f, "        xmin = 0\n        xmax = 3\n        intervals: size = %d\n", (int) intervals.size());
		for (size_t i = 0; i < intervals.size(); i++) {
			std::fprintf(f, "        intervals [%d]:\n            xmin = %.17g\n            xmax = %.17g\n"
			                "            text = \"%s\"\n",
			             (int) i + 1, intervals[i].start, intervals[i].end, intervals[i].text);
		}
	};

	FILE *f = std::fopen(path.data(), "w");
	if (!f) {
		std::fprintf(stderr, "cannot write %s\n", path.data());
		std::exit(1);
	}
	std::fprintf(f, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n");
	std::fprintf(f, "xmin = 0\nxmax = 3\ntiers? <exists>\nsize = 4\nitem []:\n");
	tier(f, 1, "word", {{0, 1, "x"}, {1, 2, "W"}, {2, 3, "y"}});
	tier(f, 2, "seg1", {{0, 0.8, ""}, {0.8, 1.0, "p1"}, {1.0, 1.3, "p2"}, {1.3, 1.8, "p3"}, {1.8, 2.1, "p4"}, {2.1, 3, ""}});
	tier(f, 3, "seg2", {{0, 0.8, ""}, {0.8, 1.2, "p0"}, {1.2, 2.0, "p6"}, {2.0, 2.2, "p5"}, {2.2, 3, ""}});
	std::fprintf(f, "    item [4]:\n        class = \"TextTier\"\n        name = \"pts\"\n");
	std::fprintf(f, "        xmin = 0\n        xmax = 3\n        points: size = 4\n");
	const double times[] = {1.0, 1.5, 2.0, 2.5};
	for (int i = 0; i < 4; i++) {
		std::fprintf(f, "        points [%d]:\n            number = %.17g\n            mark = \"t%d\"\n",
		             i + 1, times[i], i + 1);
	}
	std::fclose(f);
}

// Run "W <relation> <any labelled event on seg1/seg2/pts>" and return the labels of the second
// target, sorted, as a space-separated string.
static std::string related_labels(const String &path, Constraint::Relation relation)
{
	Constraint word;
	word.op = Constraint::Operator::Equals;
	word.relation = Constraint::Relation::None;
	word.layer_index = 1;
	word.target = "W";

	Constraint other;
	other.op = Constraint::Operator::Matches;
	other.relation = relation;
	other.layer_index = -1;
	other.layer_pattern = "seg.*|pts";
	other.target = "^[pt][0-9]$";

	Array<Handle<Annotation>> annotations;
	annotations.append(Handle<Annotation>::make(nullptr, path));
	auto query = Handle<Query>::make(nullptr, String());
	query->add_constraint(word, false);
	query->add_constraint(other, false);
	query->set_selection(annotations);
	auto conc = query->execute();

	std::vector<std::string> labels;
	for (intptr_t i = 0; i < conc->match_count(); i++) {
		labels.push_back(conc->get_match(i).get_value(2).data());
	}
	std::sort(labels.begin(), labels.end());
	std::string s;
	for (auto &label : labels) {
		if (!s.empty()) s += ' ';
		s += label;
	}
	return s;
}

// Run "<label> <relation> <any labelled event>" with both constraints on the same layer, and return
// the label of the second target ("" if nothing matches). Used for precedence and subsequence.
static std::string neighbour_label(const String &path, int layer_index, const char *label, Constraint::Relation relation)
{
	Constraint first;
	first.op = Constraint::Operator::Equals;
	first.relation = Constraint::Relation::None;
	first.layer_index = layer_index;
	first.target = label;

	Constraint second;
	second.op = Constraint::Operator::Matches;
	second.relation = relation;
	second.layer_index = layer_index;
	second.target = "^[pt][0-9]$";

	Array<Handle<Annotation>> annotations;
	annotations.append(Handle<Annotation>::make(nullptr, path));
	auto query = Handle<Query>::make(nullptr, String());
	query->add_constraint(first, false);
	query->add_constraint(second, false);
	query->set_selection(annotations);
	auto conc = query->execute();

	std::string s;
	for (intptr_t i = 0; i < conc->match_count(); i++) {
		if (!s.empty()) s += ' ';
		s += conc->get_match(i).get_value(2).data();
	}
	return s;
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s <path-to-test/data>\n", argv[0]);
		return 2;
	}
	String data_dir(argv[1]);
	String sound_path = filesystem::join(data_dir, "vowel_f500_1500_2500.wav");

	if (!filesystem::exists(sound_path)) {
		std::fprintf(stderr, "missing fixture: %s\n", sound_path.data());
		return 2;
	}

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	Sound::set_sound_formats();

	// Settings live in the `phon.settings` script table, which the application normally fills by
	// reading the user's profile. Seed an empty one instead: the tests below flip the
	// parallel-search switch, and going through the real profile would both depend on and clobber
	// the user's own preferences. Settings::set_value only touches this in-memory table — nothing
	// short of Settings::write() reaches the filesystem.
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	// argv[0] only matters on Windows/macOS, where it locates the bundled resources.
	Settings::initialize(&rt, String(argv[0]));
	Settings::reset_query();

	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_query");
	if (!filesystem::exists(dir)) {
		filesystem::create_directory(dir);
	}

	// Three annotations, of which the first and third contain the target. The middle one is
	// the control: nothing about it must be read beyond the annotation itself.
	String p1 = filesystem::join(dir, "one.TextGrid");
	String p2 = filesystem::join(dir, "two.TextGrid");
	String p3 = filesystem::join(dir, "three.TextGrid");
	write_textgrid(p1, {"the", "cat", "sat"});
	write_textgrid(p2, {"dog", "ran"});
	write_textgrid(p3, {"a", "cat", "naps"});

	// ── Text query ───────────────────────────────────────────────────────────────────

	{
		Array<Handle<Annotation>> annotations;
		annotations.append(Handle<Annotation>::make(nullptr, p1));
		annotations.append(Handle<Annotation>::make(nullptr, p2));
		annotations.append(Handle<Annotation>::make(nullptr, p3));

		auto query = Handle<Query>::make(nullptr, String());
		query->add_constraint(make_constraint("cat"), false);
		query->set_selection(annotations);

		std::vector<ProgressEvent> events;
		// Number of annotations still closed when each event fires, so we can tell exactly when
		// loading finished relative to the stage that assumes it did.
		std::vector<int> unloaded_at_event;

		ScopedConnection conn = query->query_progress.connect(
				[&](Query::Stage stage, int current, int total) {
					events.push_back({stage, current, total});
					int unloaded = 0;
					for (auto &a : annotations) {
						if (!a->loaded()) ++unloaded;
					}
					unloaded_at_event.push_back(unloaded);
				});

		check(!annotations[1]->loaded(), "annotation is closed before the query runs");

		auto conc = query->execute();

		auto stages = stage_order(events);
		std::printf("   stages: %s\n", describe(stages).c_str());

		check(stages.size() == 2
		      && stages[0] == Query::Stage::LoadingAnnotations
		      && stages[1] == Query::Stage::Searching,
		      "text query reports LoadingAnnotations then Searching");

		// The invariant the parallel search will depend on: nothing is left to open once
		// scanning starts, so a worker thread never has to parse a file.
		bool all_open_when_searching = true;
		for (size_t i = 0; i < events.size(); i++) {
			if (events[i].stage == Query::Stage::Searching && unloaded_at_event[i] != 0) {
				all_open_when_searching = false;
			}
		}
		check(all_open_when_searching, "every annotation is open before scanning starts");

		// Two matches, and they keep the order the annotations were given in.
		check(conc->row_count() == 2, "text query finds both occurrences of \"cat\"");
	}

	// ── Hierarchical relations: dominance, strict dominance, overlap ─────────────────

	{
		String path = filesystem::join(dir, "relations.TextGrid");
		write_relation_textgrid(path);

		auto expect = [&](Constraint::Relation rel, const char *name, const std::string &expected) {
			auto got = related_labels(path, rel);
			check(got == expected, std::string(name) + " matches {" + expected + "}");
			if (got != expected) {
				std::printf("   got: {%s}\n", got.c_str());
			}
		};
		// Containment, boundaries included: nothing that only touches W or crosses its edges.
		expect(Constraint::Relation::Dominance, "dominance", "p2 p3 p6 t1 t2 t3");
		// Containment with no shared boundary.
		expect(Constraint::Relation::StrictDominance, "strict dominance", "p3 t2");
		// A shared stretch of non-zero length: crossing an edge counts, touching it does not.
		expect(Constraint::Relation::Overlap, "overlap", "p0 p2 p3 p4 p6 t2");

		// Same-layer neighbours. Adjacent intervals share a boundary, which must neither hide the
		// neighbour nor be mistaken for it; instants have no shared boundary.
		auto expect_neighbour = [&](int layer, const char *label, Constraint::Relation rel, const char *name,
		                            const std::string &expected) {
			auto got = neighbour_label(path, layer, label, rel);
			check(got == expected, std::string(name) + " of " + label + " is {" + expected + "}");
			if (got != expected) {
				std::printf("   got: {%s}\n", got.c_str());
			}
		};
		expect_neighbour(2, "p3", Constraint::Relation::Precedence, "interval before", "p2");
		expect_neighbour(2, "p3", Constraint::Relation::Subsequence, "interval after", "p4");
		expect_neighbour(4, "t2", Constraint::Relation::Precedence, "instant before", "t1");
		expect_neighbour(4, "t2", Constraint::Relation::Subsequence, "instant after", "t3");
		expect_neighbour(4, "t1", Constraint::Relation::Precedence, "instant before", "");
		expect_neighbour(4, "t4", Constraint::Relation::Subsequence, "instant after", "");
	}

	// ── Formant query ────────────────────────────────────────────────────────────────

	{
		// Each annotation gets its own Sound object over the same file, so "how many sounds were
		// read" distinguishes loading only what the matches need from loading everything.
		Array<Handle<Annotation>> annotations;
		Array<Handle<Sound>> sounds;
		for (auto &path : {p1, p2, p3})
		{
			auto sound = Handle<Sound>::make(nullptr, sound_path);
			auto annot = Handle<Annotation>::make(nullptr, path);
			annot->set_sound(sound, false);
			sounds.append(sound);
			annotations.append(annot);
		}

		auto query = Handle<FormantQuery>::make(nullptr, String());
		query->add_constraint(make_constraint("cat"), false);
		query->set_selection(annotations);

		std::vector<ProgressEvent> events;
		std::vector<int> loaded_sounds_at_event;

		ScopedConnection conn = query->query_progress.connect(
				[&](Query::Stage stage, int current, int total) {
					events.push_back({stage, current, total});
					int loaded = 0;
					for (auto &s : sounds) {
						if (s->loaded()) ++loaded;
					}
					loaded_sounds_at_event.push_back(loaded);
				});

		auto conc = query->execute();

		auto stages = stage_order(events);
		std::printf("   stages: %s\n", describe(stages).c_str());

		check(stages.size() == 4
		      && stages[0] == Query::Stage::LoadingAnnotations
		      && stages[1] == Query::Stage::Searching
		      && stages[2] == Query::Stage::LoadingSounds
		      && stages[3] == Query::Stage::Measuring,
		      "formant query loads sounds between scanning and measuring");

		// No sound is touched by the scan: the sounds are read only once the matches are known.
		bool no_sound_during_search = true;
		int sounds_to_load = -1;
		for (size_t i = 0; i < events.size(); i++)
		{
			if (events[i].stage == Query::Stage::Searching && loaded_sounds_at_event[i] != 0) {
				no_sound_during_search = false;
			}
			if (events[i].stage == Query::Stage::LoadingSounds && sounds_to_load < 0) {
				sounds_to_load = events[i].total;
			}
		}
		check(no_sound_during_search, "no sound file is read while scanning");

		// Two of the three annotations match, so the third one's sound must stay closed.
		check(sounds_to_load == 2, "only the sounds behind matches are read (2 of 3)");
		check(!sounds[1]->loaded(), "the unmatched annotation's sound is never read");

		// Every sound the measurement needs is in memory before measurement starts.
		bool sounds_ready_when_measuring = true;
		for (size_t i = 0; i < events.size(); i++) {
			if (events[i].stage == Query::Stage::Measuring && loaded_sounds_at_event[i] != 2) {
				sounds_ready_when_measuring = false;
			}
		}
		check(sounds_ready_when_measuring, "every needed sound is in memory before measuring");

		check(conc->row_count() == 2, "formant query measures both matches");
	}

	// ── Cancellation ─────────────────────────────────────────────────────────────────

	{
		Array<Handle<Annotation>> annotations;
		annotations.append(Handle<Annotation>::make(nullptr, p1));
		annotations.append(Handle<Annotation>::make(nullptr, p2));
		annotations.append(Handle<Annotation>::make(nullptr, p3));

		auto query = Handle<Query>::make(nullptr, String());
		query->add_constraint(make_constraint("cat"), false);
		query->set_selection(annotations);

		// Cancel as soon as scanning begins: the run must stop instead of producing a concordance
		// of everything.
		ScopedConnection conn = query->query_progress.connect(
				[&](Query::Stage stage, int, int) {
					if (stage == Query::Stage::Searching) {
						query->request_cancel();
					}
				});

		auto conc = query->execute();
		check(conc->row_count() == 0, "cancelling during the scan stops the query");

		// A cancelled run must not poison the next one.
		conn.disconnect();
		auto again = query->execute();
		check(again->row_count() == 2, "a query re-runs normally after being cancelled");
	}

	// ── The query pool itself ────────────────────────────────────────────────────────

	{
		// Every index runs exactly once, whatever the scheduling.
		const intptr_t n = 500;
		std::vector<std::atomic<int>> visits(n);
		for (auto &v : visits) v.store(0);

		std::vector<intptr_t> ticks;
		QueryPool::get().apply_settings();
		QueryPool::get().run(n,
				[&](intptr_t i) { visits[(size_t) i].fetch_add(1); },
				[&](intptr_t done) { ticks.push_back(done); });

		bool once = true;
		for (auto &v : visits) {
			if (v.load() != 1) once = false;
		}
		check(once, "the pool runs every index exactly once");
		check(!ticks.empty() && ticks.back() == n, "the pool's last tick reports every item done");

		bool monotonic = true;
		for (size_t i = 1; i < ticks.size(); i++) {
			if (ticks[i] < ticks[i - 1]) monotonic = false;
		}
		check(monotonic, "the pool's progress count never goes backwards");
	}

	{
		// The reported failure is the lowest-indexed one, not whichever worker lost the race.
		std::string message;
		try
		{
			QueryPool::get().run(200,
					[](intptr_t i) {
						if (i == 7 || i == 30 || i == 150) {
							throw error("failed at %", (int) i);
						}
					},
					[](intptr_t) {});
		}
		catch (std::exception &e)
		{
			message = e.what();
		}
		check(message == "failed at 7", "the pool reports the lowest-indexed failure");
	}

	{
		// A pool with no workers still runs everything, on the calling thread.
		QueryPool serial_pool(0);
		intptr_t sum = 0;
		serial_pool.run(10, [&](intptr_t i) { sum += i; }, [](intptr_t) {});
		check(sum == 45, "a pool with no workers runs every item on the caller");
	}

	// ── Parallel scan: same answer as the serial scan ────────────────────────────────

	{
		// Enough annotations to cross the parallel threshold, with wildly uneven sizes so that
		// handing out work dynamically actually matters: a static split would leave whichever
		// worker drew the big one running alone.
		const int corpus_size = 40;
		Array<Handle<Annotation>> annotations;
		for (int i = 0; i < corpus_size; i++)
		{
			std::vector<std::string> labels;
			int intervals = (i == 17) ? 20000 : 40;
			for (int k = 0; k < intervals; k++)
			{
				// A third of the intervals match, so every annotation contributes several hits and
				// the merge order is actually observable.
				labels.push_back((k % 3 == 0) ? "cat" : (k % 3 == 1 ? "dog" : "concat"));
			}
			String path = filesystem::join(dir, String::format("corpus_%d.TextGrid", i));
			write_textgrid(path, labels);
			annotations.append(Handle<Annotation>::make(nullptr, path));
		}

		// One string per concordance row, holding every cell, so a difference in match content,
		// target order or row order all show up. Rows and columns are 0-based, as in the Qt model.
		auto dump_rows = [](const Handle<Concordance> &conc) -> std::vector<std::string>
		{
			std::vector<std::string> rows;
			for (intptr_t i = 0; i < conc->row_count(); i++)
			{
				std::string row;
				for (intptr_t j = 0; j < conc->column_count(); j++)
				{
					auto cell = conc->get_cell(i, j);
					row.append(cell.data(), (size_t) cell.size());
					row += '\x1f';
				}
				rows.push_back(std::move(row));
			}
			return rows;
		};

		auto run_query = [&](bool parallel, std::vector<intptr_t> *search_ticks,
		                     bool cancel_on_search, bool case_sensitive = false) -> std::vector<std::string>
		{
			Settings::set_value("query", "parallel", Variant::make(parallel));

			auto query = Handle<Query>::make(nullptr, String());
			query->add_constraint(make_constraint("cat", case_sensitive), false);
			query->set_selection(annotations);

			ScopedConnection conn = query->query_progress.connect(
					[&](Query::Stage stage, int current, int) {
						if (stage != Query::Stage::Searching) {
							return;
						}
						if (search_ticks) {
							search_ticks->push_back(current);
						}
						if (cancel_on_search) {
							query->request_cancel();
						}
					});

			return dump_rows(query->execute());
		};

		std::vector<intptr_t> serial_ticks, parallel_ticks;
		auto serial = run_query(false, &serial_ticks, false);
		auto parallel = run_query(true, &parallel_ticks, false);

		check(!serial.empty(), "the corpus produces a non-empty concordance");
		check(parallel == serial, "the parallel scan produces exactly the serial concordance");

		// Run it twice more: the merge must not depend on how the work was scheduled.
		auto again = run_query(true, nullptr, false);
		auto once_more = run_query(true, nullptr, false);
		check(again == serial && once_more == serial, "repeated parallel scans are identical");

		// The same comparison on the case-sensitive path, where every match holds a copy of the
		// shared pattern string. Repeated so that the refcount traffic on that one cell is heavy
		// enough for a lost update to turn into a use-after-free a sanitizer can see.
		auto cs_serial = run_query(false, nullptr, false, true);
		check(!cs_serial.empty(), "the case-sensitive constraint matches something");

		bool cs_stable = true;
		for (int attempt = 0; attempt < 6; attempt++)
		{
			if (run_query(true, nullptr, false, true) != cs_serial) cs_stable = false;
		}
		check(cs_stable, "parallel scans on the case-sensitive path match the serial one");

		// The point of keeping the submitting thread out of the work is that it can report
		// progress while the workers run. One tick would mean it never got a chance.
		check(parallel_ticks.size() > 1, "progress is reported while the parallel scan runs");
		check(!parallel_ticks.empty() && parallel_ticks.back() == corpus_size,
		      "the parallel scan reports every annotation done");

		// ── Cancelling a parallel scan ───────────────────────────────────────────────

		// How much of the scan a cancellation catches is a matter of timing — workers check the
		// flag between annotations, and by the time the first progress tick reaches the caller
		// several of them may already be done. What must hold regardless is that the rows which
		// *were* produced are the complete result with some of them missing: same rows, same
		// relative order, nothing duplicated or reordered. That is the bucket merge surviving a
		// partially finished scan, which a timing assertion would not actually test.
		auto cancelled = run_query(true, nullptr, true);

		check(cancelled.size() <= serial.size(), "a cancelled scan yields no more than the whole");

		size_t k = 0;
		for (auto &row : serial)
		{
			if (k < cancelled.size() && cancelled[k] == row) ++k;
		}
		check(k == cancelled.size(), "a cancelled parallel scan is a subsequence of the whole");
	}

	// ── Parallel measurement (IntensityQuery) ────────────────────────────────────────

	{
		// Six matches per annotation, all in the middle of the one-second fixture so the analysis
		// window never runs off either end. Several matches per annotation is the point: they all
		// measure through the *same* Sound, concurrently, which is the sharing that measurement
		// parallelism introduces and the scan never had.
		const std::vector<std::string> labels =
			{"x", "x", "cat", "cat", "cat", "cat", "cat", "cat", "x", "x"};

		Array<Handle<Annotation>> annotations;
		auto shared_sound = Handle<Sound>::make(nullptr, sound_path);
		for (int i = 0; i < 6; i++)
		{
			String path = filesystem::join(dir, String::format("meas_%d.TextGrid", i));
			write_textgrid(path, labels);
			auto annot = Handle<Annotation>::make(nullptr, path);
			// The first two annotations deliberately share one Sound object, so the run also covers
			// two *different* annotations measuring through a single Sound at the same time.
			annot->set_sound(i < 2 ? shared_sound : Handle<Sound>::make(nullptr, sound_path), false);
			annotations.append(annot);
		}

		auto run_intensity = [&](bool parallel, bool npoint) -> std::vector<std::string>
		{
			Settings::set_value("query", "parallel", Variant::make(parallel));

			auto query = Handle<IntensityQuery>::make(nullptr, String());
			query->add_constraint(make_constraint("cat"), false);
			query->set_selection(annotations);
			if (npoint)
			{
				// The n-point method measures several times per match, so each work item does more
				// and touches the Sound repeatedly.
				query->set_method(IntensityQuery::Method::NPoint);
				Array<double> points;
				points.append(20.0); points.append(50.0); points.append(80.0);
				query->set_measurement_points(std::move(points));
				query->set_output_series(true);
				query->set_output_average(true);
			}

			auto conc = query->execute();
			std::vector<std::string> rows;
			for (intptr_t i = 0; i < conc->row_count(); i++)
			{
				std::string row;
				for (intptr_t j = 0; j < conc->column_count(); j++)
				{
					auto cell = conc->get_cell(i, j);
					row.append(cell.data(), (size_t) cell.size());
					row += '\x1f';
				}
				rows.push_back(std::move(row));
			}
			return rows;
		};

		for (bool npoint : {false, true})
		{
			const char *what = npoint ? "n-point" : "midpoint";

			auto serial = run_intensity(false, npoint);
			check(serial.size() == 36, std::string("intensity ") + what + ": 36 matches measured");

			// A measured value must actually be a number: if every cell came back NaN the
			// comparison below would pass while measuring nothing.
			bool has_number = false;
			for (auto &row : serial) {
				if (row.find("nan") == std::string::npos && row.find('.') != std::string::npos) has_number = true;
			}
			check(has_number, std::string("intensity ") + what + ": produced real measurements");

			bool stable = true;
			for (int attempt = 0; attempt < 4; attempt++)
			{
				if (run_intensity(true, npoint) != serial) stable = false;
			}
			check(stable, std::string("intensity ") + what + ": parallel measurement matches serial");
		}
	}

	// ── Parallel sound loading ───────────────────────────────────────────────────────

	{
		// Twelve annotations, each with a sound file of its own (a tone of a different level), enough to cross the
		// parallel threshold. Every run gets fresh Sound objects, so that the sounds are actually read by the run being
		// tested: an earlier run would otherwise leave them loaded.
		const int nsound = 12;
		const int rate = 16000;
		const std::vector<std::string> labels = {"x", "x", "cat", "cat", "x", "x"};
		std::vector<String> textgrids, wavs;
		for (int i = 0; i < nsound; i++)
		{
			std::vector<double> samples(rate);
			double amplitude = 0.05 + 0.07 * i;
			for (int k = 0; k < rate; k++) {
				samples[k] = amplitude * std::sin(2 * M_PI * 220.0 * k / rate);
			}
			wavs.push_back(filesystem::join(dir, String::format("load_%d.wav", i)));
			write_wav(wavs.back(), samples, rate);
			textgrids.push_back(filesystem::join(dir, String::format("load_%d.TextGrid", i)));
			write_textgrid(textgrids.back(), labels);
		}

		struct Run { std::vector<std::string> rows; int sounds_to_load = -1; int progress_signals = 0; bool all_loaded; };

		auto run_loading = [&](bool parallel, const std::vector<String> &sound_files) -> Run
		{
			Settings::set_value("query", "parallel", Variant::make(parallel));

			Array<Handle<Annotation>> annotations;
			Array<Handle<Sound>> sounds;
			for (int i = 0; i < nsound; i++)
			{
				auto sound = Handle<Sound>::make(nullptr, sound_files[i]);
				auto annot = Handle<Annotation>::make(nullptr, textgrids[i]);
				annot->set_sound(sound, false);
				sounds.append(sound);
				annotations.append(annot);
			}

			Run run;
			// The GUI's progress signals for a sound being read: a worker must not emit them.
			ScopedConnection progress = Sound::update_loading.connect([&](int) { run.progress_signals++; });

			auto query = Handle<IntensityQuery>::make(nullptr, String());
			query->add_constraint(make_constraint("cat"), false);
			query->set_selection(annotations);
			ScopedConnection conn = query->query_progress.connect([&](Query::Stage stage, int, int total) {
				if (stage == Query::Stage::LoadingSounds && run.sounds_to_load < 0) run.sounds_to_load = total;
			});

			auto conc = query->execute();
			for (intptr_t i = 0; i < conc->row_count(); i++)
			{
				std::string row;
				for (intptr_t j = 0; j < conc->column_count(); j++)
				{
					auto cell = conc->get_cell(i, j);
					row.append(cell.data(), (size_t) cell.size());
					row += '\x1f';
				}
				run.rows.push_back(std::move(row));
			}
			run.all_loaded = true;
			for (auto &sound : sounds) {
				if (!sound->loaded()) run.all_loaded = false;
			}
			return run;
		};

		auto serial = run_loading(false, wavs);
		check(serial.rows.size() == size_t(2 * nsound) && serial.sounds_to_load == nsound && serial.all_loaded,
		      "sound loading: the serial run reads the 12 sounds");
		check(serial.progress_signals > 0, "sound loading: the serial run reports its progress to the GUI");

		bool stable = true, quiet = true, loaded = true;
		for (int attempt = 0; attempt < 4; attempt++)
		{
			auto parallel = run_loading(true, wavs);
			if (parallel.rows != serial.rows || parallel.sounds_to_load != nsound) stable = false;
			if (parallel.progress_signals != 0) quiet = false;
			if (!parallel.all_loaded) loaded = false;
		}
		check(stable, "sound loading: loading in parallel gives the serial measurements");
		check(loaded, "sound loading: every sound is loaded in parallel");
		check(quiet, "sound loading: workers don't emit the GUI's progress signals");

		// A file that can't be decoded: the error names it, as in the serial loop.
		String bad = filesystem::join(dir, "load_bad.wav");
		std::ofstream(bad.data()) << "not a sound file";
		auto files = wavs;
		files[7] = bad;
		std::string message;
		try { run_loading(true, files); } catch (std::exception &e) { message = e.what(); }
		check(message.find("load_bad.wav") != std::string::npos, "sound loading: a bad file is reported by name");
	}

	// ── Parallel measurement, the other four query types ─────────────────────────────

	{
		const std::vector<std::string> labels =
			{"x", "x", "cat", "cat", "cat", "cat", "cat", "cat", "x", "x"};

		// Half the annotations carry one value of the "Speaker" property and half the other, so a
		// query with per-property parameter overrides resolves a different level per annotation —
		// which is what makes the workers read metadata concurrently.
		Array<Handle<Annotation>> annotations;
		for (int i = 0; i < 6; i++)
		{
			String path = filesystem::join(dir, String::format("acou_%d.TextGrid", i));
			write_textgrid(path, labels);
			auto annot = Handle<Annotation>::make(nullptr, path);
			annot->set_sound(Handle<Sound>::make(nullptr, sound_path), false);
			annot->add_property(Property(String("Speaker"),
			                             std::any(String(i % 2 == 0 ? "spk-a" : "spk-b"))), false);
			annotations.append(annot);
		}

		auto dump = [](const Handle<Concordance> &conc) {
			std::vector<std::string> rows;
			for (intptr_t i = 0; i < conc->row_count(); i++)
			{
				std::string row;
				for (intptr_t j = 0; j < conc->column_count(); j++)
				{
					auto cell = conc->get_cell(i, j);
					row.append(cell.data(), (size_t) cell.size());
					row += '\x1f';
				}
				rows.push_back(std::move(row));
			}
			return rows;
		};

		// Build, run and dump a query of type T, with `configure` applied before execution.
		auto check_query = [&](const char *what, auto make, auto configure)
		{
			auto run = [&](bool parallel) {
				Settings::set_value("query", "parallel", Variant::make(parallel));
				auto query = make();
				query->add_constraint(make_constraint("cat"), false);
				query->set_selection(annotations);
				configure(query);
				return dump(query->execute());
			};

			auto serial = run(false);
			check(serial.size() == 36, std::string(what) + ": 36 matches measured");

			bool has_number = false;
			for (auto &row : serial) {
				if (row.find('.') != std::string::npos) has_number = true;
			}
			check(has_number, std::string(what) + ": produced real measurements");

			bool stable = true;
			for (int attempt = 0; attempt < 3; attempt++) {
				if (run(true) != serial) stable = false;
			}
			check(stable, std::string(what) + ": parallel matches serial");
		};

		auto nothing = [](auto &) {};

		// The shipped default (Praat) returns a two-element pitch contour for a 50 ms window on
		// this fixture, which is exactly the case Sound::get_pitch's interpolation used to get
		// wrong, so measuring it here is worth more than measuring an easier tracker.
		check_query("pitch (default tracker)",
		            [] { return Handle<PitchQuery>::make(nullptr, String()); }, nothing);
		check_query("pitch (Rapt)", [] { return Handle<PitchQuery>::make(nullptr, String()); },
		            [](auto &q) { q->set_algorithm(speech::PitchTracker::Rapt); });
		check_query("spectral moments",
		            [] { return Handle<SpectralMomentsQuery>::make(nullptr, String()); }, nothing);
		check_query("voice quality",
		            [] { return Handle<VoiceQualityQuery>::make(nullptr, String()); }, nothing);
		check_query("spectral shape (3 frames, flatness as a ratio)",
		            [] { return Handle<SpectralMomentsQuery>::make(nullptr, String()); },
		            [](auto &q) { q->set_frame_count(3); q->set_flatness_linear(true); });

		// Spectral shape: flatness in dB and as a ratio are the same measure on two scales, and the settings are
		// saved with the query and its concordance.
		{
			auto run_shape = [&](bool linear) {
				auto q = Handle<SpectralMomentsQuery>::make(nullptr, String());
				q->add_constraint(make_constraint("cat"), false);
				q->set_selection(annotations);
				q->set_frame_count(3);
				q->set_flatness_linear(linear);
				return q;
			};
			auto flatness_column = [](const Handle<Concordance> &c) -> intptr_t {
				for (intptr_t j = 1; j <= c->column_count(); j++) {
					if (c->get_header(j - 1) == "Flatness") return j - 1;
				}
				return -1;
			};
			auto db_query = run_shape(false);
			auto ratio_query = run_shape(true);
			auto db_conc = db_query->execute();
			auto ratio_conc = ratio_query->execute();
			intptr_t jdb = flatness_column(db_conc), jr = flatness_column(ratio_conc);
			check(jdb >= 0 && jr >= 0, "spectral shape: a Flatness column");
			check(db_conc->get_unit(jdb) == "dB" && ratio_conc->get_unit(jr).empty(),
			      "spectral shape: flatness is in dB, the ratio has no unit");
			bool consistent = jdb >= 0 && jr >= 0 && db_conc->row_count() == ratio_conc->row_count();
			int measured = 0;
			for (intptr_t i = 0; consistent && i < db_conc->row_count(); i++)
			{
				bool ok1, ok2;
				double db = db_conc->get_cell(i, jdb).to_float(&ok1);
				double ratio = ratio_conc->get_cell(i, jr).to_float(&ok2);
				if (!ok1 || !ok2) continue;
				measured++;
				if (!(db <= 0 && ratio > 0 && ratio <= 1)) consistent = false;
				// dB is printed with 2 decimals.
				if (std::abs(10 * std::log10(ratio) - db) > 0.01) consistent = false;
			}
			check(consistent && measured == 36, "spectral shape: the ratio is 10^(dB/10), between 0 and 1 (" +
			      std::to_string(measured) + " rows)");

			String shape_path = filesystem::join(dir, "shape.phon-query");
			auto saved_shape = handle_cast<SpectralMomentsQuery>(ratio_query->copy());
			saved_shape->set_selection(Array<Handle<Annotation>>());
			saved_shape->set_path(shape_path, false);
			saved_shape->save();
			auto loaded_shape = Handle<SpectralMomentsQuery>::make(nullptr, shape_path);
			check(loaded_shape->frame_count() == 3 && loaded_shape->flatness_linear() && loaded_shape->output_flatness(),
			      "spectral shape: frames and the flatness scale are saved");

			// A query saved before flatness existed has neither OutputFlatness nor Frames: it keeps its columns.
			std::string xml;
			{
				std::ifstream in(shape_path.data());
				xml.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
			}
			for (const char *tag : { "OutputFlatness", "FlatnessScale", "Frames", "KeepFramesInside" })
			{
				auto a = xml.find(std::string("<") + tag + ">");
				auto b = xml.find(std::string("</") + tag + ">");
				if (a != std::string::npos && b != std::string::npos) xml.erase(a, b + std::strlen(tag) + 3 - a);
			}
			String old_path = filesystem::join(dir, "old_moments.phon-query");
			{
				std::ofstream out(old_path.data());
				out << xml;
			}
			auto old_query = Handle<SpectralMomentsQuery>::make(nullptr, old_path);
			check(!old_query->output_flatness() && old_query->frame_count() == 1 && old_query->moment_count() == 4 &&
			      !old_query->keep_frames_inside(),
			      "spectral shape: an old query has no flatness, one frame, and measures across the interval boundaries");

			String shape_conc_path = filesystem::join(dir, "shape.phon-conc");
			ratio_conc->set_path(shape_conc_path, false);
			ratio_conc->save();
			std::string conc_xml;
			{
				std::ifstream in(shape_conc_path.data());
				conc_xml.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
			}
			check(conc_xml.find("<HasFlatness>true</HasFlatness>") != std::string::npos &&
			      conc_xml.find("<FlatnessScale>linear</FlatnessScale>") != std::string::npos,
			      "spectral shape: a saved concordance records its flatness column and scale");
		}
		// Spectral shape: frames kept inside the interval. An interval shorter than the span of the frames is not
		// measured and is counted; a point near a boundary is measured with the span moved inside the interval.
		{
			auto make_shape = [&](bool inside, double window, int frames) {
				auto q = Handle<SpectralMomentsQuery>::make(nullptr, String());
				q->add_constraint(make_constraint("cat"), false);
				q->set_selection(annotations);
				q->set_window_duration(window);
				q->set_frame_count(frames);
				q->set_keep_frames_inside(inside);
				return q;
			};
			auto interval_of = [](QueryMatch &m) {
				auto *t = m.reference_target();
				if (!t) t = m.get(1);
				return t->end_time - t->start_time;
			};
			auto all_nan = [](const QueryMatch &m) {
				for (double v : m.measurements) if (!std::isnan(v)) return false;
				return true;
			};

			// The matched intervals all last 100 ms: 3 frames spanning 120 ms do not fit, 3 frames spanning 80 ms do.
			auto probe = make_shape(true, 0.005, 1);
			auto probe_conc = probe->execute();
			bool all_100ms = probe_conc->match_count() == 36;
			for (intptr_t i = 0; i < probe_conc->match_count(); i++) {
				if (std::abs(interval_of(probe_conc->get_match(i)) - 0.1) > 1e-6) all_100ms = false;
			}
			check(all_100ms, "keep inside: 36 intervals of 100 ms");
			int frames = 3;
			auto count_missing = [&](const Handle<Concordance> &c) {
				int n = 0;
				for (intptr_t i = 0; i < c->match_count(); i++) n += all_nan(c->get_match(i));
				return n;
			};
			auto too_long = make_shape(true, 0.06, frames); // span 120 ms
			auto too_long_conc = too_long->execute();
			check(too_long->too_short_count() == 36 && count_missing(too_long_conc) == 36,
			      "keep inside: intervals shorter than the frames are counted and not measured");
			auto fitting = make_shape(true, 0.04, frames);  // span 80 ms
			auto fitting_conc = fitting->execute();
			check(fitting->too_short_count() == 0 && count_missing(fitting_conc) == 0,
			      "keep inside: intervals longer than the frames are measured");
			double window = 0.06;

			auto outside = make_shape(false, window, frames);
			auto outside_conc = outside->execute();
			check(outside->too_short_count() == 0 && count_missing(outside_conc) == 0,
			      "keep inside off: every interval is measured, frames included");

			// Points at 0 % and 1 % both lie within half a span of the start: kept inside, they are measured at the
			// same place; otherwise they are not.
			auto edge_points = [&](bool keep) {
				auto q = make_shape(keep, 0.005, 3);
				q->set_method(SpectralMomentsQuery::Method::NPoint);
				Array<double> pts;
				pts.append(0);
				pts.append(1);
				q->set_measurement_points(std::move(pts));
				auto c = q->execute();
				int same = 0, measured = 0;
				for (intptr_t i = 0; i < c->match_count(); i++)
				{
					auto &v = c->get_match(i).measurements;
					int fpp = q->moment_count();
					if (std::isnan(v[0])) continue;
					measured++;
					bool eq = true;
					for (int k = 0; k < fpp; k++) if (v[k] != v[fpp + k]) eq = false;
					same += eq;
				}
				return std::make_pair(same, measured);
			};
			auto kept = edge_points(true);
			auto free = edge_points(false);
			check(kept.second == 36 && kept.first == 36, "keep inside: points near the start are moved inside the interval");
			check(free.second == 36 && free.first < 36, "keep inside off: points near the start are measured where they are");

			String path = filesystem::join(dir, "inside.phon-query");
			auto saved = handle_cast<SpectralMomentsQuery>(outside->copy());
			saved->set_selection(Array<Handle<Annotation>>());
			saved->set_path(path, false);
			saved->save();
			auto loaded = Handle<SpectralMomentsQuery>::make(nullptr, path);
			check(!loaded->keep_frames_inside(), "keep inside: the setting is saved");
			check(Handle<SpectralMomentsQuery>::make(nullptr, String())->keep_frames_inside(), "keep inside: on by default");
		}
		check_query("voice quality + H1-H2",
		            [] { return Handle<VoiceQualityQuery>::make(nullptr, String()); },
		            [](auto &q) { q->set_output_h1h2(true); q->set_output_h1h2_corrected(true); });
		check_query("formant", [] { return Handle<FormantQuery>::make(nullptr, String()); }, nothing);

		// Per-property parameter override: every worker looks the annotation's "Speaker" value up
		// in the override table, which copies Strings out of the property. This is the path
		// freeze_match_metadata exists for.
		check_query("formant + property override",
		            [] { return Handle<FormantQuery>::make(nullptr, String()); },
		            [](auto &q) {
			            q->set_override_category(String("Speaker"));
			            FormantQuery::LevelOverride a; a.max_freq = 5000;
			            FormantQuery::LevelOverride b; b.max_freq = 5500;
			            q->set_override_level(String("spk-a"), a);
			            q->set_override_level(String("spk-b"), b);
		            });

		// The consensus path is a different shape: two passes over the matches with a corpus-level
		// EM between them, and it groups matches into (speaker x vowel) cells, so it reads metadata
		// on the workers too.
		check_query("formant + consensus",
		            [] { return Handle<FormantQuery>::make(nullptr, String()); },
		            [](auto &q) {
			            q->set_automatic(true);
			            q->set_auto_method(FormantQuery::AutoMethod::Intrinsic);
			            q->set_consensus(true);
			            q->set_speaker_property(String("Speaker"));
		            });

		// ── The one counter the measurement phase shares ─────────────────────────────

		// Matches on point targets, so VoiceQualityQuery::measure_match increments its
		// instant-target counter for each. That counter is written by every worker at once, which
		// is why it is atomic; a plain increment loses updates and the total comes out short.
		Array<Handle<Annotation>> point_annotations;
		for (int i = 0; i < 6; i++)
		{
			String path = filesystem::join(dir, String::format("points_%d.TextGrid", i));
			write_point_textgrid(path, {"cat", "cat", "cat", "cat", "cat", "cat", "cat", "cat"});
			auto annot = Handle<Annotation>::make(nullptr, path);
			annot->set_sound(Handle<Sound>::make(nullptr, sound_path), false);
			point_annotations.append(annot);
		}

		auto count_instants = [&](bool parallel) -> intptr_t {
			Settings::set_value("query", "parallel", Variant::make(parallel));
			auto query = Handle<VoiceQualityQuery>::make(nullptr, String());
			query->add_constraint(make_constraint("cat"), false);
			query->set_selection(point_annotations);
			query->execute();
			return query->instant_target_count();
		};

		intptr_t serial_instants = count_instants(false);
		check(serial_instants == 48, "voice quality: all 48 point targets counted (serial)");

		bool counter_stable = true;
		for (int attempt = 0; attempt < 5; attempt++) {
			if (count_instants(true) != serial_instants) counter_stable = false;
		}
		check(counter_stable, "voice quality: instant-target count survives parallel measurement");
	}

	// ── Numbers at full precision ────────────────────────────────────────────────────

	{
		// get_cell() rounds measurements to the display precision (whole Hz by default), but analyses read
		// get_number(), which must give the values as stored: otherwise a model or a median is computed on rounded
		// data. Long layout, so that rows are mapped to (match, point) and Step/Time columns are numbers too.
		Settings::set_value("query", "parallel", Variant::make(false));
		Array<Handle<Annotation>> annotations;
		for (auto &path : {p1, p3})
		{
			auto annot = Handle<Annotation>::make(nullptr, path);
			annot->set_sound(Handle<Sound>::make(nullptr, sound_path), false);
			annotations.append(annot);
		}
		auto query = Handle<FormantQuery>::make(nullptr, String());
		query->add_constraint(make_constraint("cat"), false);
		query->set_selection(annotations);
		query->set_method(FormantQuery::Method::NPoint);
		Array<double> points;
		for (double p : {20.0, 35.0, 50.0, 65.0, 80.0}) points.append(p);
		query->set_measurement_points(std::move(points));
		query->set_output_series(true);
		query->set_output_erb(true);
		query->set_initial_layout(Concordance::Layout::Long);
		auto conc = query->execute();
		conc->set_layout(Concordance::Layout::Long);

		check(conc->row_count() == 10, "full precision: long layout has one row per point (2 matches x 5)");

		intptr_t f1 = conc->find_column(String("F1"));
		check(f1 >= 0, "full precision: the concordance has an F1 column");
		if (f1 < 0)
		{
			for (intptr_t j = 0; j < conc->column_count(); j++)
				std::printf("   column %d: %s\n", int(j), conc->get_header(j).data());
		}

		// Every numeric cell: get_number() agrees with the text to the display precision, and the CSV export
		// writes the number in full.
		int hz_dec = 0;
		try { hz_dec = Settings::get_int("display", "hz_decimals"); } catch (...) { }
		auto check_cells = [&](const std::string &layout) {
			bool agree = true, csv_full = true, text_cells_same = true;
			int finer = 0;
			for (intptr_t j = 0; j < conc->column_count(); j++)
			{
				for (intptr_t i = 0; i < conc->row_count(); i++)
				{
					String text = conc->get_cell(i, j);
					double shown = DataTable::parse_numeric_cell(text.view());
					double exact = conc->get_number(i, j);
					if (std::isnan(shown))
					{
						// Text cells (File, Target...) and missing values: get_number() is NaN as well.
						if (!std::isnan(exact)) text_cells_same = false;
						continue;
					}
					// The coarsest display precision of any column is whole units (hz_decimals = 0).
					if (!(std::abs(exact - shown) <= 0.5 + 1e-9)) agree = false;
					if (exact != shown) finer++;
					String csv = conc->csv_cell(i, j);
					double back = DataTable::parse_numeric_cell(csv.view());
					if (!(std::abs(back - exact) <= 1e-12 * std::max(1.0, std::abs(exact)))) csv_full = false;
				}
			}
			std::string what = "full precision (" + layout + "): ";
			check(agree, what + "get_number() rounds to what get_cell() shows");
			check(text_cells_same, what + "get_number() is NaN for text cells");
			check(finer > 0, what + "get_number() keeps the decimals the display drops");
			check(csv_full, what + "CSV export writes numbers in full");
		};
		check_cells("long");
		conc->set_layout(Concordance::Layout::Wide);
		check(conc->row_count() == 2, "full precision: wide layout has one row per match");
		check_cells("wide");
		conc->set_layout(Concordance::Layout::Long);

		if (f1 >= 0)
		{
			double sum_exact = 0, sum_shown = 0;
			intptr_t n = 0;
			bool decimals = false;
			for (intptr_t i = 0; i < conc->row_count(); i++)
			{
				double exact = conc->get_number(i, f1);
				if (!std::isfinite(exact)) continue;
				sum_exact += exact;
				sum_shown += DataTable::parse_numeric_cell(conc->get_cell(i, f1).view());
				if (exact != std::round(exact)) decimals = true;
				n++;
			}
			check(n > 0 && decimals, "full precision: F1 values have decimals");
			if (hz_dec == 0)
				check(sum_exact != sum_shown, "full precision: F1 is shown rounded to whole Hz");

			// An intercept-only Gaussian model estimates the mean: it must be the mean of the stored values.
			auto model = stats::fit(*conc, stats::Formula::parse(String("F1 ~ 1")));
			double mean = n > 0 ? sum_exact / double(n) : std::nan("");
			double intercept = model.beta.empty() ? std::nan("") : model.beta[0];
			std::printf("   F1 ~ 1: intercept %.6f, mean of stored values %.6f, of displayed values %.6f\n",
			            intercept, mean, n > 0 ? sum_shown / double(n) : std::nan(""));
			check(std::abs(intercept - mean) <= 1e-9 * std::abs(mean),
			      "full precision: a model fitted on the concordance sees the stored values");

			// Merging the concordance's columns into a dataset keeps numbers numeric, at full precision, and text
			// as text.
			auto ds = Dataset::create_empty(conc->row_count());
			intptr_t target = conc->find_column(String("Target"));
			Array<std::pair<String, intptr_t>> to_add;
			to_add.append({ String("F1"), f1 });
			to_add.append({ String("Target"), target });
			auto merged = ds->merge(*conc, String("merged"), to_add, {});
			intptr_t m_f1 = merged->find_column(String("F1"));
			intptr_t m_target = merged->find_column(String("Target"));
			check(m_f1 >= 0 && merged->is_numeric(m_f1), "full precision: a merged measurement column is numeric");
			check(m_target >= 0 && !merged->is_numeric(m_target), "full precision: a merged text column stays text");
			bool same = m_f1 >= 0;
			for (intptr_t i = 0; same && i < conc->row_count(); i++)
			{
				double a = conc->get_number(i, f1), b = merged->get_number(i, m_f1);
				if (!(a == b || (std::isnan(a) && std::isnan(b)))) same = false;
			}
			check(same, "full precision: a merged measurement column keeps the stored values");
			check(m_f1 >= 0 && merged->get_unit(m_f1) == conc->get_unit(f1), "full precision: merged column keeps its unit");
		}
	}

	// ── Sound::get_pitch interpolation ───────────────────────────────────────────────

	{
		// The pitch contour is sampled at the requested time by interpolating the tracker's
		// frames. Getting that index arithmetic wrong shifts every measurement in time, which is
		// invisible on steady pitch and only shows up as an error proportional to how fast F0 is
		// moving — so it is checked here against a signal whose F0 is known at every instant: a
		// linear sweep, where the true value is a straight line between its endpoints.
		const double f_lo = 100.0, f_hi = 200.0, T = 1.0;
		const int rate = 16000;
		String sweep = filesystem::join(dir, "sweep.wav");

		// A few harmonics so every tracker locks onto the fundamental.
		{
			std::vector<double> samples((size_t)(rate * T), 0.0);
			double phase = 0;
			for (size_t i = 0; i < samples.size(); i++)
			{
				double t = double(i) / rate;
				phase += 2 * M_PI * (f_lo + (f_hi - f_lo) * t / T) / rate;
				double s = 0;
				for (int k = 1; k <= 5; k++) s += std::sin(k * phase) / k;
				samples[i] = s / 2.2;
			}
			write_wav(sweep, samples, rate);
		}

		auto snd = Handle<Sound>::make(nullptr, sweep);
		snd->open();

		// Away from the file edges the window is centred and the interpolation should land on the
		// requested time. Praat is the shipped default and the one that returns the shortest
		// contour, so it is the strictest case.
		double worst = 0;
		for (double t : {0.15, 0.30, 0.50, 0.70, 0.85})
		{
			double truth = f_lo + (f_hi - f_lo) * t / T;
			double v = snd->get_pitch(1, speech::PitchTracker::Praat, t, 75, 600, 0.45,
			                          0.35, 0.14, 0.03, 0.01, false);
			worst = std::max(worst, std::abs(v - truth));
		}
		std::printf("   worst pitch error on a known sweep: %.3f Hz\n", worst);

		// The old arithmetic was half a frame (5 ms) early, which on this sweep is a 0.5 Hz error.
		// Anything approaching that means the off-by-one is back.
		check(worst < 0.1, "pitch interpolation lands on the requested time (< 0.1 Hz)");

		// The two clipped-window cases: these used to index with size_t(-1) or one past the end.
		bool edges_ok = true;
		for (double t : {0.0, 0.002, 0.998, 1.0})
		{
			try
			{
				double v = snd->get_pitch(1, speech::PitchTracker::Praat, t, 75, 600, 0.45,
				                          0.35, 0.14, 0.03, 0.01, false);
				if (std::isnan(v) || v < 0 || v > 600) edges_ok = false;
			}
			catch (std::exception &)
			{
				// A tracker refusing a degenerate window is fine; reading out of bounds is not.
			}
		}
		check(edges_ok, "pitch at the very start and end of a file stays in range");
	}

	// ── Sound::get_pitch at the edges of voicing ─────────────────────────────────────

	{
		// A 200 Hz voice for 0.5 s, then silence. Around the offset, the frames of the contour go from voiced to
		// unvoiced (0), and interpolating between the two gave any value between 0 and 200 Hz. As in Praat, a value is
		// now either unvoiced (0) or the nearer voiced frame's: never something in between.
		const int rate = 16000;
		String offset_path = filesystem::join(dir, "offset.wav");
		{
			std::vector<double> samples(rate, 0.0);
			for (size_t i = 0; i < samples.size() / 2; i++)
			{
				double t = double(i) / rate, s = 0;
				for (int k = 1; k <= 5; k++) s += std::sin(2 * M_PI * k * 200.0 * t) / k;
				samples[i] = s / 2.2;
			}
			write_wav(offset_path, samples, rate);
		}
		auto snd = Handle<Sound>::make(nullptr, offset_path);
		snd->open();

		int voiced = 0, unvoiced = 0, in_between = 0;
		double worst = 0;
		for (int k = 0; k <= 200; k++)
		{
			double t = 0.4 + 0.001 * k;
			double v = snd->get_pitch(1, speech::PitchTracker::Praat, t, 75, 600, 0.45, 0.35, 0.14, 0.03, 0.01, false);
			if (v == 0) {
				unvoiced++;
			}
			else if (std::abs(v - 200) < 10) {
				voiced++;
			}
			else {
				in_between++;
				worst = std::max(worst, std::abs(v - 200));
			}
		}
		std::printf("   around the offset: %d voiced, %d unvoiced, %d in between (worst %.1f Hz off)\n", voiced,
		            unvoiced, in_between, worst);
		check(voiced > 0 && unvoiced > 0, "pitch around the end of voicing is voiced, then unvoiced");
		check(in_between == 0, "pitch is never interpolated towards an unvoiced frame");
	}

	// ── H1-H2 in voice quality queries ───────────────────────────────────────────────

	{
		// A steady 150 Hz voice whose harmonics have amplitudes 1/k: H1-H2 = 20 log10(2) = 6.02 dB. Targets are the
		// three "cat" intervals, from 0.3 to 0.6 s.
		Settings::set_value("query", "parallel", Variant::make(false));
		const int rate = 16000;
		String steady_path = filesystem::join(dir, "steady150.wav");
		{
			std::vector<double> samples(rate, 0.0);
			for (size_t i = 0; i < samples.size(); i++)
			{
				double t = double(i) / rate, s = 0;
				for (int k = 1; k <= 8; k++) s += std::sin(2 * M_PI * k * 150.0 * t + 0.3 * k) / k;
				samples[i] = s / 3.0;
			}
			write_wav(steady_path, samples, rate);
		}
		String grid_path = filesystem::join(dir, "steady150.TextGrid");
		write_textgrid(grid_path, {"x", "x", "x", "cat", "cat", "cat", "x", "x", "x", "x"});
		auto annot = Handle<Annotation>::make(nullptr, grid_path);
		annot->set_sound(Handle<Sound>::make(nullptr, steady_path), false);
		Array<Handle<Annotation>> annotations;
		annotations.append(annot);

		auto query = Handle<VoiceQualityQuery>::make(nullptr, String());
		check(!query->output_h1h2() && !query->output_h1h2_corrected(), "voice quality: H1-H2 is off by default");
		query->add_constraint(make_constraint("cat"), false);
		query->set_selection(annotations);
		query->set_output_h1h2(true);
		query->set_output_h1h2_corrected(true);
		auto conc = query->execute();

		intptr_t raw_col = conc->find_column(String("H1-H2(dB)"));
		intptr_t corr_col = conc->find_column(String("H1*-H2*(dB)"));
		check(raw_col >= 0 && corr_col >= 0, "voice quality: H1-H2 and H1*-H2* columns");
		check(conc->row_count() == 3, "voice quality: three targets measured");
		bool raw_ok = raw_col >= 0 && conc->row_count() == 3;
		for (intptr_t i = 0; raw_ok && i < conc->row_count(); i++)
		{
			double v = conc->get_number(i, raw_col);
			std::printf("   H1-H2 of target %d: %.3f dB (expected 6.021)\n", int(i + 1), v);
			if (!(std::abs(v - 20 * std::log10(2.0)) < 0.3)) raw_ok = false;
		}
		check(raw_ok, "voice quality: H1-H2 of a 1/k harmonic series is 6.02 dB");
		check(raw_col >= 0 && conc->get_unit(raw_col) == String("dB"), "voice quality: H1-H2 is in dB");

		// H1-H2 alone, measured in parallel over many matches. The workers must not read the settings (they share the
		// script tables of the settings, whose reference counts are not atomic): this used to corrupt memory and hang or
		// crash. Parallel and serial runs must agree.
		{
			Array<Handle<Annotation>> many;
			std::vector<std::string> labels(10, "cat");
			for (int i = 0; i < 24; i++)
			{
				String path = filesystem::join(dir, String::format("steady150_%d.TextGrid", i));
				write_textgrid(path, labels);
				auto a = Handle<Annotation>::make(nullptr, path);
				a->set_sound(Handle<Sound>::make(nullptr, steady_path), false);
				many.append(a);
			}
			auto run = [&](bool parallel) {
				Settings::set_value("query", "parallel", Variant::make(parallel));
				auto q = Handle<VoiceQualityQuery>::make(nullptr, String());
				q->add_constraint(make_constraint("cat"), false);
				q->set_selection(many);
				for (auto set : { &VoiceQualityQuery::set_output_num_pulses, &VoiceQualityQuery::set_output_voicing,
				                  &VoiceQualityQuery::set_output_mean_f0, &VoiceQualityQuery::set_output_jitter_local,
				                  &VoiceQualityQuery::set_output_shimmer_local, &VoiceQualityQuery::set_output_hnr }) {
					(q.get()->*set)(false);
				}
				q->set_output_h1h2(true);
				q->set_output_h1h2_corrected(true);
				auto c = q->execute();
				std::vector<double> values;
				for (intptr_t i = 0; i < c->row_count(); i++)
					for (intptr_t j : { c->find_column(String("H1-H2(dB)")), c->find_column(String("H1*-H2*(dB)")) })
						values.push_back(j >= 0 ? c->get_number(i, j) : -1);
				return values;
			};
			auto serial = run(false);
			check(serial.size() == 480, "voice quality: H1-H2 only, 240 matches measured");
			bool same = true;
			for (int attempt = 0; attempt < 3; attempt++) {
				auto parallel = run(true);
				if (parallel.size() != serial.size()) { same = false; continue; }
				for (size_t k = 0; k < serial.size(); k++) {
					double a = serial[k], b = parallel[k];
					if (!(a == b || (std::isnan(a) && std::isnan(b)))) same = false;
				}
			}
			check(same, "voice quality: H1-H2 only, parallel matches serial");
			Settings::set_value("query", "parallel", Variant::make(false));
		}

		// The query keeps its choices and formant parameters when saved and loaded, and so does its concordance.
		query->set_max_formant(5000);
		query->set_lpc_order(12);
		query->set_formant_window(0.03);
		String query_path = filesystem::join(dir, "h1h2.phon-query");
		auto saved = handle_cast<VoiceQualityQuery>(query->copy());
		saved->set_selection(Array<Handle<Annotation>>()); // the annotation is not in a project, so it cannot be saved
		saved->set_path(query_path, false);
		saved->save();
		auto loaded = Handle<VoiceQualityQuery>::make(nullptr, query_path);
		check(loaded->output_h1h2() && loaded->output_h1h2_corrected(), "voice quality: H1-H2 choices are saved");
		check(loaded->max_formant() == 5000 && loaded->lpc_order() == 12 && std::abs(loaded->formant_window() - 0.03) < 1e-9,
		      "voice quality: formant parameters are saved");

		String conc_path = filesystem::join(dir, "h1h2.phon-conc");
		conc->set_path(conc_path, false);
		conc->save();
		// (Reading it back needs its annotation in a project, so the file itself is checked.)
		std::string xml;
		{
			std::ifstream in(conc_path.data());
			xml.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
		}
		check(xml.find("<HasH1H2>true</HasH1H2>") != std::string::npos &&
		      xml.find("<HasH1H2Corrected>true</HasH1H2Corrected>") != std::string::npos,
		      "voice quality: a saved concordance records its H1-H2 columns");
	}

	std::printf("\n%s\n", g_failures == 0 ? "ALL OK" : "FAILURES");

	return g_failures == 0 ? 0 : 1;
}
