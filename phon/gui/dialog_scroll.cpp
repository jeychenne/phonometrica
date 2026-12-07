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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QGuiApplication>
#include <QScreen>
#include <QScrollBar>
#include <phon/gui/dialog_scroll.hpp>

namespace phonometrica {

static const char *scroll_name = "dialogContentScroll";

QVBoxLayout *addScrollingContent(QDialog *dialog, QVBoxLayout *dialog_layout)
{
	auto *scroll = new QScrollArea(dialog);
	scroll->setObjectName(QString::fromLatin1(scroll_name));
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *content = new QWidget(scroll);
	auto *layout = new QVBoxLayout(content);
	layout->setContentsMargins(0, 0, 0, 0);
	scroll->setWidget(content);
	dialog_layout->addWidget(scroll, 1);
	return layout;
}

void fitDialogToContent(QDialog *dialog, int min_width)
{
	auto *scroll = dialog->findChild<QScrollArea *>(QString::fromLatin1(scroll_name));
	if (!scroll || !scroll->widget())
	{
		dialog->resize(dialog->sizeHint());
		return;
	}
	auto *content = scroll->widget();
	content->ensurePolished();
	if (content->layout()) content->layout()->activate();

	// Width: the content's, plus room for the vertical scroll bar, so that nothing is cut when it appears.
	const int bar = scroll->verticalScrollBar()->sizeHint().width();
	const int content_width = std::max(content->sizeHint().width(), content->minimumSizeHint().width());
	scroll->setMinimumWidth(content_width + bar);

	// Height of the content at that width (word-wrapped labels get taller when narrower).
	int content_height = content->sizeHint().height();
	if (content->hasHeightForWidth())
		content_height = std::max(content_height, content->heightForWidth(content_width));

	// Everything outside the scroll area (buttons, margins, spacing).
	auto *outer = dialog->layout();
	int other = 0;
	if (outer)
	{
		outer->activate();
		other = outer->sizeHint().height() - scroll->sizeHint().height();
	}

	QScreen *screen = dialog->parentWidget() ? dialog->parentWidget()->screen() : QGuiApplication::primaryScreen();
	const QRect area = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
	const int width = std::min(std::max(min_width, content_width + bar + (outer ? outer->contentsMargins().left() +
	                                                outer->contentsMargins().right() : 0)), area.width());
	const int height = std::min(content_height + other + 2, int(area.height() * 0.9));
	// Small enough to be usable on any screen: the content scrolls.
	scroll->setMinimumHeight(std::min(content_height, 160));
	dialog->resize(width, height);
}

} // namespace phonometrica
