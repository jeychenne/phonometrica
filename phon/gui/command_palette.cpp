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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <functional>
#include <QAction>
#include <QApplication>
#include <QGraphicsDropShadowEffect>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <phon/application/analysis.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol_file.hpp>
#include <phon/gui/command_palette.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/view.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static constexpr int MAX_RESULTS = 60;
static constexpr int ROW_HEIGHT = 34;
static constexpr int VISIBLE_ROWS = 10;
static constexpr int ENTRY_ROLE = Qt::UserRole + 1;

namespace {

// "&Save as..." -> "Save as"
QString cleanText(QString text)
{
	text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
	text.remove(QLatin1Char('&'));
	text.replace(QStringLiteral("\x01"), QStringLiteral("&"));
	text = text.trimmed();
	while (text.endsWith(QLatin1Char('.')) || text.endsWith(QChar(0x2026)))
		text.chop(1);
	return text.trimmed();
}

// Subsequence match of `query` in `text`, case-insensitive. 0 when it does not match; higher is better: prefix,
// word starts and consecutive letters score more, gaps less.
int fuzzyScore(const QString &query, const QString &text)
{
	if (query.isEmpty())
		return 1;

	const QString q = query.toLower();
	const QString t = text.toLower();
	if (t.startsWith(q))
		return 1000 - t.size();
	int index = t.indexOf(q);
	if (index >= 0)
	{
		bool word_start = index == 0 || !t.at(index - 1).isLetterOrNumber();
		return (word_start ? 800 : 600) - index - t.size() / 4;
	}

	int score = 0, ti = 0, last = -2;
	for (QChar c : q)
	{
		if (c.isSpace())
			continue;
		int found = t.indexOf(c, ti);
		if (found < 0)
			return 0;
		bool word_start = found == 0 || !t.at(found - 1).isLetterOrNumber();
		score += 10;
		if (found == last + 1)
			score += 15;
		if (word_start)
			score += 20;
		score -= std::min(found - ti, 10);
		last = found;
		ti = found + 1;
	}
	return std::max(1, score);
}

// Draws one result: icon, title, where it comes from (muted) and the shortcut on the right.
class EntryDelegate final : public QStyledItemDelegate
{
public:

	using QStyledItemDelegate::QStyledItemDelegate;

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
	{
		return {option.rect.width(), ROW_HEIGHT};
	}

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		p->save();
		p->setRenderHint(QPainter::Antialiasing);
		QRectF r = QRectF(option.rect).adjusted(4, 1, -4, -1);
		if (option.state & QStyle::State_Selected)
		{
			p->setPen(Qt::NoPen);
			p->setBrush(Theme::color(ThemeRole::Raised2));
			p->drawRoundedRect(r, 6, 6);
		}

		int x = int(r.left()) + 10;
		auto icon = index.data(Qt::DecorationRole).value<QIcon>();
		if (!icon.isNull())
			icon.paint(p, QRect(x, int(r.center().y()) - 8, 16, 16));
		x += 26;

		QString title = index.data(Qt::DisplayRole).toString();
		if (index.data(ENTRY_ROLE).toInt() < 0)
		{
			p->setPen(Theme::color(ThemeRole::Text3));
			p->drawText(r.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, title);
			p->restore();
			return;
		}
		QString context = index.data(Qt::ToolTipRole).toString();
		QString shortcut = index.data(Qt::UserRole + 2).toString();

		QFont title_font = option.font;
		QFont small = option.font;
		small.setPointSizeF(small.pointSizeF() * 0.9);
		QFont mono = SignalPainter::monoFont(11);

		// Shortcut, right-aligned.
		int right = int(r.right()) - 10;
		if (!shortcut.isEmpty())
		{
			QFontMetrics fm(mono);
			int w = fm.horizontalAdvance(shortcut) + 12;
			QRectF chip(right - w, r.center().y() - 10, w, 20);
			p->setPen(Qt::NoPen);
			p->setBrush(Theme::color(ThemeRole::Raised));
			p->drawRoundedRect(chip, 4, 4);
			p->setFont(mono);
			p->setPen(Theme::color(ThemeRole::Text2));
			p->drawText(chip, Qt::AlignCenter, shortcut);
			right = int(chip.left()) - 10;
		}

