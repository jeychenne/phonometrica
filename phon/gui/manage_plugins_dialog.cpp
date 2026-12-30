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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/gui/manage_plugins_dialog.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

ManagePluginsDialog::ManagePluginsDialog(Commands commands, QWidget *parent) :
	QDialog(parent), m_commands(std::move(commands))
{
	setWindowTitle(tr("Manage plugins"));
	resize(640, 420);
	auto *layout = new QVBoxLayout(this);

	auto *hint = new QLabel(tr("The commands, protocols, dictionaries and models of a plugin are only available if it is checked."), this);
	hint->setWordWrap(true);
	layout->addWidget(hint);

	m_tree = new QTreeWidget(this);
	m_tree->setRootIsDecorated(false);
	m_tree->setHeaderLabels({ tr("Plugin"), tr("Version"), tr("Content"), tr("Status") });
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	for (int column : { 1, 2, 3 })
		m_tree->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
	layout->addWidget(m_tree, 1);

	m_details = new QLabel(this);
	m_details->setWordWrap(true);
	m_details->setTextFormat(Qt::PlainText);
	m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
	Theme::setTone(m_details, TextTone::Hint);
	layout->addWidget(m_details);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_show = buttons->addButton(tr("Show folder"), QDialogButtonBox::ActionRole);
	m_reload = buttons->addButton(tr("Reload"), QDialogButtonBox::ActionRole);
	m_reload->setToolTip(tr("Load the plugin again, after its files were modified"));
	m_uninstall = buttons->addButton(tr("Uninstall..."), QDialogButtonBox::ActionRole);
	for (auto *button : buttons->buttons())
	{
		if (auto *push = qobject_cast<QPushButton *>(button)) push->setAutoDefault(false);
	}
	layout->addWidget(buttons);

	connect(m_tree, &QTreeWidget::currentItemChanged, this, &ManagePluginsDialog::updateDetails);
	connect(m_tree, &QTreeWidget::itemChanged, this, &ManagePluginsDialog::onItemChanged);
	connect(m_show, &QPushButton::clicked, this, [this]() {
		if (auto *item = current())
			QDesktopServices::openUrl(QUrl::fromLocalFile(qstr(item->path)));
	});
	connect(m_reload, &QPushButton::clicked, this, &ManagePluginsDialog::reloadCurrent);
	connect(m_uninstall, &QPushButton::clicked, this, &ManagePluginsDialog::uninstallCurrent);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	// Before the list is filled: the height of its last row is measured right away, with the style that it then has.
	m_tree->ensurePolished();
	fill();
	m_tree->setFocus();
}

bool ManagePluginsDialog::isDuplicate(const Item &item) const
{
	return item.status == Status::Failed && std::any_of(m_plugins.begin(), m_plugins.end(), [&](const Item &other) {
		return other.status == Status::Loaded && Plugin::same_id(other.manifest.id, item.manifest.id);
	});
}

void ManagePluginsDialog::fill(const String &path)
{
	int previous = m_tree->indexOfTopLevelItem(m_tree->currentItem());
	int selected = -1;
	{
		QSignalBlocker blocker(m_tree);
		m_tree->clear();
		m_plugins = m_commands.list();
		// By name, so that a plugin stays at its place when it is enabled or disabled.
		std::stable_sort(m_plugins.begin(), m_plugins.end(), [](const Item &a, const Item &b) {
			return QString::localeAwareCompare(qstr(a.manifest.name), qstr(b.manifest.name)) < 0;
		});
		for (auto &item : m_plugins)
		{
			auto &manifest = item.manifest;
			QStringList content;
			auto add = [&content](qsizetype n, const QString &one, const QString &several) {
				if (n > 0) content << (n == 1 ? one : several.arg(n));
			};
			add(item.commands, tr("1 command"), tr("%1 commands"));
			add(item.protocols, tr("1 protocol"), tr("%1 protocols"));
			add(qsizetype(manifest.dictionaries.size()), tr("1 dictionary"), tr("%1 dictionaries"));
			add(qsizetype(manifest.models.size()), tr("1 model"), tr("%1 models"));
			if (content.isEmpty())
				content << QStringLiteral("–");
			auto status = item.status == Status::Loaded ? tr("Enabled") : item.status == Status::Disabled ? tr("Disabled") : tr("Not loaded");

			auto *row = new QTreeWidgetItem(m_tree, { qstr(manifest.name), qstr(manifest.version), content.join(QStringLiteral(", ")), status });
			if (isDuplicate(item))
				row->setFlags(row->flags() & ~Qt::ItemIsUserCheckable);
			else
				row->setCheckState(0, item.status == Status::Disabled ? Qt::Unchecked : Qt::Checked);
			if (!path.empty() && item.path == path)
				selected = m_tree->topLevelItemCount() - 1;
		}
		if (selected < 0)
			selected = std::clamp(previous, 0, std::max(0, m_tree->topLevelItemCount() - 1));
		m_tree->setCurrentItem(m_tree->topLevelItem(selected));
	}
	updateDetails();
}

