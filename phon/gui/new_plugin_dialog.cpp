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


#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <phon/gui/new_plugin_dialog.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/version.hpp>

namespace phonometrica {

static QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

static String pstr(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

NewPluginDialog::NewPluginDialog(PluginBuilder &builder, const String &plugin_dir, QWidget *parent) :
	QDialog(parent), m_builder(builder)
{
	setWindowTitle(tr("New plugin"));
	setMinimumWidth(560);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(18, 16, 18, 14);
	layout->setSpacing(10);

	auto *form = new QFormLayout;
	m_name = new QLineEdit(this);
	m_name->setObjectName(QStringLiteral("pluginName"));
	m_name->setPlaceholderText(tr("Name in the menu Tools"));
	form->addRow(tr("Name:"), m_name);
	m_id = new QLineEdit(this);
	m_id->setObjectName(QStringLiteral("pluginId"));
	m_id->setToolTip(tr("Permanent identifier and name of the folder: letters, digits, - and _, starting with a letter"));
	form->addRow(tr("Identifier:"), m_id);
	m_version = new QLineEdit(QStringLiteral("0.1"), this);
	m_version->setObjectName(QStringLiteral("pluginVersion"));
	m_version->setMaximumWidth(120);
	form->addRow(tr("Version:"), m_version);
	m_description = new QPlainTextEdit(this);
	m_description->setTabChangesFocus(true);
	m_description->setFixedHeight(64);
	form->addRow(tr("Description:"), m_description);
	m_repository = new QLineEdit(this);
	m_repository->setPlaceholderText(tr("Optional, e.g. https://github.com/name/plugin"));
	form->addRow(tr("GitHub address:"), m_repository);

	auto *location = new QHBoxLayout;
	m_location = new QLineEdit(QDir::toNativeSeparators(qstr(plugin_dir)), this);
	m_location->setObjectName(QStringLiteral("pluginLocation"));
	auto *browse = new QPushButton(tr("Browse..."), this);
	browse->setAutoDefault(false);
	location->addWidget(m_location, 1);
	location->addWidget(browse);
	form->addRow(tr("Location:"), location);
	layout->addLayout(form);

	auto *hint = new QLabel(tr("In the default location, the plugin is available at once. In another folder, it must be installed "
	                           "with Tools > Plugins > Build plugin ZIP."), this);
	hint->setWordWrap(true);
	Theme::setTone(hint, TextTone::Hint);
	layout->addWidget(hint);

	m_documentation = new QCheckBox(tr("Help page"), this);
	m_documentation->setToolTip(tr("Documentation/help.md, with a command that opens it"));
	m_documentation->setChecked(true);
	m_protocols = new QCheckBox(tr("Folder for coding protocols"), this);
	m_dictionaries = new QCheckBox(tr("Folder for pronunciation dictionaries"), this);
	m_resources = new QCheckBox(tr("Folder for other files (resources)"), this);
	m_initialize = new QCheckBox(tr("Script executed when the plugin is loaded"), this);
	m_initialize->setToolTip(tr("initialize.phon: variables shared by the scripts, reactions to events"));
	auto *content = new QLabel(tr("In addition to the description, the read me file and an example script:"), this);
	layout->addWidget(content);
	for (auto *box : { m_documentation, m_protocols, m_dictionaries, m_resources, m_initialize })
		layout->addWidget(box);

	m_message = new QLabel(this);
	m_message->setWordWrap(true);
	Theme::setTone(m_message, TextTone::Hint);
	layout->addWidget(m_message);
	layout->addStretch();

	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(8);
	buttons->addStretch();
	auto *cancel = new QPushButton(tr("Cancel"), this);
	cancel->setAutoDefault(false);
	m_create = new QPushButton(tr("Create"), this);
	m_create->setProperty("primary", true);
	m_create->setDefault(true);
	buttons->addWidget(cancel);
	buttons->addWidget(m_create);
	layout->addLayout(buttons);

	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(m_create, &QPushButton::clicked, this, &NewPluginDialog::accept);
	connect(browse, &QPushButton::clicked, this, [this]() {
		auto dir = QFileDialog::getExistingDirectory(this, tr("Location of the plugin"), m_location->text());
		if (!dir.isEmpty())
			m_location->setText(QDir::toNativeSeparators(dir));
	});
	connect(m_name, &QLineEdit::textChanged, this, [this](const QString &name) {
		if (!m_id_edited)
			m_id->setText(suggestId(name));
		validate();
	});
	connect(m_id, &QLineEdit::textEdited, this, [this](const QString &id) { m_id_edited = !id.isEmpty(); });
	for (auto *edit : { m_id, m_version, m_repository, m_location })
		connect(edit, &QLineEdit::textChanged, this, &NewPluginDialog::validate);

	validate();
	m_name->setFocus();
}

QString NewPluginDialog::suggestId(const QString &name)
{
	// Accents are separate characters once decomposed, and go with the rest.
	QString id;
	for (QChar c : name.normalized(QString::NormalizationForm_D))
	{
		if (c.unicode() < 128 && (c.isLetterOrNumber() || c == QLatin1Char('_')))
			id += c;
		else if (!c.isMark() && !id.isEmpty() && !id.endsWith(QLatin1Char('-')))
			id += QLatin1Char('-');
	}
	static const QRegularExpression head(QStringLiteral("^[^A-Za-z]+"));
	id.remove(head);
	while (id.endsWith(QLatin1Char('-')))
		id.chop(1);
	return id;
}

void NewPluginDialog::validate()
{
	QString message;
	auto id = m_id->text().trimmed(), version = m_version->text().trimmed(), repository = m_repository->text().trimmed();
	auto location = m_location->text().trimmed();
	bool ready = !m_name->text().trimmed().isEmpty() && !id.isEmpty() && !location.isEmpty();
	if (!id.isEmpty() && !Plugin::is_valid_id(pstr(id)))
		message = tr("The identifier may contain letters without accents, digits, - and _, and must start with a letter.");
	else if (!version.isEmpty() && !utils::parse_version(version.toStdString()))
		message = tr("The version consists of one to four numbers separated by periods, such as 0.1 or 1.2.0.");
	else if (!repository.isEmpty() && !repository.startsWith(QLatin1String("https://github.com/")))
		message = tr("The address must start with https://github.com/.");
	else if (ready && QFileInfo::exists(QDir(location).filePath(id)))
		message = tr("There is already a folder called \"%1\" in this location.").arg(id);
	m_message->setText(message);
	m_create->setEnabled(ready && message.isEmpty());
}

void NewPluginDialog::accept()
{
	validate();
	if (!m_create->isEnabled())
		return;
	PluginBuilder::Template plugin;
	plugin.name = pstr(m_name->text().trimmed());
	plugin.id = pstr(m_id->text().trimmed());
	plugin.version = pstr(m_version->text().trimmed());
	plugin.description = pstr(m_description->toPlainText().trimmed());
	plugin.repository = pstr(m_repository->text().trimmed());
	plugin.documentation = m_documentation->isChecked();
	plugin.protocols = m_protocols->isChecked();
	plugin.dictionaries = m_dictionaries->isChecked();
	plugin.resources = m_resources->isChecked();
	plugin.initialize = m_initialize->isChecked();
	try
	{
		m_folder = m_builder.create(plugin, pstr(QDir::cleanPath(m_location->text().trimmed())));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("New plugin"), QString::fromUtf8(e.what()));
		return;
	}
	QDialog::accept();
}

} // namespace phonometrica