		// Title, then the context in a muted colour.
		QFontMetrics tfm(title_font);
		int available = right - x;
		QString t = tfm.elidedText(title, Qt::ElideRight, available);
		p->setFont(title_font);
		p->setPen(Theme::color(ThemeRole::Text));
		p->drawText(QRect(x, int(r.top()), available, int(r.height())), Qt::AlignVCenter | Qt::AlignLeft, t);

		int used = tfm.horizontalAdvance(t) + 10;
		if (!context.isEmpty() && used < available - 30)
		{
			QFontMetrics sfm(small);
			p->setFont(small);
			p->setPen(Theme::color(ThemeRole::Text3));
			p->drawText(QRect(x + used, int(r.top()), available - used, int(r.height())),
			            Qt::AlignVCenter | Qt::AlignLeft, sfm.elidedText(context, Qt::ElideRight, available - used));
		}
		p->restore();
	}
};

} // namespace

CommandPalette::CommandPalette(QMainWindow *window) :
		QFrame(window), m_window(window)
{
	setObjectName(QStringLiteral("commandPalette"));
	setAttribute(Qt::WA_StyledBackground, true);
	hide();

	auto *shadow = new QGraphicsDropShadowEffect(this);
	shadow->setBlurRadius(32);
	shadow->setOffset(0, 8);
	setGraphicsEffect(shadow);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(6);

	m_input = new QLineEdit(this);
	m_input->setObjectName(QStringLiteral("paletteInput"));
	m_input->setPlaceholderText(tr("Search commands and files"));
	m_input->addAction(Theme::icon(QStringLiteral(":/icons/search.svg")), QLineEdit::LeadingPosition);
	m_input->installEventFilter(this);
	layout->addWidget(m_input);

	m_list = new QListWidget(this);
	m_list->setObjectName(QStringLiteral("paletteList"));
	m_list->setItemDelegate(new EntryDelegate(m_list));
	m_list->setUniformItemSizes(true);
	m_list->setFocusPolicy(Qt::NoFocus);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	layout->addWidget(m_list);

	connect(m_input, &QLineEdit::textChanged, this, &CommandPalette::refilter);
	connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { activate(m_list->row(item)); });

	// Close when the focus goes elsewhere (a click outside, another window).
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
		if (isVisible() && (!now || !isAncestorOf(now)))
			hide();
	});
	m_window->installEventFilter(this);
}

void CommandPalette::popup(View *view)
{
	m_entries.clear();
	std::vector<QAction *> seen;

	auto *script = qobject_cast<ScriptView *>(view);
	m_editor = script ? script->editor() : nullptr;
	m_input->setPlaceholderText(m_editor ? tr("Search commands and files, @ for a function, : for a line")
	                                     : tr("Search commands and files"));

	// The current view's commands first: they are the most specific.
	if (view)
		collectView(view, seen);
	for (auto *top : m_window->menuBar()->actions())
	{
		if (top->menu())
			collectMenu(top->menu(), cleanText(top->text()), seen);
	}
	collectFiles();

	// Shadow: near-black, stronger on the dark theme (read each time: the theme may have changed).
	if (auto *shadow = qobject_cast<QGraphicsDropShadowEffect *>(graphicsEffect()))
	{
		QColor c = Theme::color(Theme::isDark() ? ThemeRole::App : ThemeRole::Text);
		c.setAlphaF(Theme::isDark() ? 0.6f : 0.2f);
		shadow->setColor(c);
	}

	m_input->clear();
	refilter();
	place();
	show();
	raise();
	m_input->setFocus();
}

void CommandPalette::place()
{
	int w = std::min(640, m_window->width() - 16);
	int rows = std::clamp(m_list->count(), 1, VISIBLE_ROWS);
	m_list->setFixedHeight(ROW_HEIGHT * rows + 4);
	int h = 8 + m_input->sizeHint().height() + 6 + ROW_HEIGHT * rows + 4 + 8;

	// Under the search field of the menu bar, aligned with its right edge (kept inside the window). Without the field
	// (native menu bar on macOS), centred near the top.
	auto *field = m_window->findChild<QWidget *>(QStringLiteral("paletteButton"));
	if (field && field->isVisible())
	{
		QRect r(field->mapTo(m_window, QPoint(0, 0)), field->size());
		int top = r.bottom() + 5;
		int left = std::clamp(r.right() - w, 8, std::max(8, m_window->width() - w - 8));
		setGeometry(left, top, w, std::min(h, m_window->height() - top - 20));
	}
	else
	{
		int top = m_window->menuBar()->height() + 48;
		setGeometry((m_window->width() - w) / 2, top, w, std::min(h, m_window->height() - top - 20));
	}
}

