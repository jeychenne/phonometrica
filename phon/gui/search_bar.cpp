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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QHBoxLayout>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QKeyEvent>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/regex.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

SearchBar::SearchBar(QWidget *parent) :
	QWidget(parent)
{
	setupUi();
	hide();
}

void SearchBar::setupUi()
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(4, 2, 4, 2);

	// Close button
	m_close_btn = new QPushButton(this);
	m_close_btn->setIcon(Theme::icon(QStringLiteral(":/icons/x.svg")));
	m_close_btn->setIconSize(QSize(14, 14));
	m_close_btn->setFixedSize(24, 24);
	m_close_btn->setFlat(true);
	m_close_btn->setToolTip(tr("Close (Escape)"));
	layout->addWidget(m_close_btn);
	connect(m_close_btn, &QPushButton::clicked, this, &QWidget::hide);

	// Layer selector (hidden by default; shown when setLayerChoices() is called).
	m_layer_combo = new QComboBox(this);
	m_layer_combo->setToolTip(tr("Layer to search in"));
	m_layer_combo->hide();
	layout->addWidget(m_layer_combo);

	// Search field
	m_search_edit = new QLineEdit(this);
	m_search_edit->setPlaceholderText(tr("Find text"));
	m_search_edit->setClearButtonEnabled(true);
	layout->addWidget(m_search_edit);

	// Find button
	m_find_btn = new QPushButton(tr("Find"), this);
	layout->addWidget(m_find_btn);
	connect(m_find_btn, &QPushButton::clicked, this, &SearchBar::findRequested);

	// With setLive().
	auto add_button = [this, layout](const QString &icon, const QString &tooltip) {
		auto *button = new QPushButton(this);
		button->setIcon(Theme::icon(icon));
		button->setIconSize(QSize(14, 14));
		button->setFixedSize(26, 24);
		button->setToolTip(tooltip);
		button->setFocusPolicy(Qt::NoFocus);
		button->hide();
		layout->addWidget(button);
		return button;
	};
	m_previous_btn = add_button(QStringLiteral(":/icons/arrow-up.svg"), tr("Previous match"));
	CommandRegistry::setToolTip(m_previous_btn, tr("Previous match"), "script.find_previous");
	m_next_btn = add_button(QStringLiteral(":/icons/arrow-down.svg"), tr("Next match"));
	CommandRegistry::setToolTip(m_next_btn, tr("Next match"), "script.find_next");
	connect(m_previous_btn, &QPushButton::clicked, this, &SearchBar::previousRequested);
	connect(m_next_btn, &QPushButton::clicked, this, &SearchBar::findRequested);
	m_matches = new QLabel(this);
	m_matches->setObjectName(QStringLiteral("searchMatches"));
	m_matches->setMinimumWidth(fontMetrics().horizontalAdvance(tr("%1 of %2").arg(1000).arg(1000)));
	m_matches->hide();
	layout->addWidget(m_matches);

	// Replace field
	m_replace_edit = new QLineEdit(this);
	m_replace_edit->setPlaceholderText(tr("Replace with"));
	m_replace_edit->setClearButtonEnabled(true);
	layout->addWidget(m_replace_edit);

	// Replace buttons
	m_replace_btn = new QPushButton(tr("Replace"), this);
	layout->addWidget(m_replace_btn);
	connect(m_replace_btn, &QPushButton::clicked, this, &SearchBar::replaceRequested);

	m_replace_all_btn = new QPushButton(tr("Replace all"), this);
	layout->addWidget(m_replace_all_btn);
	connect(m_replace_all_btn, &QPushButton::clicked, this, &SearchBar::replaceAllRequested);

	// Options
	m_case_check = new QCheckBox(tr("Case"), this);
	m_case_check->setToolTip(tr("Case sensitive"));
	layout->addWidget(m_case_check);

	m_regex_check = new QCheckBox(tr("Regex"), this);
	m_regex_check->setToolTip(tr("Use regular expressions"));
	layout->addWidget(m_regex_check);

	// Enter in the search field triggers find
	connect(m_search_edit, &QLineEdit::returnPressed, this, &SearchBar::findRequested);

	// Enter in the replace field triggers replace
	connect(m_replace_edit, &QLineEdit::returnPressed, this, &SearchBar::replaceRequested);
}

