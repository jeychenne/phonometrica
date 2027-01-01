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

#include <cmath>
#include <QAction>
#include <QApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QTableView>
#include <QToolBar>
#include <QToolButton>
#include <phon/statistics/formula_engine.hpp>
#include <phon/application/data_table.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/view.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>

namespace phonometrica {

namespace {

// Number of decimals written in `text` ("38.1150677889" → 10), or -1 if it is not a plain decimal number (e.g.
// "1e-05", "NA", "abc").
int writtenDecimals(const QString &text)
{
	int n = text.size();
	int i = 0;
	if (i < n && (text[i] == QLatin1Char('-') || text[i] == QLatin1Char('+'))) i++;
	int digits = 0;
	while (i < n && text[i].isDigit()) { i++; digits++; }
	int decimals = 0;
	if (i < n && text[i] == QLatin1Char('.'))
	{
		i++;
		while (i < n && text[i].isDigit()) { i++; decimals++; }
	}
	if (i != n || digits + decimals == 0) return -1;
	return decimals;
}

} // namespace

ColumnDisplay::ColumnDisplay(HintFunction hint) :
		m_hint(std::move(hint))
{

}

void ColumnDisplay::reset()
{
	m_columns.clear();
}

const ColumnDisplay::Column &ColumnDisplay::column(const DataTable &table, intptr_t j)
{
	if (j >= intptr_t(m_columns.size()))
		m_columns.resize(size_t(table.column_count()));
	Column &c = m_columns[size_t(j)];
	if (c.known) return c;
	c.known = true;

	Hint hint = m_hint ? m_hint(j) : Hint();
	c.kind = hint.kind;
	if (c.kind == ColumnKind::Text || (c.kind != ColumnKind::Unknown && !hint.shorten))
		return c;

	// One pass over the column: is it numeric, how large are its values, and are some written with long decimals?
	const intptr_t nrow = table.row_count();
	bool numeric = true, any = false, long_decimals = false;
	double maxabs = 0;
	for (intptr_t i = 0; i < nrow; i++)
	{
		auto cell = table.get_cell(i, j);
		std::string_view view(cell.data(), cell.size());
		if (view.empty() || DataTable::is_missing_value_token(view)) continue;
		double v = DataTable::parse_numeric_cell(view);
		if (!std::isfinite(v))
		{
			numeric = false;
			break;
		}
		any = true;
		maxabs = std::max(maxabs, std::abs(v));
		if (!long_decimals)
		{
			int d = writtenDecimals(QString::fromUtf8(cell.data(), int(cell.size())));
			if (d > 4) long_decimals = true;
		}
	}
	if (c.kind == ColumnKind::Unknown)
		c.kind = (numeric && any) ? ColumnKind::Numeric : ColumnKind::Text;
	if (c.kind != ColumnKind::Numeric || !hint.shorten || !numeric || !long_decimals)
		return c;

	// Two to four decimals depending on the magnitude: 1234.57, 38.12, 6.596, 0.6596.
	int magnitude = maxabs > 0 ? int(std::floor(std::log10(maxabs))) : 0;
	c.decimals = std::clamp(3 - magnitude, 2, 4);
	return c;
}

ColumnKind ColumnDisplay::kind(const DataTable &table, intptr_t j)
{
	if (j < 0 || j >= table.column_count()) return ColumnKind::Unknown;
	return column(table, j).kind;
}

QString ColumnDisplay::display(const DataTable &table, intptr_t j, const QString &raw)
{
	if (j < 0 || j >= table.column_count()) return raw;
	const Column &c = column(table, j);
	if (c.decimals < 0) return raw;
	int written = writtenDecimals(raw);
	if (written <= c.decimals) return raw;   // not a plain number, or already short enough
	bool ok = false;
	double v = raw.toDouble(&ok);
	if (!ok) return raw;
	return QString::number(v, 'f', c.decimals);
}

QFont ColumnDisplay::cellFont()
{
	static const QFont font = [] {
		QFont f = ipaFont();
		QStringList families;
		if (QFontDatabase::hasFamily(QStringLiteral("Noto Sans"))) families << QStringLiteral("Noto Sans");
		for (const auto &family : f.families())
		{
			if (!families.contains(family)) families << family;
		}
		if (!families.isEmpty()) f.setFamilies(families);
		QFont ui = QApplication::font();
		if (ui.pointSizeF() > 0) f.setPointSizeF(ui.pointSizeF());
		else f.setPixelSize(ui.pixelSize());
		// Tabular figures: every digit has the same width.
		f.setFeature(QFont::Tag("tnum"), 1);
		return f;
	}();
	return font;
}

QString originText(const ColumnOrigin &origin)
{
	if (origin.empty()) return {};
	auto qs = [](const String &s) { return QString::fromUtf8(s.data(), int(s.size())); };
	if (origin.source.empty()) return qs(origin.expression);
	std::vector<std::string> names { std::string(origin.source.data(), size_t(origin.source.size())) };
	for (auto &name : origin.more_sources)
		names.emplace_back(name.data(), size_t(name.size()));
	return QString::fromStdString(FormulaEngine::substitute_columns(
		std::string(origin.expression.data(), size_t(origin.expression.size())), names, true));
}

void paintTypeBadge(QPainter *painter, const QRectF &rect, bool numeric)
{
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing);
	painter->setPen(Qt::NoPen);
	painter->setBrush(Theme::color(ThemeRole::Raised2));
	painter->drawRoundedRect(rect, 4, 4);
	painter->setFont(SignalPainter::monoFont(10));
	painter->setPen(Theme::color(numeric ? ThemeRole::Pitch : ThemeRole::AccentInk));
	painter->drawText(rect, Qt::AlignCenter, numeric ? QStringLiteral("#") : QStringLiteral("Aa"));
	painter->restore();
}

