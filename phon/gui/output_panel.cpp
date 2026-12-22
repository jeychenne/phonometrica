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
 * Created: 25/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QToolButton>
#include <QApplication>
#include <QClipboard>
#include <QStackedWidget>
#include <QTabWidget>
#include <phon/gui/file_dialog.hpp>
#include <QFile>
#include <QSaveFile>
#include <QTextStream>
#include <QMessageBox>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

OutputPanel *OutputPanel::s_instance = nullptr;

OutputPanel::OutputPanel(QWidget *parent) :
	QWidget(parent)
{
	s_instance = this;

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// Copy, save and clear buttons. They are shown in the Utilities panel's tab strip (see headerTools()), not here.
	m_header_tools = new QWidget;
	auto *tools_layout = new QHBoxLayout(m_header_tools);
	tools_layout->setContentsMargins(0, 0, 8, 0);  // a little room before the panel's close button
	tools_layout->setSpacing(2);
	auto add_tool = [&](const char *icon, const QString &tip, auto slot) {
		auto *button = new QToolButton(m_header_tools);
		button->setIcon(Theme::icon(QString::fromLatin1(icon)));
		button->setIconSize(QSize(14, 14));
		button->setAutoRaise(true);
		button->setFocusPolicy(Qt::NoFocus);
		button->setToolTip(tip);
		connect(button, &QToolButton::clicked, this, slot);
		tools_layout->addWidget(button);
	};
	add_tool(":/icons/clipboard-copy.svg", tr("Copy all"), &OutputPanel::onCopyAll);
	add_tool(":/icons/save.svg", tr("Save to file..."), &OutputPanel::onSaveToFile);
	add_tool(":/icons/eraser.svg", tr("Clear"), &OutputPanel::clear);

	// Read-only text area.
	m_text = new QPlainTextEdit(this);
	m_text->setObjectName(QStringLiteral("outputText"));
	m_text->setReadOnly(true);
	m_text->setUndoRedoEnabled(false);

	// Use a monospace font for aligned columns.
	m_text->setFont(consoleFont());
	connect(new TraceLinks(m_text), &TraceLinks::activated, this, &OutputPanel::locationActivated);

	layout->addWidget(m_text);
}

void OutputPanel::appendResult(const QString &heading, const QString &body)
{
	// If the output isn't empty, add a blank line before the new block.
	if (!m_text->document()->isEmpty())
		m_text->appendPlainText(QString());

	QString separator = QStringLiteral("── ") + heading + QStringLiteral(" ──");
	m_text->appendPlainText(separator);
	m_text->appendPlainText(body);

	// Scroll to the bottom.
	auto cursor = m_text->textCursor();
	cursor.movePosition(QTextCursor::End);
	m_text->setTextCursor(cursor);
	m_text->ensureCursorVisible();

	// Auto-switch to the Output tab.
	showInToolsPanel(this);
}

void OutputPanel::appendText(const QString &text)
{
	auto cursor = m_text->textCursor();
	cursor.movePosition(QTextCursor::End);
	cursor.insertText(text, QTextCharFormat()); // not in red after an error

	cursor = m_text->textCursor();
	cursor.movePosition(QTextCursor::End);
	m_text->setTextCursor(cursor);
	m_text->ensureCursorVisible();

	// Auto-switch to the Output tab.
	showInToolsPanel(this);
}

void OutputPanel::appendError(const QString &message, const std::vector<TraceEntry> &trace, const QString &buffer_key,
                              const QString &buffer_label)
{
	auto cursor = m_text->textCursor();
	cursor.movePosition(QTextCursor::End);
	if (!cursor.atBlockStart())
		cursor.insertText(QStringLiteral("\n"), QTextCharFormat());

	QTextCharFormat format;
	format.setForeground(Theme::color(ThemeRole::Error));
	cursor.insertText(message, format);
	cursor.insertText(QStringLiteral("\n"), QTextCharFormat());
	insertTrace(cursor, trace, buffer_key, buffer_label);

	cursor.movePosition(QTextCursor::End);
	m_text->setTextCursor(cursor);
	m_text->ensureCursorVisible();
	showInToolsPanel(this);
}

void OutputPanel::clear()
{
	m_text->clear();
}

void OutputPanel::onCopyAll()
{
	auto *clipboard = QApplication::clipboard();
	clipboard->setText(m_text->toPlainText());
}

void OutputPanel::onSaveToFile()
{
	auto path = getSaveFileName(this, tr("Save output to file"),
		tr("Text files (*.txt);;All files (*)"), QStringLiteral("output.txt"));

	if (path.isEmpty())
		return;

	QSaveFile file(path);
	auto data = m_text->toPlainText().toUtf8();
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text) || file.write(data) != data.size() || !file.commit())
	{
		QMessageBox::warning(this, tr("Error"),
			tr("Could not write to file: %1").arg(file.errorString()));
	}
}

void showInToolsPanel(QWidget *page)
{
	// The page sits in a QStackedWidget (the Tools dock, whose pill tabs follow the stack) or, in older layouts, in a
	// QTabWidget: make it the current page of the first one found above it.
	QWidget *child = page;
	for (QWidget *ancestor = page->parentWidget(); ancestor; child = ancestor, ancestor = ancestor->parentWidget())
	{
		if (auto *stack = qobject_cast<QStackedWidget *>(ancestor))
		{
			// A QTabWidget also holds its pages in a QStackedWidget: switch through the tab widget then.
			if (auto *tabs = qobject_cast<QTabWidget *>(stack->parentWidget()))
				tabs->setCurrentWidget(child);
			else
				stack->setCurrentWidget(child);
			return;
		}
	}
}

} // namespace phonometrica