void CommandPalette::addAction(QAction *action, const QString &context, std::vector<QAction *> &seen)
{
	if (!action || action->isSeparator() || qobject_cast<QWidgetAction *>(action)
	    || action->property("noPalette").toBool())
		return;
	if (std::find(seen.begin(), seen.end(), action) != seen.end())
		return;
	seen.push_back(action);

	// A command with a submenu: its entries, under its name.
	if (action->menu())
	{
		QString sub = cleanText(action->text());
		collectMenu(action->menu(), context.isEmpty() ? sub : context + QStringLiteral(" › ") + sub, seen);
		return;
	}

	QString title = cleanText(action->text());
	if (title.isEmpty() || !action->isEnabled() || !action->isVisible())
		return;

	Entry e;
	e.title = title;
	e.context = context;
	e.shortcut = action->shortcut().toString(QKeySequence::NativeText);
	// An action may carry a separate icon for lists (e.g. Play, whose own icon is drawn for the accent button).
	QVariant list_icon = action->property("paletteIcon");
	e.icon = list_icon.isValid() ? list_icon.value<QIcon>() : action->icon();
	e.action = action;
	e.checkable = action->isCheckable();
	e.checked = action->isChecked();
	m_entries.push_back(std::move(e));
}

void CommandPalette::collectMenu(QMenu *menu, const QString &context, std::vector<QAction *> &seen)
{
	// Some menus fill themselves when they are about to be shown (e.g. recent projects).
	emit menu->aboutToShow();
	for (auto *action : menu->actions())
		addAction(action, context, seen);
	emit menu->aboutToHide();
}

void CommandPalette::collectView(View *view, std::vector<QAction *> &seen)
{
	QString context = tr("Current view");

	for (auto *toolbar : view->findChildren<QToolBar *>())
	{
		for (auto *action : toolbar->actions())
			addAction(action, context, seen);

		// Menu buttons (Display, Measure, Edit...) are widgets of the toolbar, not actions.
		for (auto *button : toolbar->findChildren<QToolButton *>())
		{
			if (button->menu())
			{
				// A button whose label is a value (the playback speed, 0.75×) names its menu with a property.
				QString sub = button->property("paletteContext").toString();
				if (sub.isEmpty())
					sub = cleanText(button->text().isEmpty() ? button->toolTip() : button->text());
				collectMenu(button->menu(), context + QStringLiteral(" › ") + sub, seen);
			}
		}
	}

	// Commands that only have a shortcut (F5-F9, Ctrl+0...).
	for (auto *action : view->actions())
		addAction(action, context, seen);
}

void CommandPalette::collectFiles()
{
	auto *project = Project::get();
	if (!project)
		return;

	auto iconFor = [](Element *elem) -> QString {
		if (dynamic_cast<Sound *>(elem)) return QStringLiteral(":/icons/waveform.svg");
		if (dynamic_cast<Annotation *>(elem)) return QStringLiteral(":/icons/annotation.svg");
		if (dynamic_cast<Script *>(elem)) return QStringLiteral(":/icons/file-terminal.svg");
		if (dynamic_cast<Dataset *>(elem)) return QStringLiteral(":/icons/file-spreadsheet.svg");
		if (dynamic_cast<Analysis *>(elem)) return QStringLiteral(":/icons/statistics.svg");
		if (dynamic_cast<Query *>(elem)) return QStringLiteral(":/icons/file-search-corner.svg");
		if (dynamic_cast<ProtocolFile *>(elem)) return QStringLiteral(":/icons/clipboard-list.svg");
		if (dynamic_cast<Concordance *>(elem)) return QStringLiteral(":/icons/concordance.svg");
		if (dynamic_cast<Note *>(elem)) return QStringLiteral(":/icons/notebook-pen.svg");
		return QStringLiteral(":/icons/file-text.svg");
	};

	std::function<void(const Directory *, const QString &)> walk = [&](const Directory *dir, const QString &where) {
		for (auto &child : *dir)
		{
			auto *elem = child.get();
			if (auto *sub = dynamic_cast<const Directory *>(elem))
			{
				auto label = sub->label();
				walk(sub, where + QStringLiteral(" › ") + QString::fromUtf8(label.data(), (int) label.size()));
				continue;
			}
			auto *doc = dynamic_cast<Document *>(elem);
			if (!doc || dynamic_cast<Bookmark *>(elem) || !doc->has_path())
				continue;

			auto label = doc->browser_label();
			auto &path = doc->path();
			Entry e;
			e.title = QString::fromUtf8(label.data(), (int) label.size());
			e.context = where;
			e.icon = Theme::icon(iconFor(elem));
			e.path = QString::fromUtf8(path.data(), (int) path.size());
			m_entries.push_back(std::move(e));
		}
	};

	const std::pair<const Handle<Directory> *, QString> roots[] = {
		{&project->corpus(), tr("Corpus")}, {&project->queries(), tr("Queries")}, {&project->data(), tr("Data tables")},
		{&project->analyses(), tr("Analyses")}, {&project->scripts(), tr("Scripts")}, {&project->notes(), tr("Notes")}
	};
	for (auto &[root, name] : roots)
	{
		if (*root)
			walk(root->get(), name);
	}
}

