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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the validation of a layer against a coding protocol. Runs offscreen.                               *
 *                                                                                                                     *
 * Every label that is not empty must follow the protocol as a whole (validate_layer). The pattern of the labels that  *
 * do not (protocol_mismatch_pattern) must match exactly those, so that a text query with it finds what the            *
 * validation reports. The dialog (ValidateLayerDialog) lists them for the layer and the protocol the user picks, and  *
 * the annotation view builds the concordance when the user asks for it.                                               *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_validate_layer                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QComboBox>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <phon/regex.hpp>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/protocol_apply.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/validate_layer_dialog.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// Three concatenated fields: any character, then a digit from 0 to 2, then a digit from 1 to 3.
static const char *SCHWA = R"({
	"name": "Schwa coding", "version": "0.2", "type": "coding_protocol", "separator": "", "layer_index": 2,
	"fields": [
		{"name": "Spelling", "match_all": ".", "values": [{"match": "e", "text": "graphical e"}, {"match": "[^e]", "text": "no e"}]},
		{"name": "Schwa", "match_all": "[0-2]", "values": [{"match": "0", "text": "Absent"}, {"match": "1", "text": "Present"}, {"match": "2", "text": "Uncertain"}]},
		{"name": "Position", "match_all": "[1-3]", "values": [{"match": "1", "text": "monosyllable"}, {"match": "2", "text": "initial syllable"}, {"match": "3", "text": "median syllable"}]}
	]
})";

// Two fields with a separator that is special in a regex, and case matters.
static const char *TONES = R"({
	"name": "Tones", "version": "1", "type": "coding_protocol", "separator": "|", "layer_index": 1, "case_sensitive": true,
	"fields": [
		{"name": "Tone", "match_all": "H|L", "values": [{"match": "H", "text": "high"}, {"match": "L", "text": "low"}]},
		{"name": "Strength", "match_all": "[0-9]+", "values": []}
	]
})";

// One field that accepts any character, but lists three values: only those are valid.
static const char *VOT = R"({
	"type": "coding_protocol", "name": "VOT", "separator": "",
	"fields": [
		{"name": "Phase", "match_all": ".", "values": [{"match": "T", "text": "Tenue"}, {"match": "V", "text": "Voisement"}, {"match": "D", "text": "Détente"}]}
	]
})";

static Layer make_layer(const char *name, const std::vector<const char *> &labels)
{
	Layer layer(String(name), false);
	double t = 0;
	for (auto *label : labels)
	{
		layer.events.append(Event{t, t + 1, String(label)});
		t += 1;
	}
	return layer;
}

static std::vector<std::string> texts(const ProtocolValidation &v)
{
	std::vector<std::string> result;
	for (auto &m : v.mismatches)
		result.emplace_back(m.text.data(), m.text.size());
	return result;
}

// The labels the mismatch pattern matches, which must each be matched as a whole.
static std::vector<std::string> query_matches(const Layer &layer, const Protocol &protocol, bool &whole)
{
	std::vector<std::string> result;
	Regex regex(protocol_mismatch_pattern(protocol), protocol.case_sensitive() ? Regex::None : Regex::Caseless);
	for (auto &event : layer.events)
	{
		auto m = regex.match(event.text);
		if (m)
		{
			result.emplace_back(event.text.data(), event.text.size());
			if (m.capture(0) != event.text) whole = false;
		}
	}
	return result;
}

