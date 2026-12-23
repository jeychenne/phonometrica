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

#include <algorithm>
#include <QAbstractListModel>
#include <QApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <phon/gui/completion_popup.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/script_help.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

constexpr int ROW_HEIGHT = 24;
constexpr int MAX_ROWS = 9;
constexpr int WIDTH = 440;

} // namespace

class CompletionModel final : public QAbstractListModel
{
public:

	using QAbstractListModel::QAbstractListModel;

	void setCompletion(const Completion *completion)
	{
		beginResetModel();
		m_completion = completion;
		endResetModel();
	}

	int rowCount(const QModelIndex &parent = {}) const override
	{
		return parent.isValid() || !m_completion ? 0 : (int) m_completion->items.size();
	}

	QVariant data(const QModelIndex &index, int role) const override
	{
		return index.isValid() && role == Qt::DisplayRole ? m_completion->items[index.row()].name : QVariant();
	}

	const CompletionItem &item(int row) const { return m_completion->items[row]; }

	const QString &prefix() const { return m_completion->prefix; }

private:

	const Completion *m_completion = nullptr;
};

namespace {

// The letter of the kind (as in the outline), the name with the typed part highlighted, and the parameters or the type.
class CompletionDelegate final : public QStyledItemDelegate
{
public:

	using QStyledItemDelegate::QStyledItemDelegate;

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
	{
		return { option.rect.width(), ROW_HEIGHT };
	}

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		auto *model = static_cast<const CompletionModel *>(index.model());
		const CompletionItem &item = model->item(index.row());
		p->save();
		p->setRenderHint(QPainter::Antialiasing);
		const bool selected = option.state & QStyle::State_Selected;
		if (selected)
		{
			p->setPen(Qt::NoPen);
			p->setBrush(Theme::color(ThemeRole::AccentSoft));
			p->drawRoundedRect(QRectF(option.rect).adjusted(0, 0.5, 0, -0.5), 4, 4);
		}
		QRectF area = QRectF(option.rect).adjusted(6, 0, -8, 0);

		QString letter;
		ThemeRole colour = ThemeRole::Text2;
		switch (item.kind)
		{
			case CompletionKind::Keyword:   letter = QStringLiteral("k"); colour = ThemeRole::SyntaxKeyword; break;
			case CompletionKind::Template:  letter = QStringLiteral("\u2261"); colour = ThemeRole::SyntaxKeyword; break;
			case CompletionKind::Function:  letter = QStringLiteral("f"); colour = ThemeRole::SyntaxKeyword; break;
			case CompletionKind::Method:    letter = QStringLiteral("m"); colour = ThemeRole::SyntaxKeyword; break;
			case CompletionKind::Class:
			case CompletionKind::Type:      letter = QStringLiteral("C"); colour = ThemeRole::SyntaxType; break;
			case CompletionKind::Constant:  letter = QStringLiteral("c"); break;
			case CompletionKind::Variable:  letter = QStringLiteral("v"); break;
			case CompletionKind::Parameter: letter = QStringLiteral("p"); break;
			case CompletionKind::Field:     letter = QStringLiteral("."); break;
			case CompletionKind::Option:    letter = QStringLiteral("="); break;
			case CompletionKind::Module:    letter = QStringLiteral("i"); break;
		}
		QFont font = codeFont();
		QFont bold = font;
		bold.setBold(true);
		p->setFont(bold);
		p->setPen(Theme::color(colour));
		p->drawText(QRectF(area.left(), area.top(), 14, area.height()), Qt::AlignCenter, letter);
		area.setLeft(area.left() + 22);

		// The name.
		const QString &prefix = model->prefix();
		int at = prefix.isEmpty() ? -1 : (int) item.name.indexOf(prefix, 0, Qt::CaseInsensitive);
		if (at > 0)
			if (int word = (int) item.name.indexOf(QLatin1Char('_') + prefix, 0, Qt::CaseInsensitive); word >= 0)
				at = word + 1;
		const QString parts[3] = { item.name.left(std::max(at, 0)), at < 0 ? QString() : item.name.mid(at, prefix.size()),
		                           at < 0 ? item.name : item.name.mid(at + prefix.size()) };
		double x = area.left();
		for (int i = 0; i < 3; i++)
		{
			const QFont &part_font = i == 1 ? bold : font;
			p->setFont(part_font);
			p->setPen(Theme::color(i == 1 ? ThemeRole::AccentInk : ThemeRole::Text));
			const double width = QFontMetricsF(part_font).horizontalAdvance(parts[i]);
			p->drawText(QRectF(x, area.top(), std::max(0.0, area.right() - x), area.height()), Qt::AlignVCenter | Qt::AlignLeft, parts[i]);
			x += width;
		}

		// Its parameters directly after it, or its type at the right.
		if (!item.detail.isEmpty() && x + 16 < area.right())
		{
			const bool parameters = item.detail.startsWith(QLatin1Char('('));
			p->setFont(parameters ? font : option.font);
			p->setPen(Theme::color(ThemeRole::Text3));
			QRectF rest(x + (parameters ? 0 : 12), area.top(), area.right() - x - (parameters ? 0 : 12), area.height());
			p->drawText(rest, Qt::AlignVCenter | (parameters ? Qt::AlignLeft : Qt::AlignRight),
			            QFontMetrics(p->font()).elidedText(item.detail, Qt::ElideRight, int(rest.width())));
		}
		p->restore();
	}
};

} // namespace

