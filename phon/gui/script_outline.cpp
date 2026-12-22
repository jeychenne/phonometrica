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
 **********************************************************************************************************************/

#include <algorithm>
#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_help.hpp>
#include <phon/gui/script_outline.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

enum Role
{
	IndexRole = Qt::UserRole, // index of the item in ScriptOutline::m_items
	KindRole,
	DetailRole,
	LocalRole,
	ErrorRole
};

constexpr int ROW_HEIGHT = 26;

// A letter for the kind of the item, its name, and its parameters or its type.
class OutlineDelegate final : public QStyledItemDelegate
{
public:

	using QStyledItemDelegate::QStyledItemDelegate;

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
	{
		return { option.rect.width(), ROW_HEIGHT };
	}

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		p->save();
		p->setRenderHint(QPainter::Antialiasing);
		QRectF row = QRectF(option.rect).adjusted(0, 1, -4, -1);
		const bool selected = option.state & QStyle::State_Selected;
		if (selected || (option.state & QStyle::State_MouseOver))
		{
			p->setPen(Qt::NoPen);
			p->setBrush(Theme::color(selected ? ThemeRole::Raised2 : ThemeRole::Raised));
			p->drawRoundedRect(row, 5, 5);
		}

		const auto kind = static_cast<OutlineKind>(index.data(KindRole).toInt());
		const bool is_local = index.data(LocalRole).toBool();
		const QString name = index.data(Qt::DisplayRole).toString();
		QRectF area = row.adjusted(6, 0, -8, 0);

		if (index.data(ErrorRole).toBool())
		{
			p->setPen(Qt::NoPen);
			p->setBrush(Theme::color(ThemeRole::Error));
			p->drawEllipse(QPointF(area.right() - 3, area.center().y()), 3, 3);
			area.setRight(area.right() - 14);
		}

		if (kind == OutlineKind::Section)
		{
			QFont font = option.font;
			font.setBold(true);
			p->setFont(font);
			p->setPen(Theme::color(ThemeRole::Text2));
			p->drawText(area, Qt::AlignVCenter | Qt::AlignLeft,
			            QFontMetrics(font).elidedText(name, Qt::ElideRight, int(area.width())));
			p->restore();
			return;
		}

		QString letter;
		ThemeRole colour = ThemeRole::Text2;
		switch (kind)
		{
			case OutlineKind::Function: letter = QStringLiteral("f"); colour = ThemeRole::SyntaxKeyword; break;
			case OutlineKind::Method:   letter = QStringLiteral("m"); colour = ThemeRole::SyntaxKeyword; break;
			case OutlineKind::Class:    letter = QStringLiteral("C"); colour = ThemeRole::SyntaxType; break;
			case OutlineKind::Field:    letter = QStringLiteral("."); break;
			case OutlineKind::Variable: letter = QStringLiteral("v"); break;
			case OutlineKind::Constant: letter = QStringLiteral("c"); break;
			case OutlineKind::Import:   letter = QStringLiteral("i"); break;
			case OutlineKind::Section:  break;
		}
		QFont badge = codeFont();
		badge.setBold(true);
		p->setFont(badge);
		p->setPen(Theme::color(colour));
		p->setOpacity(is_local ? 0.65 : 1.0);
		p->drawText(QRectF(area.left(), area.top(), 14, area.height()), Qt::AlignCenter, letter);
		area.setLeft(area.left() + 21);

		QFontMetrics metrics(option.font);
		p->setFont(option.font);
		p->setPen(Theme::color(is_local ? ThemeRole::Text2 : ThemeRole::Text));
		QString shown = metrics.elidedText(name, Qt::ElideRight, int(area.width()));
		p->drawText(area, Qt::AlignVCenter | Qt::AlignLeft, shown);

		QString detail = index.data(DetailRole).toString();
		double left = area.left() + metrics.horizontalAdvance(shown) + (detail.startsWith(QLatin1Char('(')) ? 1 : 6);
		if (!detail.isEmpty() && left + 12 < area.right())
		{
			p->setPen(Theme::color(ThemeRole::Text3));
			QRectF rest(left, area.top(), area.right() - left, area.height());
			p->drawText(rest, Qt::AlignVCenter | Qt::AlignLeft, metrics.elidedText(detail, Qt::ElideRight, int(rest.width())));
		}
		p->restore();
	}
};

QString toQString(const std::string &s)
{
	return QString::fromUtf8(s.data(), (qsizetype) s.size());
}

} // namespace

