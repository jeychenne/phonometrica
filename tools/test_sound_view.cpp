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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of sound views (SoundView, phon/gui/sound_view.cpp), offscreen.                                       *
 *                                                                                                                     *
 * Pitch placement (Display > Pitch placement): the pitch is drawn in a track of its own or over the spectrogram,      *
 * never in both places. Placed over the spectrogram, it goes back to its track while the spectrogram is hidden, so    *
 * that a pitch that is switched on is always visible. The choice is remembered, and the figure made from the view     *
 * starts with the same placement.                                                                                     *
 *                                                                                                                     *
 * Mouse tracking (the crosshair button of the toolbar): with tracking on, moving the pointer over a plot gives the     *
 * time model the time under the pointer, the plot, the height of the pointer and the value there (which the Y axis    *
 * shows next to the plot); nothing is tracked once it is switched off. The choice is remembered.                      *
 *                                                                                                                     *
 * Settings are seeded with an empty table, so the user's profile is neither read nor written.                         *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_sound_view <path-to-test/data>                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/pitch_widget.hpp>
#include <phon/gui/signal_figure.hpp>
#include <phon/gui/sound_view.hpp>
#include <phon/gui/spectrogram_widget.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/gui/waveform_widget.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// A sound view that lets the test see what it would put in a figure.
struct TestView : SoundView
{
	using SoundView::SoundView;
	using SoundView::fillFigureSpec;

	QAction *action(const char *text) const
	{
		for (auto *a : findChildren<QAction *>())
		{
			if (a->text() == QLatin1String(text))
				return a;
		}
		std::printf("no action named \"%s\"\n", text);
		std::exit(1);
	}

	// Check or uncheck an entry of the Display menu, as a click would.
	void set(const char *text, bool checked)
	{
		auto *a = action(text);
		if (a->isChecked() != checked)
			a->trigger();
		QApplication::processEvents();
	}

	int pitchTracks() const
	{
		int n = 0;
		for (auto *pw : findChildren<PitchWidget *>())
			n += pw->isVisible() ? 1 : 0;
		return n;
	}

	int pitchOverlays() const
	{
		int n = 0;
		for (auto *sg : findChildren<SpectrogramWidget *>())
			n += (sg->isVisible() && sg->showPitch()) ? 1 : 0;
		return n;
	}

	int figurePanels(FigurePanelKind kind) const
	{
		SignalFigureSpec spec;
		fillFigureSpec(spec);
		int n = 0;
		for (auto &panel : spec.panels)
			n += (panel.kind == kind) ? 1 : 0;
		return n;
	}

