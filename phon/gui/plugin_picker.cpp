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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/


#include <QComboBox>
#include <QDir>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/plugin_picker.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

static String s_last;

PluginPicker::PluginPicker(PluginSources &sources, QWidget *parent) : QWidget(parent), m_sources(sources)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(8);
	m_combo = new QComboBox(this);
	m_combo->setObjectName(QStringLiteral("pluginCombo"));
	m_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	layout->addWidget(m_combo, 1);
	auto *other = new QPushButton(tr("Other folder..."), this);
	other->setToolTip(tr("Choose a plugin that you develop in another folder, such as a clone of its repository"));
	other->setAutoDefault(false);
	layout->addWidget(other);
	m_remove = new QPushButton(tr("Remove from list"), this);
	m_remove->setObjectName(QStringLiteral("removePluginFolder"));
	m_remove->setToolTip(tr("Remove this folder from the list. Its files are not deleted."));
	m_remove->setAutoDefault(false);
	layout->addWidget(m_remove);
	setFocusProxy(m_combo);

	fill(s_last);
	updateButtons();
	connect(other, &QPushButton::clicked, this, &PluginPicker::chooseFolder);
	connect(m_remove, &QPushButton::clicked, this, &PluginPicker::removeFolder);
	connect(m_combo, &QComboBox::currentIndexChanged, this, [this]() {
		if (auto *folder = current())
			s_last = folder->path;
		updateButtons();
		emit changed();
	});
}

void PluginPicker::fill(const String &selected)
{
	QSignalBlocker blocker(m_combo);
	m_folders = m_sources.folders();
	m_combo->clear();
	for (size_t i = 0; i < m_folders.size(); i++)
	{
		auto &folder = m_folders[i];
		auto path = QDir::toNativeSeparators(qstr(folder.path));
		QString text = qstr(folder.name);
		if (!folder.in_place)
		{
			QString home = QDir::toNativeSeparators(QDir::homePath());
			if (!folder.installed)
				text = tr("%1 (not installed)").arg(text);
			text += QStringLiteral("   —   %1").arg(path.startsWith(home) ? QLatin1Char('~') + path.mid(home.size()) : path);
		}
		m_combo->addItem(text);
		m_combo->setItemData(int(i), path, Qt::ToolTipRole);
		if (folder.path == selected)
			m_combo->setCurrentIndex(int(i));
	}
	if (m_folders.empty())
		m_combo->setPlaceholderText(tr("No plugin"));
	m_combo->setEnabled(!m_folders.empty());
}

const PluginSources::Folder *PluginPicker::current() const
{
	int i = m_combo->currentIndex();
	return (i >= 0 && size_t(i) < m_folders.size()) ? &m_folders[size_t(i)] : nullptr;
}

void PluginPicker::chooseFolder()
{
	auto dir = getExistingDirectory(this, tr("Choose the folder of a plugin"));
	if (dir.isEmpty())
		return;
	try
	{
		auto bytes = dir.toUtf8();
		m_sources.remember(String(bytes.constData(), bytes.size()));
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Choose a plugin"), QString::fromUtf8(e.what()));
		return;
	}
	// Select it: its path may be written in another way in the list.
	fill(String());
	for (size_t i = 0; i < m_folders.size(); i++)
	{
		if (QFileInfo(qstr(m_folders[i].path)) == QFileInfo(dir))
			m_combo->setCurrentIndex(int(i));
	}
	if (auto *folder = current())
		s_last = folder->path;
	updateButtons();
	emit changed();
}

void PluginPicker::removeFolder()
{
	auto *folder = current();
	if (!folder || folder->in_place)
		return;
	m_sources.forget(folder->path);
	// The installed copy of the plugin, if there is one, takes the place of its source.
	fill(String());
	s_last = current() ? current()->path : String();
	updateButtons();
	emit changed();
}

void PluginPicker::updateButtons()
{
	// Plugins that are edited where they are installed leave the list when they are uninstalled.
	auto *folder = current();
	m_remove->setVisible(folder && !folder->in_place);
}

} // namespace phonometrica
