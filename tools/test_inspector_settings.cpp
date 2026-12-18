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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the Signal tab of the inspector (InspectorPanel, phon/gui/inspector_panel.cpp), offscreen. Each    *
 * section has a visible Apply button, disabled while nothing is pending: typing a value enables it without applying   *
 * the value, and Apply or Enter applies it and disables the button again. Reset to defaults applies at once. Settings *
 * are seeded with an empty table, so the user's profile is neither read nor written. Choosing a custom spectrogram    *
 * window size waits for a value instead of complaining about the empty field.                                         *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_inspector_settings                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/formant_settings_dialog.hpp>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/pitch_settings_dialog.hpp>
#include <phon/gui/spectrogram_settings_dialog.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// Type `text` into a line edit as the user would, replacing its content.
static void type(QLineEdit *edit, const QString &text)
{
	edit->setFocus();
	edit->selectAll();
	for (QChar c : text)
	{
		QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
		QApplication::sendEvent(edit, &press);
	}
	QApplication::processEvents();
}

static void press_enter(QLineEdit *edit)
{
	QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
	QApplication::sendEvent(edit, &press);
	QApplication::processEvents();
}

// Let the delayed apply of choices made with the mouse (350 ms) run.
static void wait_ms(int ms)
{
	QElapsedTimer t;
	t.start();
	while (t.elapsed() < ms)
		QApplication::processEvents(QEventLoop::AllEvents, 20);
}

static QPushButton *button(QWidget *parent, const char *text)
{
	for (auto *b : parent->findChildren<QPushButton *>())
	{
		if (b->text().remove(QLatin1Char('&')) == QLatin1String(text))
			return b;
	}
	return nullptr;
}

