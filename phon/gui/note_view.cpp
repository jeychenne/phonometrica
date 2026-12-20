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
 * Created: 06/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTimer>
#include <QDesktopServices>
#include <QInputDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QUrl>
#include <phon/gui/file_dialog.hpp>
#include <QTextList>
#include <QTextBlock>
#include <phon/gui/note_view.hpp>
#include <phon/gui/note_editor.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/application/macros.hpp>
#include <phon/application/project.hpp>
#include <phon/application/constants.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>

namespace phonometrica {

NoteView::NoteView(const Handle<Note> &note, QWidget *parent) :
		View(parent),
		m_note(note)
{
	setupUi();

	// Load existing content (a new note is an empty page, laid out the same way).
	QString text;
	if (m_note->has_path())
	{
		m_note->open();
		auto &content = m_note->content();
		text = QString::fromUtf8(content.data(), (int) content.size());
	}
	m_editor->load(text);
	updateReadOnlyBar(text);

	connect(m_editor->document(), &QTextDocument::contentsChanged, this, &NoteView::onModification);
	connect(m_editor, &QTextEdit::currentCharFormatChanged, this, &NoteView::onCurrentCharFormatChanged);
	connect(m_editor, &QTextEdit::cursorPositionChanged, this, &NoteView::onCursorPositionChanged);
	connect(m_editor, &NoteEditor::linkActivated, this, [](const QString &url) {
		QDesktopServices::openUrl(QUrl::fromUserInput(url));
	});
	connect(&Theme::instance(), &Theme::themeChanged, m_editor, &NoteEditor::recolorLinks);

	m_save_action->setEnabled(false);
	onCursorPositionChanged();

	QTimer::singleShot(0, m_editor, [this]() { m_editor->setFocus(); });
}

// A checkable toolbar action with a shortcut, shown in its tooltip.
static QAction *addFormatAction(QToolBar *toolbar, const QString &icon, const QString &text, const QKeySequence &keys)
{
	auto *action = toolbar->addAction(Theme::icon(icon), text);
	action->setCheckable(true);
	if (!keys.isEmpty())
	{
		action->setShortcut(keys);
		action->setToolTip(QStringLiteral("%1 (%2)").arg(text, keys.toString(QKeySequence::NativeText)));
	}
	return action;
}

void NoteView::setupUi()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// ── Toolbar ──

	m_toolbar = new QToolBar(this);
	ToolbarKit::setupViewToolbar(m_toolbar);

	m_save_action = m_toolbar->addAction(Theme::icon(QStringLiteral(":/icons/save.svg")), tr("Save"));
	m_save_action->setToolTip(tr("Save note (" CTRL_KEY "S)"));
	m_save_action->setEnabled(false);
	connect(m_save_action, &QAction::triggered, this, &NoteView::save);

	ToolbarKit::addGap(m_toolbar);

	// Block style.
	m_heading_combo = new QComboBox;
	m_heading_combo->addItem(tr("Normal text"));    // index 0
	m_heading_combo->addItem(tr("Heading 1"));      // index 1
	m_heading_combo->addItem(tr("Heading 2"));      // index 2
	m_heading_combo->addItem(tr("Heading 3"));      // index 3
	m_heading_combo->setToolTip(tr("Style of the paragraph"));
	m_heading_combo->setMinimumWidth(120);
	connect(m_heading_combo, QOverload<int>::of(&QComboBox::activated), this, &NoteView::onHeadingChanged);
	m_toolbar->addWidget(m_heading_combo);

	ToolbarKit::addGap(m_toolbar);

