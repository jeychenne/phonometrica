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
 * Purpose: the Process sound dialog: each command opens it with its own section ticked, mono sounds cannot be mixed   *
 * to mono, the settings become a SoundProcessing, impossible filters are refused with a message, the output names     *
 * describe the processing. With PHON_SCREENSHOT_DIR set, saves pictures of the dialog there.                          *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_process_sound_dialog                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <filesystem>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QElapsedTimer>
#include <sndfile.hh>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/gui/process_sound_dialog.hpp>
#include <phon/gui/sound_view.hpp>
#include <QMenu>
#include <QToolButton>

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static Handle<Sound> make_sound(const fs::path &path, int channels, int rate)
{
	SndfileHandle out(path.string().c_str(), SFM_WRITE, SF_FORMAT_WAV | SF_FORMAT_PCM_16, channels, rate);
	std::vector<float> frames(size_t(rate) * channels / 2, 0.1f);
	out.writef(frames.data(), rate / 2);
	out = SndfileHandle();
	return Handle<Sound>::make(nullptr, String(path.string().c_str()));
}

template<class T>
static T *child(QDialog &dlg, const char *name)
{
	return dlg.findChild<T *>(QString::fromLatin1(name));
}

// The filter response and its description are updated after a short delay.
static void wait(int ms = 300)
{
	QElapsedTimer timer;
	timer.start();
	while (timer.elapsed() < ms)
		QApplication::processEvents(QEventLoop::AllEvents, 50);
}