const ManagePluginsDialog::Item *ManagePluginsDialog::itemOf(QTreeWidgetItem *row) const
{
	int index = m_tree->indexOfTopLevelItem(row);
	return index < 0 || index >= int(m_plugins.size()) ? nullptr : &m_plugins[size_t(index)];
}

const ManagePluginsDialog::Item *ManagePluginsDialog::current() const
{
	return itemOf(m_tree->currentItem());
}

void ManagePluginsDialog::updateDetails()
{
	auto *item = current();
	m_show->setEnabled(item != nullptr);
	m_reload->setEnabled(item && item->status != Status::Disabled);
	m_uninstall->setEnabled(item && !item->system);
	if (!item)
	{
		m_details->setText(m_plugins.empty() ? tr("No plugin is installed.") : QString());
		return;
	}
	QStringList lines;
	if (item->status == Status::Failed)
		lines << tr("This plugin could not be loaded: %1").arg(qstr(item->problem));
	else if (auto &text = item->manifest.description; !text.empty())
		lines << qstr(text);
	if (item->ignored)
		lines << tr("Disabled by the file ignore.txt in its folder, which is deleted if you enable the plugin.");
	if (item->system)
		lines << tr("This plugin is supplied with Phonometrica.");
	if (!item->manifest.repository.empty())
		lines << tr("Repository: %1").arg(qstr(item->manifest.repository));
	lines << tr("Folder: %1").arg(QDir::toNativeSeparators(qstr(item->path)));
	m_details->setText(lines.join(QLatin1Char('\n')));
}

void ManagePluginsDialog::onItemChanged(QTreeWidgetItem *row, int column)
{
	auto *item = itemOf(row);
	if (!item || column != 0)
		return;
	const bool enabled = row->checkState(0) == Qt::Checked;
	if (enabled == (item->status != Status::Disabled))
		return;
	// The list is filled again: not while it is handling the click.
	QTimer::singleShot(0, this, [this, plugin = *item, enabled]() {
		m_commands.set_enabled(plugin, enabled);
		fill(plugin.path);
	});
}

void ManagePluginsDialog::reloadCurrent()
{
	if (auto *item = current())
	{
		auto plugin = *item;
		m_commands.reload(plugin);
		fill(plugin.path);
	}
}

void ManagePluginsDialog::uninstallCurrent()
{
	auto *item = current();
	if (!item || item->system)
		return;

	// The folder is deleted: it may contain files that the user wrote.
	auto plugin = *item;
	QMessageBox box(QMessageBox::Question, tr("Uninstall plugin"), tr("Uninstall \"%1\"?").arg(qstr(plugin.manifest.name)), QMessageBox::Cancel, this);
	auto info = tr("Its folder and all the files that it contains will be deleted:\n%1").arg(QDir::toNativeSeparators(qstr(plugin.path)));
	if (auto source = m_commands.source(plugin.manifest.id); !source.isEmpty())
	{
		info += QStringLiteral("\n\n") + tr("The folder in which you develop this plugin is kept, but it is removed from the list of the plugins that you can edit:\n%1")
			.arg(QDir::toNativeSeparators(source));
	}
	box.setInformativeText(info);
	auto *yes = box.addButton(tr("Uninstall"), QMessageBox::DestructiveRole);
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();
	if (box.clickedButton() != yes)
		return;
	m_commands.uninstall(plugin);
	fill();
}

} // namespace phonometrica
