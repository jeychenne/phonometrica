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
 * Created: 27/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/gui/shortcuts_page.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static constexpr int ID_ROLE = Qt::UserRole;

static QString shown_key(const QKeySequence &key)
{
	return key.toString(QKeySequence::NativeText);
}

ShortcutsPage::ShortcutsPage(QWidget *parent) :
	QWidget(parent), m_chosen(CommandRegistry::chosenKeys())
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(20, 16, 20, 16);
	layout->setSpacing(10);

	m_search = new QLineEdit;
	m_search->setObjectName(QStringLiteral("shortcutSearch"));
	m_search->setPlaceholderText(tr("Search commands and keys"));
	m_search->setClearButtonEnabled(true);
	auto *reset_button = new QPushButton(tr("Default shortcuts"));
	reset_button->setToolTip(tr("Give all the commands their default keys"));
	reset_button->setAutoDefault(false);
	auto *top = new QHBoxLayout;
	top->setSpacing(8);
	top->addWidget(m_search, 1);
	top->addWidget(reset_button);
	layout->addLayout(top);

	m_tree = new QTreeWidget;
	m_tree->setObjectName(QStringLiteral("shortcutList"));
	m_tree->setHeaderLabels({ tr("Command"), tr("Shortcut") });
	m_tree->setUniformRowHeights(true);
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_tree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
	m_tree->header()->resizeSection(1, 160);
	layout->addWidget(m_tree, 1);

	// The selected command.
	auto *card = new QWidget;
	card->setObjectName(QStringLiteral("settingsCard"));
	card->setAttribute(Qt::WA_StyledBackground, true);
	auto *card_layout = new QVBoxLayout(card);
	card_layout->setContentsMargins(14, 12, 14, 12);
	card_layout->setSpacing(8);
	m_name = new QLabel;
	m_name->setTextFormat(Qt::PlainText);
	m_edit = new QKeySequenceEdit;
	m_edit->setObjectName(QStringLiteral("shortcutKey"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	m_edit->setMaximumSequenceLength(1);
#endif
	m_edit->setFixedWidth(160);
	m_remove = new QPushButton(tr("Remove"));
	m_remove->setToolTip(tr("Leave this command without a key"));
	m_default = new QPushButton(tr("Default"));
	auto *row = new QHBoxLayout;
	row->setSpacing(8);
	row->addWidget(m_name, 1);
	row->addWidget(m_edit);
	row->addWidget(m_remove);
	row->addWidget(m_default);
	card_layout->addLayout(row);
	m_message = new QLabel;
	m_message->setObjectName(QStringLiteral("shortcutMessage"));
	m_message->setTextFormat(Qt::PlainText);
	m_message->setWordWrap(true);
	m_reassign = new QPushButton(tr("Reassign"));
	m_reassign->setToolTip(tr("Give this key to the selected command"));
	auto *message_row = new QHBoxLayout;
	message_row->setSpacing(8);
	message_row->addWidget(m_message, 1);
	message_row->addWidget(m_reassign);
	card_layout->addLayout(message_row);
	// The card keeps its height when the button appears.
	card_layout->addStrut(0);
	message_row->addStrut(m_reassign->sizeHint().height());
	layout->addWidget(card);
	for (auto *button : { m_remove, m_default, m_reassign })
		button->setAutoDefault(false);

	connect(m_search, &QLineEdit::textChanged, this, &ShortcutsPage::filter);
	connect(reset_button, &QPushButton::clicked, this, &ShortcutsPage::reset);
	connect(m_tree, &QTreeWidget::currentItemChanged, this, &ShortcutsPage::showCurrent);
	connect(m_tree, &QTreeWidget::itemActivated, this, [this]() { if (current()) m_edit->setFocus(); });
	connect(m_edit, &QKeySequenceEdit::keySequenceChanged, this, [this](const QKeySequence &key) {
		// An empty sequence is only the start of a new one.
		if (!key.isEmpty()) setKey(QKeySequence(key[0]));
	});
	connect(m_remove, &QPushButton::clicked, this, [this]() { setKey({}); });
	connect(m_default, &QPushButton::clicked, this, [this]() { if (auto *command = current()) setKey(command->key); });
	connect(m_reassign, &QPushButton::clicked, this, [this]() { setKey(m_wanted, true); });

	// Before the list is filled: the height of the rows is measured once, with the style that they then have.
	m_tree->ensurePolished();
	fill();
	showCurrent();
}

void ShortcutsPage::fill()
{
	using Scope = CommandRegistry::Scope;
	const std::pair<Scope, QString> places[] = {
		{ Scope::Window, tr("Main window") },
		{ Scope::Sound, tr("Sounds and annotations") },
		{ Scope::Annotation, tr("Annotations") },
		{ Scope::Script, tr("Scripts") },
		{ Scope::DataTable, tr("Concordances and datasets") },
		{ Scope::Concordance, tr("Concordances") },
		{ Scope::Dataset, tr("Datasets") },
		{ Scope::Note, tr("Notes") },
		{ Scope::Analysis, tr("Analyses") }
	};

	auto addPlace = [this](const QString &name) {
		auto *item = new QTreeWidgetItem(m_tree, { name });
		item->setFlags(Qt::ItemIsEnabled);
		item->setFirstColumnSpanned(true);
		item->setExpanded(true);
		return item;
	};
	auto addCommand = [this](QTreeWidgetItem *place, const CommandRegistry::Command &command) {
		auto *item = new QTreeWidgetItem(place, { command.title() });
		item->setData(0, ID_ROLE, command.id);
		m_rows.insert(command.id, item);
	};

	for (auto &[scope, name] : places)
	{
		auto *place = addPlace(name);
		for (auto &command : CommandRegistry::commands())
			if (command.scope == scope) addCommand(place, command);
	}
	QHash<QString, QTreeWidgetItem *> plugins;
	for (auto *command : CommandRegistry::pluginCommands())
	{
		auto *&place = plugins[command->group];
		if (!place)
			place = addPlace(tr("Plugin %1").arg(command->group));
		addCommand(place, *command);
	}
	updateKeys();
}

void ShortcutsPage::updateKeys()
{
	m_keys = CommandRegistry::resolve(m_chosen);
	for (auto it = m_rows.cbegin(); it != m_rows.cend(); ++it)
	{
		auto *item = it.value();
		const auto key = m_keys.value(it.key());
		const auto default_key = CommandRegistry::find(it.key())->key;
		const bool changed = key != default_key;
		item->setText(1, shown_key(key));
		// The keys that are not the default ones stand out.
		auto font = m_tree->font();
		font.setBold(changed);
		item->setFont(0, font);
		item->setFont(1, font);
		item->setToolTip(1, !changed ? QString() : default_key.isEmpty() ? tr("No key by default")
		                                         : tr("Default key: %1").arg(shown_key(default_key)));
	}
}

void ShortcutsPage::filter()
{
	const auto text = m_search->text().trimmed();
	auto matches = [&text](QTreeWidgetItem *place, QTreeWidgetItem *row) {
		if (row->text(0).contains(text, Qt::CaseInsensitive) || row->text(1).contains(text, Qt::CaseInsensitive))
			return true;
		// The name of a plugin gives all its commands.
		return row->data(0, ID_ROLE).toString().startsWith(QStringLiteral("plugin.")) && place->text(0).contains(text, Qt::CaseInsensitive);
	};
	for (int i = 0; i < m_tree->topLevelItemCount(); i++)
	{
		auto *place = m_tree->topLevelItem(i);
		bool any = false;
		for (int k = 0; k < place->childCount(); k++)
		{
			auto *row = place->child(k);
			const bool found = matches(place, row);
			row->setHidden(!found);
			any = any || found;
		}
		place->setHidden(!any);
	}
	// The editor below the list is that of a command that is visible.
	if (auto *item = m_tree->currentItem(); item && item->isHidden())
		m_tree->setCurrentItem(nullptr);
	else if (item)
		m_tree->scrollToItem(item);
}

const CommandRegistry::Command *ShortcutsPage::current() const
{
	auto *item = m_tree->currentItem();
	return item ? CommandRegistry::find(item->data(0, ID_ROLE).toString()) : nullptr;
}

void ShortcutsPage::showCurrent()
{
	auto *command = current();
	const auto key = command ? m_keys.value(command->id) : QKeySequence();
	m_name->setText(command ? command->title() : QString());
	{
		QSignalBlocker blocker(m_edit);
		m_edit->setKeySequence(key);
	}
	m_edit->setEnabled(command != nullptr);
	m_remove->setEnabled(!key.isEmpty());
	m_default->setEnabled(command && key != command->key);
	setMessage(command ? tr("Click in the field and press the new key.") : tr("Select a command to change its key."), false);
}

void ShortcutsPage::setMessage(const QString &text, bool problem)
{
	m_message->setText(text);
	Theme::setTone(m_message, problem ? TextTone::Warning : TextTone::Hint);
	m_reassign->setVisible(!m_wanted.isEmpty());
}

void ShortcutsPage::setKey(QKeySequence key, bool confirmed)
{
	auto *command = current();
	if (!command)
		return;
	m_wanted = QKeySequence();
	if (key == m_keys.value(command->id))
	{
		showCurrent();
		return;
	}
	if (!key.isEmpty())
	{
		if (auto problem = CommandRegistry::fixedKeyProblem(key, command->scope); !problem.isEmpty())
		{
			setMessage(tr("%1 cannot be a shortcut: %2.").arg(shown_key(key), problem), true);
			return;
		}
	}
	QStringList names;
	for (auto *other : CommandRegistry::holders(key, command->scope, command->id, m_keys))
		names << QStringLiteral("\"%1\"").arg(other->title());
	if (!names.isEmpty() && !confirmed)
	{
		m_wanted = key;
		setMessage(tr("%1 is the key of %2.").arg(shown_key(key), names.join(QStringLiteral(", "))), true);
		return;
	}
	CommandRegistry::choose(m_chosen, command->id, key);
	updateKeys();
	showCurrent();
	if (!names.isEmpty())
		setMessage(tr("Commands without a key from now on: %1.").arg(names.join(QStringLiteral(", "))), false);
}

void ShortcutsPage::reset()
{
	// The keys of the plugins that are not loaded are kept.
	for (auto it = m_rows.cbegin(); it != m_rows.cend(); ++it)
		m_chosen.remove(it.key());
	m_wanted = QKeySequence();
	updateKeys();
	showCurrent();
}

void ShortcutsPage::apply()
{
	if (m_chosen == CommandRegistry::chosenKeys())
		return;
	CommandRegistry::setChosenKeys(m_chosen);
	CommandRegistry::saveKeys();
}

} // namespace phonometrica
