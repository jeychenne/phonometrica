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

#include <QScrollBar>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/script_help.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

QString coloured(const QString &html, ThemeRole role)
{
	return QStringLiteral("<span style=\"color:%1;\">%2</span>").arg(Theme::color(role).name(), html);
}

QString code(const QString &html)
{
	return QStringLiteral("<span style=\"font-family:'%1';\">%2</span>").arg(codeFont().family(), html);
}

// The name of the function in the colour of the accent, and the type of the result.
QString signatureHtml(const NameHelp::Version &version)
{
	const int open = (int) version.signature.indexOf(QLatin1Char('('));
	const QString name = open < 0 ? version.signature : version.signature.left(open);
	QString html = QStringLiteral("<b>%1</b>").arg(name.toHtmlEscaped());
	if (open >= 0)
		html += version.signature.mid(open).toHtmlEscaped();
	if (!version.result.isEmpty())
		html += coloured(QStringLiteral(" \u2192\u00A0%1").arg(version.result.toHtmlEscaped()), ThemeRole::SyntaxType);
	return code(html);
}

QString pluginHtml(const QString &plugin)
{
	return QStringLiteral("<p style=\"margin:0 0 2px 0;\">%1</p>")
	    .arg(coloured(QObject::tr("Plugin %1").arg(plugin).toHtmlEscaped(), ThemeRole::Text3));
}

} // namespace

QString markCode(const QString &text)
{
	QString html;
	const QStringList parts = text.split(QLatin1Char('`'));
	for (int i = 0; i < parts.size(); i++)
		html += i % 2 ? code(parts[i].toHtmlEscaped()) : parts[i].toHtmlEscaped();
	return html;
}

QString descriptionHtml(const QString &text, int bottom, const QString &suffix)
{
	QString html;
	const QStringList blocks = text.split(QLatin1Char('\n'));
	for (int i = 0; i < blocks.size(); i++)
	{
		const bool last = i + 1 == blocks.size();
		const bool item = blocks[i].startsWith(QLatin1String("- "));
		const bool item_follows = !last && blocks[i + 1].startsWith(QLatin1String("- "));
		QString content = item ? QStringLiteral("\u2022\u00A0") + markCode(blocks[i].mid(2)) : markCode(blocks[i]);
		if (last && !suffix.isEmpty())
			content += (content.isEmpty() ? QString() : QStringLiteral(" ")) + suffix;
		if (!content.isEmpty())
			html += QStringLiteral("<p style=\"margin:0 0 %1px %2px; text-indent:%3px;\">%4</p>")
			            .arg(last ? bottom : item_follows ? 2 : 6).arg(item ? 10 : 0).arg(item ? -10 : 0).arg(content);
	}
	return html;
}

QString helpToolTip(const NameHelp &help)
{
	if (help.isEmpty())
		return {};
	constexpr int MAX_VERSIONS = 3;
	QString html;
	for (int i = 0; i < std::min(MAX_VERSIONS, (int) help.versions.size()); i++)
	{
		const auto &v = help.versions[i];
		html += QStringLiteral("<p style=\"margin:%1px 0 0 0;\">%2</p>").arg(i ? 8 : 0).arg(signatureHtml(v));
		if (!v.plugin.isEmpty())
			html += pluginHtml(v.plugin);
		html += descriptionHtml(v.description, 0);
	}
	if (const int others = (int) help.versions.size() - MAX_VERSIONS; others > 0)
		html += QStringLiteral("<p style=\"margin:8px 0 0 0;\">%1</p>")
		            .arg(coloured(others == 1 ? QObject::tr("1 other version") : QObject::tr("%1 other versions").arg(others), ThemeRole::Text3));
	return QStringLiteral("<qt>%1</qt>").arg(html);
}

ScriptHelpCard::ScriptHelpCard(QWidget *parent) :
	QTextBrowser(parent)
{
	setObjectName(QStringLiteral("scriptHelpCard"));
	setFrameShape(QFrame::NoFrame);
	setOpenLinks(false);
	document()->setDocumentMargin(0);
	connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) { HelpBrowser::showPage(url.toString(), window()); });
	connect(&Theme::instance(), &Theme::themeChanged, this, &ScriptHelpCard::updateText);
	updateText();
}

void ScriptHelpCard::setHelp(const NameHelp &help)
{
	if (help.isEmpty())
		return;
	auto same = [](const NameHelp &a, const NameHelp &b) {
		if (a.name != b.name || a.kind != b.kind || a.versions.size() != b.versions.size())
			return false;
		for (int i = 0; i < a.versions.size(); i++)
			if (a.versions[i].signature != b.versions[i].signature || a.versions[i].result != b.versions[i].result
			    || a.versions[i].description != b.versions[i].description || a.versions[i].parameters != b.versions[i].parameters
			    || a.versions[i].plugin != b.versions[i].plugin)
				return false;
		return true;
	};
	if (same(help, m_help))
		return;
	m_help = help;
	updateText();
	verticalScrollBar()->setValue(0);
}

void ScriptHelpCard::updateText()
{
	if (m_help.isEmpty())
	{
		setHtml(coloured(tr("The function or the variable at the caret is described here."), ThemeRole::Text3));
		return;
	}
	QString html = QStringLiteral("<p style=\"margin:0 0 4px 0;\">%1</p>").arg(coloured(m_help.kind.toHtmlEscaped(), ThemeRole::Text3));
	auto add_list = [&html](const QString &title, const QVector<QPair<QString, QString>> &list, int bottom) {
		if (list.isEmpty())
			return;
		html += QStringLiteral("<p style=\"margin:0 0 4px 0;\">%1</p>").arg(coloured(title, ThemeRole::Text3));
		for (int i = 0; i < list.size(); i++)
			html += QStringLiteral("<p style=\"margin:0 0 %1px 0;\">%2&nbsp; %3</p>").arg(i + 1 == list.size() ? bottom : 4)
			            .arg(code(QStringLiteral("<b>%1</b>").arg(list[i].first.toHtmlEscaped())), markCode(list[i].second));
	};
	for (int i = 0; i < m_help.versions.size(); i++)
	{
		const auto &v = m_help.versions[i];
		// One link for the versions that are on the same page.
		const bool last = i + 1 == m_help.versions.size() || m_help.versions[i + 1].page != v.page;
		html += QStringLiteral("<p style=\"margin:0 0 2px 0;\">%1</p>").arg(signatureHtml(v));
		if (!v.plugin.isEmpty())
			html += pluginHtml(v.plugin);
		QString link;
		if (last && !v.page.isEmpty())
			link = QStringLiteral("<a href=\"%1\" style=\"color:%2;\">%3</a>")
			           .arg(v.page.toHtmlEscaped(),
			                 Theme::color(ThemeRole::AccentInk).name(), tr("Open manual").replace(QLatin1Char(' '), QChar(0xA0)));
		html += descriptionHtml(v.description, 10, link);
		add_list(tr("Parameters"), v.parameters, 10);
	}
	add_list(tr("Options"), m_help.options, 4);
	setHtml(html);
}

} // namespace phonometrica
