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
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/dictionary_field.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/plugin_resource_dialogs.hpp>
#include <phon/gui/plugin_updater.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// The dictionaries offered by "Download...".
const std::vector<PublishedPlugin> &published_plugins()
{
	static const std::vector<PublishedPlugin> plugins = {
		{ "French lexicons", "https://github.com/jeychenne/french-lexicons", {
			{ "lexicon-french", "French (standard)", "CC BY-SA 4.0" },
			{ "lexicon-southern-french", "French (Southern)", "CC BY-SA 4.0" } } },
		{ "English lexicons", "https://github.com/jeychenne/english-lexicons", {
			{ "lexicon-american-english", "English (American)", "BSD 2-Clause" } } },
	};
	return plugins;
}

constexpr int MAX_RECENT = 5;
const QString RECENT_KEY = QStringLiteral("align/recent_dictionaries");

QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

// One way to write a path, to compare two of them.
QString normalized(const QString &path)
{
	return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

} // namespace

DictionaryField::DictionaryField(const QString &path, QWidget *parent) : QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *row = new QHBoxLayout;
	m_combo = new QComboBox(this);
	m_combo->setObjectName(QStringLiteral("dictionaryCombo"));
	m_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_combo->setMinimumContentsLength(20);
	m_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_combo->setPlaceholderText(tr("Choose a dictionary"));
	row->addWidget(m_combo, 1);
	auto *browse_button = new QPushButton(tr("Browse..."), this);
	browse_button->setToolTip(tr("Choose a dictionary file in MFA format (e.g. french_mfa.dict)"));
	browse_button->setAutoDefault(false);
	row->addWidget(browse_button);
	auto *download_button = new QPushButton(tr("Download..."), this);
	download_button->setToolTip(tr("Install a dictionary made for Phonometrica"));
	download_button->setAutoDefault(false);
	row->addWidget(download_button);
	layout->addLayout(row);

	m_hint = new QLabel(this);
	m_hint->setTextFormat(Qt::RichText);
	m_hint->setWordWrap(true);
	Theme::setTone(m_hint, TextTone::Hint);
	layout->addWidget(m_hint);
	setFocusProxy(m_combo);

	fill(path);
	connect(m_combo, &QComboBox::currentIndexChanged, this, [this]() {
		updateHint();
		emit changed();
	});
	connect(browse_button, &QPushButton::clicked, this, &DictionaryField::browse);
	connect(download_button, &QPushButton::clicked, this, &DictionaryField::download);
	connect(m_hint, &QLabel::linkActivated, this, [this](const QString &link) {
		if (link == QLatin1String("details")) showDetails();
		else QDesktopServices::openUrl(QUrl(link));
	});
}

QString DictionaryField::path() const
{
	return m_combo->currentData().toString();
}

QString DictionaryField::rememberedPath() const
{
	return path().isEmpty() && m_unavailable ? qstr(m_unavailable->path) : path();
}

QString DictionaryField::language() const
{
	auto *d = current();
	return d ? qstr(d->info.language) : QString();
}

const InstalledDictionary *DictionaryField::current() const
{
	auto chosen = normalized(path());
	for (auto &d : m_installed)
		if (normalized(qstr(d.path)) == chosen) return &d;
	return nullptr;
}

