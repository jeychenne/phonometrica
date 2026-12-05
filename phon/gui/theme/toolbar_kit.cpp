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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>

namespace phonometrica {

void ToolbarKit::setupViewToolbar(QToolBar *toolbar)
{
	toolbar->setIconSize(QSize(18, 18));
	toolbar->setMovable(false);
	toolbar->setFixedHeight(ViewToolbarHeight);
}

void ToolbarKit::addGap(QToolBar *toolbar, int width)
{
	auto *gap = new QWidget(toolbar);
	gap->setFixedWidth(width);
	toolbar->addWidget(gap);
}

void ToolbarKit::addSpacer(QToolBar *toolbar)
{
	auto *spacer = new QWidget(toolbar);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	toolbar->addWidget(spacer);
}

QToolButton *ToolbarKit::addMenuButton(QToolBar *toolbar, const QString &icon, const QString &text,
                                       const QString &tooltip, QMenu *menu)
{
	auto *button = new QToolButton(toolbar);
	button->setIcon(Theme::icon(icon));
	button->setText(text);
	button->setToolTip(tooltip);
	button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	button->setPopupMode(QToolButton::InstantPopup);
	button->setIconSize(QSize(16, 16));
	button->setProperty("labelled", true);
	button->setMenu(menu);
	toolbar->addWidget(button);
	return button;
}

QToolButton *ToolbarKit::addTextToggle(QToolBar *toolbar, QAction *action)
{
	toolbar->addAction(action);
	auto *button = qobject_cast<QToolButton *>(toolbar->widgetForAction(action));
	if (button)
	{
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		button->setIconSize(QSize(16, 16));
		button->setProperty("textToggle", true);
	}
	return button;
}

QToolButton *ToolbarKit::addPrimary(QToolBar *toolbar, QAction *action, const QString &icon, QAction *before)
{
	// The icon sits on the accent colour.
	action->setIcon(Theme::icon(icon, ThemeRole::OnAccent));
	if (before)
		toolbar->insertAction(before, action);
	else
		toolbar->addAction(action);

	auto *button = qobject_cast<QToolButton *>(toolbar->widgetForAction(action));
	if (button)
	{
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		button->setIconSize(QSize(15, 15));
		button->setProperty("primary", true);
	}
	return button;
}

void ToolbarKit::styleChip(QLabel *label)
{
	label->setObjectName(QStringLiteral("countChip"));
	label->setFont(SignalPainter::monoFont(11.5));
}

void ToolbarKit::addChip(QToolBar *toolbar, QLabel *label, QAction *before)
{
	styleChip(label);
	if (before)
		toolbar->insertWidget(before, label);
	else
		toolbar->addWidget(label);
}

} // namespace phonometrica