void setupDataTableView(QTableView *table)
{
	table->setObjectName(QStringLiteral("dataTable"));
	table->setShowGrid(false);
	table->setAlternatingRowColors(false);
	table->setWordWrap(false);
	table->verticalHeader()->setDefaultSectionSize(28);
	table->verticalHeader()->setDefaultAlignment(Qt::AlignRight | Qt::AlignVCenter);
}

QHBoxLayout *makeCountStrip(QLabel *&count)
{
	auto *strip = new QHBoxLayout;
	strip->setContentsMargins(2, 2, 2, 8);
	strip->setSpacing(6);
	count = new QLabel;
	ToolbarKit::styleChip(count);
	// The height of the controls beside it (as in the toolbar): shorter, the chip would lose its rounded ends.
	count->setFixedHeight(28);
	strip->addWidget(count);
	strip->addStretch();
	return strip;
}

QString countText(qint64 n, const QString &one, const QString &many)
{
	return QStringLiteral("%1 %2").arg(QLocale().toString(n), n == 1 ? one : many);
}

void FilterActions::add(QToolBar *toolbar, View *view, const QString &subset_tooltip)
{
	toggle = new QAction(Theme::icon(QStringLiteral(":/icons/filter.svg")), QObject::tr("Filter"), view);
	view->bindCommand(toggle, "data_table.filter");
	toggle->setToolTip(QObject::tr("Show/hide the filter bar"));
	toggle->setCheckable(true);
	ToolbarKit::addTextToggle(toolbar, toggle);

	clear = new QAction(Theme::icon(QStringLiteral(":/icons/filter-x.svg")), QObject::tr("Clear"), view);
	view->bindCommand(clear, "data_table.clear_filter");
	clear->setToolTip(QObject::tr("Remove all filter rules"));
	ToolbarKit::addTextToggle(toolbar, clear);

	subset = new QAction(Theme::icon(QStringLiteral(":/icons/scissors.svg")), QObject::tr("Subset"), view);
	view->bindCommand(subset, "data_table.subset");
	subset->setToolTip(subset_tooltip);
	ToolbarKit::addTextToggle(toolbar, subset);

	update(false, false);
}

void FilterActions::update(bool has_rules, bool filtered)
{
	// Hidden rather than disabled: they only make sense once a filter is set.
	clear->setVisible(has_rules);
	clear->setEnabled(has_rules);
	subset->setVisible(has_rules);
	subset->setEnabled(filtered);
}

void showDefaultFormatFirst(QMenu *menu, QAction *xlsx, QAction *csv)
{
	QObject::connect(menu, &QMenu::aboutToShow, menu, [menu, xlsx, csv]() {
		auto *first = prefersCsvTables() ? csv : xlsx;
		if (menu->actions().value(0) != first)
			menu->insertAction(menu->actions().value(0), first);
	});
}

void addExportButton(QToolBar *toolbar, View *view, const QString &tooltip, std::function<void(TableFormat)> export_table)
{
	auto *action = view->addCommand(toolbar, "data_table.export_csv", Theme::icon(QStringLiteral(":/icons/file-spreadsheet.svg")));
	action->setToolTip(tooltip);
	QObject::connect(action, &QAction::triggered, view, [export_table]() { export_table(TableFormat::Default); });

	auto *menu = new QMenu(view);
	auto *xlsx = view->addCommand(menu, "data_table.export_as_xlsx");
	QObject::connect(xlsx, &QAction::triggered, view, [export_table]() { export_table(TableFormat::Xlsx); });
	auto *csv = view->addCommand(menu, "data_table.export_as_csv");
	QObject::connect(csv, &QAction::triggered, view, [export_table]() { export_table(TableFormat::Csv); });

	showDefaultFormatFirst(menu, xlsx, csv);

	if (auto *button = qobject_cast<QToolButton *>(toolbar->widgetForAction(action)))
	{
		button->setMenu(menu);
		button->setPopupMode(QToolButton::MenuButtonPopup);
	}
}

} // namespace phonometrica