	int figureOverlays() const
	{
		SignalFigureSpec spec;
		fillFigureSpec(spec);
		int n = 0;
		for (auto &panel : spec.panels)
			n += (panel.kind == FigurePanelKind::Spectrogram && panel.pitch_overlay) ? 1 : 0;
		return n;
	}
};

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");

	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <path-to-test/data>\n", argv[0]);
		return 2;
	}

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

	auto sound = Handle<Sound>::make(nullptr, filesystem::join(String(argv[1]), "vowel_f500_1500_2500.wav"));
	sound->open();

	// ── Pitch placement ──────────────────────────────────────────────────────────────────────────────────────────────

	{
		TestView view(sound);
		view.resize(900, 600);
		view.show();
		QApplication::processEvents();

		view.set("Spectrogram", true);
		view.set("Pitch", true);
		check(view.action("Separate track")->isChecked(), "the pitch is in a separate track by default");
		check(view.pitchTracks() == 1 && view.pitchOverlays() == 0, "separate track: a pitch track and no contour on the spectrogram");
		check(view.figurePanels(FigurePanelKind::Pitch) == 1 && view.figureOverlays() == 0,
		      "separate track: the figure has a pitch panel");

		view.set("Over the spectrogram", true);
		check(!view.action("Separate track")->isChecked(), "the two placements exclude each other");
		check(view.pitchTracks() == 0 && view.pitchOverlays() == 1, "over the spectrogram: a contour on the spectrogram and no pitch track");
		check(view.figurePanels(FigurePanelKind::Pitch) == 0 && view.figureOverlays() == 1,
		      "over the spectrogram: the figure has the contour on its spectrogram and no pitch panel");
		check(Settings::get_boolean("sound_plots", "pitch_overlay"), "the placement is saved in the settings");

		view.set("Pitch", false);
		check(view.pitchTracks() == 0 && view.pitchOverlays() == 0, "pitch switched off: neither a track nor a contour");
		view.set("Pitch", true);
		check(view.pitchTracks() == 0 && view.pitchOverlays() == 1, "pitch switched on again: back over the spectrogram");

		view.set("Spectrogram", false);
		check(view.pitchTracks() == 1 && view.pitchOverlays() == 0, "spectrogram hidden: the pitch goes to its own track");
		check(view.figurePanels(FigurePanelKind::Pitch) == 1 && view.figureOverlays() == 0,
		      "spectrogram hidden: the figure has a pitch panel");
		view.set("Spectrogram", true);
		check(view.pitchTracks() == 0 && view.pitchOverlays() == 1, "spectrogram shown again: the pitch goes back over it");

		// A paint with the contour on the spectrogram (the pitch itself is computed on another thread).
		view.grab();
	}

	{
		// Another view opens with the placement that was chosen.
		TestView view(sound);
		view.resize(900, 600);
		view.show();
		QApplication::processEvents();
		check(view.action("Over the spectrogram")->isChecked(), "a new view opens with the saved placement");
		check(view.pitchTracks() == 0 && view.pitchOverlays() == 1, "a new view draws the pitch over the spectrogram");

		view.set("Separate track", true);
		check(view.pitchTracks() == 1 && view.pitchOverlays() == 0, "back to a separate track");
		check(!Settings::get_boolean("sound_plots", "pitch_overlay"), "the separate track is saved in the settings");
	}

	// ── Mouse tracking ───────────────────────────────────────────────────────────────────────────────────────────────

	{
		TestView view(sound);
		view.resize(900, 600);
		view.show();
		view.set("Spectrogram", true);
		view.set("Pitch", true);
		view.set("Over the spectrogram", true);
		QApplication::processEvents();

		auto *model = view.findChild<TimeModel *>();
		SpectrogramWidget *spectrogram = nullptr;
		for (auto *sg : view.findChildren<SpectrogramWidget *>())
		{
			if (sg->isVisible())
				spectrogram = sg;
		}
		auto move = [&](QWidget *w, QPointF pos) {
			QMouseEvent event(QEvent::MouseMove, pos, w->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(w, &event);
			QApplication::processEvents();
		};
		auto leave = [&](QWidget *w) {
			QEvent event(QEvent::Leave);
			QApplication::sendEvent(w, &event);
			QApplication::processEvents();
		};

		check(view.action("Track mouse position")->isChecked(), "mouse tracking is on by default");
		check(model && spectrogram, "the view has a visible spectrogram");
		if (model && spectrogram)
		{
			// A quarter of the way down a spectrogram that goes up to 5000 Hz.
			const QPointF pos(spectrogram->width() / 2.0, spectrogram->height() / 4.0);
			const double freq = spectrogram->maxFrequency() * 0.75;
			move(spectrogram, pos);
			check(model->hasCursor() && model->cursorLane() == spectrogram, "the pointer is tracked in the plot it is over");
			check(std::abs(model->cursorY() - pos.y()) < 1e-6, "at the height of the pointer");
			const QString value = model->cursorValue();
			check(value.endsWith(QLatin1String(" Hz")) && std::abs(value.chopped(3).toDouble() - freq) <= 0.01 * freq,
			      "with the frequency at that height (" + value.toStdString() + ")");
			// A paint with the crosshair, the value next to the Y axis and the pitch at the other end of the line.
			view.grab();

			leave(spectrogram);
			check(!model->hasCursor() && model->cursorLane() == nullptr, "nothing is tracked once the pointer has left");

			move(spectrogram, pos);
			view.set("Track mouse position", false);
			check(!model->hasCursor(), "switching tracking off removes the crosshair");
			move(spectrogram, pos);
			check(!model->hasCursor(), "and the pointer is no longer tracked");
			check(!Settings::get_boolean("enable_mouse_tracking"), "the choice is saved in the settings");
		}
	}

	{
		TestView view(sound);
		check(!view.action("Track mouse position")->isChecked(), "a new view opens with tracking off, as it was left");
		view.set("Track mouse position", true);
		check(Settings::get_boolean("enable_mouse_tracking"), "switching it on again is saved too");
	}

	// The voice report and the glottal pulses take their pitch range from the pitch settings, as the contour does.
	{
		auto voiced = Handle<Sound>::make(nullptr, String(argv[1]) + "/voiced_stretch.wav");
		voiced->open();
		OutputPanel output;
		auto *text = output.findChild<QPlainTextEdit *>();
		const String category("pitch_tracking");
		const double low = Settings::get_number(category, "minimum_pitch");
		const double high = Settings::get_number(category, "maximum_pitch");

		TestView view(voiced);
		view.resize(1000, 800);
		view.show();
		view.set("Glottal pulses", true);
		auto *model = view.findChild<TimeModel *>();
		model->setSelection(0.45, 0.85);
		WaveformWidget *waveform = nullptr;
		for (auto *w : view.findChildren<WaveformWidget *>())
			if (w->isVisible()) waveform = w;
		QApplication::processEvents();
		check(waveform != nullptr, "the view has a visible waveform");

		// The voice has an F0 of about 120 Hz, which is outside the second range.
		QImage images[2];
		intptr_t counts[2] = { 0, 0 };
		const std::pair<double, double> ranges[2] = { { 70, 500 }, { 300, 500 } };
		for (int i = 0; i < 2; i++)
		{
			const auto [f0_min, f0_max] = ranges[i];
			Settings::set_value(category, "minimum_pitch", f0_min);
			Settings::set_value(category, "maximum_pitch", f0_max);
			view.applyAnalysisSettings();
			QApplication::processEvents();
			output.clear();
			view.action("Get voice report")->trigger();
			const QString report = text->toPlainText();
			const auto expected = voiced->compute_voice_report(1, 0.45, 0.85, f0_min, f0_max).num_pulses;
			const std::string range = std::to_string(int(f0_min)) + "-" + std::to_string(int(f0_max)) + " Hz";
			check(report.contains(QString::fromUtf8("Pitch range: %1–%2 Hz").arg(f0_min).arg(f0_max)), "the voice report gives its range: " + range);
			check(report.contains(QString("Number of pulses: %1\n").arg(expected)), "and has the pulses found in it: " + std::to_string(expected));
			counts[i] = expected;

			SignalFigureSpec spec;
			view.fillFigureSpec(spec);
			spec.t1 = 0.45;
			spec.t2 = 0.85;
			bool same = false;
			for (auto &panel : computeFigurePanels(*voiced, spec, FigureAnalysisSettings::fromSettings(*voiced)))
				if (panel.kind == FigurePanelKind::Waveform) same = intptr_t(panel.pulses.size()) == expected;
			check(same, "a figure shows the same pulses");
			if (waveform) images[i] = waveform->grab().toImage();
		}
		check(counts[0] > 0 && counts[0] != counts[1], "the number of pulses depends on the range");
		check(images[0] != images[1], "the waveform shows other pulses after a change of range");

		Settings::set_value(category, "minimum_pitch", low);
		Settings::set_value(category, "maximum_pitch", high);
	}

	std::printf("\n%s\n", g_failures == 0 ? "All tests passed" : "Some tests FAILED");
	return g_failures == 0 ? 0 : 1;
}