ScriptOutline::ScriptOutline(ScriptEditor *editor, QWidget *parent) :
	QWidget(parent), m_editor(editor)
{
	auto *page = new QVBoxLayout(this);
	page->setContentsMargins(10, 0, 10, 10);
	page->setSpacing(0);
	auto *splitter = new QSplitter(Qt::Vertical, this);
	splitter->setChildrenCollapsible(false);
	page->addWidget(splitter);
	auto *names = new QWidget(splitter);
	auto *layout = new QVBoxLayout(names);
	layout->setContentsMargins(0, 0, 0, 8);
	layout->setSpacing(8);

	auto *row = new QHBoxLayout;
	row->setSpacing(6);
	m_filter = new QLineEdit(this);
	m_filter->setPlaceholderText(tr("Filter"));
	m_filter->setClearButtonEnabled(true);
	row->addWidget(m_filter, 1);
	m_sort = new QToolButton(this);
	m_sort->setText(tr("A\u2013Z"));
	m_sort->setCheckable(true);
	m_sort->setAutoRaise(true);
	m_sort->setToolTip(tr("Sort by name instead of the order in the script"));
	row->addWidget(m_sort);
	layout->addLayout(row);

	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("scriptOutline"));
	m_tree->setHeaderHidden(true);
	m_tree->setColumnCount(1);
	m_tree->header()->setStretchLastSection(true);
	m_tree->setIndentation(16);
	m_tree->setUniformRowHeights(true);
	m_tree->setMouseTracking(true);
	m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_tree->setExpandsOnDoubleClick(false);
	m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tree->setItemDelegate(new OutlineDelegate(m_tree));
	layout->addWidget(m_tree, 1);

	m_empty = new QLabel(this);
	m_empty->setWordWrap(true);
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setContentsMargins(4, 8, 4, 8);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty);
	layout->addStretch();

	auto *bottom = new QWidget(splitter);
	auto *help_layout = new QVBoxLayout(bottom);
	help_layout->setContentsMargins(0, 8, 0, 0);
	help_layout->setSpacing(4);
	auto *title = new QLabel(tr("Help"), bottom);
	title->setObjectName(QStringLiteral("scriptHelpTitle"));
	help_layout->addWidget(title);
	m_help = new ScriptHelpCard(bottom);
	help_layout->addWidget(m_help, 1);
	bottom->setMinimumHeight(90);
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 2);
	splitter->setSizes({ 300, 200 });

	// The card changes when the caret stops, not at every place it goes through.
	m_help_timer = new QTimer(this);
	m_help_timer->setSingleShot(true);
	m_help_timer->setInterval(200);
	connect(m_help_timer, &QTimer::timeout, this, &ScriptOutline::updateHelp);
	connect(editor, &QsciScintilla::cursorPositionChanged, m_help_timer, qOverload<>(&QTimer::start));
	connect(editor, &ScriptEditor::scanChanged, m_help_timer, qOverload<>(&QTimer::start));

	// A pause after the last change: names appear when they are written, not letter by letter.
	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(150);
	connect(m_timer, &QTimer::timeout, this, &ScriptOutline::refresh);
	connect(editor, &ScriptEditor::scanChanged, m_timer, qOverload<>(&QTimer::start));
	connect(editor, &QsciScintilla::cursorPositionChanged, this, [this]() {
		// While the script changes, the lines of the items are not known.
		if (!m_timer->isActive())
			followCaret();
	});
	connect(editor, &ScriptEditor::errorLineChanged, this, &ScriptOutline::markError);

	connect(m_filter, &QLineEdit::textChanged, this, &ScriptOutline::applyFilter);
	connect(m_sort, &QToolButton::toggled, this, &ScriptOutline::rebuild);
	connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *node) { goTo(node->data(0, IndexRole).toInt()); });
	connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *node) { goTo(node->data(0, IndexRole).toInt()); });
	connect(m_tree, &QWidget::customContextMenuRequested, this, &ScriptOutline::showMenu);
	connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *node) {
		if (!m_rebuilding)
			m_collapsed.insert(keyOf(node->data(0, IndexRole).toInt()));
	});
	connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *node) {
		if (!m_rebuilding)
			m_collapsed.remove(keyOf(node->data(0, IndexRole).toInt()));
	});
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() { m_tree->viewport()->update(); });

	refresh();
}

