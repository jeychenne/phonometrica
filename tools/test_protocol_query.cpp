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
 * Purpose: test of the query editor of coding protocols (ProtocolQueryEditor). Runs offscreen.                        *
 *                                                                                                                     *
 * Edit last query: a query made with a protocol of a plugin must open again in the protocol's form, with the values   *
 * the user checked, its name and its context, and searching again from it must build the same query. If the protocol  *
 * no longer has the same fields, the form opens with nothing checked. A saved query file keeps the protocol and the   *
 * checked values, so that it opens in the protocol's form too.                                                        *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_protocol_query                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/conc/protocol_query_editor.hpp>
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

	if (g_failures > 0) {
		std::printf("\n%d FAILURE(S)\n", g_failures);
		return 1;
	}
	std::printf("\nAll tests passed\n");
	return 0;
}
