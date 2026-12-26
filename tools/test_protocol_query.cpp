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
 * Purpose: test of coding protocols in the GUI: their query editor (ProtocolQueryEditor), the protocol builder and    *
 *          protocol files in a project. Runs offscreen.                                                               *
 *                                                                                                                     *
 * Edit last query: a query made with a protocol of a plugin must open again in the protocol's form, with the values   *
 * the user checked, its name and its context, and searching again from it must build the same query. If the protocol  *
 * no longer has the same fields, the form opens with nothing checked. A saved query file keeps the protocol and the   *
 * checked values, so that it opens in the protocol's form too.                                                        *
 *                                                                                                                     *
 * The protocol builder must keep, when it loads a protocol and builds it again, what it does not show (the field      *
 * that chooses the layer, choices, version, fields per row), and its Layer box sets the layer to search. A protocol   *
 * file (.phon-protocol) added to a project is listed with the queries, and still there once the project is saved and  *
 * opened again. A protocol may let a field choose the layer: the search form searches the layers of the values        *
 * checked in it (or the field's pattern), and that field is not part of the codes.                                    *
 *                                                                                                                     *
 * The script of a query is chosen among those of the project; one that is not in the project is kept.                 *
 *                                                                                                                     *
 * The file properties are those of the annotations, without the properties and values that only other files have.      *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_protocol_query                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <phon/application/annotation.hpp>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/script.hpp>
#include <phon/application/protocol_apply.hpp>
#include <phon/regex.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/protocol_file.hpp>
#include <phon/gui/conc/protocol_builder_dialog.hpp>
#include <phon/gui/conc/protocol_query_editor.hpp>
#include <phon/gui/conc/formant_query_editor.hpp>
#include <phon/gui/conc/pitch_query_editor.hpp>
#include <phon/gui/conc/voice_quality_query_editor.hpp>
#include <phon/gui/conc/property_widget.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static const char *SCHWA = R"({
	"name": "Schwa coding", "version": "0.2", "type": "coding_protocol", "separator": "", "layer_index": 2,
	"fields": [
		{"name": "Spelling", "match_all": ".", "values": [{"match": "e", "text": "graphical e"}, {"match": "[^e]", "text": "no e"}]},
		{"name": "Schwa", "match_all": "[0-2]", "values": [{"match": "0", "text": "Absent"}, {"match": "1", "text": "Present"}, {"match": "2", "text": "Uncertain"}]},
		{"name": "Position", "match_all": "[1-3]", "values": [{"match": "1", "text": "monosyllable"}, {"match": "2", "text": "initial syllable"}, {"match": "3", "text": "median syllable"}]}
	]
})";

// The same protocol with a field less.
static const char *SHORTER = R"({
	"name": "Schwa coding", "version": "0.3", "type": "coding_protocol", "separator": "", "layer_index": 2,
	"fields": [
		{"name": "Schwa", "match_all": "[0-2]", "values": [{"match": "0", "text": "Absent"}, {"match": "1", "text": "Present"}, {"match": "2", "text": "Uncertain"}]},
		{"name": "Position", "match_all": "[1-3]", "values": [{"match": "1", "text": "monosyllable"}, {"match": "2", "text": "initial syllable"}, {"match": "3", "text": "median syllable"}]}
	]
})";

// A protocol with what the builder does not show: the layer chosen by a field, the field's layers, choices, version
// and fields per row.
static const char *RICH = R"json({
	"name": "Liaison", "version": "1.4", "type": "coding_protocol", "separator": "", "layer_name": "^phon", "layer_field": 2,
	"fields_per_row": 2,
	"fields": [
		{"name": "Syllables", "match_all": "[1-2]", "values": [{"match": "1", "text": "one", "choices": "a|b", "display": "first|second"}, {"match": "2", "text": "two"}]},
		{"name": "Layer", "match_all": "[pw]", "layer_pattern": "^(phon|word)", "values": [{"match": "p", "text": "phonetic", "layer_name": "phon"}, {"match": "w", "text": "words", "layer_name": "word"}]}
	]
})json";

