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
 * describe the processing; the amplitude section; the new sound is listed after its source. The Anonymize dialog: the *
 * selection or labelled intervals, the method, the names of the copies, and the whole command, whose copies are added *
 * to the project and bound. With PHON_SCREENSHOT_DIR set, saves pictures of the dialogs there.                        *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_process_sound_dialog                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QTimer>
#include <QElapsedTimer>
#include <sndfile.hh>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/gui/process_sound_dialog.hpp>
#include <phon/gui/anonymize_dialog.hpp>
#include <phon/application/annotation.hpp>
#include <QListWidget>
#include <QRadioButton>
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
		ProcessSoundDialog dlg(nullptr, { stereo }, Op::Amplitude);
		dlg.show();
		check(child<QGroupBox>(dlg, "gain")->isChecked() && !child<QGroupBox>(dlg, "filter")->isChecked(),
		      "Change amplitude ticks the amplitude section only");
		auto *mode = child<QComboBox>(dlg, "gainMode");
		auto *value = child<QDoubleSpinBox>(dlg, "gainValue");
		mode->setCurrentIndex(mode->findData(int(GainSpec::Mode::Decibels)));
		value->setValue(6);
		auto p = dlg.processing();
		check(p.gain.mode == GainSpec::Mode::Decibels && p.gain.value == 6, "processing: +6 dB");
		check(child<QLineEdit>(dlg, "path")->text().endsWith(QStringLiteral("speaker_+6dB.wav")), "suggested name: speaker_+6dB.wav");
		mode->setCurrentIndex(mode->findData(int(GainSpec::Mode::Peak)));
		value->setValue(-1);
		p = dlg.processing();
		check(p.gain.mode == GainSpec::Mode::Peak && std::abs(p.gain.value - 0.8913) < 1e-4, "peak at -1 dB FS is 0.891");
		check(child<QLabel>(dlg, "summary")->text().contains(QStringLiteral("scale the peak")), "the summary says it");
		check(child<QLineEdit>(dlg, "path")->text().endsWith(QStringLiteral("speaker_peak-1dB.wav")), "suggested name: speaker_peak-1dB.wav");
		mode->setCurrentIndex(mode->findData(int(GainSpec::Mode::Decibels)));
		check(value->value() == 6, "each mode keeps its own value");
		screenshot(dlg, "amplitude.png");
	}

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
		ProcessSoundDialog dlg(nullptr, { stereo }, Op::Restore);
		dlg.show();
		auto *offset = child<QCheckBox>(dlg, "dcOffset");
		auto *hum = child<QCheckBox>(dlg, "hum");
		check(offset->isChecked() && hum->isChecked() && !child<QGroupBox>(dlg, "filter")->isChecked(),
		      "Remove DC offset and hum ticks both, and nothing else");
		auto *frequency = child<QComboBox>(dlg, "humFrequency");
		frequency->setCurrentIndex(frequency->findData(60.0));
		child<QDoubleSpinBox>(dlg, "humMax")->setValue(2000);
		auto p = dlg.processing();
		check(p.remove_dc_offset && p.hum && p.hum->frequency == 60 && p.hum->max_frequency == 2000 && p.filters.empty(),
		      "processing: offset, hum at 60 Hz up to 2000 Hz");
		check(child<QLineEdit>(dlg, "path")->text().endsWith(QStringLiteral("speaker_nodc_nohum60.wav")),
		      "suggested name: speaker_nodc_nohum60.wav");
		check(child<QLabel>(dlg, "summary")->text().contains(QStringLiteral("remove the hum at 60 Hz")), "the summary says it");
		check(child<QLabel>(dlg, "error")->text().isEmpty(), "no error");
		check(child<QLabel>(dlg, "humInfo")->isVisible(), "the warning about acoustic measurements is shown");
		screenshot(dlg, "restoration.png");
		hum->setChecked(false);
		p = dlg.processing();
		check(p.remove_dc_offset && !p.hum && !child<QLabel>(dlg, "humInfo")->isVisible(), "the offset alone");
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

	// The new file is listed right after its source, not at the end of the folder.
	{
		auto *project = Project::get();
		auto str = [](const fs::path &p) { return String(p.string().c_str()); };
		make_sound(dir / "a.wav", 2, 44100);
		make_sound(dir / "b.wav", 2, 44100);
		project->import_file(str(dir / "a.wav"));
		project->import_file(str(dir / "b.wav"));
		auto names = [&](const Directory &folder) {
			std::string text;
			for (auto &elem : folder)
			{
				auto label = elem->label();
				text += (text.empty() ? "" : " ") + std::string(label.data(), size_t(label.size()));
			}
			return text;
		};
		auto run = [&](const char *source) {
			QTimer::singleShot(200, [&]() {
				if (auto *dlg = qobject_cast<ProcessSoundDialog *>(QApplication::activeModalWidget()))
					for (auto *b : dlg->findChildren<QPushButton *>())
						if (b->text() == QStringLiteral("Process")) b->click();
			});
			return processSounds(nullptr, { handle_cast<Sound>(project->get(str(dir / source))) }, Op::Mono);
		};
		check(run("a.wav") == 1 && names(*project->corpus()) == "a a_mono b", "the new sound follows its source (" +
		      names(*project->corpus()) + ")");
		check(run("b.wav") == 1 && names(*project->corpus()) == "a a_mono b b_mono", "also when the source is the last file (" +
		      names(*project->corpus()) + ")");

		// In a subfolder.
		auto folder = Handle<Directory>::make(project->corpus().get(), String("sub"));
		project->corpus()->append(folder);
		make_sound(dir / "c.wav", 2, 44100);
		make_sound(dir / "d.wav", 2, 44100);
		project->add_file(str(dir / "c.wav"), folder, FileType::CorpusFile, true);
		project->add_file(str(dir / "d.wav"), folder, FileType::CorpusFile, true);
		auto copy = [&] {
			run("c.wav");
			return project->get(str(dir / "c_mono.wav"));
		}();
		check(names(*folder) == "c c_mono d" && copy && copy->parent() == folder.get(),
		      "and in the folder of its source (" + names(*folder) + ")");
		check(!project->add_derived_file(str(dir / "c_mono.wav"), *project->get(str(dir / "d.wav"))) &&
		      names(*folder) == "c c_mono d", "a file that is already in the project stays where it is");

		// A copy in another folder of the disk.
		auto &corpus = project->corpus();
		auto subfolder = [](const Handle<Directory> &parent, const char *name) {
			auto result = Handle<Directory>::make(parent.get(), String(name));
			parent->append(result);
			return result;
		};
		auto place = [&](const fs::path &path, const char *source) {
			fs::create_directories(path.parent_path());
			make_sound(path, 1, 16000);
			auto doc = project->add_derived_file(str(path), *project->get(str(dir / source)));
			return doc ? doc->parent() : nullptr;
		};
		auto is_last = [](const Directory *folder, const char *label) {
			return folder && (*(folder->end() - 1))->label() == String(label);
		};
		auto speakers = subfolder(corpus, "speakers"), s1 = subfolder(speakers, "s1"), clean = subfolder(speakers, "clean"),
		     clean_s1 = subfolder(clean, "s1"), renamed = subfolder(corpus, "My recordings");
		fs::create_directories(dir / "speakers/s1");
		fs::create_directories(dir / "extra");
		for (auto name : { "speakers/s1/e.wav", "speakers/s1/f.wav" })
		{
			make_sound(dir / name, 2, 44100);
			project->add_file(str(dir / name), s1, FileType::CorpusFile, true);
		}
		make_sound(dir / "extra/g.wav", 2, 44100);
		project->add_file(str(dir / "extra/g.wav"), renamed, FileType::CorpusFile, true);

		check(place(dir / "speakers/clean/s1/e1.wav", "speakers/s1/e.wav") == clean_s1.get(),
		      "another folder: the folder with the same name and position, even empty");
		check(place(dir / "speakers/e2.wav", "speakers/s1/e.wav") == speakers.get(), "another folder: the parent folder");
		auto *place3 = place(dir / "extra/e3.wav", "speakers/s1/e.wav");
		check(place3 == renamed.get() && names(*renamed) == "g e3", "another folder: the one that lists its files, whatever its name");
		auto *place4 = place(dir / "elsewhere/e4.wav", "speakers/s1/e.wav");
		check(place4 == corpus.get() && is_last(place4, "e4"), "another folder that is not in the project: the end of the corpus");
		auto *place5 = place(dir / "speakers/s1/new/e5.wav", "speakers/s1/e.wav");
		check(place5 == corpus.get() && is_last(place5, "e5"), "also for a new subfolder of the folder of the source");
		check(place(dir / "speakers/s1/../s1/e6.wav", "speakers/s1/e.wav") == s1.get() && names(*s1) == "e e6 f",
		      "the same folder written in another way: after the source");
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

	// ── Anonymize ──
	auto click = [](QDialog *dlg, const QString &text) {
		for (auto *b : dlg->findChildren<QPushButton *>())
			if (b->text() == text) { b->click(); return true; }
		return false;
	};
	auto ok_button = [](QDialog &dlg) -> QPushButton * {
		for (auto *b : dlg.findChildren<QPushButton *>())
			if (b->text() == QStringLiteral("Anonymize")) return b;
		return nullptr;
	};

	{
		// A sound alone, with a selection.
		AnonymizeDialog dlg(nullptr, AnonymizeItem { stereo, {} }, TimeSpan { 0.1, 0.2 }, -1);
		dlg.show();
		wait();
		check(dlg.useSelection() && child<QRadioButton>(dlg, "useSelection")->isChecked(), "anonymize: the selection is offered first");
		QString problem;
		auto spans = dlg.spans(AnonymizeItem { stereo, {} }, nullptr, &problem);
		check(spans.size() == 1 && spans[0].start == 0.1 && spans[0].end == 0.2, "anonymize: the parts are the selection");
		check(!child<QGroupBox>(dlg, "annotation"), "anonymize: no annotation section without an annotation");
		check(child<QLabel>(dlg, "names")->text().contains(QStringLiteral("speaker_anon.wav")),
		      "anonymize: the copy is speaker_anon.wav (" + child<QLabel>(dlg, "names")->text().toStdString() + ")");
		check(ok_button(dlg) && ok_button(dlg)->isEnabled(), "anonymize: the button is enabled");
		auto *method = child<QComboBox>(dlg, "method");
		method->setCurrentIndex(method->findData(int(AnonymizationSpec::Method::Formula)));
		child<QLineEdit>(dlg, "formula")->setText(QStringLiteral("0.1 * sin(2*pi*f*t)"));
		wait();
		auto error = child<QLabel>(dlg, "error")->text();
		check(error.contains(QStringLiteral("formula")) && !ok_button(dlg)->isEnabled(),
		      "anonymize: an invalid formula is refused (" + error.toStdString() + ")");
		child<QLineEdit>(dlg, "formula")->setText(QStringLiteral("0.1 * sin(2*pi*440*t)"));
		wait();
		check(ok_button(dlg)->isEnabled() && dlg.spec().formula == "0.1 * sin(2*pi*440*t)", "anonymize: a valid formula");
		screenshot(dlg, "anonymize_selection.png");
	}

	{
		AnonymizeDialog dlg(nullptr, AnonymizeItem { stereo, {} }, TimeSpan(), -1);
		dlg.show();
		wait();
		check(!ok_button(dlg)->isEnabled() && !child<QLabel>(dlg, "error")->text().isEmpty(),
		      "anonymize: nothing to do without a selection or an annotation");
	}

	// An annotation bound to the sound, with a layer that marks the parts.
	auto write_textgrid = [&](const fs::path &path, bool with_marks) {
		std::ofstream tg(path);
		tg << "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 0.5\ntiers? <exists>\nsize = "
		   << (with_marks ? 2 : 1) << "\nitem []:\n"
		   << "    item [1]:\n        class = \"IntervalTier\"\n        name = \"words\"\n        xmin = 0\n        xmax = 0.5\n"
		      "        intervals: size = 3\n"
		      "        intervals [1]:\n            xmin = 0\n            xmax = 0.1\n            text = \"I'm\"\n"
		      "        intervals [2]:\n            xmin = 0.1\n            xmax = 0.3\n            text = \"Julien\"\n"
		      "        intervals [3]:\n            xmin = 0.3\n            xmax = 0.5\n            text = \"\"\n";
		if (with_marks)
			tg << "    item [2]:\n        class = \"IntervalTier\"\n        name = \"anon\"\n        xmin = 0\n        xmax = 0.5\n"
			      "        intervals: size = 3\n"
			      "        intervals [1]:\n            xmin = 0\n            xmax = 0.1\n            text = \"\"\n"
			      "        intervals [2]:\n            xmin = 0.1\n            xmax = 0.3\n            text = \"name\"\n"
			      "        intervals [3]:\n            xmin = 0.3\n            xmax = 0.5\n            text = \"\"\n";
	};
	write_textgrid(dir / "speaker.TextGrid", true);
	auto annot = Handle<Annotation>::make(nullptr, String((dir / "speaker.TextGrid").string().c_str()));
	annot->open();
	annot->set_sound(stereo, false);
	auto other_sound = make_sound(dir / "other.wav", 1, 16000);
	write_textgrid(dir / "other.TextGrid", false);
	auto other = Handle<Annotation>::make(nullptr, String((dir / "other.TextGrid").string().c_str()));
	other->open();
	other->set_sound(other_sound, false);

	{
		AnonymizeDialog dlg(nullptr, AnonymizeItem { stereo, annot }, TimeSpan(), 0);
		dlg.show();
		wait();
		auto *layer = child<QComboBox>(dlg, "layer");
		check(!dlg.useSelection() && child<QRadioButton>(dlg, "useLayer")->isChecked(), "anonymize: no selection, labelled intervals");
		check(layer && layer->currentText().endsWith(QStringLiteral("anon")), "anonymize: the layer named anon is chosen (" +
		      (layer ? layer->currentText().toStdString() : std::string()) + ")");
		intptr_t index = -1;
		auto spans = dlg.spans(AnonymizeItem { stereo, annot }, &index, nullptr);
		check(index == 1 && spans.size() == 1 && spans[0].start == 0.1 && spans[0].end == 0.3, "anonymize: one part, 0.1-0.3 s");
		check(child<QLabel>(dlg, "parts")->text().startsWith(QStringLiteral("1 part")), "anonymize: the parts are counted");
		check(child<QGroupBox>(dlg, "annotation") && dlg.writeAnnotation(), "anonymize: a copy of the annotation by default");
		check(child<QLabel>(dlg, "names")->text().contains(QStringLiteral("speaker_anon.TextGrid")), "anonymize: and its name");
		screenshot(dlg, "anonymize_layer.png");

		auto *match = child<QComboBox>(dlg, "match");
		match->setCurrentIndex(match->findData(int(LabelMatch::Equals)));
		child<QLineEdit>(dlg, "pattern")->setText(QStringLiteral("zzz"));
		wait();
		check(!ok_button(dlg)->isEnabled() && child<QLabel>(dlg, "error")->text().contains(QStringLiteral("no label matches")),
		      "anonymize: no matching label, nothing to do");
		match->setCurrentIndex(match->findData(int(LabelMatch::NonEmpty)));
	}

	{
		AnonymizeDialog dlg(nullptr, { AnonymizeItem { stereo, annot }, AnonymizeItem { other_sound, other } });
		dlg.show();
		wait();
		auto parts = child<QLabel>(dlg, "parts")->text();
		check(parts.contains(QStringLiteral("in 1 file.")) && parts.contains(QStringLiteral("other.TextGrid")),
		      "anonymize, batch: the file without the layer is skipped (" + parts.toStdString() + ")");
		check(ok_button(dlg)->isEnabled(), "anonymize, batch: the other is anonymized");
		child<QListWidget>(dlg, "files")->item(0)->setCheckState(Qt::Unchecked);
		wait();
		check(!ok_button(dlg)->isEnabled(), "anonymize, batch: unticking the only file with parts leaves nothing to do");
		screenshot(dlg, "anonymize_batch.png");
	}

	// The whole command: copies written, added to the project and bound.
	{
		QTimer::singleShot(200, [&]() {
			if (auto *dlg = qobject_cast<AnonymizeDialog *>(QApplication::activeModalWidget()))
			{
				auto *method = dlg->findChild<QComboBox *>(QStringLiteral("method"));
				method->setCurrentIndex(method->findData(int(AnonymizationSpec::Method::Silence)));
				wait();
				click(dlg, QStringLiteral("Anonymize"));
			}
			// The summary that follows.
			QTimer::singleShot(400, [&]() {
				if (auto *box = QApplication::activeModalWidget(); box && !qobject_cast<AnonymizeDialog *>(box))
					box->close();
			});
		});
		int count = anonymizeFromView(nullptr, stereo, annot, TimeSpan(), 1);
		auto sound_path = dir / "speaker_anon.wav", annot_path = dir / "speaker_anon.TextGrid";
		check(count == 1 && fs::exists(sound_path) && fs::exists(annot_path), "anonymizeFromView writes both copies");
		auto &files = Project::get()->files();
		auto it = files.find(String(annot_path.string().c_str()));
		auto *copy = (it != files.end()) ? dynamic_cast<Annotation *>(it->second.get()) : nullptr;
		check(copy && files.find(String(sound_path.string().c_str())) != files.end(), "and adds them to the project");
		auto &corpus = Project::get()->corpus();
		check(corpus->size() >= 2 && copy && copy->parent() == corpus.get(), "a copy whose source is in no folder is in the corpus");
		check(copy && copy->has_sound() && copy->sound()->path() == String(sound_path.string().c_str()),
		      "the copy of the annotation is bound to the copy of the sound");
		if (copy)
		{
			copy->open();
			check(copy->get_event(0, 1).text == "xxx" && copy->get_event(1, 1).text == "name",
			      "the word is replaced, the mark is kept");
		}
		SndfileHandle in(sound_path.string().c_str());
		std::vector<double> frames(size_t(in.frames()) * 2);
		in.readf(frames.data(), in.frames());
		check(frames[size_t(0.2 * 44100) * 2] == 0 && std::abs(frames[size_t(0.4 * 44100) * 2] - 0.1) < 1e-3,
		      "silence inside the part, the signal elsewhere");
	}

	// The "…" menu of sound views offers Anonymize.
	{
		SoundView view(stereo);
		view.show();
		QApplication::processEvents();
		QAction *anonymize = nullptr;
		for (auto *b : view.findChildren<QToolButton *>())
			if (b->toolTip() == QStringLiteral("More commands") && b->menu())
				for (auto *a : b->menu()->actions())
					if (a->text() == QStringLiteral("Anonymize...")) anonymize = a;
		check(anonymize && anonymize->isEnabled(), "sound view: More > Anonymize...");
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
