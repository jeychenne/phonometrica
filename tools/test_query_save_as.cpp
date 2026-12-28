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
 * Created: 28/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of "Save as" in the query editors. A query that is already saved must stay in the project, with its   *
 *          name and its file, beside the new one. Every kind of query editor is tested. Runs offscreen.               *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_query_save_as                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <functional>
#include <string>
#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/conc/formant_query_editor.hpp>
#include <phon/gui/conc/intensity_query_editor.hpp>
#include <phon/gui/conc/pitch_query_editor.hpp>
#include <phon/gui/conc/protocol_query_editor.hpp>
#include <phon/gui/conc/query_editor.hpp>
#include <phon/gui/conc/spectral_moments_query_editor.hpp>
#include <phon/gui/conc/voice_quality_query_editor.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static String str(const QString &s) { return String(s.toUtf8().constData()); }

static QByteArray content(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The query's name: the line edit whose placeholder is the default name ("Query 1").
static QLineEdit *nameEdit(QWidget &w)
{
	for (auto *edit : w.findChildren<QLineEdit *>())
		if (edit->placeholderText().contains(QStringLiteral("uery "))) return edit;
	return nullptr;
}

// Click "Save as..." and choose `path` in the file dialog, agreeing to replace an existing file. Returns the text of the
// message shown by the editor, if any.
static QString saveAs(QWidget &editor, const QString &path)
{
	QString message;
	bool chosen = false;
	int ticks = 0;
	QTimer timer;
	QObject::connect(&timer, &QTimer::timeout, [&] {
		auto *modal = QApplication::activeModalWidget();
		if (auto *box = qobject_cast<QMessageBox *>(modal))
		{
			if (auto *yes = box->button(QMessageBox::Yes)) { yes->click(); return; }
			message = box->text();
			box->accept();
		}
		else if (auto *dialog = qobject_cast<QFileDialog *>(modal); dialog && chosen)
		{
			if (++ticks < 100) return;
			std::printf("the file dialog does not accept %s\n", path.toUtf8().constData());
			dialog->reject();
		}
		else if (dialog)
		{
			chosen = true;
			// Not selectFile(), which leaves the suggested name if its field has the focus.
			dialog->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(path);
			QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection); // protected
		}
	});
	timer.start(20);
	for (auto *button : editor.findChildren<QPushButton *>())
		if (button->text() == QStringLiteral("Save as...")) { button->click(); break; }
	return message;
}

static int queryCount() { return (int) Project::get()->get_queries().size(); }