void DictionaryField::fill(const QString &path)
{
	QSignalBlocker blocker(m_combo);
	m_combo->clear();
	m_installed.clear();
	m_disabled.clear();
	if (auto *window = MainWindow::instance(); window && window->pluginUpdater())
	{
		m_installed = installed_dictionaries(window->pluginUpdater()->session());
		m_disabled = disabled_dictionaries(window->pluginUpdater()->session());
	}

	for (auto &d : m_installed)
	{
		m_combo->addItem(qstr(d.info.name), qstr(d.path));
		m_combo->setItemData(m_combo->count() - 1, qstr(d.info.description), Qt::ToolTipRole);
	}

	auto add_file = [this](const QString &file) {
		for (int i = 0; i < m_combo->count(); i++)
			if (normalized(m_combo->itemData(i).toString()) == normalized(file)) return i;
		auto native = QDir::toNativeSeparators(file);
		m_combo->addItem(QFileInfo(file).fileName(), native);
		m_combo->setItemData(m_combo->count() - 1, native, Qt::ToolTipRole);
		return m_combo->count() - 1;
	};
	auto find_disabled = [this](const QString &file) -> const InstalledDictionary * {
		for (auto &d : m_disabled)
			if (normalized(qstr(d.path)) == normalized(file)) return &d;
		return nullptr;
	};
	for (auto &file : DialogSettings().value(RECENT_KEY).toStringList())
		if (QFileInfo(file).isFile() && !find_disabled(file)) add_file(file);

	// A file that no longer exists is kept, so that the dialog can say so rather than silently use another one.
	m_unavailable = find_disabled(path);
	m_combo->setCurrentIndex(path.isEmpty() || m_unavailable ? -1 : add_file(path));
	updateHint();
}

void DictionaryField::updateHint()
{
	auto file = path();
	if (auto *d = current())
	{
		m_hint->setText(plugin_resource_hint(d->info, d->plugin, d->plugin_version));
	}
	else if (file.isEmpty() && m_unavailable)
	{
		m_hint->setText(disabled_resource_hint(m_unavailable->info, m_unavailable->plugin));
	}
	else if (!file.isEmpty() && !QFileInfo(file).isFile())
	{
		m_hint->setText(tr("<small>This file does not exist: %1</small>").arg(file.toHtmlEscaped()));
	}
	else
	{
		m_hint->setText(tr("<small>Dictionaries for many languages: "
			"<a href=\"https://mfa-models.readthedocs.io/en/latest/dictionary/index.html\">MFA dictionaries</a> "
			"(CC BY 4.0). Phone symbols must be IPA.</small>"));
	}
}

void DictionaryField::saveSettings() const
{
	auto file = path();
	if (file.isEmpty() || current() || !QFileInfo(file).isFile())
		return;
	DialogSettings settings;
	auto recent = settings.value(RECENT_KEY).toStringList();
	recent.removeIf([&](const QString &other) { return normalized(other) == normalized(file); });
	recent.prepend(file);
	settings.setValue(RECENT_KEY, recent.mid(0, MAX_RECENT));
}

void DictionaryField::browse()
{
	// Start in the folder of the current file, unless it belongs to a plugin.
	auto start = path().isEmpty() || current() ? QDir::homePath() : QFileInfo(path()).absolutePath();
	auto file = QFileDialog::getOpenFileName(this, tr("Select pronunciation dictionary"), start,
	                                         tr("Dictionary (*.dict *.txt);;All files (*)"));
	if (file.isEmpty())
		return;
	fill(file);
	emit changed();
}

void DictionaryField::showDetails()
{
	if (auto *d = current())
		show_plugin_resource(this, d->info, d->plugin, d->plugin_version, QFileInfo(qstr(d->path)).absolutePath());
}

void DictionaryField::download()
{
	auto *plugin = download_published_plugin(this, tr("Download dictionaries"), tr("Choose a plugin. All its dictionaries are installed together."),
		published_plugins(), [this](const PublishedResource &r) {
			return std::any_of(m_installed.begin(), m_installed.end(), [&](auto &d) { return Plugin::same_id(d.info.id, String(r.id)); });
		});
	if (!plugin)
		return;

	// List the dictionaries again. Keep the current one if it belongs to this plugin, otherwise choose the first one.
	fill(rememberedPath());
	const InstalledDictionary *first = nullptr;
	for (auto &r : plugin->resources)
	{
		for (auto &d : m_installed)
		{
			if (!Plugin::same_id(d.info.id, String(r.id))) continue;
			if (&d == current()) return;
			if (!first) first = &d;
		}
	}
	if (first)
	{
		fill(qstr(first->path));
		emit changed();
	}
}

} // namespace phonometrica
