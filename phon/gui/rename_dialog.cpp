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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see rename_dialog.hpp.                                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>
#include <phon/gui/match_list.hpp>
#include <phon/gui/rename_dialog.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

RenameField::RenameField(const QString &name, QWidget *parent) :
	QFrame(parent)
{
	setObjectName(QStringLiteral("renameField"));
	setAttribute(Qt::WA_StyledBackground);
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(6);
	m_edit = new QLineEdit(name, this);
	m_edit->setObjectName(QStringLiteral("renameEdit"));
	m_edit->setMinimumWidth(240);
	m_edit->installEventFilter(this);
	layout->addWidget(m_edit);
	m_message = new QLabel(tr("New name, then Enter"), this);
	m_message->setWordWrap(true);
	m_message->setMaximumWidth(360);
	Theme::setTone(m_message, TextTone::Hint);
	layout->addWidget(m_message);
	setFocusProxy(m_edit);
	connect(m_edit, &QLineEdit::textEdited, this, [this]() {
		m_message->setText(tr("New name, then Enter"));
		Theme::setTone(m_message, TextTone::Hint);
		place();
	});
}

void RenameField::show(const QPoint &pos)
{
	m_pos = pos;
	place();
	QFrame::show();
	raise();
	m_edit->selectAll();
	m_edit->setFocus();
}

void RenameField::place()
{
	layout()->activate();
	adjustSize();
	const QSize room = parentWidget()->size();
	move(std::clamp(m_pos.x() - 8, 4, std::max(4, room.width() - width() - 4)),
	     std::clamp(m_pos.y() + 2, 4, std::max(4, room.height() - height() - 4)));
}

void RenameField::showError(const QString &message)
{
	m_message->setText(message);
	Theme::setTone(m_message, TextTone::Error);
	place();
	m_edit->setFocus();
}

bool RenameField::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::ShortcutOverride)
	{
		event->accept();
		return true;
	}
	if (event->type() == QEvent::KeyPress)
	{
		const int key = static_cast<QKeyEvent *>(event)->key();
		if (key == Qt::Key_Escape)
		{
			parentWidget()->setFocus();
			hide();
			deleteLater();
			return true;
		}
		if (key == Qt::Key_Return || key == Qt::Key_Enter)
		{
			QPointer<RenameField> self(this);
			m_busy = true;
			emit accepted(m_edit->text().trimmed());
			if (self)
				m_busy = false;
			return true;
		}
	}
	if (event->type() == QEvent::FocusOut && !m_busy && static_cast<QFocusEvent *>(event)->reason() != Qt::PopupFocusReason)
	{
		hide();
		deleteLater();
	}
	return QFrame::eventFilter(watched, event);
}

RenameDialog::RenameDialog(const RenamePlan &plan, const QString &name, QWidget *parent) :
	QDialog(parent), m_plan(plan), m_name(name)
{
	setObjectName(QStringLiteral("renameDialog"));
	setWindowTitle(tr("Rename"));
	resize(720, 460);
	auto *layout = new QVBoxLayout(this);
	auto *title = new QLabel(tr("Change <b>%1</b> to <b>%2</b> in these places:").arg(plan.name.toHtmlEscaped(), name.toHtmlEscaped()), this);
	layout->addWidget(title);

	m_list = new MatchList(true, this);
	m_list->setFrameShape(QFrame::StyledPanel);
	m_list->setLocations(plan.locations);
	layout->addWidget(m_list, 1);

	QStringList notes;
	const bool closed = std::any_of(plan.locations.begin(), plan.locations.end(), [](const ScriptLocation &l) {
		return !ScriptWorkspace::instance().editor(l.file);
	});
	if (closed)
		notes << tr("The scripts that are not open are saved with the change, which cannot be undone. The others are left for you to save.");
	if (plan.hasUncertain())
		notes << tr("The places that are not checked may be about something else with the same name.");
	if (!notes.isEmpty())
	{
		auto *note = new QLabel(notes.join(QLatin1Char(' ')), this);
		note->setWordWrap(true);
		Theme::setTone(note, TextTone::Hint);
		layout->addWidget(note);
	}
	m_error = new QLabel(this);
	m_error->setWordWrap(true);
	m_error->hide();
	Theme::setTone(m_error, TextTone::Error);
	layout->addWidget(m_error);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Rename"));
	connect(buttons, &QDialogButtonBox::accepted, this, &RenameDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_list, &QTreeWidget::itemChanged, this, [this, buttons]() {
		buttons->button(QDialogButtonBox::Ok)->setEnabled(!m_list->checkedLocations().isEmpty());
	});
	layout->addWidget(buttons);
}

void RenameDialog::accept()
{
	const QString error = ScriptWorkspace::instance().rename(m_plan, m_list->checkedLocations(), m_name);
	if (error.isEmpty())
	{
		QDialog::accept();
		return;
	}
	m_error->setText(error);
	m_error->show();
}

} // namespace phonometrica