	// Character style.
	m_bold_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/bold.svg"), tr("Bold"), QKeySequence::Bold);
	connect(m_bold_action, &QAction::triggered, this, &NoteView::onBold);
	m_italic_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/italic.svg"), tr("Italic"), QKeySequence::Italic);
	connect(m_italic_action, &QAction::triggered, this, &NoteView::onItalic);
	m_strike_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/strikethrough.svg"), tr("Strikethrough"),
	                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X));
	connect(m_strike_action, &QAction::triggered, this, &NoteView::onStrikethrough);
	m_code_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/code.svg"), tr("Code"),
	                                QKeySequence(Qt::CTRL | Qt::Key_E));
	m_code_action->setToolTip(tr("Code: show the text in the code font (%1)")
	                          .arg(m_code_action->shortcut().toString(QKeySequence::NativeText)));
	connect(m_code_action, &QAction::triggered, this, [this]() { m_editor->toggleCode(); updateFormatActions(); });

	ToolbarKit::addGap(m_toolbar);

	// Lists.
	m_bullet_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/list.svg"), tr("Bulleted list"),
	                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_8));
	connect(m_bullet_action, &QAction::triggered, this, [this]() {
		m_editor->toggleList(NoteEditor::ListKind::Bullet);
		updateFormatActions();
	});
	m_numbered_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/list-ordered.svg"), tr("Numbered list"),
	                                    QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_7));
	connect(m_numbered_action, &QAction::triggered, this, [this]() {
		m_editor->toggleList(NoteEditor::ListKind::Numbered);
		updateFormatActions();
	});
	m_checklist_action = addFormatAction(m_toolbar, QStringLiteral(":/icons/list-checks.svg"), tr("Checklist"),
	                                     QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_9));
	m_checklist_action->setToolTip(tr("Checklist: click a box to tick it (%1)")
	                               .arg(m_checklist_action->shortcut().toString(QKeySequence::NativeText)));
	connect(m_checklist_action, &QAction::triggered, this, [this]() {
		m_editor->toggleList(NoteEditor::ListKind::Checklist);
		updateFormatActions();
	});

	ToolbarKit::addGap(m_toolbar);

	// Link and clear formatting.
	auto *link_action = m_toolbar->addAction(Theme::icon(QStringLiteral(":/icons/link.svg")), tr("Link..."));
	link_action->setToolTip(tr("Add, change or remove a link"));
	connect(link_action, &QAction::triggered, this, &NoteView::onLink);

	auto *clear_action = m_toolbar->addAction(Theme::icon(QStringLiteral(":/icons/remove-formatting.svg")),
	                                          tr("Clear formatting"));
	clear_action->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Backslash));
	clear_action->setToolTip(tr("Clear formatting (%1)").arg(clear_action->shortcut().toString(QKeySequence::NativeText)));
	connect(clear_action, &QAction::triggered, this, [this]() { m_editor->clearFormatting(); updateFormatActions(); });

	// ── Right: Help ──
	ToolbarKit::addSpacer(m_toolbar);
	auto *help_action = m_toolbar->addAction(Theme::icon(QStringLiteral(":/icons/circle-help.svg")), tr("Help"));
	help_action->setProperty("help", true);
	connect(help_action, &QAction::triggered, this, [this]() { HelpBrowser::showPage(helpAnchor(), this); });

	layout->addWidget(m_toolbar);

	// ── Read-only bar (Markdown that the editor cannot keep) ──

	m_read_only_bar = new QWidget(this);
	m_read_only_bar->setObjectName(QStringLiteral("noteReadOnlyBar"));
	m_read_only_bar->setAttribute(Qt::WA_StyledBackground);
	auto *row = new QHBoxLayout(m_read_only_bar);
	row->setContentsMargins(14, 7, 14, 7);
	row->setSpacing(10);
	auto *icon = new QLabel(m_read_only_bar);
	icon->setPixmap(Theme::icon(QStringLiteral(":/icons/info.svg"), ThemeRole::Emphasis).pixmap(16, 16));
	row->addWidget(icon);
	m_read_only_text = new QLabel(m_read_only_bar);
	m_read_only_text->setWordWrap(true);
	Theme::setTone(m_read_only_text, TextTone::Hint);
	row->addWidget(m_read_only_text, 1);
	auto *edit_button = new QPushButton(tr("Edit anyway..."), m_read_only_bar);
	connect(edit_button, &QPushButton::clicked, this, &NoteView::editAnyway);
	row->addWidget(edit_button);
	m_read_only_bar->hide();
	layout->addWidget(m_read_only_bar);

	// ── Editor ──

	m_editor = new NoteEditor(this);
	layout->addWidget(m_editor, 1);

	// ── Search bar (the same as in script and annotation views) ──

	m_searchbar = new SearchBar(this);
	layout->addWidget(m_searchbar);
	connect(m_searchbar, &SearchBar::findRequested, this, &NoteView::onFind);
	connect(m_searchbar, &SearchBar::replaceRequested, this, &NoteView::onReplace);
	connect(m_searchbar, &SearchBar::replaceAllRequested, this, &NoteView::onReplaceAll);
}

