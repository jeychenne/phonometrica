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
 * Purpose: see match_list.hpp.                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QHeaderView>
#include <QPainter>
#include <QStyledItemDelegate>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/match_list.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

constexpr int ROW_HEIGHT = 24;
constexpr int BOX = 22;      // the width of a check box
constexpr int LocationRole = Qt::UserRole;

// A file: its name, its folder, and the number of lines. A place: its line number, and the line with the match highlighted.
class MatchDelegate final : public QStyledItemDelegate
{
public:

	MatchDelegate(const QVector<ScriptLocation> &locations, bool checkable, QObject *parent) :
		QStyledItemDelegate(parent), m_locations(locations), m_checkable(checkable) { }

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
	{
		return { option.rect.width(), ROW_HEIGHT };
	}

	void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QStyleOptionViewItem box = option;
		initStyleOption(&box, index);
		box.text.clear();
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
		QRectF area = row.adjusted(6, 0, -8, 0);
		if (m_checkable)
		{
			QStyleOptionViewItem check = option;
			check.rect = option.widget->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &box, option.widget);
			check.state &= ~(QStyle::State_HasFocus | QStyle::State_MouseOver);
			const auto state = static_cast<Qt::CheckState>(index.data(Qt::CheckStateRole).toInt());
			check.state |= state == Qt::Checked ? QStyle::State_On : state == Qt::Unchecked ? QStyle::State_Off : QStyle::State_NoChange;
			option.widget->style()->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &check, p, option.widget);
			area.setLeft(area.left() + BOX);
		}

		auto write = [&](const QString &text, const QFont &font, ThemeRole role, int space = 0) {
			p->setFont(font);
			p->setPen(Theme::color(role));
			const QString shown = QFontMetrics(font).elidedText(text, Qt::ElideRight, std::max(0, int(area.width())));
			p->drawText(area, Qt::AlignVCenter | Qt::AlignLeft, shown);
			area.setLeft(area.left() + QFontMetricsF(font).horizontalAdvance(shown) + space);
		};

		const int number = index.data(LocationRole).toInt();
		if (number < 0)
		{
			QFont bold = option.font;
			bold.setBold(true);
			write(index.data(Qt::DisplayRole).toString(), bold, ThemeRole::Text, 8);
			write(QString::number(index.model()->rowCount(index)), option.font, ThemeRole::AccentInk, 8);
			write(index.data(Qt::ToolTipRole).toString(), option.font, ThemeRole::Text3);
			p->restore();
			return;
		}

		const ScriptLocation &l = m_locations[number];
		QFont font = codeFont();
		font.setPointSizeF(option.font.pointSizeF());
		QFont small = option.font;
		const QString line = QString::number(l.line + 1);
		p->setFont(font);
		p->setPen(Theme::color(ThemeRole::Text3));
		const double width = QFontMetricsF(font).horizontalAdvance(QStringLiteral("00000"));
		p->drawText(QRectF(area.left(), area.top(), width, area.height()), Qt::AlignVCenter | Qt::AlignRight, line);
		area.setLeft(area.left() + width + 12);

		// A long line is cut before the match.
		const QByteArray utf8 = l.text.toUtf8();
		QString before = QString::fromUtf8(utf8.left(l.column)), match = QString::fromUtf8(utf8.mid(l.column, l.length)),
		        after = QString::fromUtf8(utf8.mid(l.column + l.length));
		while (!before.isEmpty() && before.front().isSpace())
			before.remove(0, 1);
		before.replace(QLatin1Char('\t'), QLatin1Char(' '));
		if (before.size() > 60)
			before = QChar(0x2026) + before.right(59);
		after = after.replace(QLatin1Char('\t'), QLatin1Char(' ')).left(200);

		QString note;
		if (l.uncertain)
			note = MatchList::tr("may be another name");
		else if (l.declaration)
			note = MatchList::tr("declaration");
		if (!note.isEmpty())
		{
			const double w = QFontMetricsF(small).horizontalAdvance(note);
			p->setFont(small);
			p->setPen(Theme::color(l.uncertain ? ThemeRole::Warning : ThemeRole::Text3));
			p->drawText(QRectF(area.right() - w, area.top(), w + 1, area.height()), Qt::AlignVCenter | Qt::AlignLeft, note);
			area.setRight(area.right() - w - 12);
		}
		write(before, font, ThemeRole::Text2);
		QColor tint = Theme::color(ThemeRole::Warning);
		tint.setAlpha(60);
		p->setPen(Qt::NoPen);
		p->setBrush(tint);
		const double w = std::min(area.width(), QFontMetricsF(font).horizontalAdvance(match));
		if (w > 0)
			p->drawRoundedRect(QRectF(area.left() - 1, area.top() + 2, w + 2, area.height() - 4), 2, 2);
		write(match, font, ThemeRole::Text);
		write(after, font, ThemeRole::Text2);
		p->restore();
	}

private:

	const QVector<ScriptLocation> &m_locations;
	bool m_checkable;
};

} // namespace

MatchList::MatchList(bool checkable, QWidget *parent) :
	QTreeWidget(parent), m_checkable(checkable)
{
	setObjectName(QStringLiteral("matchList"));
	setHeaderHidden(true);
	setUniformRowHeights(true);
	setFrameShape(QFrame::NoFrame);
	setEditTriggers(QAbstractItemView::NoEditTriggers);
	setMouseTracking(true);
	setIndentation(16);
	setItemDelegate(new MatchDelegate(m_locations, checkable, this));

	auto activate = [this](QTreeWidgetItem *item) {
		const int index = item->data(0, LocationRole).toInt();
		if (index >= 0)
			emit locationActivated(ScriptLocation(m_locations[index]));
	};
	if (!checkable)
		connect(this, &QTreeWidget::itemClicked, this, activate);
	connect(this, &QTreeWidget::itemActivated, this, activate);
	connect(&Theme::instance(), &Theme::themeChanged, viewport(), qOverload<>(&QWidget::update));
}

void MatchList::setLocations(const QVector<ScriptLocation> &locations)
{
	clear();
	m_locations = locations;
	QTreeWidgetItem *file = nullptr;
	for (int i = 0; i < m_locations.size(); i++)
	{
		auto &l = m_locations[i];
		if (i == 0 || l.file != m_locations[i - 1].file)
		{
			file = new QTreeWidgetItem(this);
			file->setText(0, ScriptWorkspace::label(l.file));
			file->setData(0, LocationRole, -1);
			file->setToolTip(0, l.file.startsWith(QLatin1String("untitled:")) ? QString() : l.file);
			file->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
			if (m_checkable)
				file->setFlags(file->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
		}
		auto *row = new QTreeWidgetItem(file);
		row->setText(0, l.text.trimmed());
		row->setData(0, LocationRole, i);
		if (m_checkable)
			row->setCheckState(0, l.uncertain ? Qt::Unchecked : Qt::Checked);
	}
	expandAll();
}

QVector<ScriptLocation> MatchList::checkedLocations() const
{
	QVector<ScriptLocation> result;
	for (int i = 0; i < topLevelItemCount(); i++)
		for (int k = 0; k < topLevelItem(i)->childCount(); k++)
			if (auto *row = topLevelItem(i)->child(k); row->checkState(0) == Qt::Checked)
				result << m_locations[row->data(0, LocationRole).toInt()];
	return result;
}

} // namespace phonometrica
