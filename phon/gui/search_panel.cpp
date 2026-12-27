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
 * Purpose: see search_panel.hpp.                                                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/match_list.hpp>
#include <phon/gui/search_panel.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// This page only searches scripts: the search in the corpus is elsewhere.
static QString annotation_hint()
{
	return QStringLiteral("<br><br>") + SearchPanel::tr("To search annotations, use %1.")
		.arg(QStringLiteral("<a href=\"annotations\">%1</a>").arg(SearchPanel::tr("Analysis &gt; Find in annotations")));
}

SearchPanel::SearchPanel(QWidget *parent) :
	QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 4, 0, 4);
	layout->setSpacing(4);

	auto *bar = new QHBoxLayout;
	bar->setContentsMargins(8, 0, 12, 0);
	bar->setSpacing(10);
	m_edit = new QLineEdit(this);
	m_edit->setObjectName(QStringLiteral("scriptSearch"));
	m_edit->setPlaceholderText(tr("Find in scripts"));
	m_edit->setClearButtonEnabled(true);
	m_edit->setMaximumWidth(360);
	m_edit->addAction(Theme::icon(QStringLiteral(":/icons/search.svg")), QLineEdit::LeadingPosition);
	bar->addWidget(m_edit, 1);
	m_case = new QCheckBox(tr("Case"), this);
	m_case->setToolTip(tr("Case sensitive"));
	bar->addWidget(m_case);
	m_regex = new QCheckBox(tr("Regex"), this);
	m_regex->setToolTip(tr("Use regular expressions"));
	bar->addWidget(m_regex);
	m_summary = new QLabel(this);
	m_summary->setObjectName(QStringLiteral("searchSummary"));
	Theme::setTone(m_summary, TextTone::Hint);
	bar->addWidget(m_summary, 1);
	layout->addLayout(bar);

	m_list = new MatchList(false, this);
	layout->addWidget(m_list, 1);
	m_empty = new QLabel(this);
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setObjectName(QStringLiteral("searchHint"));
	m_empty->setTextFormat(Qt::RichText);
	m_empty->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
	m_empty->setWordWrap(true);
	m_empty->setContentsMargins(12, 12, 12, 12);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty, 1);

	connect(m_edit, &QLineEdit::returnPressed, this, &SearchPanel::search);
	connect(m_case, &QCheckBox::toggled, this, &SearchPanel::search);
	connect(m_regex, &QCheckBox::toggled, this, &SearchPanel::search);
	connect(m_list, &MatchList::locationActivated, this, &SearchPanel::locationActivated);
	connect(m_empty, &QLabel::linkActivated, this, &SearchPanel::annotationSearchRequested);
	// Matches of a text that is not there anymore would be misleading. The uses of a name do not depend on the field.
	connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &text) {
		if (text.isEmpty() && !m_uses)
			clearResults();
	});
	clearResults();
}

void SearchPanel::clearResults()
{
	showLocations({});
	m_summary->clear();
	m_empty->setText(tr("Find a text in the scripts of the project, or in those that are in the same folder or plugin as the current one. ")
	                 + CommandRegistry::withKey(tr("The uses of a name are listed here too"), "script.find_uses") + QLatin1Char('.')
	                 + annotation_hint());
}

void SearchPanel::startSearch(const QString &text)
{
	if (!text.isEmpty())
	{
		m_edit->setText(text);
		search();
	}
	m_edit->setFocus();
	m_edit->selectAll();
}

void SearchPanel::search()
{
	if (m_edit->text().isEmpty())
		return;
	m_uses = false;
	QString error;
	const auto found = ScriptWorkspace::instance().search(m_file, m_edit->text(), m_case->isChecked(), m_regex->isChecked(), &error);
	showLocations(found);
	Theme::setTone(m_summary, error.isEmpty() ? TextTone::Hint : TextTone::Error);
	if (!error.isEmpty())
	{
		m_summary->setText(error);
		m_empty->clear();
		return;
	}
	const QString matches = found.size() == 1 ? tr("1 match") : tr("%1 matches").arg(found.size());
	m_summary->setText(found.isEmpty() ? QString() : m_list->fileCount() == 1 ? tr("%1 in 1 script").arg(matches)
	                                                                         : tr("%1 in %2 scripts").arg(matches).arg(m_list->fileCount()));
	m_empty->setText(tr("\u201C%1\u201D was not found in the scripts.").arg(m_edit->text().toHtmlEscaped()) + annotation_hint());
}

void SearchPanel::showUses(const QString &name, const QVector<ScriptLocation> &uses)
{
	m_edit->clear();
	m_uses = true;
	showLocations(uses);
	Theme::setTone(m_summary, TextTone::Hint);
	const QString count = uses.size() == 1 ? tr("1 use of %1").arg(name) : tr("%1 uses of %2").arg(uses.size()).arg(name);
	m_summary->setText(m_list->fileCount() == 1 ? tr("%1 in 1 script").arg(count) : tr("%1 in %2 scripts").arg(count).arg(m_list->fileCount()));
}

void SearchPanel::showLocations(const QVector<ScriptLocation> &locations)
{
	m_list->setLocations(locations);
	m_list->setVisible(!locations.isEmpty());
	m_empty->setVisible(locations.isEmpty());
}

} // namespace phonometrica