// The plain line edit of `dialog` that shows `value`.
static QLineEdit *field_showing(QWidget *dialog, double value)
{
	for (auto *e : dialog->findChildren<QLineEdit *>())
	{
		bool ok;
		double v = e->text().toDouble(&ok);
		if (ok && v == value)
			return e;
	}
	return nullptr;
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
	Settings::reset(); // the defaults, in memory only

	const double default_min_pitch = Settings::get_number("pitch_tracking", "minimum_pitch");

	auto *file_page = new QWidget;
	InspectorPanel panel(file_page);
	panel.resize(360, 900);
	panel.show();
	panel.showSignalSettings(InspectorPanel::AllSignalSettings); // the Signal tab is built when first shown
	QApplication::processEvents();

	auto *pitch = panel.findChild<PitchSettingsDialog *>();
	check(pitch != nullptr, "the Signal tab has a pitch section");
	if (!pitch) return 1;
	auto *apply = button(pitch, "Apply");
	auto *reset = button(pitch, "Reset to defaults");
	check(apply && reset, "the pitch section has Apply and Reset to defaults");
	if (!apply || !reset) return 1;
	check(!apply->isHidden(), "Apply is shown");
	check(!apply->isEnabled(), "Apply is disabled while nothing is pending");
	check(button(pitch, "OK")->isHidden() && button(pitch, "Cancel")->isHidden(), "OK and Cancel are hidden");

	auto *min_edit = field_showing(pitch, default_min_pitch);
	check(min_edit != nullptr, "the minimum pitch field shows the setting");
	if (!min_edit) return 1;

	// Typing does not apply, but makes the change visibly pending.
	type(min_edit, "100");
	check(min_edit->text() == "100", "the typed value is in the field");
	check(apply->isEnabled(), "typing a value enables Apply");
	check(Settings::get_number("pitch_tracking", "minimum_pitch") == default_min_pitch, "a typed value is not applied yet");

	// Apply commits it.
	apply->click();
	QApplication::processEvents();
	check(Settings::get_number("pitch_tracking", "minimum_pitch") == 100, "Apply applies the typed value");
	check(!apply->isEnabled(), "Apply is disabled again once applied");

	// So does Enter.
	type(min_edit, "90");
	check(apply->isEnabled(), "typing again enables Apply");
	press_enter(min_edit);
	check(Settings::get_number("pitch_tracking", "minimum_pitch") == 90, "Enter applies the typed value");
	check(!apply->isEnabled(), "Apply is disabled after Enter");

	// Reset to defaults applies at once, even over a pending value.
	type(min_edit, "120");
	reset->click();
	QApplication::processEvents();
	check(Settings::get_number("pitch_tracking", "minimum_pitch") == default_min_pitch,
	      "Reset to defaults applies the default values");
	check(min_edit->text().toDouble() == default_min_pitch, "Reset to defaults shows the default values");
	check(!apply->isEnabled(), "nothing is pending after Reset to defaults");

	// The other sections work the same way: the formant section, whose reset used to leave the defaults unapplied.
	auto *formants = panel.findChild<FormantSettingsDialog *>();
	check(formants != nullptr, "the Signal tab has a formant section");
	if (formants)
	{
		const double default_lpc = Settings::get_number("formants", "lpc_order");
		auto *lpc_edit = field_showing(formants, default_lpc);
		auto *formant_apply = button(formants, "Apply");
		if (lpc_edit && formant_apply)
		{
			type(lpc_edit, "14");
			check(formant_apply->isEnabled() && Settings::get_number("formants", "lpc_order") == default_lpc,
			      "formants: a typed value is pending");
			formant_apply->click();
			QApplication::processEvents();
			check(Settings::get_number("formants", "lpc_order") == 14, "formants: Apply applies it");
			button(formants, "Reset to defaults")->click();
			QApplication::processEvents();
			check(Settings::get_number("formants", "lpc_order") == default_lpc, "formants: Reset to defaults applies");
		}
		else
		{
			check(false, "formants: the LPC order field and Apply are found");
		}
	}

	// Spectrogram: choosing "Custom window size" enables an empty field, and waits for a value and Apply instead of
	// complaining that the field is empty. Error boxes are closed (and counted) so that the test cannot hang on one.
	int error_boxes = 0;
	QTimer closer;
	QObject::connect(&closer, &QTimer::timeout, [&error_boxes]() {
		for (auto *w : QApplication::topLevelWidgets())
		{
			if (auto *box = qobject_cast<QMessageBox *>(w); box && box->isVisible())
			{
				error_boxes++;
				box->reject();
			}
		}
	});
	closer.start(20);

	auto *spectrogram = panel.findChild<SpectrogramSettingsDialog *>();
	check(spectrogram != nullptr, "the Signal tab has a spectrogram section");
	if (spectrogram)
	{
		QRadioButton *custom = nullptr, *wide = nullptr;
		for (auto *r : spectrogram->findChildren<QRadioButton *>())
		{
			if (r->text().startsWith(QLatin1String("Custom"))) custom = r;
			else if (r->text().startsWith(QLatin1String("Wide"))) wide = r;
		}
		auto *spec_apply = button(spectrogram, "Apply");
		QLineEdit *winlen = nullptr;
		for (auto *e : spectrogram->findChildren<QLineEdit *>())
			if (!e->isEnabled()) winlen = e; // the custom window size, disabled until Custom is chosen
		if (custom && wide && spec_apply && winlen)
		{
			const double default_window = Settings::get_number("spectrogram", "window_size");
			custom->click();
			wait_ms(600);
			check(error_boxes == 0, "spectrogram: choosing Custom does not complain about the empty field");
			check(winlen->isEnabled() && winlen->text().isEmpty() && spec_apply->isEnabled(),
			      "spectrogram: the custom field is enabled and Apply is pending");
			check(Settings::get_number("spectrogram", "window_size") == default_window,
			      "spectrogram: nothing is applied before a value is given");
			type(winlen, "10");
			spec_apply->click();
			QApplication::processEvents();
			check(Settings::get_number("spectrogram", "window_size") == 0.010 && !spec_apply->isEnabled(),
			      "spectrogram: Apply applies the custom window size");
			wide->click();
			wait_ms(600);
			check(error_boxes == 0 && Settings::get_number("spectrogram", "window_size") == 0.005,
			      "spectrogram: going back to wide-band applies at once");
		}
		else
		{
			check(false, "spectrogram: the radio buttons, the custom field and Apply are found");
		}
	}
	closer.stop();

	std::printf("\n%s\n", g_failures == 0 ? "ALL OK" : "FAILURES");
	return g_failures == 0 ? 0 : 1;
}
