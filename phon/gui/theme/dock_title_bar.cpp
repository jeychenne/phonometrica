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

#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <phon/gui/theme/dock_title_bar.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

DockTitleBar::DockTitleBar(QDockWidget *dock, bool show_title) :
		QWidget(dock), m_layout(new QHBoxLayout(this)), m_label(new QLabel(this))
{
	// Background and bottom border come from the stylesheet (QWidget#dockTitleBar).
	setObjectName(QStringLiteral("dockTitleBar"));
	setAttribute(Qt::WA_StyledBackground, true);
	setFixedHeight(HEIGHT);

	m_layout->setContentsMargins(show_title ? 14 : 8, 0, 6, 0);
	m_layout->setSpacing(2);

	m_label->setObjectName(QStringLiteral("dockTitle"));
	m_label->setFont(SignalPainter::labelFont());
	m_label->setText(dock->windowTitle());
	m_label->setVisible(show_title);
	connect(dock, &QDockWidget::windowTitleChanged, m_label, &QLabel::setText);
	m_layout->addWidget(m_label);
	if (show_title)
		m_layout->addStretch(1);

	auto *close = new QToolButton(this);
	close->setIcon(Theme::icon(QStringLiteral(":/icons/x.svg")));
	close->setIconSize(QSize(14, 14));
	close->setAutoRaise(true);
	close->setFocusPolicy(Qt::NoFocus);
	close->setToolTip(tr("Hide this panel"));
	connect(close, &QToolButton::clicked, dock, &QDockWidget::close);
	m_layout->addWidget(close);

	m_insert_pos = m_layout->count() - 1;
}

void DockTitleBar::addWidget(QWidget *widget, int stretch)
{
	widget->setParent(this);
	m_layout->insertWidget(m_insert_pos++, widget, stretch);
}

void DockTitleBar::addStretch()
{
	m_layout->insertStretch(m_insert_pos++, 1);
}

QSize DockTitleBar::sizeHint() const
{
	return QSize(QWidget::sizeHint().width(), HEIGHT);
}

QSize DockTitleBar::minimumSizeHint() const
{
	return QSize(QWidget::minimumSizeHint().width(), HEIGHT);
}

} // namespace phonometrica
