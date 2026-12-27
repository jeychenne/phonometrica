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
 * Purpose: test of annotation views. Runs offscreen on a throwaway TextGrid.                                           *
 *                                                                                                                     *
 * Keyboard navigation between the events of a layer (LayerWidget, phon/gui/layer_widget.cpp): the left and right      *
 * arrow keys must visit every event of the layer once, in order, whatever the zoom level. Adjacent intervals share a  *
 * boundary and the window's edges may fall exactly on one, which is where events used to be skipped or to be out of   *
 * reach. The selection must also stay on the same event when the view is scrolled, and the Delete key must clear the  *
 * label of the selected event and no other.                                                                           *
 *                                                                                                                     *
 * Undo (AnnotationView, phon/gui/annotation_commands.cpp): undoing the removal of a layer must bring the layer back   *
 * with its events, and clearing a layer must be undoable.                                                             *
 *                                                                                                                     *
 * Layer menu (YAxisWidget, AnnotationView::showLayerMenu): the button next to a layer's name and a right click on its *
 * row open a menu that renames, duplicates, clears, moves, hides or removes that layer, whichever layer has the       *
 * focus, and that shows that layer alone or all the layers again.                                                     *
 *                                                                                                                     *
 * Time axis (TimeAxisWidget): when a sound can be played, the selection band of the time axis is a play button: the   *
 * pointer over it is noticed, and a click there asks to play the selection instead of clearing it. Anywhere else, or  *
 * without a sound, a click clears the selection.                                                                      *
 *                                                                                                                     *
 * Selection edges (SignalPainter::drawTimeOverlays): at a fractional scale such as 1.7, the two edges of a selection  *
 * must have the same width wherever they fall, rather than one or two device pixels depending on their position.     *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_annotation_view [annotation]                                                  *
 * With an annotation file, its layers are walked with the arrow keys as well (the file is only read).                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QContextMenuEvent>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <QMenu>
#include <QTimer>
#include <QTreeView>
#include <phon/gui/file_manager.hpp>
#include <phon/gui/annotation_commands.hpp>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/layer_widget.hpp>
#include <phon/gui/merge_layers_dialog.hpp>
#include <phon/gui/plugin_commands.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/gui/extract_layers_dialog.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <phon/gui/time_axis_widget.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/gui/y_axis_widget.hpp>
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

