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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the number of speakers in the Transcribe audio dialog (phon/gui/transcribe_dialog.cpp): with 2 or more,    *
 * pause detection and splitting at pauses are forced on and come back as the user left them with 1, the speaker      *
 * model is required, and the options carry the speakers. Run offscreen, with HOME and the XDG folders pointing to a   *
 * scratch folder (see CMakeLists.txt), so that the user's settings and models are not touched.                        *
 *                                                                                                                     *
 *     test_transcribe_dialog [SCREENSHOT.png]                                                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <filesystem>
#include <string>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/speaker_embedder.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/model_download.hpp>
#include <phon/gui/transcribe_dialog.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

int main(int argc, char **argv)
{
	// The test deletes and fakes the speaker model: the models folder (and the settings) must never be the user's,
	// even when the test is run by hand rather than by ctest (which also redirects them).
	QStandardPaths::setTestModeEnabled(true);
#ifdef Q_OS_MACOS
	// The test mode has no effect on macOS if HOME is not the user's real home folder, as with ctest: Qt looks for HOME
	// in a path that the system gives without it. Only this variable moves the user's Library folder.
	QTemporaryDir home;
	qputenv("CFFIXED_USER_HOME", home.path().toUtf8());
#endif
	QApplication app(argc, argv);
	QApplication::setOrganizationName(QStringLiteral("phonometrica-test"));
	QApplication::setApplicationName(QStringLiteral("test_transcribe_dialog"));
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

	// No speaker model yet.
	const auto model = TranscribeDialog::speakerModel();
	const auto model_path = QDir(ModelDownloadDialog::modelDirectory()).filePath(model.file_name);
#ifdef Q_OS_MACOS
	// Without symbolic links: macOS gives /tmp for /private/tmp.
	auto canonical = [](const QString &path) {
		return QString::fromStdU16String(std::filesystem::weakly_canonical(path.toStdU16String()).u16string());
	};
	if (!canonical(model_path).startsWith(canonical(home.path()) + '/'))
	{
		std::printf("Stopped: the test would delete %s\n", qPrintable(model_path));
		return 1;
	}
#endif
	QFile::remove(model_path);

	// Earlier versions remembered the number of speakers: the dialog now ignores it and opens with one.
	Settings::set_value(String("transcribe"), String("speakers"), 3);

	{
		// Opened from a sound view whose sound is no longer in the project: that sound is offered, not another one.
		auto sound = Handle<Sound>::make(nullptr, String("/nowhere/not_in_project.wav"));
		TranscribeDialog preset(nullptr);
		check(!preset.sound(), "the project has no sound to choose");
		preset.setSound(sound);
		check(preset.sound().get() == sound.get(), "the dialog opens with the sound it is given, even outside the project");
	}

	TranscribeDialog dlg(nullptr);
	dlg.show();
	QApplication::processEvents();
	auto *speakers = dlg.findChild<QSpinBox *>(QStringLiteral("speakers"));
	auto *pauses = dlg.findChild<QGroupBox *>(QStringLiteral("pauses"));
	auto *split = dlg.findChild<QCheckBox *>(QStringLiteral("split_at_pauses"));
	auto *status = dlg.findChild<QLabel *>(QStringLiteral("speaker_model_status"));
	if (!speakers || !pauses || !split || !status)
	{
		std::printf("widgets not found\n");
		return 1;
	}

	auto *hesitations = dlg.findChild<QCheckBox *>(QStringLiteral("keep_hesitations"));
	check(hesitations != nullptr, "the dialog has a \"Keep hesitations\" check box");
	if (hesitations)
	{
		hesitations->setChecked(true);
		const bool on = dlg.options().keep_hesitations;
		hesitations->setChecked(false);
		check(on && !dlg.options().keep_hesitations, "the options follow \"Keep hesitations\"");
		hesitations->setChecked(true);
	}

	if (!SpeakerEmbedder::available())
	{
		check(!speakers->isEnabled() && speakers->value() == 1, "without ggml: one speaker, the spin box disabled");
		check(dlg.options().n_speakers == 1, "without ggml: the options have one speaker");
		std::printf("\n%s\n", g_failures == 0 ? "transcribe dialog: all tests passed" : "transcribe dialog: SOME TESTS FAILED");
		return g_failures == 0 ? 0 : 1;
	}

	check(speakers->value() == 1 && pauses->isCheckable() && !status->isVisible(),
	      "one speaker on opening, whatever was saved: pause detection optional, no speaker model row");

	// The user's own choices: no pause detection, no splitting.
	pauses->setChecked(false);
	split->setChecked(false);

	speakers->setValue(2);
	QApplication::processEvents();
	auto opts = dlg.options();
	check(!pauses->isCheckable() && split->isChecked() && !split->isEnabled(),
	      "two speakers: pause detection and splitting at pauses forced on");
	check(opts.n_speakers == 2 && opts.detect_pauses && opts.split_at_pauses, "the options have 2 speakers and pauses");
	check(status->isVisible() && status->text().contains(QStringLiteral("Not downloaded")) &&
	      opts.speaker_model_path.empty(), "the speaker model is not downloaded yet");
	bool hint = false;
	for (auto *label : dlg.findChildren<QLabel *>())
		hint = hint || (label->isVisible() && label->text().contains(QStringLiteral("transcription - Speaker 1")) &&
		                label->text().contains(QStringLiteral("transcription - Speaker 2")));
	check(hint, "the names of the speakers' layers are shown");
	auto *forced_hint = dlg.findChild<QLabel *>(QStringLiteral("pauses_forced_hint"));
	check(forced_hint && forced_hint->isVisible(), "two speakers: a note says why the pause options are locked on");

	speakers->setValue(1);
	QApplication::processEvents();
	check(pauses->isCheckable() && !pauses->isChecked() && split->isEnabled() && !split->isChecked() &&
	      !dlg.options().detect_pauses, "back to one speaker: the user's choices come back");
	check(forced_hint && !forced_hint->isVisible(), "back to one speaker: the note is hidden");

	// A model file of the right size counts as downloaded.
	QDir().mkpath(ModelDownloadDialog::modelDirectory());
	{
		QFile f(model_path);
		f.open(QIODevice::WriteOnly);
		f.resize(model.size);
	}
	speakers->setValue(3);
	QApplication::processEvents();
	opts = dlg.options();
	check(status->text().contains(QStringLiteral("downloaded")) && !opts.speaker_model_path.empty() &&
	      opts.n_speakers == 3, "with the model downloaded, the options point to it");
	check(String(opts.speaker_prefix) == String("Speaker "), "speaker layers are named \"Speaker <i>\"");

	if (argc > 1)
	{
		dlg.grab().save(QString::fromLocal8Bit(argv[1]));
		std::printf("screenshot: %s\n", argv[1]);
	}
	QFile::remove(model_path);

	std::printf("\n%s\n", g_failures == 0 ? "transcribe dialog: all tests passed" : "transcribe dialog: SOME TESTS FAILED");
	return g_failures == 0 ? 0 : 1;
}
