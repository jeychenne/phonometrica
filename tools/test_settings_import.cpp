/***********************************************************************************************************************
 *                                                                                                                    *
 * Copyright (C) 2026 Julien Eychenne                                                                                 *
 *                                                                                                                    *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public  *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any     *
 * later version.                                                                                                     *
 *                                                                                                                    *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more       *
 * details.                                                                                                           *
 *                                                                                                                    *
 * You should have received a copy of the GNU General Public License along with this program. If not, see             *
 * <http://www.gnu.org/licenses/>.                                                                                    *
 *                                                                                                                    *
 * Created: 25/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the settings: choices of the dialogs, import of those of versions before 1.0, reading from         *
 * another thread, and JSON file.                                                                                      *
 *                                                                                                                     *
 * Usage: test_settings_import                                                                                         *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <QSettings>
#include <QStringList>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/phonetizer.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/speech_detector.hpp>
#include <phon/application/tagger.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/settings_import.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const char *what)
{
	std::printf("%-100s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static void clear_settings(Runtime &rt)
{
	Table phon_namespace;
	phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
	rt.add_global("phon", Variant::make(phon_namespace));
}

static const QByteArray GEOMETRY("\x01\xd9\xd0\xcb\x00\x03\xff", 7);

// The file of a version before 1.0, read back from the disk so that the values have lost their types.
static void write_old_file(const QString &path)
{
	QSettings old(path, QSettings::IniFormat);
	old.setValue("align/model_path", QStringLiteral("/data/modèles, {v1}/align.gguf"));
	old.setValue("align/threshold", 0.025);
	old.setValue("align/tags", true);
	old.setValue("align/tag_layers", "pos  lemma");
	old.setValue("align/phone_map", "");
	old.setValue("align/recent_dictionaries", QStringList{ "/a.dict", "/b, c.dict" });
	old.setValue("tag/recent_models", QStringList{ "/one.gguf" });
	old.setValue("phonetize/input", "espeak");
	old.setValue("tag/lemma", false);
	old.setValue("mainwindow/geometry", GEOMETRY);
	old.setValue("pause_detection/vad_min_silence_ms", 150);
	old.setValue("find_silences/speech_label", "talk"); // key of an earlier version, no newer one
	old.setValue("transcribe/vad", true);               // same
	old.setValue("transcribe/vad_min_silence_ms", 999); // an earlier version, but there is a newer value
	old.setValue("transcribe/speakers", 3);             // no longer used
	old.setValue("merge_layers/separator", " ");
}

int main(int, char **argv)
{
	QTemporaryDir dir;
	const auto path = dir.filePath("Phonometrica.conf");
	write_old_file(path);

	Runtime rt;
	clear_settings(rt);
	Settings::initialize(&rt, String(argv[0]));

	std::printf("== Import\n");
	Settings::set_value(String("phonetize"), String("input"), String("dictionary")); // already chosen in the new version
	{
		QSettings old(path, QSettings::IniFormat);
		import_old_settings(old);
	}
	DialogSettings s;
	check(s.value("align/model_path").toString() == QStringLiteral("/data/modèles, {v1}/align.gguf"), "a path");
	check(Settings::get_value(String("align"), String("threshold")).is_number(), "a number has the type of a number");
	check(Settings::get_value(String("align"), String("tags")).is_bool(), "a Boolean has the type of a Boolean");
	check(s.contains("align/phone_map") && s.value("align/phone_map", "x").toString().isEmpty(), "an empty text is a value");
	check(s.value("align/recent_dictionaries").toStringList() == QStringList({ "/a.dict", "/b, c.dict" }), "a list");
	check(s.value("tag/recent_models").toStringList() == QStringList({ "/one.gguf" }), "a list with one item");
	check(QByteArray::fromBase64(s.value("mainwindow/geometry").toString().toLatin1()) == GEOMETRY, "the layout of the window");
	check(s.value("merge_layers/separator").toString() == " ", "a space");
	check(s.value("pause_detection/speech_label").toString() == "talk", "a key of an earlier version is renamed");
	check(s.value("pause_detection/vad_min_silence_ms").toInt() == 150, "unless there is a newer one");
	check(!s.contains("transcribe/speakers") && !s.contains("transcribe/vad"), "the other old keys are left out");
	check(s.value("phonetize/input").toString() == "dictionary", "a choice made since then is kept");

	{
		QSettings old(path, QSettings::IniFormat);
		check(old.contains("align/model_path"), "the old file is left as it is");
		s.remove("align/model_path");
		s.setValue("align/threshold", 0.5);
		import_old_settings(old);
		check(!s.contains("align/model_path") && s.value("align/threshold").toDouble() == 0.5, "the import is done once");
	}

	std::printf("\n== Options of the script functions\n");
	auto align = ForcedAligner::saved_options();
	check(align.confidence_threshold == 0.5, "the threshold of the alignment");
	check(align.tag_layers.size() == 2 && align.tag_layers[1] == "lemma", "the tag layers, separated by any number of spaces");
	check(!Tagger::saved_options().lemma && Tagger::saved_options().pos, "tagging: a saved choice, and a default one");
	check(Transcriber::saved_options().detect_pauses && Transcriber::saved_options().language == "auto", "transcription");
	check(SpeechDetector::saved_options().speech_label == "talk", "pause detection");

	std::printf("\n== Another thread\n");
	Settings::set_value(String("align"), String("dictionary"), String("/dict/français.dict"));
	std::string text;
	double number = 0;
	bool missing = false;
	std::thread([&]() {
		auto v = Settings::value_or(String("align"), String("dictionary"), String());
		text.assign(v.data(), size_t(v.size()));
		number = Settings::value_or(String("align"), String("threshold"), 0.0);
		missing = Settings::value_or(String("align"), String("none"), true);
	}).join();
	check(text == "/dict/français.dict" && number == 0.5 && missing, "it reads the current values");

	std::printf("\n== Values of the wrong type\n");
	Settings::set_value(String("align"), String("threshold"), String("high"));
	check(Settings::value_or(String("align"), String("threshold"), 0.001) == 0.001, "the default value is used");
	Settings::set_value(String("align"), 3);
	check(Settings::value_or(String("align"), String("threshold"), 0.001) == 0.001, "also if a script replaced the category");
	s.setValue("align/threshold", 0.1); // must not throw
	check(!s.contains("align/threshold"), "and the dialogs still work");

	std::printf("\n== JSON\n");
	auto json = rt.to_json(rt.get_global("phon"));
	auto back = rt.from_json(json).to<Table>().get(Variant::make(String("settings"))).to<Table>();
	auto layers = back.get(Variant::make(String("tag"))).to<Table>();
	check(layers.get(Variant::make(String("lemma"))).is_bool(), "the settings are read back from their JSON text");
	bool refused = false;
	try { rt.to_json(Variant::make(std::nan(""))); } catch (std::exception &) { refused = true; }
	check(refused, "a value that JSON cannot represent raises an error");
	check(rt.do_string("1 + 1").to<double>() == 2, "after which the session still works");

	// Nothing is written unless saving is enabled: this test must not touch the settings of the user.
	Settings::save();

	std::printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
	return g_failures != 0;
}