void CommandPalette::collectOutline(const QString &query)
{
	std::vector<std::pair<int, Entry>> found;
	const auto &outline = m_editor->scan().outline;
	for (auto &item : outline)
	{
		if (item.kind != OutlineKind::Function && item.kind != OutlineKind::Method && item.kind != OutlineKind::Class)
			continue;
		Entry e;
		e.title = QString::fromStdString(item.name);
		const int score = fuzzyScore(query, e.title);
		if (score <= 0)
			continue;
		e.context = QString::fromStdString(item.detail);
		if (item.parent >= 0 && outline[size_t(item.parent)].kind != OutlineKind::Section)
			e.context += QStringLiteral(" \u00B7 ") + QString::fromStdString(outline[size_t(item.parent)].name);
		else if (item.kind == OutlineKind::Class)
			e.context = tr("class");
		e.shortcut = QString::number(item.line + 1);
		e.icon = Theme::icon(QStringLiteral(":/icons/code.svg"));
		e.line = item.line;
		e.column = item.column;
		found.emplace_back(score, std::move(e));
	}
	if (!query.isEmpty())
		std::stable_sort(found.begin(), found.end(), [](auto &a, auto &b) { return a.first > b.first; });
	for (auto &f : found)
		m_places.push_back(std::move(f.second));
}

void CommandPalette::collectLine(const QString &query)
{
	bool ok = false;
	const int line = query.toInt(&ok);
	if (!ok || line < 1)
		return;
	Entry e;
	e.line = std::min(line, m_editor->lines()) - 1;
	e.title = tr("Go to line %1").arg(e.line + 1);
	e.context = m_editor->text(e.line).trimmed();
	m_places.push_back(std::move(e));
}