static bool same_layer(const Layer &a, const Layer &b)
{
	if (a.label != b.label || a.has_instants != b.has_instants || a.events.size() != b.events.size()) return false;
	for (intptr_t i = 0; i < a.events.size(); i++) {
		auto &x = a.events[i];
		auto &y = b.events[i];
		if (x.start != y.start || x.end != y.end || x.text != y.text) return false;
	}
	return true;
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
	// application does the same in phon/phonometrica.cpp).
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	// The views read their preferences from the `phon.settings` script table, which the application fills from the
	// user's profile. Seed an empty one instead, so that the test neither depends on that profile nor touches it.
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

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

	// ── Undo of layer removal and clearing ───────────────────────────────────────────────────────────────────────────

	{
		String undo_path = filesystem::join(dir, "undo.TextGrid");
		write_textgrid(undo_path);
		auto doc = Handle<Annotation>::make(nullptr, undo_path);
		AnnotationView view(doc);
		view.resize(1000, 600);

		const Layer words = doc->layers()[0];
		const Layer tones = doc->layers()[1];
		check(words.events.size() == 11 && tones.events.size() == 7, "the annotation view opens both layers");

		for (intptr_t index = 0; index < 2; index++)
		{
			const char *which = (index == 0) ? "first" : "last";
			const Layer &other = (index == 0) ? tones : words;
			view.submit(std::make_unique<RemoveLayerCommand>(&view, index));
			check(doc->layer_count() == 1 && same_layer(doc->layers()[0], other),
			      std::string("removing the ") + which + " layer leaves the other one");
			view.undo();
			check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones),
			      std::string("undoing the removal of the ") + which + " layer restores it with its events");
			check(view.findChildren<LayerWidget *>().size() == 2, "both layers are displayed again");
			view.redo();
			check(doc->layer_count() == 1 && same_layer(doc->layers()[0], other), "redo removes the layer again");
			view.undo();
			check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones),
			      "a second undo restores it again");
		}

		// "Clear selected layer" acts on the focused layer.
		for (auto *w : view.findChildren<LayerWidget *>()) {
			if (w->layerIndex() == 0) w->setEventFocus(0.75);
		}
		check(QMetaObject::invokeMethod(&view, "onClearLayer", Qt::DirectConnection), "the clear layer action runs");
		bool cleared = true;
		for (auto &ev : doc->layers()[0].events) {
			if (!ev.text.empty()) cleared = false;
		}
		check(cleared && doc->layers()[0].events.size() == 11, "clearing a layer empties its labels and keeps its events");
		check(same_layer(doc->layers()[1], tones), "clearing a layer leaves the other layers alone");
		view.undo();
		check(same_layer(doc->layers()[0], words), "undoing the clearing of a layer restores its labels");
	}

	// ── The menu next to a layer's name ──────────────────────────────────────────────────────────────────────────────

	{
		String menu_path = filesystem::join(dir, "menu.TextGrid");
		write_textgrid(menu_path);
		auto doc = Handle<Annotation>::make(nullptr, menu_path);
		AnnotationView view(doc);
		view.resize(1000, 600);
		view.show();
		QApplication::processEvents();

		const Layer words = doc->layers()[0];
		const Layer tones = doc->layers()[1];
		auto *gutter = view.findChild<YAxisWidget *>();
		auto layer_widget = [&view](intptr_t index) -> LayerWidget * {
			for (auto *w : view.findChildren<LayerWidget *>()) {
				if (w->layerIndex() == index) return w;
			}
			return nullptr;
		};

		// The menu and the dialog it may open are modal: pick the command from a timer once the menu is up. A
		// second timer closes whatever is still open, so that a failure cannot hang the test.
		auto choose = [&view](const QString &text) {
			QTimer::singleShot(0, &view, [&view, text] {
				auto *menu = view.findChild<QMenu *>(QStringLiteral("layerMenu"));
				if (!menu) return;
				for (auto *action : menu->actions()) {
					if (action->text() == text) action->trigger();
				}
				menu->close();
			});
			QTimer::singleShot(5000, &view, [] {
				while (auto *w = QApplication::activeModalWidget()) w->close();
				while (auto *w = QApplication::activePopupWidget()) w->close();
			});
		};
		auto click_button = [&](intptr_t index) {
			QPoint pos = gutter->layerMenuButtonRect(layer_widget(index)).center();
			QMouseEvent press(QEvent::MouseButtonPress, pos, gutter->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton,
			                  Qt::NoModifier);
			QApplication::sendEvent(gutter, &press);
			QApplication::processEvents();
		};

		QRect first = gutter ? gutter->layerMenuButtonRect(layer_widget(0)) : QRect();
		QRect second = gutter ? gutter->layerMenuButtonRect(layer_widget(1)) : QRect();
		check(gutter && first.isValid() && second.isValid() && gutter->rect().contains(first)
		      && gutter->rect().contains(second) && second.top() > first.bottom(),
		      "each layer has its menu button in the gutter");
		if (!gutter || !first.isValid() || !second.isValid()) {
			std::printf("\n%d FAILURE(S)\n", g_failures);
			return 1;
		}

		// The commands of plugins are at the end of the menu, and find its layer through the focus.
		{
			QAction command(QStringLiteral("Plugin command"));
			Plugin::Action entry;
			entry.places = { "annotation.layer" };
			PluginCommands::instance().add(&command, entry);
			int layer = -1;
			QObject::connect(&command, &QAction::triggered, [&] { layer = view.focusedLayerIndex(); });
			layer_widget(1)->setEventFocus(2.0);
			choose(QStringLiteral("Plugin command"));
			click_button(0);
			check(layer == 0, "a command of a plugin in the menu of a layer gets this layer");
			PluginCommands::instance().remove(&command);
			layer_widget(0)->setFocused(false);
			layer_widget(1)->setEventFocus(2.0);
			layer = -1;
			choose(QStringLiteral("Plugin command"));
			click_button(0);
			check(layer == -1 && view.focusedLayerIndex() == 1, "without such a command, the menu leaves the focus alone");
		}

		// Hide: the second layer has the focus, the menu of the first one still acts on the first one.
		layer_widget(1)->setEventFocus(2.0);
		choose(QStringLiteral("Hide"));
		click_button(0);
		check(!view.isLayerVisible(0) && view.isLayerVisible(1), "Hide hides the layer whose menu was opened");
		check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words), "a hidden layer stays in the annotation");
		check(!gutter->layerMenuButtonRect(layer_widget(0)).isValid(), "a hidden layer has no menu button");
		view.setLayerVisible(0, true);
		QApplication::processEvents();
		check(gutter->layerMenuButtonRect(layer_widget(0)).isValid(), "a layer shown again gets its button back");

		// Hiding the layer that has the focus takes the focus away from it.
		choose(QStringLiteral("Hide"));
		click_button(1);
		check(!view.isLayerVisible(1) && !layer_widget(1)->isFocused(), "hiding the focused layer unfocuses it");
		view.setLayerVisible(1, true);
		QApplication::processEvents();

		// Rename: the command asks for the new name.
		QTimer::singleShot(200, &view, [&view] {
			if (auto *dialog = view.findChild<QInputDialog *>()) {
				dialog->setTextValue(QStringLiteral("mots"));
				dialog->accept();
			}
		});
		choose(QStringLiteral("Rename..."));
		click_button(0);
		check(doc->get_layer_label(0) == "mots" && doc->get_layer_label(1) == "tones", "Rename renames that layer");
		view.undo();
		check(doc->get_layer_label(0) == "words", "renaming a layer can be undone");

		// Duplicate: the command asks for the position of the copy (the end, unless changed).
		QTimer::singleShot(200, &view, [&view] {
			if (auto *dialog = view.findChild<QInputDialog *>()) dialog->accept();
		});
		choose(QStringLiteral("Duplicate..."));
		click_button(0);
		check(doc->layer_count() == 3 && same_layer(doc->layers()[2], words) && same_layer(doc->layers()[1], tones),
		      "Duplicate copies that layer");
		check(gutter->layerMenuButtonRect(layer_widget(2)).isValid(), "the copy has its own menu button");
		view.undo();
		QApplication::processEvents();
		check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words), "duplicating a layer can be undone");

		// Merge: the dialog offers the next layer of the same kind (the copy, not the instant layer in between).
		// Merging the words with a copy of them gives the words again, in a new layer after the last one.
		view.submit(std::make_unique<DuplicateLayerCommand>(&view, 0, 2));
		QApplication::processEvents();
		intptr_t merge_first = -1, merge_second = -1;
		QTimer::singleShot(200, &view, [&view, &merge_first, &merge_second] {
			if (auto *dialog = view.findChild<MergeLayersDialog *>()) {
				merge_first = dialog->firstLayer();
				merge_second = dialog->secondLayer();
				dialog->accept();
			}
		});
		choose(QStringLiteral("Merge with another layer..."));
		click_button(0);
		check(merge_first == 0 && merge_second == 2, "the merge dialog pairs the layer with the next layer of its kind");
		{
			Layer expected = words.duplicate(String("words + words"));
			check(doc->layer_count() == 4 && same_layer(doc->layers()[3], expected),
			      "merging a layer with a copy of it adds the same events in a new layer");
		}
		view.undo();
		QApplication::processEvents();
		check(doc->layer_count() == 3, "merging layers can be undone");
		view.undo();
		QApplication::processEvents();
		check(doc->layer_count() == 2, "the copy is removed again");

		// Clear labels.
		choose(QStringLiteral("Clear labels"));
		click_button(1);
		bool cleared = doc->layers()[1].events.size() == tones.events.size();
		for (auto &ev : doc->layers()[1].events) {
			if (!ev.text.empty()) cleared = false;
		}
		check(cleared && same_layer(doc->layers()[0], words), "Clear labels empties the labels of that layer only");
		view.undo();
		check(same_layer(doc->layers()[1], tones), "clearing a layer from its menu can be undone");

		// Show only this layer, then all of them again.
		auto has_action = [&](intptr_t index, const QString &text) {
			bool found = false;
			QTimer::singleShot(0, &view, [&view, &found, text] {
				auto *menu = view.findChild<QMenu *>(QStringLiteral("layerMenu"));
				if (!menu) return;
				for (auto *action : menu->actions()) {
					if (action->text() == text && action->isEnabled()) found = true;
				}
				menu->close();
			});
			click_button(index);
			return found;
		};
		check(!has_action(0, QStringLiteral("Show all layers")), "Show all layers is not offered while every layer is shown");
		check(has_action(0, QStringLiteral("Show only this layer")), "Show only this layer is offered with several layers");
		choose(QStringLiteral("Show only this layer"));
		click_button(1);
		check(!view.isLayerVisible(0) && view.isLayerVisible(1), "Show only this layer hides the other layers");
		check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words), "the other layers stay in the annotation");
		check(!has_action(1, QStringLiteral("Show only this layer")), "Show only this layer is disabled on the only layer shown");
		choose(QStringLiteral("Show all layers"));
		click_button(1);
		check(view.isLayerVisible(0) && view.isLayerVisible(1), "Show all layers shows every layer again");
		QApplication::processEvents();

		// Move down, then up: the layer takes its events, its place on screen and its focus with it.
		layer_widget(0)->setEventFocus(0.75);
		check(!has_action(0, QStringLiteral("Move up")) && has_action(0, QStringLiteral("Move down")),
		      "the first layer can only move down");
		check(has_action(1, QStringLiteral("Move up")) && !has_action(1, QStringLiteral("Move down")),
		      "the last layer can only move up");
		choose(QStringLiteral("Move down"));
		click_button(0);
		check(doc->layer_count() == 2 && same_layer(doc->layers()[0], tones) && same_layer(doc->layers()[1], words),
		      "Move down puts the layer after the next one");
		check(layer_widget(1)->isFocused() && !layer_widget(0)->isFocused(), "a moved layer keeps the focus");
		check(layer_widget(0)->hasInstants() && layer_widget(1)->hasIntervals()
		      && gutter->layerMenuButtonRect(layer_widget(1)).top() > gutter->layerMenuButtonRect(layer_widget(0)).bottom(),
		      "the layers are displayed in their new order");
		choose(QStringLiteral("Move up"));
		click_button(1);
		check(same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones), "Move up puts it back");
		view.undo();
		check(same_layer(doc->layers()[0], tones) && same_layer(doc->layers()[1], words), "moving a layer can be undone");
		view.undo();
		QApplication::processEvents();
		check(same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones), "and undone again");

		// Move to position: the command asks for the position, among all the layers.
		view.submit(std::make_unique<DuplicateLayerCommand>(&view, 0, 2));
		QApplication::processEvents();
		check(has_action(0, QStringLiteral("Move to position...")), "Move to position is offered with several layers");
		int offered = 0;
		QTimer::singleShot(200, &view, [&view, &offered] {
			if (auto *dialog = view.findChild<QInputDialog *>()) {
				offered = dialog->intValue();
				dialog->setIntValue(3);
				dialog->accept();
			}
		});
		choose(QStringLiteral("Move to position..."));
		click_button(0);
		check(offered == 1, "the dialog starts from the layer's current position");
		// words, tones, copy of words -> tones, copy of words, words (the two "words" layers are identical).
		check(doc->layer_count() == 3 && same_layer(doc->layers()[0], tones) && same_layer(doc->layers()[1], words)
		      && same_layer(doc->layers()[2], words), "Move to position moves the layer to the chosen position");
		QTimer::singleShot(200, &view, [&view] {
			if (auto *dialog = view.findChild<QInputDialog *>()) dialog->accept();
		});
		const bool could_undo_before = view.canUndo();
		choose(QStringLiteral("Move to position..."));
		click_button(0);
		check(same_layer(doc->layers()[0], tones) && could_undo_before, "keeping the current position changes nothing");
		view.undo();
		check(same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones) && same_layer(doc->layers()[2], words),
		      "moving a layer to a position can be undone");
		view.undo();
		QApplication::processEvents();
		check(doc->layer_count() == 2, "the copy is removed again");

		// A hidden layer in between is skipped over, and stays hidden.
		view.submit(std::make_unique<DuplicateLayerCommand>(&view, 0, 2));
		QApplication::processEvents();
		view.setLayerVisible(1, false);
		QApplication::processEvents();
		choose(QStringLiteral("Move down"));
		click_button(0);
		check(doc->layer_count() == 3 && same_layer(doc->layers()[0], tones) && same_layer(doc->layers()[2], words),
		      "Move down goes past a hidden layer to the next layer shown");
		check(!view.isLayerVisible(0) && view.isLayerVisible(1) && view.isLayerVisible(2), "the hidden layer stays hidden");
		view.undo();
		check(same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones) && !view.isLayerVisible(1)
		      && view.isLayerVisible(0) && view.isLayerVisible(2), "undoing that move restores the order and what is shown");
		view.showAllLayers();
		view.undo();
		QApplication::processEvents();
		check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones),
		      "the annotation is back to its two layers");

		// Remove, from a right click on the layer's row.
		choose(QStringLiteral("Remove"));
		{
			QPoint pos(20, gutter->layerMenuButtonRect(layer_widget(1)).center().y());
			QContextMenuEvent context(QContextMenuEvent::Mouse, pos, gutter->mapToGlobal(pos));
			QApplication::sendEvent(gutter, &context);
			QApplication::processEvents();
		}
		check(doc->layer_count() == 1 && same_layer(doc->layers()[0], words), "Remove removes that layer");
		view.undo();
		check(doc->layer_count() == 2 && same_layer(doc->layers()[0], words) && same_layer(doc->layers()[1], tones),
		      "removing a layer from its menu can be undone");
	}

	// ── Layers that a script appends to an annotation open in a view ────────────────────────────────────────────────

	{
		String script_path = filesystem::join(dir, "script_layers.TextGrid");
		write_textgrid(script_path);
		auto doc = Handle<Annotation>::make(nullptr, script_path);
		AnnotationView view(doc);
		view.resize(1000, 600);
		const Layer words = doc->layers()[0];
		const Layer tones = doc->layers()[1];
		check(view.adoptNewLayers() == 0, "a view with all its layers adopts nothing");

		// What the script natives do (duplicate_layer, set_layer_label, set_event_text), behind the view's back.
		doc->duplicate_layer(0, 2);
		doc->set_layer_label(2, "E");
		doc->duplicate_layer(0, 3);
		doc->set_layer_label(3, "AB");
		check(view.findChildren<LayerWidget *>().size() == 2, "the view does not know about the new layers yet");

		check(view.adoptNewLayers() == 2, "the view adopts the two layers the script appended");
		QApplication::processEvents();
		check(doc->layer_count() == 4 && view.findChildren<LayerWidget *>().size() == 4, "the new layers are displayed");
		check(doc->get_layer_label(2) == "E" && doc->get_layer_label(3) == "AB" && same_layer(doc->layers()[0], words)
		      && same_layer(doc->layers()[1], tones), "the layers keep their order and contents");
		check(view.isModified(), "the annotation is modified, not saved");
		check(view.adoptNewLayers() == 0, "adopting again does nothing");

		view.undo();
		QApplication::processEvents();
		check(doc->layer_count() == 2 && view.findChildren<LayerWidget *>().size() == 2,
		      "one undo removes the layers added by the script");
		view.redo();
		QApplication::processEvents();
		check(doc->layer_count() == 4 && doc->get_layer_label(3) == "AB" && view.findChildren<LayerWidget *>().size() == 4,
		      "redo adds them again");
	}

	// ── Output dialogs: the format and the extension of the path stay in step ──────────────────────────────────────

	{
		// The annotation is a TextGrid, so the dialog starts with that format and a .TextGrid path.
		ExtractLayersDialog dlg(nullptr, *annot);
		auto *path = dlg.findChild<QLineEdit *>();
		auto *format = dlg.findChild<QComboBox *>();
		check(path && format && dlg.outputFormat() == Annotation::Type::TextGrid
		      && path->text().endsWith(QStringLiteral(".TextGrid")), "extract layers starts with the source's format");
		if (path && format)
		{
			format->setCurrentIndex(format->findData(int(Annotation::Type::Native)));
			check(path->text().endsWith(QStringLiteral(".phon-annot")), "choosing a format changes the extension");
			path->setText(QStringLiteral("/tmp/mine.TextGrid"));
			check(dlg.outputFormat() == Annotation::Type::TextGrid, "typing a .TextGrid path selects the TextGrid format");
			path->setText(QStringLiteral("/tmp/mine.phon-annot"));
			check(dlg.outputFormat() == Annotation::Type::Native, "typing a .phon-annot path selects the native format");
		}
	}

	// ── Time axis: the selection band plays the selection ──────────────────────────────────────────────────────────

	{
		TimeModel model(10.0);
		model.setViewport(0, 10);
		TimeAxisWidget axis(&model);
		axis.resize(1000, axis.height());
		axis.show();
		int clicks = 0;
		QObject::connect(&axis, &TimeAxisWidget::selectionBandClicked, [&clicks]() { clicks++; });

		auto move = [&axis](double x) {
			QMouseEvent event(QEvent::MouseMove, QPointF(x, 10), axis.mapToGlobal(QPointF(x, 10)), Qt::NoButton,
			                  Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(&axis, &event);
		};
		auto click = [&axis](double x) {
			QMouseEvent event(QEvent::MouseButtonPress, QPointF(x, 10), axis.mapToGlobal(QPointF(x, 10)),
			                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
			QApplication::sendEvent(&axis, &event);
		};

		model.setSelection(2.0, 4.0); // x = 200 to 400
		axis.setPlayable(true);
		move(300);
		check(axis.isOverSelectionBand(), "time axis: the pointer over the selection is over its play button");
		move(600);
		check(!axis.isOverSelectionBand(), "time axis: the pointer outside the selection is not");
		move(300);
		model.setSelection(5.0, 6.0);
		check(!axis.isOverSelectionBand(), "time axis: the band follows the selection under a still pointer");
		model.setSelection(2.0, 4.0);
		check(axis.isOverSelectionBand(), "time axis: ... and comes back under it");

		click(300);
		check(clicks == 1 && model.hasSpanSelection() && model.selectionStart() == 2.0,
		      "time axis: a click on the selection plays it and keeps it");
		click(600);
		check(clicks == 1 && !model.hasSelection(), "time axis: a click outside the selection clears it");

		model.setSelection(2.0, 4.0);
		axis.setPlayable(false);
		check(!axis.isOverSelectionBand(), "time axis: without a sound, the selection is not a play button");
		click(300);
		check(clicks == 1 && !model.hasSelection(), "time axis: ... and a click on it clears it");

		axis.setPlayable(true);
		model.setSelection(3.0, 3.0);
		click(300);
		check(clicks == 1 && !model.hasSelection(), "time axis: a click on a cursor (no time span) clears it");
		axis.setPlayingSelection(true);
		axis.grab(); // paints the hovered band and its icon
	}

	// ── Selection edges have a constant width at a fractional scale ─────────────────────────────────────────────────

	for (double dpr : {1.0, 1.25, 1.5, 1.7, 2.0})
	{
		// Device columns covered by each edge of a selection from `start` to `start + 37.3` (logical pixels).
		std::vector<int> widths;
		for (int i = 0; i < 40; i++)
		{
			double start = 50 + 0.05 * i;
			QImage image(int(200 * dpr), 20, QImage::Format_ARGB32_Premultiplied);
			image.setDevicePixelRatio(dpr);
			image.fill(Qt::white);
			{
				QPainter p(&image);
				SignalPainter::drawCrispVerticalLine(p, start, 0, 10, 1, Qt::black);
				SignalPainter::drawCrispVerticalLine(p, start + 37.3, 0, 10, 1, Qt::black);
			}
			int run = 0;
			for (int x = 0; x <= image.width(); x++)
			{
				bool dark = x < image.width() && qRed(image.pixel(x, 5)) < 128;
				if (dark) run++;
				else if (run > 0) { widths.push_back(run); run = 0; }
			}
		}
		bool same = !widths.empty() && std::all_of(widths.begin(), widths.end(), [&](int n) { return n == widths[0]; });
		char what[120];
		std::snprintf(what, sizeof what, "selection edges at scale %g are always %d device pixel(s) wide", dpr,
		              widths.empty() ? 0 : widths[0]);
		check(same && widths.size() == 80 && widths[0] == std::max(1L, std::lround(dpr)), what);
	}

	// ── A real file, if one is given ─────────────────────────────────────────────────────────────────────────────────

	// ── Moving anchors goes through Annotation::move_anchor, which keeps the events in order ─────────────────────────

	{
		String move_path = filesystem::join(dir, "move.TextGrid");
		write_textgrid(move_path);
		auto doc = Handle<Annotation>::make(nullptr, move_path);
		AnnotationView view(doc);
		view.resize(1000, 600);
		auto &events = doc->layers()[0].events;

		view.submit(std::make_unique<MoveAnchorCommand>(&view, 0, 1.5, 2.0));
		check(events[0].end == 2.0 && events[1].start == 2.0, "moving a shared boundary moves both intervals");
		view.undo();
		check(events[0].end == 1.5 && events[1].start == 1.5, "undoing an anchor move restores the boundary");
		view.redo();
		check(events[0].end == 2.0 && events[1].start == 2.0, "redoing an anchor move moves it again");

		view.submit(std::make_unique<MoveAnchorCommand>(&view, 0, 0.0, 0.5));
		check(events[0].start == 0.5, "the boundary at the start of the layer can be moved");
		view.undo();
		check(events[0].start == 0.0, "undoing a move of the boundary at the start of the layer restores it");

		LayerWidget *words = nullptr;
		for (auto *w : view.findChildren<LayerWidget *>())
			if (w->layerIndex() == 0) words = w;
		check(words && !words->moveAnchor(4.0, 5.0) && events[2].start == 4.0 && events[2].end == 4.3,
		      "a move that passes a neighbouring anchor is refused and changes nothing");
		check(words && words->moveAnchor(4.0, 4.2) && events[1].end == 4.2 && events[2].start == 4.2,
		      "a move between the neighbouring anchors is made");
	}

	// ── Edit > Replace all with a regular expression ─────────────────────────────────────────────────────────────────

	{
		String replace_path = filesystem::join(dir, "replace.TextGrid");
		write_textgrid(replace_path);
		auto doc = Handle<Annotation>::make(nullptr, replace_path);
		AnnotationView view(doc);
		view.resize(1000, 600);

		auto *bar = view.findChild<SearchBar *>();
		auto edits = bar ? bar->findChildren<QLineEdit *>() : QList<QLineEdit *>();
		auto boxes = bar ? bar->findChildren<QCheckBox *>() : QList<QCheckBox *>();
		check(bar && edits.size() >= 2 && boxes.size() >= 2, "the annotation view has a search bar with replace fields");
		if (bar && edits.size() >= 2 && boxes.size() >= 2)
		{
			// The view reports the result in a modal box: close every modal box as soon as it appears.
			QTimer closer;
			QObject::connect(&closer, &QTimer::timeout, [] {
				while (auto *w = QApplication::activeModalWidget()) w->close();
			});
			closer.start(10);
			boxes[1]->setChecked(true); // Regex
			auto replace_all = [&](const char *pattern, const char *replacement) {
				edits[0]->setText(QString::fromUtf8(pattern));
				edits[1]->setText(QString::fromUtf8(replacement));
				QMetaObject::invokeMethod(&view, "onAnnotReplaceAll", Qt::DirectConnection);
			};
			auto &events = doc->layers()[0].events;

			// Before the fix, this never returned: the label was searched again after each replacement.
			replace_all("a", "ba");
			check(events[0].text == "ba", "Replace all: a replacement that matches again is not searched again");
			replace_all("^(\\w)$", "$1$1");
			check(events[1].text == "bb" && events[2].text == "cc" && events[0].text == "ba",
			      "Replace all: $1 in the replacement, as in scripts");
			replace_all("(b)", "$2");
			check(events[0].text == "ba" && events[1].text == "bb",
			      "Replace all: a replacement naming a missing group changes nothing");
			replace_all("x*", "-");
			check(events[0].text == "-b-a-", "Replace all: empty matches insert the replacement between characters");

			// Replace all is one step of the undo stack, whatever the number of layers it changed.
			auto &tones = doc->layers()[1].events;
			check(tones[0].text == "-t-1-", "Replace all changes every layer");
			view.undo();
			check(events[0].text == "ba" && events[1].text == "bb" && events[3].text == "" && tones[0].text == "t1",
			      "Replace all is undone in one step, on every layer");
			view.redo();
			check(events[0].text == "-b-a-" && events[3].text == "-" && tones[0].text == "-t-1-", "Replace all is redone");
			view.undo();
			view.undo(); // the replacement of (\w) by $1$1
			check(events[0].text == "ba" && events[1].text == "b" && events[2].text == "c",
			      "each Replace all is a step of its own");
			view.redo();

			// Replace: the current match, as one step.
			edits[0]->setText(QStringLiteral("bb"));
			edits[1]->setText(QStringLiteral("B"));
			QMetaObject::invokeMethod(&view, "onAnnotFind", Qt::DirectConnection);
			QMetaObject::invokeMethod(&view, "onAnnotReplace", Qt::DirectConnection);
			check(events[1].text == "B", "Replace changes the current match");
			check(view.canUndo(), "Replace can be undone");
			view.undo();
			check(events[1].text == "bb" && events[0].text == "ba", "Replace is undone");
			view.redo();
			check(events[1].text == "B", "Replace is redone");
			closer.stop();
		}
	}

	// ── One syntax of group references: $1, ${n}, $0, $$ (notes, script views, metadata import) ─────────────────────

	{
		QString result, error;
		check(SearchBar::expandReplacement(QStringLiteral("(\\d+)-(\\d+)"), true, QStringLiteral("12-34"),
		                                   QStringLiteral("$2/$1 [$0] ${1} $$"), result, error)
		      && result == QStringLiteral("34/12 [12-34] 12 $"),
		      "the views' replacement expands $1, ${n}, $0 and $$");
		check(!SearchBar::expandReplacement(QStringLiteral("(a)"), true, QStringLiteral("a"), QStringLiteral("$2"),
		                                    result, error) && error.contains(QStringLiteral("group 2")),
		      "the views' replacement refuses a group the pattern does not have");
		check(SearchBar::expandReplacement(QStringLiteral("é(t)"), false, QStringLiteral("ÉT"), QStringLiteral("[$1]"),
		                                   result, error) && result == QStringLiteral("[T]"),
		      "the views' replacement: case-insensitive, non-ASCII");

		// Metadata import: a file name pattern fills the values with its groups.
		String meta_annot = filesystem::join(dir, "s01_reading.TextGrid");
		write_textgrid(meta_annot);
		Project::get()->import_file(meta_annot);
		String csv = filesystem::join(dir, "metadata.csv");
		FILE *f = std::fopen(csv.data(), "w");
		std::fprintf(f, "file;Speaker;Task;Price\n^(s\\d+)_(\\w+)\\.TextGrid$;$1;${2}!;$$5\n");
		std::fclose(f);
		bool ok = true;
		try { Project::get()->import_metadata(csv, ";"); } catch (std::exception &e) { ok = false; std::printf("   %s\n", e.what()); }
		auto doc = Project::get()->get(meta_annot);
		check(ok && doc && doc->get_property_value("Speaker") == "s01" && doc->get_property_value("Task") == "reading!"
		      && doc->get_property_value("Price") == "$5",
		      "metadata import: $1 and ${n} are the groups of the file name pattern, $$ a dollar sign");
	}

	// File manager: "Store metadata in TextGrid" applies to all the TextGrids selected.
	{
		auto *project = Project::get();
		std::vector<Handle<Annotation>> grids;
		for (auto name : {"stored1.TextGrid", "stored2.TextGrid"})
		{
			String file = filesystem::join(dir, name);
			write_textgrid(file);
			project->import_file(file);
			grids.push_back(handle_cast<Annotation>(project->get(file)));
		}
		FileManager manager(project);
		manager.resize(400, 600);
		manager.show();
		manager.refresh();
		manager.expandAll();
		auto *tree = manager.findChild<QTreeView *>();

		auto toggle = [&](bool expected) {
			tree->selectionModel()->clearSelection();
			QModelIndex last;
			for (auto name : {"stored1", "stored2"})
			{
				auto found = tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, QString(name), 1,
				                                  Qt::MatchStartsWith | Qt::MatchRecursive);
				if (found.isEmpty()) return false;
				last = found.first();
				tree->selectionModel()->select(last, QItemSelectionModel::Select | QItemSelectionModel::Rows);
			}
			tree->scrollTo(last);
			bool done = false;
			QTimer::singleShot(0, [&] {
				auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
				if (!menu) return;
				for (auto *action : menu->actions())
				{
					if (action->text() == QStringLiteral("Store metadata in TextGrid") && action->isChecked() == expected)
					{
						action->trigger();
						done = true;
					}
				}
				menu->close();
			});
			emit tree->customContextMenuRequested(tree->visualRect(last).center());
			return done;
		};
		check(toggle(false) && grids[0]->metadata_in_file() && grids[1]->metadata_in_file() && grids[0]->content_modified(),
		      "file manager: the metadata of the selected TextGrids will be stored in the files");
		check(toggle(true) && !grids[0]->metadata_in_file() && !grids[1]->metadata_in_file(), "and removed from them");
	}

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