// ─────────────────────────────────────────────────
//  View interface
// ─────────────────────────────────────────────────

QString NoteView::label() const
{
	auto qlabel = QString::fromUtf8(m_note->label().data(), (int) m_note->label().size());
	if (isModified())
		qlabel += QStringLiteral(" *");
	return tabLabel(qlabel);
}

String NoteView::path() const
{
	return m_note->path();
}

Document *NoteView::document() const
{
	return m_note.get();
}

bool NoteView::isModified() const
{
	return m_editor->document()->isModified();
}

bool NoteView::save()
{
	bool firstSave = !m_note->has_path();

	if (firstSave)
	{
		// Notes are Markdown files; .phon-note (the extension of notes before 1.0) is still offered.
		auto path = getSaveFileName(this, tr("Save note as..."),
			tr("Markdown note (*%1);;Phonometrica note (*%2)").arg(QStringLiteral(PHON_EXT_MARKDOWN),
			                                                       QStringLiteral(PHON_EXT_NOTE)),
			defaultSaveName(m_note->label(), QStringLiteral(PHON_EXT_MARKDOWN)));

		if (path.isEmpty())
			return false;
		if (!path.endsWith(QLatin1String(PHON_EXT_MARKDOWN), Qt::CaseInsensitive) &&
		    !path.endsWith(QLatin1String(PHON_EXT_NOTE), Qt::CaseInsensitive))
		{
			path += QLatin1String(PHON_EXT_MARKDOWN);
		}

		auto bytes = path.toUtf8();
		m_note->set_path(String(bytes.constData(), bytes.size()), false);
	}

	auto text = content().toUtf8();
	m_note->set_content(String(text.constData(), text.size()), true);
	try
	{
		m_note->save();
	}
	catch (std::exception &e)
	{
		if (firstSave)
			m_note->set_path(String(), false);
		return reportSaveError(e);
	}

	if (firstSave)
	{
		auto *project = Project::get();
		m_note->parent()->append(handle_cast<Element>(m_note), false);
		project->register_file(m_note->path(), handle_cast<Document>(m_note));
		project->modify();
		emit addedToProject();
	}

	m_save_action->setEnabled(false);
	m_editor->document()->setModified(false);
	m_note->discard_changes();
	emit titleChanged(label());
	return true;
}

void NoteView::discardChanges()
{
	m_editor->document()->setModified(false);
	m_note->discard_changes();
}

QString NoteView::content() const
{
	// A note shown read-only is not in a form that can be saved.
	if (m_editor->isReadOnly())
		return m_text;
	return m_editor->saveMarkdown();
}

void NoteView::restoreContent(const QString &text)
{
	m_editor->load(text);
	updateReadOnlyBar(text);
	m_editor->document()->setModified(true);
	onModification();
}

void NoteView::updateReadOnlyBar(const QString &text)
{
	const QStringList &unsupported = m_editor->unsupportedFeatures();
	bool read_only = !unsupported.isEmpty();
	if (read_only)
	{
		m_read_only_text->setText(tr("This note uses Markdown that the editor cannot keep (%1). It is shown read-only, "
		                             "so that saving it does not change those parts.")
		                          .arg(unsupported.join(QStringLiteral(", "))));
	}
	m_read_only_bar->setVisible(read_only);
	m_editor->setReadOnly(read_only);
	if (read_only)
	{
		// The tables and images as they are, rather than what would be left of them in the editor.
		m_text = text;
		QString folder = m_note->has_path() ? QFileInfo(QString::fromUtf8(m_note->path().data(), int(m_note->path().size()))).absolutePath()
		                                    : QString();
		m_editor->display(text, folder);
	}
	m_editor->setTextInteractionFlags(read_only ? Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard |
	                                              Qt::LinksAccessibleByMouse
	                                            : Qt::TextEditorInteraction);
	for (auto *action : m_toolbar->actions())
	{
		if (action->property("help").toBool())
			continue;
		action->setEnabled(!read_only && action != m_save_action);
	}
	m_heading_combo->setEnabled(!read_only);
	if (!read_only)
		m_save_action->setEnabled(isModified());
}

