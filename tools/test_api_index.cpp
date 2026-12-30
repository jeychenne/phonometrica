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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the index of the script API: every function that a script can call is described with its types,    *
 * and nothing is described that does not exist. The main window is created, since it registers some of the functions. *
 * With --results, the functions whose result is not known are listed too.                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QCheckBox>
#include <QComboBox>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/api_index.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/definitions.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/preferences_dialog.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::printf("Usage: test_api_index <folder std> [--results]\n");
		return 2;
	}

	// Settings of its own.
	QTemporaryDir home;
	QDir(home.path()).mkpath(QStringLiteral(".config"));
	QDir(home.path()).mkpath(QStringLiteral(".local/share"));
	qputenv("HOME", home.path().toLocal8Bit());
	qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral(".config")).toLocal8Bit());
	qputenv("XDG_DATA_HOME", home.filePath(QStringLiteral(".local/share")).toLocal8Bit());
	qputenv("PHON_GUI_SMOKE", "1");

	QApplication app(argc, argv);
	// As in phon/phonometrica.cpp, but the scripts of the application are read from their folder.
	const QString scripts = QString::fromLocal8Bit(argv[1]);
	Settings::load_script = [scripts](const String &name) -> String {
		QFile file(QStringLiteral("%1/%2.phon").arg(scripts, QString::fromUtf8(name.data(), (int) name.size())));
		(void) file.open(QIODevice::ReadOnly);
		auto bytes = file.readAll();
		return String(bytes.constData(), bytes.size());
	};
	Runtime rt;
	rt.add_global("phon", Variant::make(Table()));
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));
	Settings::read();
	// The folder that contains the settings folder does not exist in the new home (Library/Application Support on macOS).
	QDir().mkpath(QString::fromUtf8(filesystem::application_directory().data()));
	run_script(rt, initialize);
	run_script(rt, signal);
	Theme::instance().initialize(app);
	{
		MainWindow window(rt);
		Settings::post_initialize();
		window.postInitialize();

		// The preference about the metadata of TextGrids, checked here because this test has the settings.
		{
			auto stored = [] {
				return Settings::value_or(String(Annotation::METADATA_SETTING[0]), String(Annotation::METADATA_SETTING[1]), false);
			};
			bool before = stored();
			for (bool value : { true, false })
			{
				PreferencesDialog dialog(&window);
				auto *box = dialog.findChild<QCheckBox *>(QStringLiteral("textgrid_metadata"));
				check(box && box->isChecked() == (value ? before : true), "preferences: the current choice for the metadata of TextGrids");
				box->setChecked(value);
				static_cast<QDialog &>(dialog).accept();
				check(stored() == value, "and the new one");
			}
		}

		// The default format of data tables: XLSX until the user chooses CSV.
		for (bool csv : { true, false })
		{
			PreferencesDialog dialog(&window);
			auto *box = dialog.findChild<QComboBox *>(QStringLiteral("table_format"));
			check(box && box->currentIndex() == (csv ? 0 : 1) && prefersCsvTables() == !csv, "preferences: the current format of data tables");
			if (csv && qEnvironmentVariableIsSet("PHON_TEST_IMAGES"))
			{
				dialog.show();
				app.processEvents();
				dialog.grab().save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/preferences.png");
				dialog.hide();
			}
			box->setCurrentIndex(csv ? 1 : 0);
			static_cast<QDialog &>(dialog).accept();
			check(prefersCsvTables() == csv, "and the new one");
		}

		const ApiIndex &index = ApiIndex::instance();
		auto mismatches = index.mismatches();
		for (const auto &m : mismatches)
			std::printf("%s\n", m.c_str());
		check(mismatches.empty(), "the descriptions correspond to the functions of the application");

		// The types of the results come from the registered functions.
		auto result_of = [&index](const char *name) {
			const ApiEntry *e = index.find(name);
			return e && !e->versions.empty() ? e->versions[0].result : std::string("-");
		};
		check(result_of("get_event_text") == "String", "result: a text");
		check(result_of("get_duration") == "-" && result_of("get_mean_pitch") == "Float", "result: a number");
		check(result_of("append") == "Null", "result: none");
		check(result_of("get_event") == "Event", "result: a type of the application");
		check(result_of("get_sound") == "Sound" && index.find("get_sound")->versions[0].nullable, "result: a value or null");
		check(result_of("pop") == "", "result: not known");

		// Pages: each version has its own.
		const ApiEntry *length = index.find("len");
		bool text = false, list = false;
		for (const auto &v : length->versions)
		{
			text = text || (v.parameters[0].type == "String" && v.page == "scripting/api/string#len");
			list = list || (v.parameters[0].type == "List" && v.page == "scripting/api/list#len");
		}
		check(text && list, "pages of the versions of a function");
		for (const auto &e : index.entries())
			if (e.page.empty() || e.description.empty())
				check(false, e.name + " has a page and a description");

		// Options and fields.
		auto has_option = [&index](const char *function, const char *option) {
			for (const auto &o : index.find(function)->options)
				if (o.name == option)
					return !o.description.empty();
			return false;
		};
		check(has_option("fit", "rho") && has_option("get_mean_pitch", "min_pitch") && has_option("to_csv", "separator"), "options");
		auto field_type = [&index](const char *type, const char *field) {
			for (const auto &f : index.fields(type))
				if (f.name == field)
					return f.description.empty() ? "no description" : f.type;
			return std::string("-");
		};
		for (auto [type, field, expected] : std::initializer_list<std::array<const char *, 3>>{
		         { "Annotation", "sound", "Sound" }, { "Annotation", "path", "String" }, { "Model", "aic", "Float" }, { "Error", "message", "String" } })
		{
			std::string actual = field_type(type, field);
			check(actual == expected, std::string("field ") + type + "." + field + " (" + actual + ")");
		}
		if (argc > 2 && std::strcmp(argv[2], "--results") == 0)
			for (const auto &e : index.entries())
				for (const auto &v : e.versions)
					if (v.result.empty())
						std::printf("? %s\n", v.signature.c_str());
		if (argc > 2)
			for (const auto &e : index.entries())
				if (e.kind == ApiKind::Type)
					for (const auto &f : index.fields(e.name))
						std::printf("> %s.%s : %s%s\n", e.name.c_str(), f.name.c_str(), f.type.c_str(), f.description.empty() ? " (no description)" : "");
	}
	Project::destroy();
	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d test(s) failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
