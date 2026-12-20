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


#include <stdexcept>
#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QScrollBar>
#include <QTextBlock>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/application/constants.hpp>
#include <phon/gui/note_editor.hpp>
#include <phon/gui/page_view.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>
#include <phon/utils/front_matter.hpp>

namespace phonometrica {

PageView::PageView(const QString &path, bool editable, QWidget *parent) : View(parent)
{
	setupUi(editable);

	// Editors often write a file in several steps, or replace it: wait until it settles.
	m_reload_timer.setSingleShot(true);
	m_reload_timer.setInterval(150);
	connect(&m_reload_timer, &QTimer::timeout, this, &PageView::reload);
	connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() { m_reload_timer.start(); });
	// A file that is replaced is no longer watched: the change of its folder says that it is back.
	connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
		if (!m_watcher.files().contains(m_path))
			m_reload_timer.start();
	});

	showPage(path);
}

void PageView::setupUi(bool editable)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	auto *toolbar = new QToolBar(this);
	ToolbarKit::setupViewToolbar(toolbar);
	m_back_action = toolbar->addAction(Theme::icon(QStringLiteral(":/icons/arrow-left.svg")), tr("Back"));
	m_back_action->setToolTip(tr("Back to the previous page"));
	m_back_action->setEnabled(false);
	connect(m_back_action, &QAction::triggered, this, &PageView::goBack);
	ToolbarKit::addSpacer(toolbar);
	if (editable)
	{
		auto *edit = toolbar->addAction(Theme::icon(QStringLiteral(":/icons/pencil-line.svg")), tr("Edit"));
		edit->setToolTip(tr("Edit this page"));
		if (auto *button = qobject_cast<QToolButton *>(toolbar->widgetForAction(edit)))
		{
			button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
			button->setIconSize(QSize(16, 16));
			button->setProperty("labelled", true);
		}
		connect(edit, &QAction::triggered, this, [this]() {
			emit editRequested(m_path, m_editor->unsupportedFeatures().isEmpty());
		});
	}
	layout->addWidget(toolbar);

	m_editor = new NoteEditor(this);
	m_editor->setReadOnly(true);
	m_editor->setCursorWidth(0);
	m_editor->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
	layout->addWidget(m_editor, 1);
	connect(m_editor, &NoteEditor::linkActivated, this, &PageView::followLink);
	connect(&Theme::instance(), &Theme::themeChanged, m_editor, &NoteEditor::recolorLinks);

	m_searchbar = new SearchBar(this);
	layout->addWidget(m_searchbar);
	connect(m_searchbar, &SearchBar::findRequested, this, &PageView::findNext);

	QTimer::singleShot(0, m_editor, [this]() { m_editor->setFocus(); });
}

void PageView::showPage(const QString &path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly))
		throw std::runtime_error(tr("Cannot read the page %1: %2").arg(QDir::toNativeSeparators(path), file.errorString()).toStdString());
	QByteArray bytes = file.readAll();
	std::string_view body;
	markdown::split_front_matter(std::string_view(bytes.constData(), size_t(bytes.size())), &body);

	m_path = QFileInfo(path).absoluteFilePath();
	m_editor->display(QString::fromUtf8(body.data(), qsizetype(body.size())), QFileInfo(m_path).absolutePath());

	m_title = QFileInfo(m_path).completeBaseName();
	for (QTextBlock block = m_editor->document()->begin(); block.isValid(); block = block.next())
	{
		if (block.blockFormat().headingLevel() > 0 && !block.text().trimmed().isEmpty())
		{
			m_title = block.text().trimmed();
			break;
		}
	}

	auto watched = m_watcher.files() + m_watcher.directories();
	if (!watched.isEmpty())
		m_watcher.removePaths(watched);
	m_watcher.addPath(m_path);
	m_watcher.addPath(QFileInfo(m_path).absolutePath());

	m_back_action->setEnabled(!m_history.empty());
	emit titleChanged(label());
}

void PageView::reload()
{
	if (!QFileInfo::exists(m_path))
		return; // being replaced, or deleted: the page stays as it was
	int scroll = m_editor->verticalScrollBar()->value();
	try
	{
		showPage(m_path);
		m_editor->verticalScrollBar()->setValue(scroll);
	}
	catch (std::exception &)
	{
		// Not readable for now: the next change is tried again.
	}
}

void PageView::followLink(const QString &address)
{
	QUrl url(address);
	// A scheme of one letter is the drive of a Windows path.
	if (url.scheme().size() > 1 && !url.isLocalFile())
	{
		QDesktopServices::openUrl(url);
		return;
	}

	QString name = url.isLocalFile() ? url.toLocalFile() : QUrl::fromPercentEncoding(address.section(QLatin1Char('#'), 0, 0).toUtf8());
	QString anchor = url.fragment(QUrl::FullyDecoded);
	Place here{ m_path, m_editor->verticalScrollBar()->value() };
	if (name.isEmpty())
	{
		if (m_editor->scrollToHeading(anchor))
		{
			m_history.push_back(here);
			m_back_action->setEnabled(true);
		}
		return;
	}

	QFileInfo target(QDir(QFileInfo(m_path).absolutePath()).filePath(name));
	if (!target.isFile())
	{
		QMessageBox::warning(this, tr("Open link"), tr("This file does not exist: %1")
		                     .arg(QDir::toNativeSeparators(target.absoluteFilePath())));
		return;
	}
	if (target.suffix().compare(QLatin1String(PHON_EXT_MARKDOWN + 1), Qt::CaseInsensitive) != 0)
	{
		QDesktopServices::openUrl(QUrl::fromLocalFile(target.absoluteFilePath()));
		return;
	}
	m_history.push_back(here);
	try
	{
		showPage(target.absoluteFilePath());
		if (!anchor.isEmpty())
			m_editor->scrollToHeading(anchor);
	}
	catch (std::exception &e)
	{
		m_history.pop_back();
		QMessageBox::warning(this, tr("Open link"), QString::fromUtf8(e.what()));
	}
}

void PageView::goBack()
{
	if (m_history.empty())
		return;
	Place place = m_history.back();
	m_history.pop_back();
	try
	{
		showPage(place.path);
		m_editor->verticalScrollBar()->setValue(place.scroll);
	}
	catch (std::exception &e)
	{
		m_back_action->setEnabled(!m_history.empty());
		QMessageBox::warning(this, tr("Back"), QString::fromUtf8(e.what()));
	}
}

void PageView::find()
{
	m_searchbar->setSearch();
}

void PageView::escape()
{
	m_searchbar->hide();
	m_editor->setFocus();
}

void PageView::findNext()
{
	QString text = m_searchbar->searchText();
	if (text.isEmpty())
		return;
	bool regex = m_searchbar->usesRegex(), case_sensitive = m_searchbar->isCaseSensitive();
	QTextCursor found = m_editor->findText(text, regex, case_sensitive, m_editor->textCursor());
	if (found.isNull())
		found = m_editor->findText(text, regex, case_sensitive, QTextCursor(m_editor->document())); // from the top
	if (found.isNull())
	{
		QMessageBox::information(this, tr("Find"), tr("Text not found!"));
		return;
	}
	m_editor->setTextCursor(found);
	m_editor->ensureCursorVisible();
}

} // namespace phonometrica
