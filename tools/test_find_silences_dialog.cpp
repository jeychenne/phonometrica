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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: offscreen test of the Find silences dialog, whose fields and labels must be whole at its smallest size and *
 * at the size at which it opens, with each method.                                                                    *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_find_silences_dialog [prefix of the images to write]                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <string>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/find_silences_dialog.hpp>
#include <phon/gui/pause_detection_widget.hpp>
#include <phon/gui/theme/theme.hpp>

using namespace phonometrica;

static int g_failures = 0;

// Each visible field, button and one-line label has the size that its content needs, at least.
static void checkWhole(QDialog &dlg, const QString &name)
{
	int n = 0, cut = 0;
	for (auto *w : dlg.findChildren<QWidget *>())
	{
		auto *label = qobject_cast<QLabel *>(w);
		const bool field = qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QPushButton *>(w)
			|| (qobject_cast<QLineEdit *>(w) && !qobject_cast<QAbstractSpinBox *>(w->parentWidget()));
		if (!w->isVisible() || !(field || (label && !label->wordWrap())))
			continue;
		n++;
		const QSize needed = label ? w->sizeHint() : w->minimumSizeHint();
		if (w->width() >= needed.width() && w->height() >= needed.height())
			continue;
		cut++;
		std::printf("  %s %s is %dx%d and needs %dx%d\n", w->metaObject()->className(), label ? qPrintable(label->text()) : "",
		            w->width(), w->height(), needed.width(), needed.height());
	}
	const bool ok = n > 10 && cut == 0;
	std::printf("%-80s %s\n", qPrintable(name), ok ? "ok" : "FAILED");
	if (!ok) g_failures++;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));
	Theme::instance().initialize(app);

	FindSilencesDialog dlg(nullptr);
	dlg.show();
	const QSize initial = dlg.size();
	auto *methods = dlg.findChild<PauseDetectionWidget *>()->findChild<QComboBox *>();
	for (int i = 0; i < methods->count(); i++)
	{
		methods->setCurrentIndex(i);
		for (bool smallest : { false, true })
		{
			dlg.resize(smallest ? QSize(1, 1) : initial);
			QApplication::processEvents();
			const QString size = smallest ? "smallest size" : "initial size";
			checkWhole(dlg, methods->itemText(i) + ", " + size);
			if (argc > 1)
				dlg.grab().save(QString("%1-%2-%3.png").arg(QString::fromLocal8Bit(argv[1])).arg(i).arg(size.section(' ', 0, 0)));
		}
	}

	// The sound of an open view that is not in the project, with a long name
	dlg.setSound(Handle<Sound>::make(nullptr, String(("/tmp/" + std::string(90, 'a') + ".wav").c_str())));
	QApplication::processEvents();
	checkWhole(dlg, "a sound with a long name");

	if (g_failures > 0) {
		std::printf("\n%d check(s) FAILED\n", g_failures);
		return 1;
	}
	std::printf("\nall checks passed\n");
	return 0;
}