void NoteView::editAnyway()
{
	auto reply = QMessageBox::question(this, tr("Edit anyway"),
		tr("If you edit and save this note, these parts will be simplified: %1. Tables become lines of text, images "
		   "keep only their description, HTML is kept as plain text, and list items keep their first paragraph as an "
		   "item and the rest as separate paragraphs.\n\nDo you want to edit the note anyway?")
			.arg(m_editor->unsupportedFeatures().join(QStringLiteral(", "))),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (reply != QMessageBox::Yes)
		return;

	// The simplified document, which is the one that is saved.
	m_loading = true;
	m_editor->load(m_text);
	m_loading = false;
	m_text.clear();
	m_read_only_bar->hide();
	m_editor->setReadOnly(false);
	m_editor->setTextInteractionFlags(Qt::TextEditorInteraction);
	for (auto *action : m_toolbar->actions())
		action->setEnabled(action != m_save_action || isModified());
	m_heading_combo->setEnabled(true);
	m_editor->setFocus();
}

void NoteView::find()
{
	m_searchbar->setSearch();
}

void NoteView::replace()
{
	m_searchbar->setSearchAndReplace();
}

void NoteView::escape()
{
	m_searchbar->hide();
	m_editor->setFocus();
}

void NoteView::undo()
{
	m_editor->undo();
}

void NoteView::redo()
{
	m_editor->redo();
}

// ─────────────────────────────────────────────────
//  Formatting actions
// ─────────────────────────────────────────────────

void NoteView::onModification()
{
	// Only mark the note as modified when the document truly has unsaved content.
	// This avoids spurious modifications (e.g. from setModified(false) during save, or the colour of the links
	// changing with the theme).
	if (m_editor->isRestyling() || m_loading)
		return;
	if (m_editor->document()->isModified() && !m_note->modified())
	{
		m_note->set_pending_modifications();
		m_save_action->setEnabled(true);
		emit titleChanged(label());
	}
}

void NoteView::onBold()
{
	QTextCharFormat fmt;
	fmt.setFontWeight(m_bold_action->isChecked() ? NoteEditor::boldWeight() : QFont::Normal);
	m_editor->mergeCurrentCharFormat(fmt);
}

void NoteView::onItalic()
{
	QTextCharFormat fmt;
	fmt.setFontItalic(m_italic_action->isChecked());
	m_editor->mergeCurrentCharFormat(fmt);
}

void NoteView::onStrikethrough()
{
	QTextCharFormat fmt;
	fmt.setFontStrikeOut(m_strike_action->isChecked());
	m_editor->mergeCurrentCharFormat(fmt);
}

void NoteView::onLink()
{
	QString current = m_editor->currentLink();
	bool ok = false;
	QString url = QInputDialog::getText(this, current.isEmpty() ? tr("Add link") : tr("Edit link"),
		tr("Address (leave empty to remove the link):"), QLineEdit::Normal,
		current.isEmpty() ? QStringLiteral("https://") : current, &ok).trimmed();
	if (!ok || url == QStringLiteral("https://"))
		return;
	m_editor->setLink(url);
	m_editor->setFocus();
}

void NoteView::onHeadingChanged(int index)
{
	if (m_updating_heading)
		return;
	m_editor->setHeading(index);
	m_editor->setFocus();
	updateFormatActions();
}

void NoteView::onCurrentCharFormatChanged(const QTextCharFormat &)
{
	updateFormatActions();
}

void NoteView::onCursorPositionChanged()
{
	updateFormatActions();

	// Update heading combo to reflect the current block's heading level.
	m_updating_heading = true;
	int level = m_editor->textCursor().blockFormat().headingLevel();
	m_heading_combo->setCurrentIndex(std::clamp(level, 0, 3));
	m_updating_heading = false;
}

void NoteView::updateFormatActions()
{
	auto fmt = m_editor->currentCharFormat();
	m_bold_action->setChecked(fmt.fontWeight() >= NoteEditor::boldWeight());
	m_italic_action->setChecked(fmt.fontItalic());
	m_strike_action->setChecked(fmt.fontStrikeOut());
	m_code_action->setChecked(m_editor->isCode());

	auto list = m_editor->currentListKind();
	m_bullet_action->setChecked(list == NoteEditor::ListKind::Bullet);
	m_numbered_action->setChecked(list == NoteEditor::ListKind::Numbered);
	m_checklist_action->setChecked(list == NoteEditor::ListKind::Checklist);
}


// ─────────────────────────────────────────────────
//  Find / Replace
// ─────────────────────────────────────────────────

QTextCursor NoteView::search(const QTextCursor &from) const
{
	return m_editor->findText(m_searchbar->searchText(), m_searchbar->usesRegex(), m_searchbar->isCaseSensitive(), from);
}

bool NoteView::replacementFor(const QString &match, QString &result)
{
	QString replacement = m_searchbar->replacementText();
	if (!m_searchbar->usesRegex())
	{
		result = replacement;
		return true;
	}
	QString error;
	if (!SearchBar::expandReplacement(m_searchbar->searchText(), m_searchbar->isCaseSensitive(), match, replacement,
	                                  result, error))
	{
		QMessageBox::warning(this, tr("Replace"), error);
		return false;
	}
	return true;
}

bool NoteView::findNext(bool quiet)
{
	if (m_searchbar->searchText().isEmpty())
		return false;

	QTextCursor found = search(m_editor->textCursor());
	if (found.isNull())
		found = search(QTextCursor(m_editor->document())); // from the top
	if (found.isNull())
	{
		if (!quiet)
			QMessageBox::information(this, tr("Find"), tr("Text not found!"));
		return false;
	}
	m_editor->setTextCursor(found);
	m_editor->ensureCursorVisible();
	return true;
}

void NoteView::onFind()
{
	findNext();
}

void NoteView::onReplace()
{
	if (m_searchbar->searchText().isEmpty())
		return;

	// The current match (the selection, if it is one) is replaced, then the next one is selected.
	QTextCursor cursor = m_editor->textCursor();
	if (cursor.hasSelection())
	{
		QTextCursor check(m_editor->document());
		check.setPosition(cursor.selectionStart());
		QTextCursor match = search(check);
		if (!match.isNull() && match.selectionStart() == cursor.selectionStart()
		    && match.selectionEnd() == cursor.selectionEnd())
		{
			QString text;
			if (!replacementFor(match.selectedText(), text)) return;
			cursor.insertText(text);
			m_editor->setTextCursor(cursor);
		}
	}
	findNext();
}

void NoteView::onReplaceAll()
{
	if (m_searchbar->searchText().isEmpty())
		return;

	// A replacement that cannot be made fails on the first match as on any other (the groups depend on the
	// pattern only): check it before changing anything.
	QTextCursor first = search(QTextCursor(m_editor->document()));
	QString text;
	if (!first.isNull() && !replacementFor(first.selectedText(), text))
		return;

	int count = 0;
	QTextCursor edit(m_editor->document());
	edit.beginEditBlock();
	QTextCursor from(m_editor->document());
	for (QTextCursor found = search(from); !found.isNull(); found = search(from))
	{
		replacementFor(found.selectedText(), text);
		found.insertText(text);
		from = found;
		count++;
	}
	edit.endEditBlock();

	if (count == 0)
		QMessageBox::information(this, tr("Replace"), tr("Text not found!"));
}

} // namespace phonometrica
