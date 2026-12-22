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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/problems_panel.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

enum Column { LineColumn, MessageColumn, CorrectionColumn, ColumnCount };

} // namespace

ProblemsPanel::ProblemsPanel(QWidget *parent) :
	QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 4, 0, 4);
	layout->setSpacing(0);

	m_list = new QTreeWidget(this);
	m_list->setObjectName(QStringLiteral("problemsList"));
	m_list->setColumnCount(ColumnCount);
	m_list->setHeaderHidden(true);
	m_list->setRootIsDecorated(false);
	m_list->setUniformRowHeights(true);
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	m_list->setTextElideMode(Qt::ElideRight);
	auto *header = m_list->header();
	header->setStretchLastSection(false);
	header->setSectionResizeMode(LineColumn, QHeaderView::ResizeToContents);
	header->setSectionResizeMode(MessageColumn, QHeaderView::Stretch);
	header->setSectionResizeMode(CorrectionColumn, QHeaderView::Fixed); // see refresh()
	layout->addWidget(m_list, 1);

	m_empty = new QLabel(this);
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setWordWrap(true);
	m_empty->setContentsMargins(12, 12, 12, 12);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty, 1);

	connect(m_list, &QTreeWidget::itemClicked, this, &ProblemsPanel::goTo);
	connect(m_list, &QTreeWidget::itemActivated, this, &ProblemsPanel::goTo);
	connect(m_list, &QWidget::customContextMenuRequested, this, &ProblemsPanel::showMenu);
	connect(&Theme::instance(), &Theme::themeChanged, this, &ProblemsPanel::refresh);
	refresh();
}

void ProblemsPanel::setEditor(ScriptEditor *editor)
{
	if (editor == m_editor)
	{
		refresh();
		return;
	}
	if (m_editor)
		disconnect(m_editor, nullptr, this, nullptr);
	m_editor = editor;
	if (editor)
	{
		connect(editor, &ScriptEditor::problemsChanged, this, &ProblemsPanel::refresh);
		connect(editor, &ScriptEditor::errorCheckingChanged, this, &ProblemsPanel::refresh);
		connect(editor, &QObject::destroyed, this, [this]() {
			m_editor = nullptr;
			refresh();
		});
	}
	refresh();
}

int ProblemsPanel::count() const
{
	return m_count;
}

void ProblemsPanel::refresh()
{
	m_list->clear();
	int width = 0; // of the corrections
	const auto problems = m_editor ? m_editor->problems() : QVector<ScriptProblem>();
	for (int i = 0; i < problems.size(); i++)
	{
		auto &p = problems[i];
		auto *row = new QTreeWidgetItem(m_list);
		row->setText(LineColumn, tr("Line %1").arg(p.line + 1));
		row->setTextAlignment(LineColumn, Qt::AlignRight | Qt::AlignVCenter);
		row->setForeground(LineColumn, Theme::color(ThemeRole::Text2));
		row->setText(MessageColumn, p.hint ? tr("Hint: %1").arg(p.text()) : p.text());
		if (p.hint)
			row->setForeground(MessageColumn, Theme::color(ThemeRole::Text2));
		row->setToolTip(MessageColumn, p.text());

		QStringList links;
		const auto corrections = ScriptEditor::corrections(p);
		for (int k = 0; k < corrections.size(); k++)
			links << QStringLiteral("<a href=\"%1\" style=\"text-decoration: none\">%2</a>").arg(k).arg(corrections[k].label.toHtmlEscaped());
		if (!p.module_file.isEmpty())
			links << QStringLiteral("<a href=\"module\" style=\"text-decoration: none\">%1</a>")
			             .arg(tr("Open %1").arg(moduleName(p)).toHtmlEscaped());
		if (!links.isEmpty())
		{
			auto *label = new QLabel(links.join(QStringLiteral("&nbsp;&nbsp;\u00B7&nbsp;&nbsp;")));
			label->setTextFormat(Qt::RichText);
			label->setContentsMargins(12, 0, 12, 0);
			// Queued: the correction changes the list, and with it this label.
			connect(label, &QLabel::linkActivated, this, [this, i](const QString &link) {
				if (link == QLatin1String("module"))
					openModule(i);
				else
					applyCorrection(i, link.toInt());
			}, Qt::QueuedConnection);
			m_list->setItemWidget(row, CorrectionColumn, label);
			width = std::max(width, label->sizeHint().width());
		}
	}
	// The style adds a padding to the items, which the header does not count for a widget.
	m_list->setColumnWidth(CorrectionColumn, width > 0 ? width + 12 : 0);

	m_list->setVisible(!problems.isEmpty());
	m_empty->setVisible(problems.isEmpty());
	if (!m_editor)
		m_empty->setText(tr("The errors of the script that you are editing are listed here."));
	else if (!m_editor->errorCheckingActive())
		m_empty->setText(tr("Errors are not checked as you type. This can be changed in the View menu of the script."));
	else
		m_empty->setText(tr("No errors were found in this script."));

	if (m_count != (int) problems.size())
	{
		m_count = (int) problems.size();
		emit countChanged(m_count);
	}
}

void ProblemsPanel::goTo(QTreeWidgetItem *row)
{
	const int index = m_list->indexOfTopLevelItem(row);
	if (m_editor && index >= 0 && index < m_editor->problems().size())
		m_editor->goToProblem(ScriptProblem(m_editor->problems()[index]));
}

QString ProblemsPanel::moduleName(const ScriptProblem &problem)
{
	return QFileInfo(problem.module_file).fileName();
}

void ProblemsPanel::openModule(int problem)
{
	if (!m_editor || problem >= m_editor->problems().size())
		return;
	const ScriptProblem p = m_editor->problems()[problem];
	if (!p.module_file.isEmpty())
		emit locationActivated(p.module_file, p.module_line);
}

void ProblemsPanel::applyCorrection(int problem, int correction)
{
	if (!m_editor || problem >= m_editor->problems().size())
		return;
	const ScriptProblem p = m_editor->problems()[problem];
	const auto corrections = ScriptEditor::corrections(p);
	if (correction < corrections.size())
		m_editor->correct(p, corrections[correction]);
}

void ProblemsPanel::showMenu(const QPoint &pos)
{
	auto *row = m_list->itemAt(pos);
	const int index = row ? m_list->indexOfTopLevelItem(row) : -1;
	if (!m_editor || index < 0 || index >= m_editor->problems().size())
		return;
	const ScriptProblem p = m_editor->problems()[index];
	QMenu menu(this);
	const auto corrections = ScriptEditor::corrections(p);
	for (int k = 0; k < corrections.size(); k++)
		menu.addAction(corrections[k].label, this, [this, index, k]() { applyCorrection(index, k); });
	if (!p.module_file.isEmpty())
		menu.addAction(tr("Open %1").arg(moduleName(p)), this, [this, index]() { openModule(index); });
	if (!menu.isEmpty())
		menu.addSeparator();
	menu.addAction(tr("Go to line %1").arg(p.line + 1), this, [this, p]() { if (m_editor) m_editor->goToProblem(p); });
	menu.addAction(tr("Copy message"), this, [p]() { QApplication::clipboard()->setText(p.text()); });
	menu.exec(m_list->viewport()->mapToGlobal(pos));
}

} // namespace phonometrica
