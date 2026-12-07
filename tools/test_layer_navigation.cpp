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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of keyboard navigation between the events of a layer (LayerWidget, phon/gui/layer_widget.cpp). The    *
 * left and right arrow keys must visit every event of the layer once, in order, whatever the zoom level: adjacent     *
 * intervals share a boundary and the window's edges may fall exactly on one, which is where events used to be skipped *
 * or to be out of reach. The selection must also stay on the same event when the view is scrolled, and the Delete key *
 * must clear the label of the selected event and no other. Runs offscreen on a throwaway TextGrid.                    *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_layer_navigation [annotation]                                                 *
 * With an annotation file, its layers are walked as well (the file is only read).                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QKeyEvent>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/layer_widget.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static void press(QWidget &w, int key)
{
	QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
	QApplication::sendEvent(&w, &event);
}

// A layer widget on its own time model, which records the event that the widget reports as selected.
struct Fixture
{
	Fixture(const Handle<Annotation> &annot, intptr_t layer_index, double duration) :
		annot(annot), layer_index(layer_index), model(duration), widget(&model, annot, layer_index)
	{
		widget.resize(1000, 60);
		QObject::connect(&widget, &LayerWidget::eventSelected, [this](double start, double end) {
			selected = index_of(start, end);
		});
		QObject::connect(&widget, &LayerWidget::eventTextEdited,
		                 [this](intptr_t, intptr_t event, String, String) { edited = event; });
	}

	const Array<Event> &events() const { return annot->layers()[layer_index].events; }

	intptr_t index_of(double start, double end) const
	{
		auto &evs = events();
		for (intptr_t i = 0; i < evs.size(); i++) {
			if (evs[i].start == start && evs[i].end == end) return i;
		}
		return -1;
	}

	// Is the selected event (at least partly) in the window?
	bool selection_in_view() const
	{
		if (selected < 0) return false;
		auto &ev = events()[selected];
		if (ev.is_instant()) return ev.start >= model.windowStart() && ev.start < model.windowEnd();
		return ev.start < model.windowEnd() && ev.end > model.windowStart();
	}

	void select(intptr_t index)
	{
		auto &ev = events()[index];
		selected = -1;
		widget.setEventFocus(ev.center());
	}

	Handle<Annotation> annot;
	intptr_t layer_index;
	TimeModel model;
	LayerWidget widget;
	intptr_t selected = -1;
	intptr_t edited = -1;
};

// Walk the whole layer to the right and back with a window of the given duration. Returns a description of the first
// problem, or an empty string.
static std::string walk(const Handle<Annotation> &annot, intptr_t layer_index, double duration, double window)
{
	Fixture f(annot, layer_index, duration);
	const intptr_t count = f.events().size();
	if (count == 0) return std::string();

	auto problem = [&](const char *what, intptr_t expected) {
		char buffer[200];
		std::snprintf(buffer, sizeof buffer, "%s: expected event %d, got %d (window %.3f-%.3f)", what,
		              int(expected + 1), int(f.selected + 1), f.model.windowStart(), f.model.windowEnd());
		return std::string(buffer);
	};
	auto window_changed = [&] { return std::abs(f.model.windowDuration() - window) > 1e-6; };

	f.model.setViewport(0, window);
	f.select(0);
	if (f.selected != 0) return problem("selecting the first event", 0);

	for (intptr_t i = 1; i < count; i++)
	{
		press(f.widget, Qt::Key_Right);
		if (f.selected != i) return problem("right arrow", i);
		if (!f.selection_in_view()) return problem("right arrow leaves the selection out of view", i);
		if (window_changed()) return problem("right arrow changes the zoom level", i);
	}
	// Nothing lies beyond the last event.
	press(f.widget, Qt::Key_Right);
	if (f.selected != count - 1) return problem("right arrow on the last event", count - 1);

	for (intptr_t i = count - 2; i >= 0; i--)
	{
		press(f.widget, Qt::Key_Left);
		if (f.selected != i) return problem("left arrow", i);
		if (!f.selection_in_view()) return problem("left arrow leaves the selection out of view", i);
		if (window_changed()) return problem("left arrow changes the zoom level", i);
	}
	press(f.widget, Qt::Key_Left);
	if (f.selected != 0) return problem("left arrow on the first event", 0);

	return std::string();
}