template<typename T>
static T *find(QWidget &w, const QString &text)
{
	for (auto *child : w.findChildren<T *>())
		if (child->text() == text) return child;
	return nullptr;
}

// The query's name: the line edit whose placeholder is the default name ("Query 1").
static QLineEdit *nameEdit(QWidget &w)
{
	for (auto *edit : w.findChildren<QLineEdit *>())
		if (edit->placeholderText().startsWith(QStringLiteral("Query"))) return edit;
	return nullptr;
}

static bool isChecked(QWidget &w, const QString &text)
{
	auto *box = find<QCheckBox>(w, text);
	return box && box->isChecked();
}

// Press Search; true if the dialog was accepted.
static bool search(ProtocolQueryEditor &editor)
{
	auto *button = find<QPushButton>(editor, QStringLiteral("Search"));
	if (!button) return false;
	button->click();
	QApplication::processEvents();
	return editor.result() == QDialog::Accepted;
}

static std::string target(const Handle<Query> &query)
{
	if (!query || query->constraint_count() != 1) return "<no single constraint>";
	auto t = query->get_constraint(0).target;
	return std::string(t.data(), t.size());
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	// The editor reads its preferences from the `phon.settings` script table, which the application fills from the
	// user's profile. Seed one with what it needs instead, so that the test neither depends on that profile nor
	// touches it.
	{
		Table concordance;
		concordance.set(Variant::make(String("context_length")), Variant::make(intptr_t(20)));
		concordance.set(Variant::make(String("split_protocol_fields")), Variant::make(true));
		Table settings;
		settings.set(Variant::make(String("concordance")), Variant::make(concordance));
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(settings));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

	auto protocol = std::make_shared<Protocol>(rt, String(SCHWA), Protocol::FromString{});

	// ── A first query from the protocol's form ─────────────────────────────────────────────────────────────────────

	ProtocolQueryEditor first(protocol);
	nameEdit(first)->setText(QStringLiteral("Schwa test"));
	find<QCheckBox>(first, QStringLiteral("Present"))->setChecked(true);
	find<QCheckBox>(first, QStringLiteral("Uncertain"))->setChecked(true);
	find<QCheckBox>(first, QStringLiteral("initial syllable"))->setChecked(true);
	find<QRadioButton>(first, QStringLiteral("No context"))->setChecked(true);
	check(search(first), "the first query runs");
	auto first_query = first.query();
	auto fields = first.fieldSelection();
	std::printf("   pattern: %s\n", target(first_query).c_str());
	check(target(first_query) == "(.)(1|2)2", "the first query matches what was checked");
	check(fields.size() == 3 && fields[1] == QList<bool>({false, true, true}) && fields[2] == QList<bool>({false, true, false}),
	      "the values checked in each field are remembered");

	// ── Edit last query: the same form, as the user left it ────────────────────────────────────────────────────────

	ProtocolQueryEditor again(protocol, first_query->copy());
	check(again.windowTitle() == QStringLiteral("Schwa coding"), "the query opens again in the protocol's form");
	check(nameEdit(again)->text() == QStringLiteral("Schwa test"), "... with its name");
	check(isChecked(again, QStringLiteral("Present")) && isChecked(again, QStringLiteral("Uncertain"))
	      && !isChecked(again, QStringLiteral("Absent")), "... with the values checked in the Schwa field");
	check(isChecked(again, QStringLiteral("initial syllable")) && !isChecked(again, QStringLiteral("monosyllable")),
	      "... and in the Position field");
	check(find<QRadioButton>(again, QStringLiteral("No context"))->isChecked(), "... and its context");
	check(search(again), "it runs again");
	check(target(again.query()) == target(first_query), "... and builds the same query");
	check(again.fieldSelection() == fields, "... with the same values checked");

	// ── "All values" reflects a field whose values are all checked, without changing them ─────────────────────────

	auto all = fields;
	all[1] = {true, true, true};
	auto all_query = first_query->copy();
	{
		auto source = all_query->protocol_source();
		source.fields[1] = {true, true, true};
		all_query->set_protocol_source(source);
	}
	ProtocolQueryEditor all_checked(protocol, all_query);
	auto all_boxes = all_checked.findChildren<QCheckBox *>();
	int n_all = 0;
	for (auto *box : all_boxes)
		if (box->text() == QStringLiteral("All values") && box->isChecked()) n_all++;
	check(n_all == 1, "\"All values\" is checked in a field whose values were all checked");
	check(all_checked.fieldSelection() == all, "... and the values stay as they were");

	// ── A protocol that changed: nothing checked rather than the wrong values ──────────────────────────────────────

	auto shorter = std::make_shared<Protocol>(rt, String(SHORTER), Protocol::FromString{});
	ProtocolQueryEditor changed(shorter, first_query->copy());
	check(!isChecked(changed, QStringLiteral("Present")) && !isChecked(changed, QStringLiteral("initial syllable")),
	      "if the protocol's fields changed, nothing is checked");
	check(nameEdit(changed)->text() == QStringLiteral("Schwa test"), "... but the name is kept");

	// ── A saved query keeps its protocol and checked values ───────────────────────────────────────────────────────

	{
		auto &source = first_query->protocol_source();
		check(source.name == String("Schwa coding") && source.fields.size() == 3
		      && source.fields[1] == std::vector<bool>({false, true, true}),
		      "the query records the protocol and the values checked");

		String dir = filesystem::join(filesystem::temp_directory(), "phon_test_protocol_query");
		if (!filesystem::exists(dir)) filesystem::create_directory(dir);
		String path = filesystem::join(dir, "schwa.phon-query");
		auto saved = first_query->copy();
		saved->set_path(path, false);
		saved->save();

		auto reopened = Handle<Query>::make(nullptr, path);
		reopened->open();
		auto &read = reopened->protocol_source();
		check(read.name == source.name && read.path == source.path && read.fields == source.fields,
		      "a saved query file keeps the protocol and the values checked");

		ProtocolQueryEditor from_file(protocol, reopened);
		check(isChecked(from_file, QStringLiteral("Present")) && isChecked(from_file, QStringLiteral("initial syllable"))
		      && nameEdit(from_file)->text() == QStringLiteral("Schwa test"),
		      "a saved query opens in the protocol's form as it was saved");

		// A plain query has no protocol, and its file none either.
		auto plain = Handle<Query>::make(nullptr, String());
		plain->set_label(String("plain"), true);
		String plain_path = filesystem::join(dir, "plain.phon-query");
		plain->set_path(plain_path, false);
		plain->save();
		auto plain_read = Handle<Query>::make(nullptr, plain_path);
		plain_read->open();
		check(plain_read->protocol_source().empty(), "a plain query file has no protocol");
	}

	// ── The protocol builder keeps what it does not show ──────────────────────────────────────────────────────────

	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_protocol_query");
	if (!filesystem::exists(dir)) filesystem::create_directory(dir);
	String rich_path = filesystem::join(dir, "liaison.phon-protocol");
	write_file_atomically(rich_path, std::string_view(RICH));

	{
		// Read as it is first: the builder would report an error in a message box, which blocks offscreen.
		bool readable = true;
		try { Protocol p(rt, rich_path); }
		catch (std::exception &e) { readable = false; std::printf("   %s\n", e.what()); }
		check(readable, "a protocol file with a layer field and choices is read");
		if (!readable) return 1;

		ProtocolBuilderDialog builder(rt);
		check(builder.loadFromPath(rich_path), "the builder loads a .phon-protocol file");

		// Search hands over the protocol as it stands in the dialog.
		std::shared_ptr<Protocol> built;
		QObject::connect(&builder, &ProtocolBuilderDialog::searchRequested,
		                 [&built](std::shared_ptr<Protocol> p) { built = std::move(p); });
		find<QPushButton>(builder, QStringLiteral("Search..."))->click();
		check(built != nullptr, "Search hands over the protocol");

		if (built)
		{
			auto &f = built->fields();
			check(built->name() == String("Liaison") && built->version() == String("1.4"), "... with its name and version");
			check(built->layer_pattern() == String("^phon") && built->layer_field() == 2 && built->fields_per_row() == 2,
			      "... its layer, the field that chooses the layer and fields per row");
			check(f.size() == 2 && f[1].layer_pattern == String("^(phon|word)") && f[1].values[0].layer_name == String("phon")
			      && f[1].values[1].layer_name == String("word"), "... the layers of that field");
			check(f.size() == 2 && f[0].values[0].choices.size() == 2 && f[0].values[0].choices[1].match == String("b")
			      && f[0].values[0].choices[1].text == String("second"), "... and the choices of a value");
		}
	}

	{
		// The Layer box of a protocol without a layer field: the layer to search.
		String plain_path = filesystem::join(dir, "schwa.phon-protocol");
		write_file_atomically(plain_path, std::string_view(SCHWA));
		ProtocolBuilderDialog builder(rt);
		builder.loadFromPath(plain_path);
		QLineEdit *layer_box = nullptr;
		for (auto *edit : builder.findChildren<QLineEdit *>())
			if (edit->toolTip().startsWith(QStringLiteral("Name of the layer"))) layer_box = edit;
		std::shared_ptr<Protocol> built;
		QObject::connect(&builder, &ProtocolBuilderDialog::searchRequested,
		                 [&built](std::shared_ptr<Protocol> p) { built = std::move(p); });
		auto *search_button = find<QPushButton>(builder, QStringLiteral("Search..."));
		search_button->click();
		check(built && built->layer_index() == 2 && built->layer_pattern().empty(), "a layer index is kept");
		layer_box->setText(QStringLiteral("^phon"));
		search_button->click();
		check(built && built->layer_pattern() == String("^phon"), "the Layer box sets the layer to search");
	}

	// ── A layer chosen by a field, without a layer name ───────────────────────────────────────────────────────────

	{
		String by_field(RICH);
		by_field.replace("\"layer_name\": \"^phon\", ", "");
		std::shared_ptr<Protocol> p;
		try { p = std::make_shared<Protocol>(rt, by_field, Protocol::FromString{}); }
		catch (std::exception &e) { std::printf("   %s\n", e.what()); }
		check(p && p->layer_field() == 2 && p->layer_index() == 0 && p->layer_pattern().empty(),
		      "a protocol whose layer is chosen by a field, with no layer name, searches every layer");
		if (p)
		{
			// Nothing checked in the layer field: the field's own pattern.
			ProtocolQueryEditor editor(p);
			find<QCheckBox>(editor, QStringLiteral("two"))->setChecked(true);
			check(search(editor), "... and its query runs");
			auto &c = editor.query()->get_constraint(0);
			check(c.layer_index == -1 && c.layer_pattern == String("^(phon|word)"),
			      "with nothing checked in the layer field, the field's layer pattern is searched");
			std::printf("   pattern: %s\n", target(editor.query()).c_str());
			check(target(editor.query()) == "2", "... and the layer field is not part of the code");

			// A value checked in the layer field: its layer.
			ProtocolQueryEditor phonetic(p);
			find<QCheckBox>(phonetic, QStringLiteral("two"))->setChecked(true);
			find<QCheckBox>(phonetic, QStringLiteral("phonetic"))->setChecked(true);
			check(search(phonetic) && phonetic.query()->get_constraint(0).layer_pattern == String("(?:phon)")
			      && target(phonetic.query()) == "2", "a value checked in the layer field searches its layer");

			// The searches themselves, in an annotation whose three layers hold the same code.
			{
				String tg = filesystem::join(filesystem::temp_directory(), "phon_test_protocol_layers.TextGrid");
				FILE *f = std::fopen(tg.data(), "w");
				std::fprintf(f, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 1\n"
				                "tiers? <exists>\nsize = 3\nitem []:\n");
				const char *names[] = { "phon", "word", "other" };
				for (int t = 0; t < 3; t++)
				{
					std::fprintf(f, "    item [%d]:\n        class = \"IntervalTier\"\n        name = \"%s\"\n"
					                "        xmin = 0\n        xmax = 1\n        intervals: size = 1\n"
					                "        intervals [1]:\n            xmin = 0\n            xmax = 1\n"
					                "            text = \"2\"\n", t + 1, names[t]);
				}
				std::fclose(f);

				auto rows = [&tg](const Handle<Query> &query) -> intptr_t {
					auto q = query->copy();
					Array<Handle<Annotation>> annotations;
					annotations.append(Handle<Annotation>::make(nullptr, tg));
					q->set_selection(std::move(annotations));
					auto conc = q->execute();
					return conc ? conc->row_count() : -1;
				};
				auto n_field = rows(editor.query());
				auto n_phon = rows(phonetic.query());
				std::printf("   rows: %ld with the field's pattern, %ld with \"phonetic\" checked\n", (long) n_field, (long) n_phon);
				check(n_field == 2 && n_phon == 1, "the searches find the code in the chosen layers only");
			}

			// Edited again: the layer field is as it was left.
			ProtocolQueryEditor again(p, phonetic.query()->copy());
			check(isChecked(again, QStringLiteral("phonetic")) && !isChecked(again, QStringLiteral("words")),
			      "... and is checked again when the query is edited");

			// Splitting a code into columns and checking labels leave the layer field out.
			Array<String> codes;
			codes.append(String("1"));
			codes.append(String("2p"));
			auto split = apply_protocol(codes, *p, true);
			check(split.headers.size() == 1 && split.headers[0] == String("Syllables") && split.columns[0][0] == String("one")
			      && split.failed_rows.size() == 1 && split.failed_rows[0] == 1,
			      "a code is split into the fields of the code only");
			Regex vocabulary(protocol_pattern(*p));
			check(vocabulary.match(String("2")) && !vocabulary.match(String("2p")),
			      "... and a valid label is made of them only");
		}

		String out_of_range(RICH);
		out_of_range.replace("\"layer_field\": 2", "\"layer_field\": 3");
		bool refused = false;
		try { Protocol bad(rt, out_of_range, Protocol::FromString{}); }
		catch (std::exception &) { refused = true; }
		check(refused, "a layer field beyond the last field is refused");
	}

	// ── A protocol file in the project ────────────────────────────────────────────────────────────────────────────

	{
		auto *project = Project::get();
		bool added = project->add_file(rich_path, project->corpus(), FileType::Any, false);
		auto doc = project->get(rich_path);
		check(added && doc && doc->is<ProtocolFile>() && doc->parent() == project->queries().get(),
		      "a .phon-protocol file added to the project is listed with the queries");
		check(project->protocols().size() == 1, "... and it is one of the project's protocols");

		String project_path = filesystem::join(dir, "protocols.phon-project");
		project->save(project_path);
		project->open(project_path);
		auto reopened = Project::get()->get(rich_path);
		check(reopened && reopened->is<ProtocolFile>() && reopened->parent() == Project::get()->queries().get(),
		      "... still there once the project is saved and opened again");
	}

	// ── The script of a query: chosen among the scripts of the project ───────────────────────────────────────────

	{
		auto *project = Project::get();
		auto script = [&](const char *folder, const char *name, bool add) {
			auto parent = filesystem::join(dir, folder);
			if (!filesystem::exists(parent)) filesystem::create_directory(parent);
			auto path = filesystem::join(parent, name);
			write_file_atomically(path, std::string_view("print(1)\n"));
			if (add) project->import_file(path);
			return path;
		};
		auto measure = script("a", "measure.phon", true);
		auto other_measure = script("b", "measure.phon", true);
		auto vowels = script("a", "vowels.phon", true);
		auto outside = script("a", "outside.phon", false);
		project->scripts()->append(handle_cast<Element>(Handle<Script>::make(project->scripts().get())), false); // no file yet

		auto combo = [](QWidget &w) { return w.findChild<QComboBox *>(QStringLiteral("scriptCombo")); };
		auto qpath = [](const String &p) { return QString::fromUtf8(p.data(), int(p.size())); };

		ProtocolQueryEditor editor(protocol);
		auto *box = combo(editor);
		QStringList items;
		for (int i = 0; box && i < box->count(); i++) items << box->itemText(i);
		check(items == QStringList({"None", "measure.phon (a)", "vowels.phon", "measure.phon (b)"}),
		      "the scripts of the project that have a file are listed, those with the same name with their folder");
		check(box->currentIndex() == 0, "... and none is chosen in a new query");
		box->setCurrentIndex(box->findData(qpath(vowels)));
		check(search(editor) && editor.query()->script_path() == vowels, "the script chosen is that of the query");

		ProtocolQueryEditor reopened(protocol, editor.query()->copy());
		check(combo(reopened)->currentText() == QStringLiteral("vowels.phon") && combo(reopened)->count() == 4,
		      "... and it is chosen when the query opens again");
		combo(reopened)->setCurrentIndex(0);
		check(search(reopened) && reopened.query()->script_path().empty(), "None removes it");

		auto with_outside = editor.query()->copy();
		with_outside->set_script_path(outside);
		ProtocolQueryEditor kept(protocol, with_outside);
		check(combo(kept)->currentText() == QStringLiteral("outside.phon (not in the project)"),
		      "a script that is not in the project is still shown");
		check(search(kept) && kept.query()->script_path() == outside, "... and kept");
	}

	// ── File properties: those of the annotations only ────────────────────────────────────────────────────────────

	{
		auto *project = Project::get();
		auto tg = filesystem::join(dir, "speaker.TextGrid");
		write_file_atomically(tg, std::string_view(
			"File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 1\ntiers? <exists>\nsize = 1\nitem []:\n"
			"    item [1]:\n        class = \"IntervalTier\"\n        name = \"phon\"\n        xmin = 0\n        xmax = 1\n"
			"        intervals: size = 1\n        intervals [1]:\n            xmin = 0\n            xmax = 1\n            text = \"a\"\n"));
		project->import_file(tg);
		auto annotation = project->get(tg);
		annotation->add_property(Property(String("Gender"), String("F")), false);
		annotation->add_property(Property(String("Age"), 30.0), false);

		// A script with a property of its own, and a value of "Gender" that no annotation has.
		auto tagged = filesystem::join(dir, "tagged.phon");
		write_file_atomically(tagged, std::string_view("# ---\n# Author: Ana\n# Gender: any\n# ---\nprint(1)\n"));
		project->import_file(tagged);
		auto script = project->get(tagged);
		script->open();
		check(Property::has_category(String("Author")) && script->get_property_value(String("Gender")) == String("any"),
		      "the script has properties");

		auto check_editor = [](QWidget &editor, const std::string &name, bool by_property) {
			QStringList categories, values;
			for (auto *w : editor.findChildren<PropertyWidget *>())
			{
				auto c = w->category();
				categories << QString::fromUtf8(c.data(), int(c.size()));
				if (auto *list = w->findChild<QListWidget *>(QStringLiteral("queryList")))
					for (int i = 0; i < list->count(); i++) values << list->item(i)->text();
			}
			check(categories == QStringList({"Age", "Gender"}), name + ": only the properties of the annotations are listed");
			check(values == QStringList({"F"}), name + ": ... with their values in the annotations");
			if (!by_property) return;
			// The menu is filled when the section is opened.
			for (auto *button : editor.findChildren<QToolButton *>())
				if (button->isCheckable() && button->arrowType() == Qt::RightArrow) button->setChecked(true);
			bool found = false, author = false;
			for (auto *combo : editor.findChildren<QComboBox *>())
			{
				if (combo->findText(QStringLiteral("Gender")) >= 0) found = combo->count() == 1;
				if (combo->findText(QStringLiteral("Author")) >= 0) author = true;
			}
			check(found && !author, name + ": ... also for the settings by property");
		};
		ProtocolQueryEditor by_protocol(protocol);
		check_editor(by_protocol, "protocol", false);
		PitchQueryEditor pitch;
		check_editor(pitch, "pitch", true);
		FormantQueryEditor formants;
		check_editor(formants, "formants", true);
		VoiceQualityQueryEditor voice;
		check_editor(voice, "voice quality", true);
	}

	if (g_failures > 0) {
		std::printf("\n%d FAILURE(S)\n", g_failures);
		return 1;
	}
	std::printf("\nAll tests passed\n");
	return 0;
}
