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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of missing values (NaN, empty cells) in the filter and sort model of concordances and datasets        *
 * (DataFilterProxyModel). Runs offscreen.                                                                             *
 *                                                                                                                     *
 * Sorting a column puts its missing values last whichever way it is sorted, numbers in numeric order and text after   *
 * the numbers. The comparison operators of a filter never match a missing value; "is missing" and "is not missing"    *
 * (and "= nan", "≠ nan") select on it. A column is tested both as a concordance gives it (the number in NumberRole,   *
 * NaN if there is none) and as plain text.                                                                            *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_data_filter                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <QApplication>
#include <QStandardItemModel>
#include <QStringList>
#include <phon/gui/data_filter.hpp>
#include <phon/gui/data_table_display.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// The first column (the row's name) in the order of the proxy.
static QString rows(const DataFilterProxyModel &proxy)
{
	QStringList names;
	for (int i = 0; i < proxy.rowCount(); i++)
		names << proxy.data(proxy.index(i, 0), Qt::EditRole).toString();
	return names.join(QLatin1Char(' '));
}

static void expect(const DataFilterProxyModel &proxy, const char *expected, const std::string &what)
{
	auto got = rows(proxy);
	check(got == QLatin1String(expected), what);
	if (got != QLatin1String(expected))
		std::printf("   expected: %s\n   got:      %s\n", expected, got.toUtf8().constData());
}

static FilterRule rule(int column, FilterOp op, const char *value = "")
{
	FilterRule r;
	r.column = column;
	r.op = op;
	r.value = QString::fromUtf8(value);
	return r;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	const double nan = std::numeric_limits<double>::quiet_NaN();

	// Column 0: the row's name. Column 1: a measurement, as a concordance gives it (the text is rounded or blank, the
	// number is in NumberRole). Column 2: numbers as plain text, as a model without NumberRole gives them. Column 3:
	// text, with numbers among it.
	struct Row { const char *name; const char *shown; double number; const char *plain; const char *text; };
	const Row data[] = {
		{"a", "500",   500.2,  "10",   "pear"},
		{"b", "nan",   nan,    "NA",   ""},
		{"c", "300",   300.4,  "9",    "Apple"},
		{"d", "",      nan,    "",     "12"},
		{"e", "1200",  1200.0, "100",  "NA"},
		{"f", "300",   299.6,  "nan",  "7"},
		{"g", "-5",    -5.0,   "-2.5", "fig"},
	};
	QStandardItemModel model(0, 4);
	for (auto &row : data)
	{
		QList<QStandardItem *> items;
		items << new QStandardItem(QString::fromUtf8(row.name));
		auto *measure = new QStandardItem(QString::fromUtf8(row.shown));
		measure->setData(row.number, NumberRole);
		items << measure << new QStandardItem(QString::fromUtf8(row.plain)) << new QStandardItem(QString::fromUtf8(row.text));
		model.appendRow(items);
	}

	DataFilterProxyModel proxy;
	proxy.setSourceModel(&model);

	// ── Sorting ──────────────────────────────────────────────────────────────────────────────────────────────────────

	// Rows that compare equal keep the order they had: sort by name first, so that each expectation stands alone.
	auto sort = [&](int column, Qt::SortOrder order) {
		proxy.sort(0, Qt::AscendingOrder);
		proxy.sort(column, order);
	};

	sort(1, Qt::AscendingOrder);
	expect(proxy, "g f c a e b d", "ascending: numbers as stored (not as shown), then the missing values");
	sort(1, Qt::DescendingOrder);
	expect(proxy, "e a c f g b d", "descending: the missing values are still last");

	sort(2, Qt::AscendingOrder);
	expect(proxy, "g c a e b d f", "numbers as plain text, ascending: numeric order, missing values (NA, empty, nan) last");
	sort(2, Qt::DescendingOrder);
	expect(proxy, "e a c g b d f", "numbers as plain text, descending: missing values last");

	sort(3, Qt::AscendingOrder);
	expect(proxy, "f d c g a b e", "a column that mixes numbers and text: numbers, then text ignoring case, then missing values");
	sort(3, Qt::DescendingOrder);
	expect(proxy, "a g c d f b e", "the same, descending");

	proxy.sort(0, Qt::AscendingOrder);

	// ── Filtering ────────────────────────────────────────────────────────────────────────────────────────────────────

	proxy.addRule(rule(1, FilterOp::Missing));
	expect(proxy, "b d", "\"is missing\" keeps the rows without a value, and needs no value itself");
	proxy.setRule(0, rule(1, FilterOp::NotMissing));
	expect(proxy, "a c e f g", "\"is not missing\" keeps the others");

	proxy.setRule(0, rule(1, FilterOp::Eq, "nan"));
	expect(proxy, "b d", "\"= nan\" finds the missing values, also where the cell is blank");
	proxy.setRule(0, rule(1, FilterOp::Ne, "NA"));
	expect(proxy, "a c e f g", "\"≠ NA\" keeps the rows that have a value");

	proxy.setRule(0, rule(1, FilterOp::Gt, "300"));
	expect(proxy, "a c e", "\">\" compares the numbers as stored and never matches a missing value");
	proxy.setRule(0, rule(1, FilterOp::Le, "300"));
	expect(proxy, "f g", "nor does \"<=\"");
	proxy.setRule(0, rule(1, FilterOp::Eq, "1200"));
	expect(proxy, "e", "nor \"=\"");
	proxy.setRule(0, rule(1, FilterOp::Gt, "nan"));
	expect(proxy, "", "nothing is greater than a missing value");

	// A column of plain text: "nan" in a cell is a missing value, not a number that compares false with everything.
	proxy.setRule(0, rule(2, FilterOp::Missing));
	expect(proxy, "b d f", "plain text: NA, an empty cell and nan are missing");
	proxy.setRule(0, rule(2, FilterOp::Eq, "nan"));
	expect(proxy, "b d f", "plain text: \"= nan\" finds them all");
	proxy.setRule(0, rule(2, FilterOp::Ne, "nan"));
	expect(proxy, "a c e g", "plain text: \"≠ nan\" keeps the rows that have a value");
	proxy.setRule(0, rule(2, FilterOp::Lt, "10"));
	expect(proxy, "c g", "plain text: \"<\" is numeric and skips the missing values");

	// An empty value is still no filter for the operators that take one.
	proxy.setRule(0, rule(1, FilterOp::Gt, ""));
	expect(proxy, "a b c d e f g", "an operator that takes a value filters nothing until one is typed");

	check(string_to_filter_op(filter_op_to_string(FilterOp::Missing)) == FilterOp::Missing
	      && string_to_filter_op(filter_op_to_string(FilterOp::NotMissing)) == FilterOp::NotMissing,
	      "the new operators are saved and read back");

	std::printf("%s\n", g_failures ? "FAILURES" : "all ok");
	return g_failures != 0;
}