void SearchBar::setLive()
{
	m_find_btn->hide();
	m_previous_btn->show();
	m_next_btn->show();
	m_matches->show();
	connect(m_search_edit, &QLineEdit::textChanged, this, &SearchBar::searchChanged);
	connect(m_case_check, &QCheckBox::toggled, this, &SearchBar::searchChanged);
	connect(m_regex_check, &QCheckBox::toggled, this, &SearchBar::searchChanged);
	m_search_edit->installEventFilter(this);
}

void SearchBar::showMatches(int current, int count)
{
	QString text;
	if (count == 0)
		text = searchText().isEmpty() ? QString() : tr("Not found");
	else if (current >= 0)
		text = tr("%1 of %2").arg(current + 1).arg(count);
	else
		text = count == 1 ? tr("1 match") : tr("%1 matches").arg(count);
	showMessage(text, count == 0);
	m_previous_btn->setEnabled(count > 0);
	m_next_btn->setEnabled(count > 0);
}

void SearchBar::showMessage(const QString &text, bool error)
{
	m_matches->setText(text);
	Theme::setTone(m_matches, error ? TextTone::Error : TextTone::Hint);
}

void SearchBar::setSearchText(const QString &text)
{
	m_search_edit->setText(text);
}

bool SearchBar::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_search_edit && event->type() == QEvent::KeyPress)
	{
		auto *key = static_cast<QKeyEvent *>(event);
		if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ShiftModifier))
		{
			emit previousRequested();
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}

void SearchBar::hideEvent(QHideEvent *event)
{
	QWidget::hideEvent(event);
	// Not when the whole view is hidden.
	if (isHidden())
		emit searchChanged();
}

void SearchBar::setSearch()
{
	m_replace_edit->hide();
	m_replace_btn->hide();
	m_replace_all_btn->hide();
	show();
	m_search_edit->setFocus();
	m_search_edit->selectAll();
}

void SearchBar::setSearchAndReplace()
{
	m_replace_edit->show();
	m_replace_btn->show();
	m_replace_all_btn->show();
	show();
	m_search_edit->setFocus();
	m_search_edit->selectAll();
}

QString SearchBar::searchText() const
{
	return m_search_edit->text();
}

QString SearchBar::replacementText() const
{
	return m_replace_edit->text();
}

bool SearchBar::usesRegex() const
{
	return m_regex_check->isChecked();
}

bool SearchBar::isCaseSensitive() const
{
	return m_case_check->isChecked();
}

void SearchBar::setLayerChoices(const QStringList &layer_names)
{
	m_layer_combo->clear();
	m_layer_combo->addItem(tr("(All layers)"));
	for (auto &name : layer_names)
		m_layer_combo->addItem(name);
	m_layer_combo->show();
}

int SearchBar::selectedLayer() const
{
	// Index 0 = "(All layers)" → return 0.
	// Index 1..N → return 1-based layer index.
	return m_layer_combo ? m_layer_combo->currentIndex() : 0;
}

bool SearchBar::expandReplacement(const QString &pattern, bool case_sensitive, const QString &matched,
                                  const QString &replacement, QString &result, QString &error)
{
	try
	{
		Regex re(String("^(?:" + pattern + ")$"), case_sensitive ? Regex::None : Regex::Caseless);
		auto m = re.match(String(matched));
		if (!m.has_match())
		{
			// The editor's regex engine accepted a match that the application's does not: keep the text as typed.
			result = replacement;
			return true;
		}
		result = QString(m.expand(String(replacement)));
		return true;
	}
	catch (std::exception &e)
	{
		error = QString::fromUtf8(e.what());
		return false;
	}
}

} // namespace phonometrica