// Save a new query, open it again from the project, change it and save it as another file.
static void testEditor(const std::string &kind, const QString &dir, const std::function<QDialog *(Handle<Query>)> &open,
                       const std::function<Handle<Query>(QDialog *)> &query_of)
{
	std::printf("\n%s\n", kind.c_str());
	auto *project = Project::get();
	const QString prefix = dir + QLatin1Char('/') + QString::fromStdString(kind);
	const QString first = prefix + QStringLiteral("-1.phon-query"), second = prefix + QStringLiteral("-2.phon-query"),
	              third = prefix + QStringLiteral("-3.phon-query");
	const int before = queryCount();

	std::unique_ptr<QDialog> editor(open(Handle<Query>()));
	nameEdit(*editor)->setText(QStringLiteral("Original"));
	check(saveAs(*editor, first).isEmpty() && queryCount() == before + 1, "a new query is added to the project");
	auto original = query_of(editor.get());
	original->set_description(String("A description"), false);
	check(project->get(str(first)).get() == original.get(), "... and found by its path");

	if (!original->parent()) return; // the save failed: reported above

	// In a subfolder, where the copy must go too.
	auto subfolder = Handle<Directory>::make(original->parent(), str(QString::fromStdString(kind)));
	original->parent()->append(subfolder, true);
	original->detach();
	subfolder->append(original, true);

	const auto file_before = content(first);
	editor.reset(open(original));
	nameEdit(*editor)->setText(QStringLiteral("Changed"));
	check(saveAs(*editor, second).isEmpty() && queryCount() == before + 2, "Save as: both queries are in the project");
	auto copy = query_of(editor.get());
	check(copy.get() != original.get() && copy->path() == str(second) && copy->label() == String("Changed"),
	      "... the editor continues with the new one");
	check(copy->class_name() == original->class_name(), "... of the same kind");
	check(original->path() == str(first) && original->label() == String("Original") && content(first) == file_before,
	      "... the original keeps its name, its path and its file");
	check(copy->parent() == subfolder.get() && copy->description() == String("A description"),
	      "... the new one is in the same folder, with the same description");
	check(project->get(str(second)).get() == copy.get() && project->get(str(first)).get() == original.get(),
	      "... and each is found by its path");

	editor.reset(open(original));
	check(saveAs(*editor, third).isEmpty() && query_of(editor.get())->label() == str(QString::fromStdString(kind) + "-3")
	      && nameEdit(*editor)->text() == QString::fromStdString(kind) + "-3" && original->label() == String("Original"),
	      "if the name was not changed, the new query is named after its file");

	editor.reset(open(original));
	const auto second_before = content(second);
	check(!saveAs(*editor, second).isEmpty() && queryCount() == before + 3 && content(second) == second_before
	      && query_of(editor.get()).get() == original.get(), "the file of another query of the project is refused");

	nameEdit(*editor)->setText(QStringLiteral("Renamed"));
	check(saveAs(*editor, first).isEmpty() && queryCount() == before + 3 && original->label() == String("Renamed")
	      && content(first).contains("Renamed"), "its own file: the query is saved, without a copy");

	nameEdit(*editor)->setText(QStringLiteral("Lost"));
	const QString blocked = dir + QStringLiteral("/missing/") + QString::fromStdString(kind) + QStringLiteral(".phon-query");
	saveAs(*editor, blocked);
	check(queryCount() == before + 3 && query_of(editor.get()).get() == original.get() && original->path() == str(first),
	      "if the file cannot be written, nothing changes");
}

template<class Editor, class Q>
static void testEditor(const std::string &kind, const QString &dir)
{
	testEditor(kind, dir,
		[](Handle<Query> q) -> QDialog * { return q ? new Editor(handle_cast<Q>(q)) : new Editor(); },
		[](QDialog *dlg) { return handle_cast<Query>(static_cast<Editor *>(dlg)->query()); });
}

int main(int argc, char **argv)
{
	QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");

	// Qt records the last folder of its file dialogs in the user's settings: keep the test out of them.
	QTemporaryDir temp;
	QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, temp.filePath(QStringLiteral("settings")));

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	// Settings of its own, so that the test does not depend on the user's profile (see test_protocol_query.cpp).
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

	const QString dir = temp.path();

	testEditor<QueryEditor, Query>("text", dir);
	testEditor<FormantQueryEditor, FormantQuery>("formant", dir);
	testEditor<PitchQueryEditor, PitchQuery>("pitch", dir);
	testEditor<IntensityQueryEditor, IntensityQuery>("intensity", dir);
	testEditor<SpectralMomentsQueryEditor, SpectralMomentsQuery>("spectral", dir);
	testEditor<VoiceQualityQueryEditor, VoiceQualityQuery>("voice", dir);

	auto protocol = std::make_shared<Protocol>(rt, String(R"({
		"name": "Coding", "version": "0.1", "type": "coding_protocol", "separator": "", "layer_index": 1,
		"fields": [{"name": "Schwa", "match_all": "[0-1]", "values": [{"match": "0", "text": "Absent"}, {"match": "1", "text": "Present"}]}]
	})"), Protocol::FromString{});
	testEditor("protocol", dir,
		[&](Handle<Query> q) -> QDialog * {
			return q ? new ProtocolQueryEditor(protocol, q) : new ProtocolQueryEditor(protocol);
		},
		[](QDialog *dlg) { return static_cast<ProtocolQueryEditor *>(dlg)->query(); });

	std::printf("\n%s\n", g_failures ? "FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