void ScriptOutline::showEvent(QShowEvent *e)
{
	QWidget::showEvent(e);
	m_help_timer->start();
}

void ScriptOutline::updateHelp()
{
	if (m_editor && isVisible())
		m_help->setHelp(m_editor->helpAtCaret());
}

void ScriptOutline::refresh()
{
	if (!m_editor)
		return;

	QVector<Item> items;
	for (const auto &source : m_editor->scan().outline)
	{
		Item item;
		item.kind = static_cast<int>(source.kind);
		item.name = toQString(source.name);
		item.detail = toQString(source.detail);
		item.line = source.line;
		item.column = source.column;
		item.end_line = source.end_line;
		item.parent = source.parent;
		item.is_local = source.is_local;
		items << item;
	}

	bool same = items.size() == m_items.size() && m_nodes.size() == items.size();
	for (int i = 0; same && i < items.size(); i++)
	{
		const auto &a = items[i], &b = m_items[i];
		same = a.kind == b.kind && a.name == b.name && a.detail == b.detail && a.parent == b.parent && a.is_local == b.is_local;
	}
	m_items = std::move(items);
	if (same && !m_items.isEmpty())
	{
		followCaret();
		markError();
	}
	else
	{
		rebuild();
	}
}

QString ScriptOutline::keyOf(int item) const
{
	QString key;
	for (; item >= 0 && item < m_items.size(); item = m_items[item].parent)
		key += m_items[item].name + QLatin1Char('\n');
	return key;
}

void ScriptOutline::rebuild()
{
	const int scroll = m_tree->verticalScrollBar()->value();
	m_rebuilding = true;
	m_tree->setUpdatesEnabled(false);
	m_tree->clear();
	m_nodes.clear();

	for (int i = 0; i < m_items.size(); i++)
	{
		const auto &item = m_items[i];
		auto *node = item.parent >= 0 ? new QTreeWidgetItem(m_nodes[item.parent]) : new QTreeWidgetItem(m_tree);
		node->setText(0, item.name);
		node->setData(0, IndexRole, i);
		node->setData(0, KindRole, item.kind);
		node->setData(0, DetailRole, item.detail);
		node->setData(0, LocalRole, item.is_local);
		QString space = item.detail.isEmpty() || item.detail.startsWith(QLatin1Char('(')) ? QString() : QStringLiteral(" ");
		node->setToolTip(0, item.name + space + item.detail);
		m_nodes << node;
	}
	for (int i = 0; i < m_nodes.size(); i++)
		m_nodes[i]->setExpanded(!m_collapsed.contains(keyOf(i)));

	if (m_sort->isChecked())
	{
		// The sections keep their order, since their titles are not names. The items before the first one stay there.
		auto sort = [](QList<QTreeWidgetItem *> nodes) {
			std::stable_sort(nodes.begin(), nodes.end(), [](QTreeWidgetItem *a, QTreeWidgetItem *b) {
				const int section = static_cast<int>(OutlineKind::Section);
				bool sa = a->data(0, KindRole).toInt() == section, sb = b->data(0, KindRole).toInt() == section;
				if (sa || sb)
					return !sa && sb;
				return a->text(0).compare(b->text(0), Qt::CaseInsensitive) < 0;
			});
			return nodes;
		};
		QList<QTreeWidgetItem *> top;
		while (m_tree->topLevelItemCount() > 0)
			top << m_tree->takeTopLevelItem(0);
		m_tree->addTopLevelItems(sort(top));
		for (auto *node : std::as_const(m_nodes))
			if (node->childCount() > 1)
				node->addChildren(sort(node->takeChildren()));
		// Moving an item closes it.
		for (int i = 0; i < m_nodes.size(); i++)
			m_nodes[i]->setExpanded(!m_collapsed.contains(keyOf(i)));
	}

	applyFilter();
	m_tree->setUpdatesEnabled(true);
	m_rebuilding = false;
	followCaret();
	markError();
	m_tree->verticalScrollBar()->setValue(scroll);
}

