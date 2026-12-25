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

#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/application/plugin.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/uninstall_plugin_dialog.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

UninstallPluginDialog::UninstallPluginDialog(std::function<std::vector<Item>()> list, std::function<void(const Item &)> uninstall,
                                             std::function<QString(const String &)> source, QWidget *parent) :
	QDialog(parent), m_list(std::move(list)), m_uninstall(std::move(uninstall)), m_source(std::move(source))
{
	setWindowTitle(tr("Uninstall plugins"));
	resize(580, 380);
	auto *layout = new QVBoxLayout(this);

	m_tree = new QTreeWidget(this);
	m_tree->setRootIsDecorated(false);
	m_tree->setHeaderLabels({ tr("Plugin"), tr("Version"), tr("Content") });
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	layout->addWidget(m_tree, 1);

	m_details = new QLabel(this);
	m_details->setWordWrap(true);
	m_details->setTextFormat(Qt::PlainText);
	m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
	Theme::setTone(m_details, TextTone::Hint);
	layout->addWidget(m_details);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_button = buttons->addButton(tr("Uninstall"), QDialogButtonBox::ActionRole);
	layout->addWidget(buttons);

	connect(m_tree, &QTreeWidget::currentItemChanged, this, &UninstallPluginDialog::updateDetails);
	connect(m_button, &QPushButton::clicked, this, &UninstallPluginDialog::uninstallCurrent);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	fill();
}

void UninstallPluginDialog::fill()
{
	m_tree->clear();
	m_plugins = m_list();
	for (auto &item : m_plugins)
	{
		auto *p = item.plugin;
		if (!p)
		{
			new QTreeWidgetItem(m_tree, { qstr(item.name), qstr(item.version), tr("Not loaded") });
			continue;
		}
		QStringList content;
		auto add = [&content](qsizetype n, const QString &one, const QString &several) {
			if (n > 0) content << (n == 1 ? one : several.arg(n));
		};
		auto &manifest = p->manifest();
		add(qsizetype(manifest.actions.size()), tr("1 command"), tr("%1 commands"));
		add(qsizetype(p->protocols().size()), tr("1 protocol"), tr("%1 protocols"));
		add(qsizetype(manifest.dictionaries.size()), tr("1 dictionary"), tr("%1 dictionaries"));
		add(qsizetype(manifest.models.size()), tr("1 model"), tr("%1 models"));
		new QTreeWidgetItem(m_tree, { qstr(item.name), qstr(item.version), content.join(QStringLiteral(", ")) });
	}
	if (!m_plugins.empty()) m_tree->setCurrentItem(m_tree->topLevelItem(0));
	updateDetails();
}

const UninstallPluginDialog::Item *UninstallPluginDialog::current() const
{
	int index = m_tree->indexOfTopLevelItem(m_tree->currentItem());
	return index < 0 || index >= int(m_plugins.size()) ? nullptr : &m_plugins[size_t(index)];
}

void UninstallPluginDialog::updateDetails()
{
	auto *p = current();
	m_button->setEnabled(p != nullptr);
	if (!p)
	{
		m_details->setText(m_plugins.empty() ? tr("No plugin is installed.") : QString());
		return;
	}
	QStringList lines;
	if (!p->plugin)
		lines << tr("This plugin could not be loaded: %1").arg(qstr(p->problem));
	else if (auto &text = p->plugin->manifest().description; !text.empty())
		lines << qstr(text);
	lines << tr("Folder: %1").arg(QDir::toNativeSeparators(qstr(p->path)));
	m_details->setText(lines.join(QLatin1Char('\n')));
}

void UninstallPluginDialog::uninstallCurrent()
{
	auto *p = current();
	if (!p)
		return;

	// The folder is deleted: it may contain files that the user wrote.
	QMessageBox box(QMessageBox::Question, windowTitle(), tr("Uninstall \"%1\"?").arg(qstr(p->name)), QMessageBox::Cancel, this);
	auto info = tr("Its folder and all the files that it contains will be deleted:\n%1").arg(QDir::toNativeSeparators(qstr(p->path)));
	if (auto source = m_source(p->id); !source.isEmpty())
	{
		info += QStringLiteral("\n\n") + tr("The folder in which you develop this plugin is kept, and you can still edit its files:\n%1")
			.arg(QDir::toNativeSeparators(source));
	}
	box.setInformativeText(info);
	auto *yes = box.addButton(tr("Uninstall"), QMessageBox::DestructiveRole);
	box.setDefaultButton(QMessageBox::Cancel);
	box.exec();
	if (box.clickedButton() != yes)
		return;
	m_uninstall(*p);
	fill();
}

} // namespace phonometrica