CompletionPopup::CompletionPopup(QWidget *editor) :
	QFrame(editor, Qt::ToolTip | Qt::FramelessWindowHint)
{
	setObjectName(QStringLiteral("completionPopup"));
	setAttribute(Qt::WA_ShowWithoutActivating);
	setFocusPolicy(Qt::NoFocus);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);
	m_model = new CompletionModel(this);
	m_model->setCompletion(&m_completion);
	m_list = new QListView(this);
	m_list->setModel(m_model);
	m_list->setItemDelegate(new CompletionDelegate(m_list));
	m_list->setUniformItemSizes(true);
	m_list->setFocusPolicy(Qt::NoFocus);
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	layout->addWidget(m_list);
	m_description = new QLabel(this);
	m_description->setObjectName(QStringLiteral("completionDescription"));
	m_description->setTextFormat(Qt::RichText);
	m_description->setWordWrap(true);
	m_description->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	layout->addWidget(m_description);

	connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this, &CompletionPopup::updateDescription);
	connect(m_list, &QListView::clicked, this, [this](const QModelIndex &index) {
		const CompletionItem item = m_completion.items[index.row()];
		hide();
		emit accepted(item);
	});
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() { m_list->viewport()->update(); });
}

const CompletionItem *CompletionPopup::current() const
{
	const int row = m_list->currentIndex().row();
	return row >= 0 && row < m_completion.items.size() ? &m_completion.items[row] : nullptr;
}

void CompletionPopup::setCurrent(int row)
{
	m_list->setCurrentIndex(m_model->index(row));
	m_list->scrollTo(m_list->currentIndex());
}

void CompletionPopup::showItems(const Completion &completion, const QRect &line)
{
	if (completion.items.isEmpty())
	{
		hide();
		return;
	}
	// A name that the user chose stays chosen while the word is typed.
	QString chosen;
	CompletionKind kind = CompletionKind::Variable;
	if (isVisible() && m_moved)
	{
		if (auto *item = current())
		{
			chosen = item->name;
			kind = item->kind;
		}
	}
	else
		m_moved = false;

	m_completion = completion;
	m_model->setCompletion(&m_completion);
	int row = 0;
	for (int i = 0; i < m_completion.items.size() && !chosen.isEmpty(); i++)
	{
		if (m_completion.items[i].name == chosen && m_completion.items[i].kind == kind)
		{
			row = i;
			break;
		}
	}

	const int rows = std::min(MAX_ROWS, count());
	m_list->setFixedHeight(rows * ROW_HEIGHT);
	setFixedWidth(WIDTH);
	setCurrent(row);
	updateDescription();

	// The height with a description of three lines, so that the popup does not move from one name to the next.
	const int height = m_list->height() + 3 * m_description->fontMetrics().lineSpacing() + 24;
	setFixedHeight(height);
	QPoint where(line.left() - 32, line.bottom() + 4);
	m_above = false;
	if (auto *screen = parentWidget()->screen())
	{
		const QRect area = screen->availableGeometry();
		if (where.y() + height > area.bottom() && line.top() - 4 - height >= area.top())
		{
			where.setY(line.top() - 4 - height);
			m_above = true;
		}
		where.setX(std::clamp(where.x(), area.left(), std::max(area.left(), area.right() - WIDTH)));
	}
	move(where);
	show();
}

void CompletionPopup::updateDescription()
{
	auto *item = current();
	QString text;
	if (item)
	{
		// The first sentences, as many as fit in three lines.
		m_description->ensurePolished();
		const QFontMetrics metrics(m_description->font());
		const int width = 3 * (WIDTH - 24) - 60;
		text = markCode(metrics.elidedText(item->description.simplified(), Qt::ElideRight, width));
	}
	m_description->setText(text);
}

bool CompletionPopup::handleKey(QKeyEvent *e)
{
	if (!isVisible() || count() == 0)
		return false;
	const int row = std::max(0, m_list->currentIndex().row());
	const bool plain = !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier));
	if (!plain)
		return false;
	auto go = [this](int target) {
		m_moved = true;
		setCurrent(target);
		return true;
	};
	switch (e->key())
	{
		case Qt::Key_Down:     return go(row + 1 < count() ? row + 1 : 0);
		case Qt::Key_Up:       return go(row > 0 ? row - 1 : count() - 1);
		case Qt::Key_PageDown: return go(std::min(count() - 1, row + MAX_ROWS - 1));
		case Qt::Key_PageUp:   return go(std::max(0, row - MAX_ROWS + 1));
		case Qt::Key_Escape:
			hide();
			return true;
		case Qt::Key_Return:
		case Qt::Key_Enter:
		case Qt::Key_Tab:
		{
			CompletionItem item = m_completion.items[row];
			// The word is already complete: Enter starts a new line, and Tab inserts the template of that name.
			const bool complete = item.insert.isEmpty() && item.name == m_completion.prefix;
			if (complete && e->key() == Qt::Key_Tab)
			{
				for (const auto &other : m_completion.items)
				{
					if (other.kind == CompletionKind::Template && other.name == item.name)
					{
						item = other;
						break;
					}
				}
			}
			hide();
			if (complete && e->key() != Qt::Key_Tab)
				return false;
			emit accepted(item);
			return true;
		}
		default:
			return false;
	}
}

} // namespace phonometrica
