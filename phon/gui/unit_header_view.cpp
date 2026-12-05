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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <QInputDialog>
#include <QPainter>
#include <QStyleOptionHeader>
#include <phon/gui/unit_header_view.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/data_table_display.hpp>

namespace phonometrica {

namespace {
constexpr int UNIT_GAP = 6;  // between the name and the unit
}

UnitHeaderView::UnitHeaderView(QWidget *parent) :
		QHeaderView(Qt::Horizontal, parent)
{

}

bool UnitHeaderView::nameShowsUnit(const QString &name, const QString &unit)
{
	return name.endsWith(QLatin1Char('(') + unit + QLatin1Char(')')) || name.endsWith(QLatin1Char('[') + unit + QLatin1Char(']'));
}

void UnitHeaderView::paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const
{
	QString unit = model() ? model()->headerData(logicalIndex, orientation(), UnitRole).toString() : QString();
	int kind = model() ? model()->headerData(logicalIndex, orientation(), KindRole).toInt() : 0;
	const bool badge = kind == int(ColumnKind::Numeric) || kind == int(ColumnKind::Text);
	QStyleOptionHeader opt;
	initStyleOptionForIndex(&opt, logicalIndex);
	const QString name = opt.text;
	const bool with_unit = !unit.isEmpty() && !nameShowsUnit(name, unit);
	if (!badge && !with_unit)
	{
		QHeaderView::paintSection(painter, rect, logicalIndex);
		return;
	}

	// The section without its label (background, borders, sort arrow), then the badge, the name and the unit as one
	// group.
	opt.rect = rect;
	opt.text.clear();
	painter->save();
	style()->drawControl(QStyle::CE_Header, &opt, painter, this);
	painter->restore();

	QRect label = style()->subElementRect(QStyle::SE_HeaderLabel, &opt, this);
	if (!label.isValid()) label = rect.adjusted(8, 0, -8, 0);
	QFont name_font = font();
	name_font.setWeight(QFont::DemiBold);
	QFont unit_font = font();
	QFontMetrics nfm(name_font), ufm(unit_font);
	const int badge_w = badge ? TYPE_BADGE_WIDTH + TYPE_BADGE_GAP : 0;
	int unit_w = with_unit ? ufm.horizontalAdvance(unit) : 0;
	int name_w = nfm.horizontalAdvance(name);
	QString shown_name = name;
	bool show_unit = with_unit;
	bool show_badge = badge;
	auto groupWidth = [&]() { return (show_badge ? badge_w : 0) + name_w + (show_unit ? UNIT_GAP + unit_w : 0); };
	if (groupWidth() > label.width())
	{
		// Drop the unit, then the badge, before eliding the name down to a few characters.
		int room = label.width() - (show_badge ? badge_w : 0) - (show_unit ? UNIT_GAP + unit_w : 0);
		if (room < nfm.horizontalAdvance(QStringLiteral("Mm…")) && show_unit)
		{
			show_unit = false;
			room = label.width() - (show_badge ? badge_w : 0);
		}
		if (room < nfm.horizontalAdvance(QStringLiteral("Mm…")) && show_badge)
		{
			show_badge = false;
			room = label.width();
		}
		shown_name = nfm.elidedText(name, Qt::ElideRight, room);
		name_w = nfm.horizontalAdvance(shown_name);
	}
	int x = label.left() + std::max(0, (label.width() - groupWidth()) / 2);

	if (show_badge)
	{
		QRectF tile(x, label.center().y() - 8, TYPE_BADGE_WIDTH, 16);
		paintTypeBadge(painter, tile, kind == int(ColumnKind::Numeric));
		x += badge_w;
	}

	painter->save();
	const bool selected = opt.state & QStyle::State_On;
	painter->setFont(name_font);
	painter->setPen(Theme::color(selected ? ThemeRole::Text : ThemeRole::Text2));
	painter->drawText(QRect(x, label.top(), name_w + 1, label.height()), Qt::AlignLeft | Qt::AlignVCenter, shown_name);
	if (show_unit)
	{
		painter->setFont(unit_font);
		painter->setPen(Theme::color(ThemeRole::Text3));
		painter->drawText(QRect(x + name_w + UNIT_GAP, label.top(), unit_w + 1, label.height()), Qt::AlignLeft | Qt::AlignVCenter, unit);
	}
	painter->restore();
}

QSize UnitHeaderView::sectionSizeFromContents(int logicalIndex) const
{
	QSize size = QHeaderView::sectionSizeFromContents(logicalIndex);
	QString unit = model() ? model()->headerData(logicalIndex, orientation(), UnitRole).toString() : QString();
	QString name = model() ? model()->headerData(logicalIndex, orientation(), Qt::DisplayRole).toString() : QString();
	int kind = model() ? model()->headerData(logicalIndex, orientation(), KindRole).toInt() : 0;
	if (!unit.isEmpty() && !nameShowsUnit(name, unit))
		size.rwidth() += UNIT_GAP + QFontMetrics(font()).horizontalAdvance(unit);
	if (kind == int(ColumnKind::Numeric) || kind == int(ColumnKind::Text))
		size.rwidth() += TYPE_BADGE_WIDTH + TYPE_BADGE_GAP;
	return size;
}

bool askUnit(QWidget *parent, const QString &column, const QString &current, QString &unit)
{
	static const QStringList common = {
		QStringLiteral("Hz"), QStringLiteral("kHz"), QStringLiteral("s"), QStringLiteral("ms"), QStringLiteral("dB"),
		QStringLiteral("st"), QStringLiteral("ERB"), QStringLiteral("Bark"), QStringLiteral("mel"), QStringLiteral("%"),
		QStringLiteral("syll/s")
	};
	QStringList items = common;
	if (!current.isEmpty() && !items.contains(current))
		items.prepend(current);
	int index = current.isEmpty() ? -1 : int(items.indexOf(current));

	QInputDialog dialog(parent);
	dialog.setWindowTitle(QObject::tr("Set unit"));
	dialog.setLabelText(QObject::tr("Unit of \"%1\" (leave empty for none).\nIt is only a label: the values are not converted.")
	                            .arg(column));
	dialog.setComboBoxItems(items);
	dialog.setComboBoxEditable(true);
	dialog.setTextValue(index >= 0 ? items[index] : QString());
	if (dialog.exec() != QDialog::Accepted)
		return false;
	unit = dialog.textValue().trimmed();
	return true;
}

} // namespace phonometrica