static void screenshot(QDialog &dlg, const char *name)
{
	auto dir = qgetenv("PHON_SCREENSHOT_DIR");
	if (dir.isEmpty()) return;
	wait();
	dlg.grab().save(QString::fromUtf8(dir) + QStringLiteral("/") + QString::fromLatin1(name));
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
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
	Sound::set_sound_formats();

	auto dir = fs::temp_directory_path() / "phon_test_process_dialog";
	fs::remove_all(dir);
	fs::create_directories(dir);
	auto stereo = make_sound(dir / "speaker.wav", 2, 44100);
	auto mono = make_sound(dir / "mono.wav", 1, 16000);
	using Op = ProcessSoundDialog::Operation;

	{
		ProcessSoundDialog dlg(nullptr, { stereo }, Op::Mono);
		dlg.show();
		check(child<QGroupBox>(dlg, "channels")->isChecked(), "Convert to mono ticks the channel section");
		check(!child<QGroupBox>(dlg, "filter")->isChecked() && !child<QGroupBox>(dlg, "rate")->isChecked(),
		      "and only that one");
		auto p = dlg.processing();
		check(p.channels == SoundProcessing::Channels::Average && p.filters.empty() && p.sample_rate == 0,
		      "processing: average the channels");
		auto path = child<QLineEdit>(dlg, "path")->text();
		check(path.endsWith(QStringLiteral("speaker_mono.wav")), "suggested file: speaker_mono.wav (" + path.toStdString() + ")");
		screenshot(dlg, "mono.png");
	}

	{
		ProcessSoundDialog dlg(nullptr, { stereo }, Op::Filter);
		dlg.show();
		check(child<QGroupBox>(dlg, "filter")->isChecked(), "Filter ticks the filter section");
		auto *type = child<QComboBox>(dlg, "filterType");
		type->setCurrentIndex(type->findData(int(speech::FilterType::BandPass)));
		child<QDoubleSpinBox>(dlg, "f1")->setValue(80);
		child<QDoubleSpinBox>(dlg, "f2")->setValue(8000);
		auto p = dlg.processing();
		check(p.filters.size() == 1 && p.filters[0].type == speech::FilterType::BandPass && p.filters[0].f1 == 80 &&
		      p.filters[0].f2 == 8000, "processing: band-pass 80-8000 Hz");
		check(child<QLineEdit>(dlg, "path")->text().endsWith(QStringLiteral("speaker_bp80-8000.wav")),
		      "the suggested name follows the settings");
		check(child<QLabel>(dlg, "error")->text().isEmpty(), "no error");
		screenshot(dlg, "filter.png");

		// With resampling to 16 kHz, the filter runs at 16 kHz: 8000 Hz is the Nyquist frequency.
		child<QGroupBox>(dlg, "rate")->setChecked(true);
		child<QComboBox>(dlg, "rateCombo")->setCurrentText(QStringLiteral("16000"));
		auto error = child<QLabel>(dlg, "error")->text();
		check(error.contains(QStringLiteral("Nyquist")), "a band beyond the new Nyquist frequency is refused (" +
		      error.toStdString() + ")");
		QPushButton *ok = nullptr;
		for (auto *b : dlg.findChildren<QPushButton *>())
			if (b->text() == QStringLiteral("Process")) ok = b;
		check(ok && !ok->isEnabled(), "and the Process button is disabled");
		screenshot(dlg, "filter_error.png");

		child<QDoubleSpinBox>(dlg, "f2")->setValue(5000);
		check(child<QLabel>(dlg, "error")->text().isEmpty() && ok->isEnabled(), "a band that fits is accepted");
		check(child<QLineEdit>(dlg, "path")->text().endsWith(QStringLiteral("speaker_16k_bp80-5000.wav")),
		      "suggested name: speaker_16k_bp80-5000.wav");
		check(child<QLabel>(dlg, "summary")->text().contains(QStringLiteral("16 kHz")), "the summary shows the new rate");
		wait();
		auto info = child<QLabel>(dlg, "filterInfo")->text();
		check(info.contains(QStringLiteral("taps")), "the filter length is shown (" + info.toStdString() + ")");

		// A path typed by the user is kept when the settings change.
		child<QLineEdit>(dlg, "path")->setText(QString::fromStdString((dir / "mine.wav").string()));
		child<QDoubleSpinBox>(dlg, "f2")->setValue(4000);
		check(child<QLineEdit>(dlg, "path")->text().endsWith(QStringLiteral("mine.wav")), "a path typed by the user is kept");
	}

	{
		ProcessSoundDialog dlg(nullptr, { mono }, Op::Mono);
		dlg.show();
		auto *channels = child<QGroupBox>(dlg, "channels");
		check(!channels->isEnabled() && !channels->isChecked(), "a mono sound cannot be converted to mono");
		check(channels->title().contains(QStringLiteral("already mono")), "and the section says why");
		screenshot(dlg, "already_mono.png");
	}

	{
		ProcessSoundDialog dlg(nullptr, { stereo, mono }, Op::Resample);
		dlg.show();
		check(child<QGroupBox>(dlg, "rate")->isChecked(), "Resample ticks the sample rate section");
		check(child<QGroupBox>(dlg, "channels")->isEnabled(), "a batch with a stereo sound can be mixed to mono");
		child<QComboBox>(dlg, "rateCombo")->setCurrentText(QStringLiteral("22050"));
		auto a = dlg.outputPath(*stereo), b = dlg.outputPath(*mono);
		std::string sa(a.data(), size_t(a.size())), sb(b.data(), size_t(b.size()));
		check(sa.ends_with("speaker_22.05k.wav") && sb.ends_with("mono_22.05k.wav"),
		      "batch: one file per sound, named after its source");
		screenshot(dlg, "batch.png");
	}

	// The Process sound menu of sound views: Convert to mono is disabled for a mono sound, and says why.
	for (auto &sound : { stereo, mono })
	{
		sound->open();
		SoundView view(sound);
		view.resize(1200, 500);
		view.show();
		QApplication::processEvents();
		// Process sound is a submenu of the "…" (More commands) menu, not a button of its own.
		bool toolbar_button = false;
		QMenu *process = nullptr;
		for (auto *b : view.findChildren<QToolButton *>())
		{
			if (b->text().contains(QStringLiteral("Process"))) toolbar_button = true;
			if (b->toolTip() == QStringLiteral("More commands") && b->menu())
				for (auto *a : b->menu()->actions())
					if (a->menu() && a->text() == QStringLiteral("Process sound")) process = a->menu();
		}
		check(!toolbar_button, "no Process button in the toolbar");
		QAction *to_mono = nullptr;
		if (process)
			for (auto *a : process->actions())
				if (a->text() == QStringLiteral("Convert to mono...")) to_mono = a;
		bool is_mono = sound->is_mono();
		check(process && process->menuAction()->isEnabled() && to_mono && to_mono->isEnabled() == !is_mono,
		      is_mono ? "sound view of a mono sound: More > Process sound, Convert to mono disabled"
		              : "sound view of a stereo sound: More > Process sound, with Convert to mono");
		if (is_mono && to_mono)
			check(to_mono->toolTip().contains(QStringLiteral("already mono")), "and its tooltip says why");
	}

	// The whole command: the dialog is accepted as it opens, the sound is processed on a thread of its own and the new
	// file is added to the project.
	{
		QTimer::singleShot(200, [&]() {
			if (auto *dlg = qobject_cast<ProcessSoundDialog *>(QApplication::activeModalWidget()))
			{
				dlg->findChild<QGroupBox *>(QStringLiteral("rate"))->setChecked(true);
				dlg->findChild<QComboBox *>(QStringLiteral("rateCombo"))->setCurrentText(QStringLiteral("16000"));
				for (auto *b : dlg->findChildren<QPushButton *>())
					if (b->text() == QStringLiteral("Process")) b->click();
			}
		});
		int count = processSounds(nullptr, { stereo }, Op::Mono);
		auto expected = dir / "speaker_16k_mono.wav";
		check(count == 1 && fs::exists(expected), "processSounds writes the file");
		auto &files = Project::get()->files();
		check(files.find(String(expected.string().c_str())) != files.end(), "and adds it to the project");
		SndfileHandle in(expected.string().c_str());
		check(in.channels() == 1 && in.samplerate() == 16000, "16 kHz mono");
	}

	fs::remove_all(dir);

	if (g_failures)
	{
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all tests passed\n");
	return 0;
}