static void write_textgrid(const String &path)
{
	// Several boundaries fall on multiples of 10 s, so that the edges of a 10 s window land exactly on them, and the
	// layer ends with a long empty interval, as transcriptions that stop before the end of the recording do.
	struct Interval { double start, end; const char *text; };
	const std::vector<Interval> intervals = {
		{0, 1.5, "a"}, {1.5, 4, "b"}, {4, 4.3, "c"}, {4.3, 9, ""}, {9, 10, "e"}, {10, 12, "f"}, {12, 20, "g"},
		{20, 20.5, "h"}, {20.5, 31, ""}, {31, 40, "j"}, {40, 100, ""}
	};
	const std::vector<double> points = {0.25, 2, 10, 15, 20, 55, 99.5};

	FILE *f = std::fopen(path.data(), "w");
	if (!f) {
		std::fprintf(stderr, "cannot write %s\n", path.data());
		std::exit(1);
	}
	std::fprintf(f, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n");
	std::fprintf(f, "xmin = 0\nxmax = 100\ntiers? <exists>\nsize = 2\nitem []:\n");
	std::fprintf(f, "    item [1]:\n        class = \"IntervalTier\"\n        name = \"words\"\n");
	std::fprintf(f, "        xmin = 0\n        xmax = 100\n        intervals: size = %d\n", (int) intervals.size());
	for (size_t i = 0; i < intervals.size(); i++) {
		std::fprintf(f, "        intervals [%d]:\n            xmin = %.17g\n            xmax = %.17g\n"
		                "            text = \"%s\"\n",
		             (int) i + 1, intervals[i].start, intervals[i].end, intervals[i].text);
	}
	std::fprintf(f, "    item [2]:\n        class = \"TextTier\"\n        name = \"tones\"\n");
	std::fprintf(f, "        xmin = 0\n        xmax = 100\n        points: size = %d\n", (int) points.size());
	for (size_t i = 0; i < points.size(); i++) {
		std::fprintf(f, "        points [%d]:\n            number = %.17g\n            mark = \"t%d\"\n",
		             (int) i + 1, points[i], (int) i + 1);
	}
	std::fclose(f);
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	// QApplication adopts the user's locale; numbers in annotation files are written with a decimal point (the
	// application does the same in phonometrica.cpp).
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_layer_navigation");
	if (!filesystem::exists(dir)) {
		filesystem::create_directory(dir);
	}
	String path = filesystem::join(dir, "navigation.TextGrid");
	write_textgrid(path);

	auto annot = Handle<Annotation>::make(nullptr, path);
	annot->open();
	const double duration = 100;

	// ── Arrow keys visit every event ─────────────────────────────────────────────────────────────────────────────────

	for (double window : {0.5, 3.0, 10.0, 25.0, 100.0})
	{
		for (intptr_t layer = 0; layer < 2; layer++)
		{
			auto error = walk(annot, layer, duration, window);
			char what[120];
			std::snprintf(what, sizeof what, "%s layer, %g s window: arrows visit every event in order",
			              layer == 0 ? "interval" : "instant", window);
			check(error.empty(), what);
			if (!error.empty()) std::printf("   %s\n", error.c_str());
		}
	}

	// ── The selection follows its event when the view moves ──────────────────────────────────────────────────────────

	{
		Fixture f(annot, 0, duration);
		f.model.setViewport(0, 10);
		f.select(2);
		check(f.selected == 2, "the third interval is selected");

		// Scrolling changes which events are on screen, not which one is selected.
		f.model.setViewport(3, 13);
		press(f.widget, Qt::Key_Right);
		check(f.selected == 3, "right arrow after scrolling moves on from the selected event");

		// The selected event may even be out of view: the arrows still start from it, and bring the view back.
		f.model.setViewport(50, 60);
		press(f.widget, Qt::Key_Right);
		check(f.selected == 4 && f.selection_in_view(), "right arrow with the selection out of view scrolls back to it");
		f.model.setViewport(50, 60);
		press(f.widget, Qt::Key_Left);
		check(f.selected == 3 && f.selection_in_view(), "left arrow with the selection out of view scrolls back to it");
	}

	// ── A window that starts exactly on a boundary ───────────────────────────────────────────────────────────────────

	{
		// The interval that ends at 10 s only touches this window: the left arrow must go to it at once, and show it.
		Fixture f(annot, 0, duration);
		f.model.setViewport(10, 20);
		f.select(5);
		check(f.selected == 5, "the first interval of the window is selected");
		press(f.widget, Qt::Key_Left);
		check(f.selected == 4 && f.selection_in_view(), "left arrow from a window starting on a boundary shows the previous event");
	}

	// ── Delete clears the label of the selected event ────────────────────────────────────────────────────────────────

	{
		Fixture f(annot, 0, duration);
		// The window does not start at the beginning of the layer, so positions on screen and in the layer differ.
		f.model.setViewport(3, 13);
		f.select(2);
		press(f.widget, Qt::Key_Delete);
		auto &events = f.events();
		check(events[2].text.empty(), "Delete clears the label of the selected event");
		check(events[0].text == "a" && events[1].text == "b" && events[4].text == "e", "Delete leaves the other labels alone");
		check(f.edited == 2, "Delete reports the change for undo");
	}

	// ── A real file, if one is given ─────────────────────────────────────────────────────────────────────────────────

	if (argc > 1)
	{
		auto real = Handle<Annotation>::make(nullptr, String(argv[1]));
		real->open();
		double real_duration = 0;
		for (auto &layer : real->layers()) {
			if (!layer.events.empty()) real_duration = (std::max)(real_duration, layer.events.last().end);
		}
		for (intptr_t layer = 0; layer < real->layers().size(); layer++)
		{
			for (double window : {5.0, 10.0, 30.0})
			{
				auto error = walk(real, layer, real_duration, window);
				char what[120];
				std::snprintf(what, sizeof what, "file layer %d (%d events), %g s window: arrows visit every event",
				              int(layer + 1), int(real->layers()[layer].events.size()), window);
				check(error.empty(), what);
				if (!error.empty()) std::printf("   %s\n", error.c_str());
			}
		}
	}

	if (g_failures > 0) {
		std::printf("\n%d FAILURE(S)\n", g_failures);
		return 1;
	}
	std::printf("\nAll tests passed\n");
	return 0;
}