void ScriptOutline::applyFilter()
{
	const QString pattern = m_filter->text().trimmed();
	const bool rebuilding = m_rebuilding;
	m_rebuilding = true; // items opened by the filter are not opened by the user
	QVector<bool> shown(m_nodes.size(), pattern.isEmpty());
	int count = 0;
	// The items that contain a match are listed too. They come before it.
	for (int i = (int) m_nodes.size() - 1; i >= 0; i--)
	{
		if (!pattern.isEmpty() && m_items[i].name.contains(pattern, Qt::CaseInsensitive))
			shown[i] = true;
		if (shown[i] && m_items[i].parent >= 0)
			shown[m_items[i].parent] = true;
		count += shown[i];
	}
	for (int i = 0; i < m_nodes.size(); i++)
	{
		m_nodes[i]->setHidden(!shown[i]);
		m_nodes[i]->setExpanded(!pattern.isEmpty() || !m_collapsed.contains(keyOf(i)));
	}
	m_rebuilding = rebuilding;

	m_empty->setText(m_items.isEmpty() ? tr("The functions, classes and variables of the script are listed here. "
	                                        "A comment that begins with ## starts a section.")
	                                   : tr("No name contains this text."));
	m_empty->setVisible(count == 0);
	m_tree->setVisible(count > 0);
}

int ScriptOutline::itemAt(int line) const
{
	int found = -1;
	for (int i = 0; i < m_items.size(); i++)
	{
		// The items are in the order of the script, so that the last one that contains the line is the innermost.
		if (m_items[i].line <= line && line <= m_items[i].end_line)
			found = i;
	}
	return found;
}

void ScriptOutline::followCaret()
{
	if (!m_editor || m_nodes.size() != m_items.size())
		return;
	int line, index;
	m_editor->getCursorPosition(&line, &index);
	int item = itemAt(line);
	auto *node = item >= 0 ? m_nodes[item] : nullptr;
	// Inside a closed item, that item is highlighted. The outline is not opened while the caret moves.
	for (auto *p = node ? node->parent() : nullptr; p; p = p->parent())
		if (!p->isExpanded())
			node = p;
	if (node == m_tree->currentItem() && (!node || node->isSelected()))
		return;
	QSignalBlocker blocker(m_tree);
	m_tree->setCurrentItem(node);
	if (!node)
		m_tree->clearSelection();
	else if (!node->isHidden())
		m_tree->scrollToItem(node);
	m_tree->viewport()->update();
}

void ScriptOutline::markError()
{
	if (!m_editor || m_nodes.size() != m_items.size())
		return;
	QVector<bool> marked(m_nodes.size(), false);
	for (int line : m_editor->errorLines())
		if (int item = itemAt(line); item >= 0)
			marked[item] = true;
	for (int i = 0; i < m_nodes.size(); i++)
		if (m_nodes[i]->data(0, ErrorRole).toBool() != marked[i])
			m_nodes[i]->setData(0, ErrorRole, bool(marked[i]));
}

void ScriptOutline::goTo(int item)
{
	if (!m_editor || item < 0 || item >= m_items.size())
		return;
	m_editor->goToLine(m_items[item].line + 1);
}

void ScriptOutline::showMenu(const QPoint &pos)
{
	auto *node = m_tree->itemAt(pos);
	if (!node || !m_editor)
		return;
	const int index = node->data(0, IndexRole).toInt();
	const Item item = m_items[index];
	QMenu menu(this);
	menu.addAction(tr("Go to"), this, [this, index]() { goTo(index); });
	const auto kind = static_cast<OutlineKind>(item.kind);
	if (kind != OutlineKind::Section && kind != OutlineKind::Import)
	{
		const long pos = m_editor->SendScintilla(QsciScintilla::SCI_POSITIONFROMLINE, (unsigned long) item.line) + item.column;
		menu.addAction(tr("Find uses"), this, [this, pos]() { if (m_editor) m_editor->findUses(pos); });
		menu.addAction(tr("Rename..."), this, [this, pos, index]() {
			goTo(index); // the new name is typed there
			if (m_editor)
				m_editor->rename(pos);
		});
	}
	if (kind == OutlineKind::Function || kind == OutlineKind::Method)
		menu.addAction(tr("Copy signature"), this, [item]() { QApplication::clipboard()->setText(item.name + item.detail); });
	else if (kind != OutlineKind::Section)
		menu.addAction(tr("Copy name"), this, [item]() { QApplication::clipboard()->setText(item.name); });
	if (m_editor->canFold(item.line))
	{
		bool folded = m_editor->isFolded(item.line);
		menu.addSeparator();
		menu.addAction(folded ? tr("Unfold") : tr("Fold"), this, [this, item, folded]() {
			if (m_editor)
				m_editor->setFolded(item.line, !folded);
		});
	}
	menu.exec(m_tree->viewport()->mapToGlobal(pos));
}

} // namespace phonometrica