template<typename T>
static T *find(QWidget &w, const QString &text)
{
	for (auto *child : w.findChildren<T *>())
		if (child->text() == text) return child;
	return nullptr;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	app.setOrganizationName(QStringLiteral("phonometrica-test")); // the dialog remembers the protocol in QSettings
	app.setApplicationName(QStringLiteral("test_validate_layer"));
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table concordance;
		concordance.set(Variant::make(String("context_length")), Variant::make(intptr_t(20)));
		Table settings;
		settings.set(Variant::make(String("concordance")), Variant::make(concordance));
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(settings));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

	auto schwa = std::make_shared<Protocol>(rt, String(SCHWA), Protocol::FromString{});
	auto tones = std::make_shared<Protocol>(rt, String(TONES), Protocol::FromString{});

	typedef std::vector<std::string> V;

	// ── The check itself ─────────────────────────────────────────────────────────────────────────────────────────────

	// Empty labels and labels of white space are not coded: they are skipped. "E21" follows the protocol, which is
	// not case-sensitive; a label that only contains a valid code does not. (The first field lists "e" and "[^e]":
	// any character.)
	auto codes = make_layer("schwa", {"e11", "", "x23", "e15", " ", "hello", "E21", "e1", "e112", "\t\n", "a03 "});
	{
		auto v = validate_layer(codes.events, *schwa);
		check(v.checked == 8, "empty labels and labels of white space are not checked");
		check(texts(v) == V{"e15", "hello", "e1", "e112", "a03 "}, "the labels that do not follow the protocol are reported");
		check(v.mismatches.size() == 5 && v.mismatches[0].event == 3 && v.mismatches[0].start == 3 && v.mismatches[0].end == 4,
		      "with the index and the times of their events");
		check(!v.valid(), "the layer is not valid");

		bool whole = true;
		check(query_matches(codes, *schwa, whole) == texts(v) && whole,
		      "the mismatch pattern matches exactly those labels, as a whole");
	}
	{
		auto good = make_layer("good", {"e11", "", "x23", "e03"});
		auto v = validate_layer(good.events, *schwa);
		check(v.valid() && v.checked == 3, "a layer whose labels all follow the protocol is valid");
		bool whole = true;
		check(query_matches(good, *schwa, whole).empty(), "and the mismatch pattern matches none of them");
	}
	{
		// The separator is escaped, the alternation of the first field does not leak, and case matters here.
		auto layer = make_layer("tones", {"H|1", "L|42", "h|1", "H1", "H|", "HL|3", "L|x", "|3"});
		auto v = validate_layer(layer.events, *tones);
		check(texts(v) == V{"h|1", "H1", "H|", "HL|3", "L|x", "|3"}, "separator, alternation and case are respected");
		bool whole = true;
		check(query_matches(layer, *tones, whole) == texts(v) && whole, "by the mismatch pattern too");
	}

	{
		// The values a field lists are its vocabulary, even if its match_all accepts more.
		auto vot = std::make_shared<Protocol>(rt, String(VOT), Protocol::FromString{});
		auto layer = make_layer("vot", {"T", "V", "D", "X", "t", "TV", "", "?"});
		auto v = validate_layer(layer.events, *vot);
		check(texts(v) == V{"X", "TV", "?"}, "a value that the field does not list is reported, whatever its match_all");
		bool whole = true;
		check(query_matches(layer, *vot, whole) == texts(v) && whole, "by the mismatch pattern too");
	}

	// ── The dialog, and the concordance ──────────────────────────────────────────────────────────────────────────────

	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_validate_layer");
	if (!filesystem::exists(dir)) {
		filesystem::create_directory(dir);
	}
	String path = filesystem::join(dir, "codes.TextGrid");
	{
		Array<Layer> layers;
		layers.append(make_layer("words", {"le", "", "petit", "chat", "", "", "", "", "", "", ""}));
		layers.append(codes);
		write_textgrid(path, layers);
	}
	auto annot = Handle<Annotation>::make(nullptr, path);
	annot->open();

	{
		ValidateLayerDialog dlg(nullptr, annot, 1);
		auto *build = find<QPushButton>(dlg, QStringLiteral("Build concordance"));
		auto *list = dlg.findChild<QTreeWidget *>();
		auto combos = dlg.findChildren<QComboBox *>();
		check(build && list && combos.size() == 2, "the dialog has its widgets");
		if (!build || !list || combos.size() != 2) return 1;

		check(dlg.layer() == 1 && !dlg.protocol(), "it opens on the given layer, with no protocol");
		check(!build->isEnabled() && list->topLevelItemCount() == 0, "without a protocol, nothing is listed");

		dlg.selectProtocol(schwa);
		check(dlg.protocol() == schwa && dlg.validation().mismatches.size() == 5, "choosing a protocol checks the layer");
		check(list->topLevelItemCount() == 5 && list->columnCount() == 3
		      && list->topLevelItem(0)->text(2) == QStringLiteral("e15") && list->topLevelItem(0)->text(0) == QStringLiteral("3.000"),
		      "the labels that do not follow it are listed with their times");
		check(build->isEnabled(), "and a concordance can be built");

		// The other layer: none of its labels is a code.
		combos[0]->setCurrentIndex(0);
		check(dlg.layer() == 0 && dlg.validation().checked == 3 && dlg.validation().mismatches.size() == 3,
		      "choosing another layer checks it");
		dlg.selectProtocol(tones);
		check(dlg.protocol() == tones && list->topLevelItemCount() == 3, "choosing another protocol checks the layer again");
	}

	{
		AnnotationView view(annot);
		view.resize(1000, 600);
		view.show();
		QApplication::processEvents();

		Handle<Query> query;
		Handle<Concordance> conc;
		QObject::connect(&view, &AnnotationView::concordanceBuilt,
		                 [&](const Handle<Query> &q, const Handle<Concordance> &c) { query = q; conc = c; });

		// The dialog is modal: drive it from a timer.
		bool closed = false;
		QTimer::singleShot(0, [&]() {
			auto *dlg = qobject_cast<ValidateLayerDialog *>(QApplication::activeModalWidget());
			if (!dlg) return;
			dlg->reject();
			closed = true;
		});
		view.validateLayer(1);
		check(closed && !conc, "closing the dialog builds nothing");

		bool asked = false;
		QTimer::singleShot(0, [&]() {
			auto *dlg = qobject_cast<ValidateLayerDialog *>(QApplication::activeModalWidget());
			if (!dlg) return;
			dlg->selectProtocol(schwa);
			auto *build = find<QPushButton>(*dlg, QStringLiteral("Build concordance"));
			asked = build && build->isEnabled();
			if (asked) build->click(); else dlg->reject();
		});
		view.validateLayer(1);
		check(asked && query && conc, "Build concordance runs a query");
		if (conc)
		{
			check(conc->row_count() == 5, "the concordance has one row per label that does not follow the protocol");
			intptr_t target = -1;
			for (intptr_t j = 0; j < conc->column_count(); j++)
				if (conc->is_target(j)) { target = j; break; }
			V found;
			for (intptr_t i = 0; target >= 0 && i < conc->row_count(); i++)
			{
				auto cell = conc->get_cell(i, target);
				found.emplace_back(cell.data(), cell.size());
			}
			check(found == V{"e15", "hello", "e1", "e112", "a03 "}, "with those labels as its matches");
			auto label = conc->label();
			std::printf("   concordance: %.*s\n", (int) label.size(), label.data());
		}
		if (query)
		{
			check(query->constraint_count() == 1 && query->get_constraint(0).layer_index == 2
			      && query->selection().size() == 1, "the query searches that layer of that annotation only");
		}
	}

	std::printf("%s\n", g_failures ? "FAILURES" : "all ok");
	return g_failures != 0;
}
