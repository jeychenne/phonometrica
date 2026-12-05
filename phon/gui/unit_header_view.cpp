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
	QStyleOptionHeader opt;
	initStyleOptionForIndex(&opt, logicalIndex);
	const QString name = opt.text;
	if (unit.isEmpty() || nameShowsUnit(name, unit))
	{
		QHeaderView::paintSection(painter, rect, logicalIndex);
		return;
	}

	// The section without its label (background, borders, sort arrow), then the name and the unit as one group.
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
	int unit_w = ufm.horizontalAdvance(unit);
	int name_w = nfm.horizontalAdvance(name);
	QString shown_name = name;
	bool show_unit = true;
	if (name_w + UNIT_GAP + unit_w > label.width())
	{
		// Elide the name first, down to a few characters; then drop the unit.
		int room = label.width() - UNIT_GAP - unit_w;
		if (room >= nfm.horizontalAdvance(QStringLiteral("Mm…")))
			shown_name = nfm.elidedText(name, Qt::ElideRight, room);
		else
		{
			show_unit = false;
			shown_name = nfm.elidedText(name, Qt::ElideRight, label.width());
		}
		name_w = nfm.horizontalAdvance(shown_name);
	}
	int total = name_w + (show_unit ? UNIT_GAP + unit_w : 0);
	int x = label.left() + std::max(0, (label.width() - total) / 2);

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
	if (!unit.isEmpty() && !nameShowsUnit(name, unit))
		size.rwidth() += UNIT_GAP + QFontMetrics(font()).horizontalAdvance(unit);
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