void CommandPalette::refilter()
{
	const QString query = m_input->text().trimmed();

	m_places.clear();
	if (m_editor && (query.startsWith(QLatin1Char('@')) || query.startsWith(QLatin1Char(':'))))
	{
		const bool line = query.startsWith(QLatin1Char(':'));
		if (line)
			collectLine(query.mid(1).trimmed());
		else
			collectOutline(query.mid(1).trimmed());
		m_list->clear();
		for (int i = 0; i < (int) m_places.size() && i < MAX_RESULTS; i++)
		{
			auto &e = m_places[size_t(i)];
			auto *item = new QListWidgetItem(e.icon, e.title, m_list);
			item->setData(Qt::ToolTipRole, e.context);
			item->setData(Qt::UserRole + 2, e.shortcut);
			item->setData(ENTRY_ROLE, i);
		}
		if (m_places.empty())
		{
			auto *item = new QListWidgetItem(line ? tr("Type the number of a line") : tr("No function matches \"%1\"").arg(query.mid(1)), m_list);
			item->setFlags(Qt::NoItemFlags);
			item->setData(ENTRY_ROLE, -1);
		}
		else
			m_list->setCurrentRow(0);
		place();
		return;
	}

	std::vector<std::pair<int, int>> ranked; // (score, entry index)
	for (int i = 0; i < (int) m_entries.size(); i++)
	{
		auto &e = m_entries[i];
		int score = std::max(fuzzyScore(query, e.title), fuzzyScore(query, e.context + QLatin1Char(' ') + e.title) / 2);
		if (score > 0)
			ranked.emplace_back(score, i);
	}
	// Best matches first; with no query, keep the collection order (view, menus, files).
	if (!query.isEmpty())
	{
		std::stable_sort(ranked.begin(), ranked.end(), [](auto &a, auto &b) { return a.first > b.first; });
	}

	m_list->clear();
	int n = 0;
	for (auto &[score, i] : ranked)
	{
		if (n++ >= MAX_RESULTS)
			break;
		auto &e = m_entries[i];
		auto *item = new QListWidgetItem(e.icon, e.title, m_list);
		QString context = e.context;
		if (e.checkable)
			context += (context.isEmpty() ? QString() : QStringLiteral(" · ")) + (e.checked ? tr("on") : tr("off"));
		if (!e.path.isEmpty())
			context = tr("Open file · %1").arg(context);
		item->setData(Qt::ToolTipRole, context);
		item->setData(Qt::UserRole + 2, e.shortcut);
		item->setData(ENTRY_ROLE, i);
	}
	if (m_list->count() > 0)
	{
		m_list->setCurrentRow(0);
	}
	else
	{
		auto *item = new QListWidgetItem(tr("No command or file matches \"%1\"").arg(query), m_list);
		item->setFlags(Qt::NoItemFlags);
		item->setData(ENTRY_ROLE, -1);
	}

	// The palette fits its results, up to VISIBLE_ROWS rows.
	if (isVisible() || m_list->count() > 0)
		place();
}

void CommandPalette::activate(int row)
{
	auto *item = m_list->item(row);
	if (!item || item->data(ENTRY_ROLE).toInt() < 0)
		return;
	if (!m_places.empty())
	{
		const Entry e = m_places[size_t(item->data(ENTRY_ROLE).toInt())];
		hide();
		if (m_editor)
		{
			m_editor->rememberPlace();
			if (e.column < 0)
				m_editor->goToLine(e.line + 1);
			else // the name is selected
				m_editor->showRange(m_editor->SendScintilla(QsciScintilla::SCI_POSITIONFROMLINE, (unsigned long) e.line) + e.column,
				                    e.title.toUtf8().size());
		}
		return;
	}
	const Entry &e = m_entries[item->data(ENTRY_ROLE).toInt()];
	hide();

	if (!e.path.isEmpty())
	{
		try
		{
			auto doc = Project::get()->get(String(e.path.toUtf8().constData()));
			if (doc)
				emit documentRequested(doc.get());
		}
		catch (std::exception &) {}
		return;
	}

	// Run it once the palette is gone, so that dialogs open over the window rather than over the palette.
	QPointer<QAction> action = e.action;
	QMetaObject::invokeMethod(this, [action]() {
		if (action && action->isEnabled())
			action->trigger();
	}, Qt::QueuedConnection);
}

bool CommandPalette::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_input && event->type() == QEvent::KeyPress)
	{
		auto *ke = static_cast<QKeyEvent *>(event);
		int row = m_list->currentRow();
		switch (ke->key())
		{
			case Qt::Key_Down:
				m_list->setCurrentRow(std::min(row + 1, m_list->count() - 1));
				return true;
			case Qt::Key_Up:
				m_list->setCurrentRow(std::max(row - 1, 0));
				return true;
			case Qt::Key_PageDown:
				m_list->setCurrentRow(std::min(row + VISIBLE_ROWS, m_list->count() - 1));
				return true;
			case Qt::Key_PageUp:
				m_list->setCurrentRow(std::max(row - VISIBLE_ROWS, 0));
				return true;
			case Qt::Key_Return:
			case Qt::Key_Enter:
				activate(row);
				return true;
			case Qt::Key_Escape:
				hide();
				return true;
			default:
				break;
		}
	}
	else if (watched == m_input && event->type() == QEvent::ShortcutOverride)
	{
		// Keep window-level shortcuts (Escape...) from taking the keys the palette handles.
		auto *ke = static_cast<QKeyEvent *>(event);
		if (ke->key() == Qt::Key_Escape || ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
		{
			ke->accept();
			return true;
		}
	}
	else if (watched == m_window && event->type() == QEvent::Resize && isVisible())
	{
		place();
	}

	return QFrame::eventFilter(watched, event);
}

} // namespace phonometrica
