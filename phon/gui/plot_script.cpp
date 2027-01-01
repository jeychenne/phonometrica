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
 * Created: 10/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see plot_script.hpp.                                                                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <memory>
#include <QFontDatabase>
#include <QSet>
#include <phon/application/analysis.hpp>
#include <phon/application/bindings.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/plot_script.hpp>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/signal_figure.hpp>
#include <phon/gui/theme/plot_palette.hpp>

namespace phonometrica {

namespace {

QString qstr(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

String pstr(const QString &s)
{
	return String(s.toUtf8().constData());
}

[[noreturn]] void fail(Isolate &iso, const QString &message, const char *function = "plot()")
{
	iso.raise(pstr(QStringLiteral("[Value error] %1: ").arg(QLatin1String(function)) + message), 0);
	std::abort();   // not reached: raise() throws
}


// ── Kinds ────────────────────────────────────────────────────────────

struct DataKind
{
	const char *name;
	ExplorePlotType type;
	const char *article;   // for messages: "a histogram"
};

const DataKind data_kinds[] = {
	{ "auto",       ExplorePlotType::Auto,         "an automatic plot" },
	{ "histogram",  ExplorePlotType::Histogram,    "a histogram" },
	{ "bar",        ExplorePlotType::BarChart,     "a bar chart" },
	{ "means",      ExplorePlotType::Means,        "a means plot" },
	{ "proportion", ExplorePlotType::Proportion,   "a proportion plot" },
	{ "boxplot",    ExplorePlotType::BoxPlot,      "a boxplot" },
	{ "scatter",    ExplorePlotType::Scatter,      "a scatter plot" },
	{ "heatmap",    ExplorePlotType::Heatmap,      "a heatmap" },
	{ "formant",    ExplorePlotType::FormantChart, "a formant chart" },
	{ "trajectory", ExplorePlotType::Trajectory,   "a trajectory plot" },
};

const DataKind &dataKind(ExplorePlotType type)
{
	for (auto &k : data_kinds)
		if (k.type == type) return k;
	return data_kinds[0];
}

struct ModelKind
{
	const char *name;
	ModelPlotSpec::Kind kind;
};

const ModelKind model_kinds[] = {
	{ "effects",          ModelPlotSpec::Kind::Effects },
	{ "residuals",        ModelPlotSpec::Kind::Residuals },
	{ "qq",               ModelPlotSpec::Kind::QQ },
	{ "scaled_residuals", ModelPlotSpec::Kind::ScaledResiduals },
	{ "scaled_qq",        ModelPlotSpec::Kind::ScaledQQ },
	{ "acf",              ModelPlotSpec::Kind::ACF },
	{ "collinearity",     ModelPlotSpec::Kind::Collinearity },
	{ "ppc",              ModelPlotSpec::Kind::PPC },
	{ "posterior",        ModelPlotSpec::Kind::Posterior },
};

const char *modelKindName(ModelPlotSpec::Kind kind)
{
	for (auto &k : model_kinds)
		if (k.kind == kind) return k.name;
	return "effects";
}

template<class T, size_t N>
QString kindList(const T (&kinds)[N])
{
	QStringList names;
	for (auto &k : kinds) names << QStringLiteral("\"%1\"").arg(QLatin1String(k.name));
	return names.join(QStringLiteral(", "));
}


QString number(double v)
{
	return QString::number(v, 'g', 10);
}

// ── Options of data plots ────────────────────────────────────────────
//
// Which options apply to which kind of plot. An option given for a kind to which it does not apply is an error, as
// an unknown option is: it would otherwise be silently ignored.

using T = ExplorePlotType;

struct DataOption
{
	const char *name;
	std::vector<ExplorePlotType> kinds;   // empty: every kind
};

const std::vector<DataOption> &dataOptions()
{
	static const std::vector<DataOption> options = {
		{ "group",      { T::Histogram, T::BarChart, T::Means, T::Proportion, T::BoxPlot, T::Scatter, T::FormantChart,
		                  T::Trajectory } },
		{ "facet",      {} },
		{ "free_axes",  { T::Histogram, T::BarChart, T::Means, T::Proportion, T::BoxPlot, T::Scatter, T::FormantChart,
		                  T::Trajectory } },
		{ "same_panel", { T::Trajectory } },
		{ "pool",       { T::BarChart, T::Means, T::Proportion, T::BoxPlot, T::Scatter, T::FormantChart, T::Trajectory,
		                  T::Heatmap } },
		{ "style",      { T::Means, T::Proportion, T::Scatter, T::FormantChart, T::Trajectory } },
		{ "label",      { T::Scatter, T::FormantChart } },
		{ "color",      { T::Scatter, T::FormantChart, T::Trajectory } },
		{ "cells",      { T::Heatmap } },
		{ "value",      { T::Heatmap } },
		{ "path",       { T::FormantChart } },
		{ "series",     { T::Trajectory, T::FormantChart } },
		{ "bins",       { T::Histogram, T::Proportion, T::Trajectory, T::FormantChart } },
		{ "show",       { T::Histogram } },
		{ "smoothing",  { T::Histogram, T::Scatter, T::FormantChart } },
		{ "bars",       { T::BarChart } },
		{ "error_bars", { T::BarChart, T::Means } },
		{ "means",      { T::BoxPlot, T::Scatter, T::FormantChart } },
		{ "points",     { T::BoxPlot, T::Scatter, T::FormantChart } },
		{ "violins",    { T::BoxPlot } },
		{ "regression", { T::Scatter } },
		{ "loess",      { T::Scatter } },
		{ "logistic",   { T::Proportion } },
		{ "span",       { T::Scatter } },
		{ "ellipses",   { T::Scatter, T::FormantChart } },
		{ "level",      { T::Scatter, T::FormantChart } },
		{ "contours",   { T::Scatter, T::FormantChart } },
		{ "contour_levels", { T::Scatter, T::FormantChart } },
		{ "reverse",    { T::Scatter } },
		{ "scale",      { T::FormantChart } },
		{ "rotation",   { T::FormantChart } },
		{ "align",      { T::Trajectory, T::FormantChart } },
		{ "tracks",     { T::Trajectory, T::Means, T::Proportion, T::FormantChart } },
		{ "smooth",     { T::Trajectory } },
		{ "line",       { T::Trajectory, T::FormantChart } },
		{ "order",      {} },
		{ "title",      {} },
		{ "xlab",       {} },
		{ "ylab",       {} },
		{ "xlim",       {} },
		{ "ylim",       {} },
		{ "xscale",     { T::Histogram, T::Proportion, T::Scatter } },
		{ "yscale",     { T::Means, T::BoxPlot, T::Scatter, T::Trajectory } },
		{ "colorlim",   { T::Scatter, T::FormantChart, T::Trajectory, T::Heatmap } },
		{ "columns",    {} },
		{ "font",       {} },
		{ "font_size",  {} },
		{ "hline",      { T::Histogram, T::BarChart, T::Means, T::Proportion, T::BoxPlot, T::Scatter, T::FormantChart,
		                  T::Trajectory } },
		{ "vline",      { T::Histogram, T::Proportion, T::Scatter, T::FormantChart, T::Trajectory } },
		{ "notes",      { T::Histogram, T::Proportion, T::Scatter, T::FormantChart, T::Trajectory } },
		{ "palette",    {} },
		{ "colors",     {} },
	};
	return options;
}

const DataOption *findDataOption(const String &name)
{
	for (auto &opt : dataOptions())
		if (name == opt.name) return &opt;
	return nullptr;
}

bool appliesTo(const DataOption &opt, ExplorePlotType type)
{
	if (opt.kinds.empty() || type == ExplorePlotType::Auto) return true;
	return std::find(opt.kinds.begin(), opt.kinds.end(), type) != opt.kinds.end();
}

QStringList optionsOf(ExplorePlotType type)
{
	QStringList names;
	for (auto &opt : dataOptions())
		if (appliesTo(opt, type)) names << QStringLiteral("\"%1\"").arg(QLatin1String(opt.name));
	return names;
}


// ── Converting option values ─────────────────────────────────────────

struct OptionReader
{
	Isolate &iso;
	String key;
	const char *function = "plot()";

	[[noreturn]] void bad(const QString &expected) const
	{
		fail(iso, QStringLiteral("option \"%1\": expected %2").arg(qstr(key), expected), function);
	}

	double number(const Variant &v) const
	{
		try { return v.to<double>(); } catch (std::exception &) { bad(QStringLiteral("a number")); }
	}

	bool boolean(const Variant &v) const
	{
		try { return v.to<bool>(); } catch (std::exception &) { bad(QStringLiteral("true or false")); }
	}

	// The shares of the distribution inside density contours.
	std::vector<double> shares(const Variant &v) const
	{
		const QString expected = QStringLiteral("a list of one to five different numbers between 0.05 and 0.99, e.g. [0.5, 0.95]");
		std::vector<double> values = numbers(v);
		std::sort(values.begin(), values.end());
		const bool valid = !values.empty() && values.size() <= 5 && values.front() >= 0.05 && values.back() <= 0.99
		                   && std::adjacent_find(values.begin(), values.end()) == values.end();
		if (!valid) bad(expected);
		return values;
	}

	QString string(const Variant &v) const
	{
		try { return qstr(v.to<String>()); } catch (std::exception &) { bad(QStringLiteral("a string")); }
	}

	QString choice(const Variant &v, std::initializer_list<const char *> choices) const
	{
		QString s = string(v);
		QStringList names;
		for (auto *c : choices)
		{
			if (s == QLatin1String(c)) return s;
			names << QStringLiteral("\"%1\"").arg(QLatin1String(c));
		}
		bad(names.join(QStringLiteral(", ")));
	}

	// A List of strings (a single string is a list of one).
	QStringList strings(const Variant &v) const
	{
		if (v.is<String>()) return { string(v) };
		List list;
		try { list = v.to<List>(); } catch (std::exception &) { bad(QStringLiteral("a List of strings")); }
		QStringList out;
		for (intptr_t i = 1; i <= list.size(); i++)
		{
			try { out << qstr(list.get(i).to<String>()); }
			catch (std::exception &) { bad(QStringLiteral("a List of strings")); }
		}
		return out;
	}

	// The order of the levels of variables: a Table of Lists of strings, by column of the data.
	LevelOrders levelOrders(const Variant &v, const DataTable &data) const
	{
		const QString expected = QStringLiteral("a Table with a List of levels for each variable, e.g. {\"Vowel\": [\"i\", \"a\", \"u\"]}");
		if (!v.is<Table>()) bad(expected);
		LevelOrders orders;
		Table table = v.to<Table>();
		List names = table.keys();
		for (intptr_t i = 1; i <= names.size(); i++)
		{
			const Variant name = names.get(i);
			if (!name.is<String>()) bad(expected);
			const QString variable = qstr(name.to<String>());
			const intptr_t col = data.find_column(name.to<String>());
			if (col < 0)
				fail(iso, QStringLiteral("option \"%1\": no column \"%2\" in the data").arg(qstr(key), variable));
			const QStringList levels = strings(table.get(name));
			if (levels.isEmpty()) bad(expected);
			// Levels that the data does not have are ignored, since a script may draw a part of the data at a time, unless
			// it has none of them.
			bool found = false;
			for (intptr_t r = 0; r < data.row_count() && !found; r++)
				found = levels.contains(qstr(data.get_cell(r, col)));
			if (!found && data.row_count() > 0)
				fail(iso, QStringLiteral("option \"%1\": the data has none of the levels given for \"%2\"").arg(qstr(key), variable));
			for (auto &level : levels)
				if (levels.count(level) > 1)
					fail(iso, QStringLiteral("option \"%1\": the level \"%2\" of \"%3\" is given several times")
					              .arg(qstr(key), level, variable));
			orders[variable] = levels;
		}
		return orders;
	}

	QColor color(const Variant &v) const
	{
		QString name;
		try { name = qstr(v.to<String>()); } catch (std::exception &) { }
		const QColor c = QColor::fromString(name);
		if (!c.isValid()) bad(QStringLiteral("colors, e.g. \"#1f77b4\" or \"darkred\" (the option \"color\" "
		                                    "is the numeric variable shown by the color)"));
		return c;
	}

	// The colours of the groups: in order (a List), by name (a Table), or a single colour for a plot without groups.
	void colors(const Variant &v, PlotColors &out) const
	{
		if (v.is<String>())
		{
			out.custom[QString()] = color(v);
		}
		else if (v.is<Table>())
		{
			Table table = v.to<Table>();
			List names = table.keys();
			for (intptr_t i = 1; i <= names.size(); i++)
			{
				const Variant name = names.get(i);
				if (!name.is<String>()) bad(QStringLiteral("the names of the groups as strings"));
				out.custom[qstr(name.to<String>())] = color(table.get(name));
			}
		}
		else
		{
			List list;
			try { list = v.to<List>(); } catch (std::exception &) { bad(QStringLiteral("a color, or a List or a Table of colors")); }
			if (list.size() == 0) bad(QStringLiteral("at least one color"));
			for (intptr_t i = 1; i <= list.size(); i++) out.sequence << color(list.get(i));
		}
	}

	QString font(const Variant &v) const
	{
		const QString family = string(v);
		if (!QFontDatabase::hasFamily(family)) bad(QStringLiteral("the name of a font installed on this computer"));
		return family;
	}

	double fontSize(const Variant &v) const
	{
		const double size = number(v);
		if (!(size >= 4 && size <= 36)) bad(QStringLiteral("a size between 4 and 36 points"));
		return size;
	}

	// Lines: a number, a list of numbers, or a Table with the number or numbers of each label.
	std::vector<ReferenceLine> lines(const Variant &v) const
	{
		const QString expected = QStringLiteral("a number, a list of numbers, or a Table with the position of each label, e.g. "
		                                        "{\"chance level\": 0.5}");
		std::vector<ReferenceLine> out;
		auto add = [&](const Variant &item, const QString &label) {
			std::vector<double> values;
			try { values.push_back(item.to<double>()); } catch (std::exception &) { values = numbers(item); }
			if (values.empty()) bad(expected);
			for (double value : values)
			{
				if (!std::isfinite(value)) bad(expected);
				out.push_back({ value, label });
			}
		};
		if (!v.is<Table>())
		{
			add(v, QString());
			return out;
		}
		Table table = v.to<Table>();
		List labels = table.keys();
		if (labels.size() == 0) bad(expected);
		for (intptr_t i = 1; i <= labels.size(); i++)
		{
			const Variant label = labels.get(i);
			if (!label.is<String>()) bad(expected);
			add(table.get(label), qstr(label.to<String>()));
		}
		return out;
	}

	// Notes: a List of lists of two numbers and a text. A single note need not be in a list of its own.
	std::vector<PlotNote> notes(const Variant &v) const
	{
		const QString expected = QStringLiteral("a list of notes, each with its position on both axes and its text, e.g. "
		                                        "[[1500, 300, \"merger\"]]");
		std::vector<PlotNote> out;
		auto add = [&](const Variant &item) {
			PlotNote note;
			try
			{
				List list = item.to<List>();
				if (list.size() != 3 || !list.get(3).is<String>()) bad(expected);
				note = { list.get(1).to<double>(), list.get(2).to<double>(), qstr(list.get(3).to<String>()) };
			}
			catch (std::exception &) { bad(expected); }
			if (!std::isfinite(note.x) || !std::isfinite(note.y) || note.text.trimmed().isEmpty()) bad(expected);
			out.push_back(note);
		};
		List list;
		try { list = v.to<List>(); } catch (std::exception &) { bad(expected); }
		if (list.size() == 0) bad(expected);
		if (!list.get(1).is<List>())
		{
			add(v);
			return out;
		}
		for (intptr_t i = 1; i <= list.size(); i++) add(list.get(i));
		return out;
	}

	// The limits of an axis, in order.
	std::pair<double, double> limits(const Variant &v) const
	{
		auto [lo, hi] = pair(v);
		if (lo > hi) std::swap(lo, hi);
		if (lo == hi) bad(QStringLiteral("two different numbers"));
		return { lo, hi };
	}

	// Two numbers, as a List or an Array.
	// A list or an array of numbers; empty if it is something else.
	static std::vector<double> numbers(const Variant &v)
	{
		std::vector<double> values;
		try
		{
			List list = v.to<List>();
			for (intptr_t i = 1; i <= list.size(); i++) values.push_back(list.get(i).to<double>());
		}
		catch (std::exception &)
		{
			try
			{
				NumArray arr = v.to<NumArray>().contiguous();
				const double *d = arr.data() + arr.offset();
				values.assign(d, d + arr.size());
			}
			catch (std::exception &) { values.clear(); }
		}
		return values;
	}

	std::pair<double, double> pair(const Variant &v) const
	{
		const std::vector<double> values = numbers(v);
		if (values.size() != 2 || !std::isfinite(values[0]) || !std::isfinite(values[1]))
			bad(QStringLiteral("two numbers, e.g. [200, 1000]"));
		return { values[0], values[1] };
	}
};

// Columns named in a plot must exist in the data.
void checkColumn(Isolate &iso, const DataTable &data, const QString &name, const char *what)
{
	if (data.find_column(pstr(name)) < 0)
		fail(iso, QStringLiteral("%1: no column \"%2\" in the data").arg(QLatin1String(what), name));
}

// Title, axis labels and ranges (the Customize dialog of the Explore tab), and colours. Returns false if `key` is not one of them.
bool readCustomization(const OptionReader &r, const Variant &v, ExploreCustomization &custom)
{
	const String &key = r.key;
	if (key == "title") custom.title = r.string(v);
	else if (key == "xlab") custom.x_label = r.string(v);
	else if (key == "ylab") custom.y_label = r.string(v);
	else if (key == "xlim" || key == "ylim")
	{
		auto [lo, hi] = r.limits(v);
		(key == "xlim" ? custom.x_min : custom.y_min) = lo;
		(key == "xlim" ? custom.x_max : custom.y_max) = hi;
	}
	else if (key == "palette")
	{
		const QString id = r.string(v);
		if (!plotPaletteIds().contains(id))
			r.bad(QStringLiteral("\"%1\"").arg(plotPaletteIds().join(QStringLiteral("\", \""))));
		custom.colors.palette = (id == plotPaletteIds().first()) ? QString() : id;
	}
	else if (key == "colors") r.colors(v, custom.colors);
	else if (key == "font") custom.font = r.font(v);
	else if (key == "font_size") custom.font_size = r.fontSize(v);
	else if (key == "hline") custom.references.horizontal = r.lines(v);
	else if (key == "vline") custom.references.vertical = r.lines(v);
	else if (key == "notes") custom.references.notes = r.notes(v);
	else return false;
	return true;
}


// ── The formula of a data plot ───────────────────────────────────────

struct PlotFormula
{
	QStringList lhs;   // empty: "~ x"
	QStringList rhs;
};

// "y ~ x", "~ x", "y1 + y2 ~ x" for several measurements or, for the 3D formant chart, "y ~ x + z". Names that are not plain identifiers are quoted, as in
// fit(): 'Time (normalized)'.
PlotFormula parseFormula(Isolate &iso, const String &text)
{
	const QString f = qstr(text);
	std::vector<QString> parts;   // split on '~' and '+' outside quotes; separators kept as parts
	QString current;
	QChar quote;
	bool quoted_part = false;
	auto flush = [&]() {
		QString t = current.trimmed();
		if (quoted_part)
			t = current;   // the name between the quotes, as is
		parts.push_back(t);
		current.clear();
		quoted_part = false;
	};
	for (int i = 0; i < f.size(); i++)
	{
		QChar c = f[i];
		if (!quote.isNull())
		{
			if (c == quote) quote = QChar();
			else current += c;
			continue;
		}
		if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
		{
			if (!current.trimmed().isEmpty())
				fail(iso, QStringLiteral("invalid formula \"%1\"").arg(f));
			current.clear();
			quote = c;
			quoted_part = true;
			continue;
		}
		if (c == QLatin1Char('~') || c == QLatin1Char('+'))
		{
			flush();
			parts.push_back(QString(c));
			continue;
		}
		if (quoted_part && !c.isSpace())
			fail(iso, QStringLiteral("invalid formula \"%1\"").arg(f));
		if (!quoted_part) current += c;
	}
	if (!quote.isNull())
		fail(iso, QStringLiteral("unterminated quoted name in formula \"%1\"").arg(f));
	flush();

	// parts: names separated by "~" or "+", with a single "~"; only the left-hand side may be empty.
	PlotFormula out;
	auto syntax = [&]() {
		fail(iso, QStringLiteral("invalid formula \"%1\": expected \"y ~ x\" or \"~ x\" (or \"y1 + y2 ~ x\" for several "
		                         "measurements, and \"y ~ x + z\" for a 3D formant chart)").arg(f));
	};
	bool right = false;
	for (size_t i = 0; i < parts.size(); i += 2)
	{
		const QString separator = i + 1 < parts.size() ? parts[i + 1] : QString();
		const bool one_sided = i == 0 && separator == QLatin1String("~");
		if (parts[i].isEmpty() ? !one_sided : (parts[i] == QLatin1String("~") || parts[i] == QLatin1String("+"))) syntax();
		if (!parts[i].isEmpty()) (right ? out.rhs : out.lhs) << parts[i];
		if (separator == QLatin1String("~"))
		{
			if (right) syntax();
			right = true;
		}
	}
	if (out.rhs.isEmpty()) syntax();
	return out;
}


// ── Building a data plot ─────────────────────────────────────────────

ExploreSpec buildDataSpec(Isolate &iso, const PlotFormula &formula, const DataTable &data, ExplorePlotType type,
                          const Table *options, std::vector<String> &given)
{
	ExploreSpec spec;
	spec.type = type;
	const QString kind_article = QLatin1String(dataKind(type).article);

	// Axes.
	const bool one_sided = formula.lhs.isEmpty();
	if (formula.rhs.size() > 2 || (formula.rhs.size() == 2 && type != T::FormantChart))
		fail(iso, QStringLiteral("a formula with \"+\" on its right-hand side is only for the 3D formant chart, e.g. "
		                         "plot(\"F1 ~ F2 + F3\", data, \"formant\")"));
	if (one_sided)
	{
		if (type != T::Auto && type != T::Histogram && type != T::BarChart && type != T::BoxPlot)
			fail(iso, QStringLiteral("%1 needs a formula with two sides, \"y ~ x\"").arg(kind_article));
		spec.x = formula.rhs[0];
	}
	else
	{
		if (type == T::Histogram)
			fail(iso, QStringLiteral("a histogram has a single variable: write the formula \"~ %1\"")
			              .arg(formula.rhs[0]));
		spec.x = formula.rhs[0];
		spec.y = formula.lhs[0];
		spec.more_y = formula.lhs.mid(1);
		if (formula.rhs.size() == 2)
		{
			spec.z = formula.rhs[1];
			spec.formant_pair = FormantPair::F1F2F3;
		}
		else if (type == T::FormantChart && spec.y.compare(QLatin1String("F3"), Qt::CaseInsensitive) == 0)
		{
			spec.formant_pair = FormantPair::F2F3;
		}
	}
	for (auto *name : { &spec.x, &spec.y, &spec.z })
		if (!name->isEmpty()) checkColumn(iso, data, *name, "formula");
	for (auto &name : spec.more_y) checkColumn(iso, data, name, "formula");
	if (!spec.more_y.isEmpty())
	{
		const ExplorePlotType drawn = ExplorePlotter::effectiveType(spec, &data);
		if (!ExplorePlotter::acceptsMeasurements(drawn))
			fail(iso, QStringLiteral("%1 cannot show several measurements (\"y1 + y2 ~ x\"): this formula is for a trajectory plot, "
			                         "a means plot, a boxplot or a scatter plot").arg(QLatin1String(dataKind(drawn).article)));
		if (formula.lhs.size() > 4)
			fail(iso, QStringLiteral("a plot shows at most four measurements"));
		for (auto &name : formula.lhs)
			if (formula.lhs.count(name) > 1)
				fail(iso, QStringLiteral("the formula has \"%1\" several times on its left-hand side").arg(name));
	}

	// Defaults of the kind, as the Explore tab sets them when the plot type is chosen.
	if (type == T::FormantChart)
	{
		spec.ellipse_level = 95;
		spec.align = eda::TimeAlignment::Normalized;
		spec.tracks = false;
	}

	if (!options) return spec;

	List keys = options->keys();
	for (intptr_t n = 1; n <= keys.size(); n++)
	{
		Variant k = keys.get(n);
		String key;
		try { key = k.to<String>(); }
		catch (std::exception &) { fail(iso, QStringLiteral("option names must be strings")); }
		const Variant v = options->get(k);
		OptionReader r{ iso, key };

		const DataOption *opt = findDataOption(key);
		if (!opt)
			fail(iso, QStringLiteral("unknown option \"%1\". Options of %2: %3")
			              .arg(qstr(key), kind_article, optionsOf(type).join(QStringLiteral(", "))));
		if (!appliesTo(*opt, type))
			fail(iso, QStringLiteral("option \"%1\" does not apply to %2. Options of %2: %3")
			              .arg(qstr(key), kind_article, optionsOf(type).join(QStringLiteral(", "))));
		given.push_back(key);

		auto column = [&](QString &slot) {
			slot = r.string(v);
			checkColumn(iso, data, slot, key.data());
		};

		if (key == "ylim" && v.is<Table>())
		{
			// The limits of each measurement.
			const QString expected = QStringLiteral("two numbers, e.g. [200, 1000], or with several measurements, a Table with the "
			                                        "limits of each one, e.g. {\"F1\": [200, 1000]}");
			if (spec.more_y.isEmpty()) r.bad(expected);
			Table table = v.to<Table>();
			List names = table.keys();
			for (intptr_t i = 1; i <= names.size(); i++)
			{
				if (!names.get(i).is<String>()) r.bad(expected);
				const QString name = qstr(names.get(i).to<String>());
				if (!ExplorePlotter::measurements(spec).contains(name))
					fail(iso, QStringLiteral("option \"ylim\": \"%1\" is not one of the measurements of the formula").arg(name));
				spec.custom.y_ranges[name] = r.limits(table.get(names.get(i)));
			}
			continue;
		}
		if (readCustomization(r, v, spec.custom)) continue;
		if (key == "group") column(spec.group);
		else if (key == "facet")
		{
			// One variable, or two: those of the columns and of the rows.
			const QStringList names = r.strings(v);
			if (names.isEmpty() || names.size() > 2)
				r.bad(QStringLiteral("the name of a column, or a List of two of them: the columns and the rows of panels"));
			for (auto &name : names) checkColumn(iso, data, name, "facet");
			if (names.size() == 2 && names[0] == names[1])
				fail(iso, QStringLiteral("option \"facet\": the columns and the rows of panels need two different variables"));
			spec.facet = names[0];
			spec.facet_rows = names.value(1);
		}
		else if (key == "free_axes")
		{
			const QString s = r.choice(v, { "none", "x", "y", "both" });
			spec.free_x = (s == QLatin1String("x") || s == QLatin1String("both"));
			spec.free_y = (s == QLatin1String("y") || s == QLatin1String("both"));
		}
		else if (key == "same_panel") spec.same_panel = r.boolean(v);
		else if (key == "xscale" || key == "yscale")
		{
			const QString s = r.choice(v, { "linear", "log", "semitones" });
			(key == "xscale" ? spec.x_scale : spec.y_scale) = s == QLatin1String("log") ? AxisScale::Log
			                                                : s == QLatin1String("semitones") ? AxisScale::Semitones
			                                                                                  : AxisScale::Linear;
		}
		else if (key == "pool") column(spec.pool);
		else if (key == "style") column(spec.style);
		else if (key == "label") column(spec.label);
		else if (key == "series") column(spec.series);
		else if (key == "path") column(spec.path);
		else if (key == "value") column(spec.value);
		else if (key == "color")
		{
			const QString expected = QStringLiteral("the name of a numeric column (the colors themselves are chosen with the "
			                                        "option \"colors\")");
			if (!v.is<String>()) r.bad(expected);
			spec.color = r.string(v);
			if (data.find_column(pstr(spec.color)) < 0)
			{
				if (QColor::fromString(spec.color).isValid()) r.bad(expected);
				checkColumn(iso, data, spec.color, "color");
			}
		}
		else if (key == "cells")
		{
			QString s = r.choice(v, { "count", "row", "column", "mean" });
			spec.cells = (s == QLatin1String("row")) ? eda::CellValue::RowPercent
			           : (s == QLatin1String("column")) ? eda::CellValue::ColumnPercent
			           : (s == QLatin1String("mean")) ? eda::CellValue::Mean : eda::CellValue::Count;
		}
		else if (key == "colorlim")
		{
			auto [lo, hi] = r.limits(v);
			spec.custom.color_min = lo;
			spec.custom.color_max = hi;
		}
		else if (key == "order") spec.order = r.levelOrders(v, data);
		else if (key == "bins")
		{
			double b = r.number(v);
			if (b < 0 || b > 200 || b != std::floor(b)) r.bad(QStringLiteral("a whole number from 0 (automatic) to 200"));
			spec.bins = int(b);
		}
		else if (key == "show")
		{
			QString s = r.choice(v, { "bars", "bars+density", "density", "ridges" });
			spec.hist_show = (s == QLatin1String("bars+density")) ? QStringLiteral("both") : s;
		}
		else if (key == "smoothing")
		{
			double b = r.number(v);
			if (!(b >= 0.1 && b <= 5)) r.bad(QStringLiteral("a number between 0.1 and 5 (1 = Silverman's rule)"));
			spec.bandwidth = b;
		}
		else if (key == "bars")
		{
			QString s = r.choice(v, { "dodge", "stack", "fill" });
			spec.bar_layout = (s == QLatin1String("stack")) ? PlotWidget::BarLayout::Stack
			                : (s == QLatin1String("fill")) ? PlotWidget::BarLayout::Fill : PlotWidget::BarLayout::Dodge;
		}
		else if (key == "error_bars")
		{
			QString s = r.choice(v, { "ci", "se", "sd", "none" });
			spec.error_bar = (s == QLatin1String("se")) ? eda::ErrorBar::SE
			               : (s == QLatin1String("sd")) ? eda::ErrorBar::SD
			               : (s == QLatin1String("none")) ? eda::ErrorBar::None : eda::ErrorBar::CI;
		}
		else if (key == "means") spec.means = r.boolean(v);
		else if (key == "points") spec.points = spec.show_points = r.boolean(v);
		else if (key == "contours") spec.contours = r.boolean(v);
		else if (key == "contour_levels") spec.contour_levels = r.shares(v);
		else if (key == "violins") spec.violins = r.boolean(v);
		else if (key == "regression") spec.regression = r.boolean(v);
		else if (key == "loess") spec.loess = r.boolean(v);
		else if (key == "logistic") spec.logistic = r.boolean(v);
		else if (key == "span")
		{
			double s = r.number(v);
			if (!(s >= 0.1 && s <= 1)) r.bad(QStringLiteral("a number between 0.1 and 1"));
			spec.span = s;
		}
		else if (key == "ellipses") spec.ellipses = r.boolean(v);
		else if (key == "level")
		{
			double l = r.number(v);
			if (!(l >= 0.5 && l <= 0.99)) r.bad(QStringLiteral("a probability between 0.5 and 0.99, e.g. 0.95"));
			spec.ellipse_level = int(std::lround(l * 100));
		}
		else if (key == "reverse") spec.formant = r.boolean(v);
		else if (key == "scale")
		{
			QString s = r.choice(v, { "hertz", "bark", "erb" });
			spec.formant_scale = (s == QLatin1String("bark")) ? FormantScale::Bark
			                   : (s == QLatin1String("erb")) ? FormantScale::Erb : FormantScale::Hz;
		}
		else if (key == "rotation")
		{
			if (spec.formant_pair != FormantPair::F1F2F3)
				fail(iso, QStringLiteral("option \"rotation\" applies to the 3D formant chart (\"F1 ~ F2 + F3\")"));
			auto [azimuth, elevation] = r.pair(v);
			spec.yaw = azimuth * M_PI / 180.0;
			spec.pitch = elevation * M_PI / 180.0;
		}
		else if (key == "align")
		{
			QString s = r.choice(v, { "none", "onset", "normalized" });
			spec.align = (s == QLatin1String("onset")) ? eda::TimeAlignment::FromOnset
			           : (s == QLatin1String("normalized")) ? eda::TimeAlignment::Normalized : eda::TimeAlignment::AsIs;
		}
		else if (key == "tracks") spec.tracks = r.boolean(v);
		else if (key == "smooth") spec.smooth = r.boolean(v);
		else if (key == "line")
		{
			QString s = r.choice(v, { "mean", "median", "none" });
			spec.centre = (s == QLatin1String("none")) ? QString() : s;
		}
		else if (key == "columns")
		{
			double c = r.number(v);
			if (c < 0 || c > 8 || c != std::floor(c)) r.bad(QStringLiteral("a whole number from 0 (automatic) to 8"));
			spec.custom.facet_ncols = int(c);
		}
	}

	// Options that only make sense with another one.
	auto has = [&](const char *name) { return std::find(given.begin(), given.end(), String(name)) != given.end(); };
	if (has("style") && spec.group.isEmpty())
		fail(iso, QStringLiteral("option \"style\" needs \"group\": it varies the marker shape or the line type within "
		                         "each group"));
	// "auto" has already chosen its kind for the next checks.
	const ExplorePlotType drawn = ExplorePlotter::effectiveType(spec, &data);

	// The points: those of a box plot, which are hidden by default, or of a scatter plot, and its contours.
	if (drawn == T::Scatter || drawn == T::FormantChart)
	{
		spec.points = false;
		for (auto *name : { "contours", "contour_levels", "smoothing", "points" })
		{
			if (has(name) && spec.formant_pair == FormantPair::F1F2F3)
				fail(iso, QStringLiteral("option \"%1\" does not apply to the 3D formant chart").arg(QLatin1String(name)));
			if (has(name) && has("path"))
				fail(iso, QStringLiteral("option \"%1\" does not apply to a formant chart with \"path\", in which the paths "
				                         "replace the points").arg(QLatin1String(name)));
		}
		for (auto *name : { "contour_levels", "smoothing" })
			if (has(name) && !spec.contours)
				fail(iso, QStringLiteral("option \"%1\" applies to the density contours: add contours = true").arg(QLatin1String(name)));
		if (!spec.show_points && !spec.color.isEmpty())
			fail(iso, QStringLiteral("points = false cannot be used with \"color\", which is the color of the points"));
		if (!spec.show_points && !ExplorePlotter::canHidePoints(spec, &data))
			fail(iso, QStringLiteral("points = false would leave nothing to show: add contours, or for groups, means or ellipses"));
	}
	else spec.show_points = true;
	if (spec.hist_show == QLatin1String("ridges"))
	{
		if (spec.group.isEmpty())
			fail(iso, QStringLiteral("show = \"ridges\" needs \"group\": its levels are the rows of the plot"));
		if (has("bins"))
			fail(iso, QStringLiteral("option \"bins\" does not apply to ridgelines, which are density curves: use \"smoothing\""));
		if (has("ylim"))
			fail(iso, QStringLiteral("option \"ylim\" does not apply to ridgelines, whose Y axis has the levels of \"group\""));
	}

	// The axes.
	const auto [scalable_x, scalable_y] = ExplorePlotter::scalableAxes(spec, &data);
	if (has("xscale") && !scalable_x)
		fail(iso, QStringLiteral("option \"xscale\" does not apply: the X axis of this plot does not show the values of a "
		                         "numeric variable"));
	if (has("yscale") && !scalable_y)
		fail(iso, QStringLiteral("option \"yscale\" does not apply: the Y axis of this plot does not show the values of a "
		                         "numeric variable"));
	if (spec.x_scale == AxisScale::Log && spec.custom.x_min && *spec.custom.x_min <= 0)
		fail(iso, QStringLiteral("option \"xlim\": the limits of a logarithmic axis must be greater than zero"));
	bool positive = !spec.custom.y_min || *spec.custom.y_min > 0;
	for (auto &range : spec.custom.y_ranges) positive = positive && range.first > 0;
	if (spec.y_scale == AxisScale::Log && !positive)
		fail(iso, QStringLiteral("option \"ylim\": the limits of a logarithmic axis must be greater than zero"));
	{
		const auto &all = spec.custom.references;
		const auto drawn = ExplorePlotter::scaledReferences(all, spec.x_scale, spec.y_scale);
		const char *option = drawn.horizontal.size() < all.horizontal.size() ? "hline"
			: drawn.vertical.size() < all.vertical.size() ? "vline" : drawn.notes.size() < all.notes.size() ? "notes" : nullptr;
		if (option)
			fail(iso, QStringLiteral("option \"%1\": a position on a logarithmic axis must be greater than zero").arg(QLatin1String(option)));
	}

	// Several measurements, and the panels.
	if (spec.same_panel && spec.more_y.isEmpty())
		fail(iso, QStringLiteral("option \"same_panel\" needs several measurements, e.g. \"F1 + F2 ~ Time\""));
	if (spec.same_panel && !ExplorePlotter::canSharePanel(spec, &data))
		fail(iso, QStringLiteral("option \"same_panel\": the measurements must have the same unit"));
	const bool measurement_rows = !spec.more_y.isEmpty() && !spec.same_panel;
	if (measurement_rows)
	{
		if (!spec.facet_rows.isEmpty())
			fail(iso, QStringLiteral("option \"facet\": the rows of panels are those of the measurements, so that a single variable "
			                         "can be given (the columns)"));
		if (spec.free_x || spec.free_y)
			fail(iso, QStringLiteral("option \"free_axes\" does not apply to several measurements: each of them has its own Y axis, "
			                         "and the X axis is shared"));
		if (spec.custom.y_min)
			fail(iso, QStringLiteral("option \"ylim\": give the limits of each measurement, e.g. ylim = {\"%1\": [%2, %3]}")
			              .arg(spec.y, number(*spec.custom.y_min), number(*spec.custom.y_max)));
	}
	else if (!spec.custom.y_ranges.isEmpty())
	{
		fail(iso, QStringLiteral("option \"ylim\": the measurements have the same Y axis: give two numbers"));
	}
	if ((spec.free_x || spec.free_y) && spec.facet.isEmpty())
		fail(iso, QStringLiteral("option \"free_axes\" needs \"facet\": it applies to the axes of the panels"));
	if (has("columns") && (!spec.facet_rows.isEmpty() || measurement_rows))
		fail(iso, QStringLiteral("option \"columns\" does not apply: the columns of panels are the levels of \"facet\""));

	// The color scale, and the values of a heatmap.
	if (!spec.color.isEmpty())
	{
		if (!ExplorePlotter::columnIsNumeric(&data, pstr(spec.color)))
			fail(iso, QStringLiteral("option \"color\" needs a numeric column: \"%1\" is not numeric. The option \"group\" "
			                         "shows its levels in different colors").arg(spec.color));
		if (!spec.group.isEmpty())
			fail(iso, QStringLiteral("options \"color\" and \"group\" cannot be used together: the colors show either a numeric "
			                         "variable or groups"));
		if (has("colors"))
			fail(iso, QStringLiteral("option \"colors\" gives the colors of the groups, which a plot with \"color\" does not have: "
			                         "the limits of its color scale are set with \"colorlim\""));
		for (auto *name : { "path", "means", "ellipses", "level" })
			if (has(name))
				fail(iso, QStringLiteral("option \"%1\" does not apply with \"color\": it is for groups").arg(QLatin1String(name)));
		if (spec.formant_pair == FormantPair::F1F2F3)
			fail(iso, QStringLiteral("option \"color\" does not apply to the 3D formant chart"));
		const bool has_series = has("series") || (data.row_count() > 0 && data.row_series(0) >= 0);
		if (drawn == T::Trajectory && (!spec.tracks || (!has_series && spec.pool.isEmpty())))
			fail(iso, !spec.tracks ? QStringLiteral("option \"color\" of a trajectory plot is the color of the tracks: it cannot be "
			                                        "used with tracks = false")
			                       : QStringLiteral("option \"color\" of a trajectory plot is the color of the tracks: it needs "
			                                        "\"series\", the column that identifies the tokens, or \"pool\""));
	}
	else if (has("colorlim") && drawn != T::Heatmap && drawn != T::Auto)
	{
		fail(iso, QStringLiteral("option \"colorlim\" sets the limits of a color scale: it needs \"color\", a numeric variable"));
	}
	if (drawn == T::Heatmap)
	{
		if (has("value") && spec.cells != eda::CellValue::Mean)
			fail(iso, QStringLiteral("option \"value\" is the variable whose mean the cells show: add cells = \"mean\""));
		if (spec.cells == eda::CellValue::Mean)
		{
			if (spec.value.isEmpty())
				fail(iso, QStringLiteral("cells = \"mean\" needs the option \"value\", the numeric variable that is averaged"));
			if (!ExplorePlotter::columnIsNumeric(&data, pstr(spec.value)))
				fail(iso, QStringLiteral("option \"value\" needs a numeric column: \"%1\" is not numeric").arg(spec.value));
			if (has("colors"))
				fail(iso, QStringLiteral("option \"colors\" does not apply to a heatmap of means, which has a color scale: its "
				                         "limits are set with \"colorlim\""));
		}
		else if (has("pool"))
		{
			fail(iso, QStringLiteral("option \"pool\" of a heatmap applies to means: add cells = \"mean\" and value"));
		}
	}
	if (type == T::FormantChart)
	{
		// The options of the paths, and those of the points, which the paths replace.
		if (has("path") && spec.formant_pair == FormantPair::F1F2F3)
			fail(iso, QStringLiteral("option \"path\" does not apply to the 3D formant chart"));
		for (auto *name : { "series", "bins", "align", "tracks", "line" })
			if (has(name) && !has("path"))
				fail(iso, QStringLiteral("option \"%1\" needs \"path\" in a formant chart: it applies to the paths of the "
				                         "groups, for example over time").arg(QLatin1String(name)));
		for (auto *name : { "label", "means" })
			if (has(name) && has("path"))
				fail(iso, QStringLiteral("option \"%1\" does not apply to a formant chart with \"path\", in which the paths "
				                         "replace the points").arg(QLatin1String(name)));
		const bool categorical = has("path") && !ExplorePlotter::columnIsNumeric(&data, pstr(spec.path));
		for (auto *name : { "series", "bins", "align" })
			if (has(name) && categorical)
				fail(iso, QStringLiteral("option \"%1\" applies to a path over time: \"%2\" is not numeric")
				              .arg(QLatin1String(name), spec.path));
		const bool has_series = has("series") || (data.row_count() > 0 && data.row_series(0) >= 0);
		if (has("tracks") && spec.tracks && spec.pool.isEmpty() && (categorical || !has_series))
			fail(iso, categorical ? QStringLiteral("option \"tracks\" needs \"pool\" if the path is not numeric: the lines are "
			                                       "those of the levels of this variable, for example the speakers")
			                      : QStringLiteral("option \"tracks\" needs \"series\", the column that identifies the tokens, "
			                                       "or \"pool\""));
		if (has("align") && !has_series)
			fail(iso, QStringLiteral("option \"align\" needs \"series\", the column that identifies the tokens"));
		ExplorePlotter::cleanOptions(spec, &data);
	}
	if (type == T::Proportion && !ExplorePlotter::proportionIsNumeric(&data, spec.x))
		for (auto *name : { "bins", "logistic" })
			if (has(name))
				fail(iso, QStringLiteral("option \"%1\" applies to proportions against a number: \"%2\" is not numeric")
				              .arg(QLatin1String(name), spec.x));
	if (has("tracks") && (type == T::Means || type == T::Proportion) && spec.pool.isEmpty())
		fail(iso, QStringLiteral("option \"tracks\" needs \"pool\" in %1: the lines are those of the levels of this "
		                         "variable, for example the speakers").arg(kind_article));
	if (has("pool") && type == T::BarChart && spec.y.isEmpty())
		fail(iso, QStringLiteral("option \"pool\" applies to bars of means (\"y ~ x\"), not to bars of counts"));
	if (has("span") && !spec.loess)
		fail(iso, QStringLiteral("option \"span\" applies to the LOESS curve: add loess = true"));
	if (has("smoothing") && !spec.contours && spec.hist_show == QLatin1String("bars"))
		fail(iso, QStringLiteral("option \"smoothing\" applies to density curves: add show = \"density\", "
		                         "show = \"bars+density\" or show = \"ridges\""));
	if (has("bars") && (!spec.y.isEmpty() || spec.group.isEmpty()))
		fail(iso, QStringLiteral("option \"bars\" applies to bars of counts with a group (\"~ x\" and group = ...)"));
	if (has("error_bars") && type == T::BarChart && spec.y.isEmpty())
		fail(iso, QStringLiteral("option \"error_bars\" applies to bars of means (\"y ~ x\"), not to bars of counts"));
	if (has("facet") && spec.formant_pair == FormantPair::F1F2F3)
		fail(iso, QStringLiteral("the 3D formant chart has a single panel: option \"facet\" does not apply"));
	if (has("group") && type == T::Heatmap)
		fail(iso, QStringLiteral("option \"group\" does not apply to a heatmap"));
	return spec;
}


// ── Building a model plot ────────────────────────────────────────────

ModelPlotSpec buildModelSpec(Isolate &iso, ModelPlotSpec::Kind kind, const DataTable &data, const Table *options)
{
	ModelPlotSpec spec;
	spec.kind = kind;
	if (!options) return spec;

	const bool effects = (kind == ModelPlotSpec::Kind::Effects);
	const bool posterior = (kind == ModelPlotSpec::Kind::Posterior);
	QStringList supported = { "\"title\"", "\"xlab\"", "\"ylab\"", "\"xlim\"", "\"ylim\"", "\"palette\"", "\"colors\"",
	                          "\"font\"", "\"font_size\"", "\"hline\"", "\"vline\"", "\"notes\"" };
	if (effects)
		supported = QStringList{ "\"term\"", "\"by\"", "\"re_form\"", "\"levels\"", "\"points\"", "\"pool\"",
		                         "\"intervals\"", "\"legend\"",
		                         "\"scale\"", "\"order\"" } + supported;
	if (posterior) supported.prepend(QStringLiteral("\"coefficients\""));
	const bool scaled = (kind == ModelPlotSpec::Kind::ScaledResiduals || kind == ModelPlotSpec::Kind::ScaledQQ);
	if (scaled) supported = QStringList{ "\"nsim\"", "\"seed\"", "\"random_effects\"" } + supported;
	const QString kind_name = QLatin1String(modelKindName(kind));

	List keys = options->keys();
	for (intptr_t n = 1; n <= keys.size(); n++)
	{
		Variant k = keys.get(n);
		String key;
		try { key = k.to<String>(); }
		catch (std::exception &) { fail(iso, QStringLiteral("option names must be strings")); }
		const Variant v = options->get(k);
		OptionReader r{ iso, key };

		if (readCustomization(r, v, spec.custom)) continue;
		if (effects && key == "term")
		{
			QStringList terms = r.strings(v);
			if (terms.isEmpty() || terms.size() > 2)
				r.bad(QStringLiteral("a predictor, or a List of two numeric predictors for a surface"));
			spec.term = terms[0];
			spec.term2 = (terms.size() == 2) ? terms[1] : QString();
			spec.term2_given = true;
		}
		else if (effects && key == "by") spec.by = r.string(v);
		else if (effects && key == "re_form") spec.re_form = r.string(v);
		else if (effects && key == "levels") spec.levels = r.strings(v);
		else if (effects && key == "order") spec.order = r.levelOrders(v, data);
		else if (effects && key == "points") spec.points = r.choice(v, { "observations", "means", "partial" });
		else if (effects && key == "pool") spec.pool = r.string(v);
		else if (effects && key == "intervals") spec.intervals = r.boolean(v);
		else if (effects && key == "legend") spec.legend = r.boolean(v);
		else if (effects && key == "scale") spec.original_scale = (r.choice(v, { "model", "original" }) == "original");
		else if (posterior && key == "coefficients") spec.coefficients = r.strings(v);
		else if (scaled && key == "nsim")
		{
			const double x = r.number(v);
			if (!(x >= 2 && x <= 5000) || x != std::floor(x)) r.bad(QStringLiteral("an integer between 2 and 5000"));
			spec.nsim = (int) x;
		}
		else if (scaled && key == "seed")
		{
			const double x = r.number(v);
			if (!(x >= 0 && x <= 4294967295.0) || x != std::floor(x))
				r.bad(QStringLiteral("an integer between 0 and 4294967295"));
			spec.seed = (unsigned int) x;
		}
		else if (scaled && key == "random_effects")
			spec.redraw_random_effects = (r.choice(v, { "conditional", "unconditional" }) == "unconditional");
		else
		{
			fail(iso, QStringLiteral("unknown option \"%1\". Options of a model plot of kind \"%2\": %3")
			              .arg(qstr(key), kind_name, supported.join(QStringLiteral(", "))));
		}
	}
	if (spec.points == QLatin1String("means") && spec.pool.isEmpty())
		fail(iso, QStringLiteral("points = \"means\" needs the option \"pool\": the grouping factor of the model with one mean "
		                         "per level, e.g. pool = \"Speaker\""));
	if (!spec.pool.isEmpty() && spec.points != QLatin1String("means"))
		fail(iso, QStringLiteral("option \"pool\" of a model plot needs points = \"means\""));
	return spec;
}


// ── Drawing ──────────────────────────────────────────────────────────

// A plot drawn offscreen: a plot widget of its own for a data plot, the widget of an analysis view's tab for a
// model plot (the view is never shown).
class DrawnPlot
{
public:

	PlotWidget *widget() const { return m_widget; }

	static std::unique_ptr<DrawnPlot> draw(const ScriptPlot &plot, QString &error)
	{
		auto out = std::unique_ptr<DrawnPlot>(new DrawnPlot);
		if (!plot.is_model_plot)
		{
			out->m_own = std::make_unique<PlotWidget>();
			out->m_widget = out->m_own.get();
			out->m_widget->resize(700, 500);
			ExplorePlotter plotter(plot.spec, plot.data.get());
			plotter.render(out->m_widget);
			out->m_summary = plotter.summary();
			out->m_nobs = plotter.drawnRowCount();
			out->m_type = plotter.drawnType();
			error = plotter.hint();
			if (error.isEmpty() && (!out->m_widget->hasData() || plotter.drawnType() == T::Auto))
				error = QObject::tr("there is nothing to plot: no row has a value for every variable of the plot");
			return out;
		}

		auto analysis = Handle<Analysis>::make(nullptr, plot.data);
		analysis->add_model(*plot.model);
		out->m_view = std::make_unique<AnalysisView>(analysis);
		out->m_view->resize(1200, 800);
		error = out->m_view->setModelPlotSpec(0, plot.model_spec);
		out->m_widget = out->m_view->modelPlotWidget(plot.model_spec.kind);
		out->m_summary = out->m_view->modelPlotSummary(plot.model_spec.kind);
		if (error.isEmpty() && !out->m_widget->hasData())
			error = QObject::tr("this plot cannot be drawn for this model");
		// Title, labels and ranges over the tab's.
		applyModelCustomization(out->m_widget, plot.model_spec.custom);
		return out;
	}

	const ExploreSummary &summary() const { return m_summary; }
	intptr_t drawnRowCount() const { return m_nobs; }
	ExplorePlotType drawnType() const { return m_type; }

private:

	DrawnPlot() = default;

	std::unique_ptr<PlotWidget> m_own;
	std::unique_ptr<AnalysisView> m_view;
	PlotWidget *m_widget = nullptr;
	ExploreSummary m_summary;
	intptr_t m_nobs = 0;
	ExplorePlotType m_type = T::Auto;
};

// Draw the plot, fill in its fields, and check the options against the kind that "auto" chose.
Handle<ScriptPlot> finish(Isolate &iso, ScriptPlot plot, const std::vector<String> &given)
{
	QString error;
	auto drawn = DrawnPlot::draw(plot, error);
	if (!error.isEmpty())
		fail(iso, error);

	auto *w = drawn->widget();
	// Colours that name no group of the plot would be ignored.
	const auto &colors = (plot.is_model_plot ? plot.model_spec.custom : plot.spec.custom).colors;
	const auto groups = w->colorNames();
	if (!colors.custom.isEmpty() && !groups.empty() && colors.restrictedTo(groups).custom.isEmpty())
	{
		QStringList names;
		for (auto &g : groups) names << QStringLiteral("\"%1\"").arg(g);
		fail(iso, groups.front().isEmpty()
		          ? QStringLiteral("option \"colors\": the plot has no groups: give a single color, e.g. colors = \"darkred\"")
		          : QStringLiteral("option \"colors\": expected the colors of the groups %1").arg(names.join(QStringLiteral(", "))));
	}
	// Lines and notes need numeric axes.
	const auto [numeric_x, numeric_y] = w->numericAxes();
	const auto &references = (plot.is_model_plot ? plot.model_spec.custom : plot.spec.custom).references;
	const QString no_x = QStringLiteral("the X axis of this plot is not numeric");
	const QString no_y = plot.is_model_plot || plot.spec.more_y.isEmpty() || plot.spec.same_panel
	                     ? QStringLiteral("the Y axis of this plot is not numeric")
	                     : QStringLiteral("each measurement has its own Y axis");
	auto refuse = [&](const char *option, const QString &reason) {
		fail(iso, QStringLiteral("option \"%1\" does not apply: %2").arg(QLatin1String(option), reason));
	};
	if (!numeric_y && !references.horizontal.empty()) refuse("hline", no_y);
	if (!numeric_x && !references.vertical.empty()) refuse("vline", no_x);
	if (!(numeric_x && numeric_y) && !references.notes.empty()) refuse("notes", numeric_x ? no_y : no_x);

	if (!plot.is_model_plot)
	{
		plot.kind = dataKind(drawn->drawnType()).name;
		if (plot.spec.type == T::Auto)
		{
			for (auto &key : given)
			{
				auto *opt = findDataOption(key);
				if (opt && !appliesTo(*opt, drawn->drawnType()))
					fail(iso, QStringLiteral("option \"%1\" does not apply to %2 (the kind that \"auto\" chose): give "
					                         "the kind explicitly").arg(qstr(key),
					                                                      QLatin1String(dataKind(drawn->drawnType()).article)));
			}
		}
		plot.nobs = drawn->drawnRowCount();
		plot.missing = plot.data->row_count() - plot.nobs;
	}
	else
	{
		plot.kind = modelKindName(plot.model_spec.kind);
		plot.nobs = plot.model->nobs;
		plot.missing = plot.data->row_count() - plot.model->nobs;
	}
	plot.title = pstr(w->title());
	plot.xlab = pstr(w->xLabel());
	plot.ylab = pstr(w->yLabel());
	plot.summary = drawn->summary();
	return Handle<ScriptPlot>::make(std::move(plot));
}

Handle<ScriptPlot> dataPlot(Isolate &iso, const String &formula, DataTable &data, const String &kind,
                            const Table *options)
{
	bindings::guarded(iso, [&] { data.open(); return 0; });
	ExplorePlotType type = T::Auto;
	bool found = false;
	for (auto &k : data_kinds)
		if (kind == k.name) { type = k.type; found = true; }
	if (!found)
		fail(iso, QStringLiteral("unknown kind \"%1\". Kinds of data plots: %2").arg(qstr(kind), kindList(data_kinds)));

	ScriptPlot plot;
	plot.data = Handle<DataTable>(&data);
	plot.formula = formula;
	std::vector<String> given;
	plot.spec = buildDataSpec(iso, parseFormula(iso, formula), data, type, options, given);
	return finish(iso, std::move(plot), given);
}

Handle<ScriptPlot> modelPlot(Isolate &iso, const stats::Model &model, DataTable &data, const String &kind,
                             const Table *options)
{
	bindings::guarded(iso, [&] { data.open(); return 0; });
	ModelPlotSpec::Kind k = ModelPlotSpec::Kind::Effects;
	bool found = false;
	for (auto &mk : model_kinds)
		if (kind == mk.name) { k = mk.kind; found = true; }
	if (!found)
		fail(iso, QStringLiteral("unknown kind \"%1\". Kinds of model plots: %2").arg(qstr(kind), kindList(model_kinds)));

	// The model must have been fitted on this data: every variable of its formula, the response included (which
	// variable_info leaves out), is a column.
	Array<String> variables;
	try { variables = stats::Formula::parse(model.formula).all_variables(); }
	catch (std::exception &) { for (auto &v : model.variable_info) variables.append(v.name); }
	for (auto &name : variables)
	{
		if (data.find_column(name) < 0)
			fail(iso, QStringLiteral("the model was not fitted on this data: it has no column \"%1\"").arg(qstr(name)));
	}
	if (model.has_source_rows() && !model.source_rows.empty()
	    && *std::max_element(model.source_rows.begin(), model.source_rows.end()) >= data.row_count())
		fail(iso, QStringLiteral("the model was not fitted on this data: it has fewer rows than the model"));

	ScriptPlot plot;
	plot.is_model_plot = true;
	plot.data = Handle<DataTable>(&data);
	plot.model = Handle<stats::Model>::make(model);
	plot.model_spec = buildModelSpec(iso, k, data, options);
	return finish(iso, std::move(plot), {});
}


// ── The summary as text ──────────────────────────────────────────────

String summaryText(const ScriptPlot &plot)
{
	const auto &table = plot.summary;
	QString out = QStringLiteral("\n%1\n").arg(qstr(plot.title));
	if (table.isEmpty())
		return pstr(out + QObject::tr("(no summary for this plot)\n"));

	std::vector<int> widths;
	for (int j = 0; j < table.headers.size(); j++)
	{
		int w = table.headers[j].size();
		for (auto &row : table.rows)
			if (j < row.size()) w = std::max(w, int(row[j].size()));
		widths.push_back(w);
	}
	auto line = [&](const QStringList &cells) {
		QString s;
		for (int j = 0; j < table.headers.size(); j++)
		{
			QString c = (j < cells.size()) ? cells[j] : QString();
			// Keys to the left, statistics to the right.
			s += (j < table.key_count) ? c.leftJustified(widths[size_t(j)]) : c.rightJustified(widths[size_t(j)]);
			s += (j + 1 < table.headers.size()) ? QStringLiteral("  ") : QString();
		}
		return s.trimmed().isEmpty() ? s : s + QLatin1Char('\n');
	};
	out += line(table.headers);
	for (auto &row : table.rows) out += line(row);
	return pstr(out);
}


// ── export_figure() ──────────────────────────────────────────────────

[[noreturn]] void exportFail(Isolate &iso, const QString &message, const char *kind = "Value")
{
	iso.raise(pstr(QStringLiteral("[%1 error] export_figure: ").arg(QLatin1String(kind)) + message), 0);
	std::abort();   // not reached: raise() throws
}

// The options of export_figure() for a plot, or for a page that contains several figures.
struct ExportOptions
{
	double width = 16, height = 0;   // in centimeters; a height of 0 is the default one
	int dpi = 300;
	std::optional<QString> title;
	QString font;                    // empty: that of each plot
	double font_size = 0;            // 0: that of each plot
	int columns = 0;                 // 0: default
	bool letters = false;
	std::vector<double> widths, heights;
};

ExportOptions readExportOptions(Isolate &iso, const Table *options, bool page)
{
	ExportOptions out;
	if (!options) return out;
	List keys = options->keys();
	for (intptr_t n = 1; n <= keys.size(); n++)
	{
		Variant k = keys.get(n);
		String key;
		try { key = k.to<String>(); } catch (std::exception &) { exportFail(iso, QStringLiteral("option names must be strings")); }
		const Variant v = options->get(k);
		OptionReader r{ iso, key, "export_figure" };
		auto proportions = [&]() {
			const auto values = OptionReader::numbers(v);
			if (values.empty() || !std::all_of(values.begin(), values.end(), [](double x) { return std::isfinite(x) && x > 0; }))
				r.bad(QStringLiteral("a list of proportions greater than zero, e.g. [2, 1]"));
			return values;
		};
		if (key == "width") out.width = std::clamp(r.number(v), 2.0, 100.0);
		else if (key == "height") out.height = std::clamp(r.number(v), 2.0, 100.0);
		else if (key == "dpi") out.dpi = std::clamp(int(r.number(v)), 72, 2400);
		else if (key == "font") out.font = r.font(v);
		else if (key == "font_size") out.font_size = r.fontSize(v);
		else if (!page && key == "title") out.title = r.string(v);
		else if (page && key == "letters") out.letters = r.boolean(v);
		else if (page && key == "widths") out.widths = proportions();
		else if (page && key == "heights") out.heights = proportions();
		else if (page && key == "columns")
		{
			const double columns = r.number(v);
			if (!(columns >= 1 && columns <= 20) || columns != std::floor(columns)) r.bad(QStringLiteral("an integer between 1 and 20"));
			out.columns = int(columns);
		}
		else if (page)
			exportFail(iso, QStringLiteral("unknown option \"%1\". Options for several figures: \"columns\", \"letters\", \"widths\", "
			                               "\"heights\", \"width\", \"height\", \"font\", \"font_size\", \"dpi\"").arg(qstr(key)));
		else
			exportFail(iso, QStringLiteral("unknown option \"%1\". Options for a plot: \"width\", \"height\", \"dpi\", \"title\", "
			                               "\"font\", \"font_size\"").arg(qstr(key)));
	}
	return out;
}

// A plot as a figure of the given size, in points. The figure keeps the plot that it draws.
Figure plotFigure(Isolate &iso, ScriptPlot plot, const ExportOptions &options, QSizeF size, bool page = false, const QString &letter = QString())
{
	auto &custom = plot.is_model_plot ? plot.model_spec.custom : plot.spec.custom;
	if (!options.font.isEmpty()) custom.font = options.font;
	if (options.font_size > 0) custom.font_size = options.font_size;
	QString error;
	std::shared_ptr<DrawnPlot> drawn = DrawnPlot::draw(plot, error);
	if (!error.isEmpty()) exportFail(iso, error, "Runtime");
	PlotWidget *w = drawn->widget();
	if (options.title) w->setTitle(*options.title);
	w->setLetter(letter);
	auto figure = w->figure(size, page);
	figure.dpi = options.dpi;
	figure.paint = [drawn, paint = std::move(figure.paint)](QPainter &painter) { paint(painter); };
	return figure;
}

double toPoints(double centimeters)
{
	return centimeters / 2.54 * 72;
}

void exportPlot(Isolate &iso, const ScriptPlot &plot, const String &path, const Table *options)
{
	FigureFormat format;
	const QString qpath = qstr(path);
	QString error;
	if (!figureFormatFromPath(qpath, format, &error))
		exportFail(iso, error);

	// The plot is laid out in points: a 16 cm wide figure is 454 units wide, and the plot's text (11 units) is 11 pt.
	const ExportOptions opt = readExportOptions(iso, options, false);
	const double height = opt.height > 0 ? opt.height : 10;
	const auto figure = plotFigure(iso, plot, opt, QSizeF(std::round(toPoints(opt.width)), std::round(toPoints(height))));
	if (!saveFigure(qpath, figure, &error))
		exportFail(iso, error, "Runtime");
}

// Several figures on a page: plots, sounds and annotations, the last two with their options if they are in a list, as in
// [snd, {"t1": 1.2, "t2": 1.8}].
void exportPage(Isolate &iso, const List &items, const String &path, const Table *options)
{
	FigureFormat format;
	const QString qpath = qstr(path);
	QString error;
	if (!figureFormatFromPath(qpath, format, &error))
		exportFail(iso, error);
	const ExportOptions opt = readExportOptions(iso, options, true);

	const int count = int(items.size());
	if (count == 0) exportFail(iso, QStringLiteral("the list of figures is empty"));
	FigurePage page;
	page.columns = opt.columns > 0 ? opt.columns : opt.widths.empty() ? 2 : int(opt.widths.size());
	page.columns = std::min(page.columns, std::max(count, int(opt.widths.size())));
	page.widths = opt.widths;
	page.heights = opt.heights;
	const int rows = (count + page.columns - 1) / page.columns;
	if (!page.widths.empty() && int(page.widths.size()) != page.columns)
		exportFail(iso, QStringLiteral("option \"widths\": expected a proportion for each of the %1 columns").arg(page.columns));
	if (!page.heights.empty() && int(page.heights.size()) != rows)
		exportFail(iso, QStringLiteral("option \"heights\": expected a proportion for each of the %1 rows").arg(rows));
	// By default, the height of a figure is three quarters of its width.
	const double height = opt.height > 0 ? opt.height : std::clamp(opt.width / page.columns * 0.75 * rows, 2.0, 100.0);
	page.size = QSizeF(std::round(toPoints(opt.width)), std::round(toPoints(height)));
	page.dpi = opt.dpi;
	const auto cells = page.cells(count);
	for (auto &cell : cells)
		if (cell.width() < toPoints(2) || cell.height() < toPoints(2))
			exportFail(iso, QStringLiteral("the page is too small: each figure needs at least 2 cm in width and in height"));

	std::vector<Figure> figures;
	for (int i = 0; i < count; i++)
	{
		const QString letter = opt.letters ? figureLetter(i) : QString();
		Variant item = items.get(i + 1);
		std::optional<Table> own;
		if (item.is<List>())
		{
			List list = item.to<List>();
			if (list.size() == 2 && list.get(2).is<Table>())
			{
				own = list.get(2).to<Table>();
				item = Variant(list.get(1));
			}
		}
		if (item.is<Handle<ScriptPlot>>())
		{
			if (own) exportFail(iso, QStringLiteral("item %1: the options of a plot are those of plot()").arg(i + 1));
			figures.push_back(plotFigure(iso, *item.to<Handle<ScriptPlot>>(), opt, cells[size_t(i)].size(), true, letter));
			continue;
		}
		Handle<Annotation> annot;
		Handle<Sound> sound;
		if (item.is<Handle<Annotation>>())
		{
			annot = item.to<Handle<Annotation>>();
			bindings::guarded(iso, [&] { annot->open(); return 0; });
			if (!annot->has_sound()) exportFail(iso, QStringLiteral("the annotation is not bound to a sound"));
			sound = annot->sound();
		}
		else if (item.is<Handle<Sound>>()) sound = item.to<Handle<Sound>>();
		else
		{
			exportFail(iso, QStringLiteral("item %1: expected a plot, a sound or an annotation, or a list that contains a sound or an "
			                               "annotation and a Table of its options").arg(i + 1));
		}
		SignalFigureStyle style;
		style.font = opt.font;
		style.font_size = opt.font_size > 0 ? opt.font_size : 11;   // that of the plots
		style.dpi = opt.dpi;
		style.letter = letter;
		figures.push_back(scriptSignalFigure(iso, *sound, annot.get(), own ? &*own : nullptr, cells[size_t(i)].size(), style));
	}
	if (!saveFigure(qpath, figurePage(std::move(figures), page), &error))
		exportFail(iso, error, "Runtime");
}


// ── Plots as script calls ────────────────────────────────────────────

QString literal(const QString &s)
{
	QString out = s;
	out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
	out.replace(QLatin1Char('"'), QStringLiteral("\\\""));
	out.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
	return QLatin1Char('"') + out + QLatin1Char('"');
}

QString formulaName(const QString &name)
{
	return qstr(stats::quote_name(pstr(name)));
}

void appendOrder(QStringList &args, const LevelOrders &orders)
{
	QStringList variables;
	for (auto it = orders.begin(); it != orders.end(); ++it)
	{
		QStringList levels;
		for (auto &level : it.value()) levels << literal(level);
		variables << QStringLiteral("%1: [%2]").arg(literal(it.key()), levels.join(QStringLiteral(", ")));
	}
	if (!variables.isEmpty()) args << QStringLiteral("order = {%1}").arg(variables.join(QStringLiteral(", ")));
}

void appendCustomization(QStringList &args, const ExploreCustomization &c)
{
	if (!c.title.isEmpty()) args << QStringLiteral("title = ") + literal(c.title);
	if (!c.x_label.isEmpty()) args << QStringLiteral("xlab = ") + literal(c.x_label);
	if (!c.y_label.isEmpty()) args << QStringLiteral("ylab = ") + literal(c.y_label);
	if (c.x_min && c.x_max) args << QStringLiteral("xlim = [%1, %2]").arg(number(*c.x_min), number(*c.x_max));
	if (c.y_min && c.y_max) args << QStringLiteral("ylim = [%1, %2]").arg(number(*c.y_min), number(*c.y_max));
	if (!c.y_ranges.isEmpty())
	{
		QStringList ranges;
		for (auto it = c.y_ranges.begin(); it != c.y_ranges.end(); ++it)
			ranges << QStringLiteral("%1: [%2, %3]").arg(literal(it.key()), number(it->first), number(it->second));
		args << QStringLiteral("ylim = {%1}").arg(ranges.join(QStringLiteral(", ")));
	}
	if (c.color_min && c.color_max)
		args << QStringLiteral("colorlim = [%1, %2]").arg(number(*c.color_min), number(*c.color_max));
	if (!c.font.isEmpty()) args << QStringLiteral("font = ") + literal(c.font);
	if (c.font_size > 0) args << QStringLiteral("font_size = ") + number(c.font_size);
	auto lines = [&](const char *option, const std::vector<ReferenceLine> &all) {
		if (all.empty()) return;
		// The values of each label.
		QStringList labels;
		for (auto &line : all) if (!labels.contains(line.label)) labels << line.label;
		QStringList parts;
		for (auto &label : labels)
		{
			QStringList values;
			for (auto &line : all) if (line.label == label) values << number(line.value);
			const QString value = values.size() == 1 ? values[0] : QStringLiteral("[%1]").arg(values.join(QStringLiteral(", ")));
			parts << (labels.size() == 1 && label.isEmpty() ? value : QStringLiteral("%1: %2").arg(literal(label), value));
		}
		const bool labelled = labels.size() > 1 || !labels[0].isEmpty();
		args << QStringLiteral("%1 = %2").arg(QLatin1String(option), labelled ? QStringLiteral("{%1}").arg(parts.join(QStringLiteral(", "))) : parts[0]);
	};
	lines("hline", c.references.horizontal);
	lines("vline", c.references.vertical);
	if (!c.references.notes.empty())
	{
		QStringList notes;
		for (auto &note : c.references.notes)
			notes << QStringLiteral("[%1, %2, %3]").arg(number(note.x), number(note.y), literal(note.text));
		args << QStringLiteral("notes = [%1]").arg(notes.join(QStringLiteral(", ")));
	}
	if (!c.colors.palette.isEmpty()) args << QStringLiteral("palette = ") + literal(c.colors.palette);
	const auto &custom = c.colors.custom;
	QStringList colors;
	if (custom.size() == 1 && custom.firstKey().isEmpty())
	{
		args << QStringLiteral("colors = ") + literal(custom.first().name());
	}
	else if (!custom.isEmpty())
	{
		for (auto it = custom.begin(); it != custom.end(); ++it)
			colors << QStringLiteral("%1: %2").arg(literal(it.key()), literal(it.value().name()));
		args << QStringLiteral("colors = {%1}").arg(colors.join(QStringLiteral(", ")));
	}
	else if (!c.colors.sequence.isEmpty())
	{
		for (auto &color : c.colors.sequence) colors << literal(color.name());
		args << QStringLiteral("colors = [%1]").arg(colors.join(QStringLiteral(", ")));
	}
}

} // namespace


void applyModelCustomization(PlotWidget *plot, const ExploreCustomization &custom)
{
	if (!custom.title.isEmpty()) plot->setTitle(custom.title);
	if (!custom.x_label.isEmpty()) plot->setXLabel(custom.x_label);
	if (!custom.y_label.isEmpty()) plot->setYLabel(custom.y_label);
	if (custom.x_min && custom.x_max) plot->setForcedXRange(*custom.x_min, *custom.x_max);
	if (custom.y_min && custom.y_max) plot->setForcedYRange(*custom.y_min, *custom.y_max);
	plot->setReferences(custom.references);
}

QString exploreSpecToScript(const ExploreSpec &spec, const QString &data)
{
	const ExplorePlotType type = spec.type;
	const bool chart3d = (type == T::FormantChart && spec.formant_pair == FormantPair::F1F2F3);
	const bool paths = (type == T::FormantChart && !chart3d && !spec.path.isEmpty());

	// Formula. A boxplot of a single variable may be set through Y alone.
	QString x = spec.x, y = spec.y;
	if (type == T::BoxPlot && x.isEmpty()) { x = y; y.clear(); }
	const bool several = !y.isEmpty() && !spec.more_y.isEmpty();
	QStringList left;
	if (!y.isEmpty())
		for (auto &name : several ? ExplorePlotter::measurements(spec) : QStringList{ y }) left << formulaName(name);
	QString formula = QStringLiteral("%1 ~ %2").arg(left.join(QStringLiteral(" + ")), formulaName(x)).trimmed();
	if (chart3d) formula += QStringLiteral(" + ") + formulaName(spec.z);

	QStringList args;
	args << literal(formula) << data;
	if (type != T::Auto) args << literal(QLatin1String(dataKind(type).name));

	const ExploreSpec defaults;
	auto applies = [type](const char *name) {
		auto *opt = findDataOption(String(name));
		return opt && opt->kinds.empty() ? true : opt && std::find(opt->kinds.begin(), opt->kinds.end(), type) != opt->kinds.end();
	};
	auto column = [&](const char *name, const QString &value) {
		if (!value.isEmpty() && (applies(name) || type == T::Auto)) args << QStringLiteral("%1 = %2").arg(QLatin1String(name), literal(value));
	};
	auto flag = [&](const char *name, bool value, bool default_value) {
		if (value != default_value && applies(name)) args << QStringLiteral("%1 = %2").arg(QLatin1String(name), value ? "true" : "false");
	};

	if (type != T::Heatmap) column("group", spec.group);
	if (!chart3d && !spec.facet.isEmpty())
	{
		if (spec.facet_rows.isEmpty()) column("facet", spec.facet);
		else args << QStringLiteral("facet = [%1, %2]").arg(literal(spec.facet), literal(spec.facet_rows));
		if (spec.free_x || spec.free_y)
			args << QStringLiteral("free_axes = \"%1\"").arg(QLatin1String(spec.free_x && spec.free_y ? "both" : spec.free_x ? "x" : "y"));
	}
	if (several) flag("same_panel", spec.same_panel, false);
	auto scale = [&](const char *name, AxisScale value) {
		if (value != AxisScale::Linear)
			args << QStringLiteral("%1 = \"%2\"").arg(QLatin1String(name), QLatin1String(value == AxisScale::Log ? "log" : "semitones"));
	};
	scale("xscale", spec.x_scale);
	scale("yscale", spec.y_scale);
	if (type == T::Heatmap ? spec.cells == eda::CellValue::Mean : (type != T::BarChart || !y.isEmpty()))
		column("pool", spec.pool);
	if (!spec.group.isEmpty()) column("style", spec.style);
	if (!paths) column("label", spec.label);
	if (paths) column("path", spec.path);
	if (spec.group.isEmpty() && !paths && !chart3d) column("color", spec.color);
	if ((type == T::Heatmap || type == T::Auto) && spec.cells != defaults.cells)
	{
		args << QStringLiteral("cells = \"%1\"").arg(spec.cells == eda::CellValue::RowPercent ? QStringLiteral("row")
		                                           : spec.cells == eda::CellValue::ColumnPercent ? QStringLiteral("column")
		                                                                                         : QStringLiteral("mean"));
		if (spec.cells == eda::CellValue::Mean) column("value", spec.value);
	}
	if (paths || type != T::FormantChart) column("series", spec.series);
	appendOrder(args, spec.order);

	switch (type)
	{
	case T::Histogram:
		if (spec.bins != 0 && spec.hist_show != QLatin1String("density") && spec.hist_show != QLatin1String("ridges")) args << QStringLiteral("bins = %1").arg(spec.bins);
		if (spec.hist_show != defaults.hist_show)
			args << QStringLiteral("show = %1").arg(literal(spec.hist_show == QLatin1String("both") ? QStringLiteral("bars+density") : spec.hist_show));
		if (spec.hist_show != QLatin1String("bars") && spec.bandwidth != defaults.bandwidth)
			args << QStringLiteral("smoothing = %1").arg(number(spec.bandwidth));
		break;
	case T::BarChart:
	case T::Means:
		if (type == T::BarChart && y.isEmpty() && !spec.group.isEmpty() && spec.bar_layout != defaults.bar_layout)
			args << QStringLiteral("bars = %1").arg(literal(spec.bar_layout == PlotWidget::BarLayout::Stack ? QStringLiteral("stack") : QStringLiteral("fill")));
		if ((type == T::Means || !y.isEmpty()) && spec.error_bar != defaults.error_bar)
		{
			const char *e = (spec.error_bar == eda::ErrorBar::SE) ? "se" : (spec.error_bar == eda::ErrorBar::SD) ? "sd" : "none";
			args << QStringLiteral("error_bars = \"%1\"").arg(QLatin1String(e));
		}
		if (type == T::Means && !spec.pool.isEmpty()) flag("tracks", spec.tracks, true);
		break;
	case T::Proportion:
		if (spec.bins != 0) args << QStringLiteral("bins = %1").arg(spec.bins);
		flag("logistic", spec.logistic, false);
		if (!spec.pool.isEmpty()) flag("tracks", spec.tracks, true);
		break;
	case T::BoxPlot:
		flag("means", spec.means, false);
		flag("points", spec.points, false);
		flag("violins", spec.violins, false);
		break;
	case T::Scatter:
	case T::FormantChart:
		if (type == T::Scatter)
		{
			flag("regression", spec.regression, false);
			flag("loess", spec.loess, false);
			if (spec.loess && spec.span != defaults.span) args << QStringLiteral("span = %1").arg(number(spec.span));
			flag("reverse", spec.formant, false);
		}
		if (paths)
		{
			if (spec.bins != 0) args << QStringLiteral("bins = %1").arg(spec.bins);
			if (spec.align != eda::TimeAlignment::Normalized)
				args << QStringLiteral("align = \"%1\"").arg(spec.align == eda::TimeAlignment::FromOnset ? "onset" : "none");
			flag("tracks", spec.tracks, false);
			if (spec.centre != defaults.centre)
				args << QStringLiteral("line = \"%1\"").arg(spec.centre.isEmpty() ? QStringLiteral("none") : spec.centre);
		}
		else flag("means", spec.means, false);
		flag("ellipses", spec.ellipses, false);
		if (spec.ellipses && spec.ellipse_level != (type == T::FormantChart ? 95 : 68))
			args << QStringLiteral("level = %1").arg(number(spec.ellipse_level / 100.0));
		if (!paths && !chart3d && spec.contours)
		{
			args << QStringLiteral("contours = true");
			if (spec.contour_levels != defaults.contour_levels)
			{
				QStringList levels;
				for (double share : spec.contour_levels) levels << number(share);
				args << QStringLiteral("contour_levels = [%1]").arg(levels.join(QStringLiteral(", ")));
			}
			if (spec.bandwidth != defaults.bandwidth) args << QStringLiteral("smoothing = %1").arg(number(spec.bandwidth));
		}
		if (!spec.show_points)
		{
			ExploreSpec typed = spec;
			typed.type = type;
			if (ExplorePlotter::canHidePoints(typed, nullptr)) args << QStringLiteral("points = false");
		}
		if (type == T::FormantChart && spec.formant_scale != FormantScale::Hz)
			args << QStringLiteral("scale = \"%1\"").arg(spec.formant_scale == FormantScale::Bark ? "bark" : "erb");
		if (chart3d && std::isfinite(spec.yaw) && std::isfinite(spec.pitch)
		    && (std::abs(spec.yaw - PlotWidget::defaultYaw3D()) > 1e-6 || std::abs(spec.pitch - PlotWidget::defaultPitch3D()) > 1e-6))
			args << QStringLiteral("rotation = [%1, %2]").arg(number(std::round(spec.yaw * 1800 / M_PI) / 10),
			                                                   number(std::round(spec.pitch * 1800 / M_PI) / 10));
		break;
	case T::Trajectory:
		if (spec.bins != 0) args << QStringLiteral("bins = %1").arg(spec.bins);
		if (spec.align != eda::TimeAlignment::AsIs)
			args << QStringLiteral("align = \"%1\"").arg(spec.align == eda::TimeAlignment::FromOnset ? "onset" : "normalized");
		flag("tracks", spec.tracks, true);
		flag("smooth", spec.smooth, true);
		if (spec.centre != defaults.centre)
			args << QStringLiteral("line = \"%1\"").arg(spec.centre.isEmpty() ? QStringLiteral("none") : spec.centre);
		break;
	default:
		break;
	}
	appendCustomization(args, spec.custom);
	if (spec.custom.facet_ncols != 0 && !spec.facet.isEmpty() && spec.facet_rows.isEmpty() && (!several || spec.same_panel))
		args << QStringLiteral("columns = %1").arg(spec.custom.facet_ncols);
	return QStringLiteral("plot(%1)").arg(args.join(QStringLiteral(", ")));
}

QString modelPlotSpecToScript(const ModelPlotSpec &spec, const QString &model, const QString &data)
{
	QStringList args;
	args << model << data;
	if (spec.kind != ModelPlotSpec::Kind::Effects)
		args << literal(QLatin1String(modelKindName(spec.kind)));
	if (spec.isEffects())
	{
		if (!spec.term2.isEmpty())
			args << QStringLiteral("term = [%1, %2]").arg(literal(spec.term), literal(spec.term2));
		else if (!spec.term.isEmpty())
			args << QStringLiteral("term = %1").arg(literal(spec.term));
		if (!spec.by.isEmpty()) args << QStringLiteral("by = %1").arg(literal(spec.by));
		if (!spec.re_form.isEmpty()) args << QStringLiteral("re_form = %1").arg(literal(spec.re_form));
		if (!spec.levels.isEmpty())
		{
			QStringList levels;
			for (auto &l : spec.levels) levels << literal(l);
			args << QStringLiteral("levels = [%1]").arg(levels.join(QStringLiteral(", ")));
		}
		if (!spec.points.isEmpty()) args << QStringLiteral("points = %1").arg(literal(spec.points));
		if (!spec.pool.isEmpty()) args << QStringLiteral("pool = %1").arg(literal(spec.pool));
		// The tab's defaults: intervals with population-level curves, not with one curve per group.
		const bool per_group = !spec.re_form.isEmpty();
		if (spec.intervals.has_value() && *spec.intervals == per_group)
			args << QStringLiteral("intervals = %1").arg(*spec.intervals ? "true" : "false");
		if (spec.legend.has_value() && !*spec.legend && !per_group)
			args << QStringLiteral("legend = false");
		if (spec.original_scale) args << QStringLiteral("scale = \"original\"");
		appendOrder(args, spec.order);
	}
	if (spec.kind == ModelPlotSpec::Kind::Posterior && !spec.coefficients.isEmpty())
	{
		QStringList coefs;
		for (auto &c : spec.coefficients) coefs << literal(c);
		args << QStringLiteral("coefficients = [%1]").arg(coefs.join(QStringLiteral(", ")));
	}
	if (spec.nsim) args << QStringLiteral("nsim = %1").arg(*spec.nsim);
	if (spec.seed) args << QStringLiteral("seed = %1").arg(*spec.seed);
	if (spec.redraw_random_effects) args << QStringLiteral("random_effects = \"unconditional\"");
	appendCustomization(args, spec.custom);
	return QStringLiteral("plot(%1)").arg(args.join(QStringLiteral(", ")));
}

void registerPlotFunctions(Runtime &rt, std::function<void(const ScriptPlot &)> view)
{
	using namespace bindings;
	rt.add_class<ScriptPlot>("Plot", rt.get_class("Object"));

	// ── Fields ──
	rt.add_field<ScriptPlot>("kind", [](const ScriptPlot &p) -> String { return p.kind; });
	rt.add_field<ScriptPlot>("formula", [](const ScriptPlot &p) -> String { return p.formula; });
	rt.add_field<ScriptPlot>("nobs", [](const ScriptPlot &p) -> intptr_t { return p.nobs; });
	rt.add_field<ScriptPlot>("missing", [](const ScriptPlot &p) -> intptr_t { return p.missing; });
	rt.add_field<ScriptPlot>("title", [](const ScriptPlot &p) -> String { return p.title; });
	rt.add_field<ScriptPlot>("xlab", [](const ScriptPlot &p) -> String { return p.xlab; });
	rt.add_field<ScriptPlot>("ylab", [](const ScriptPlot &p) -> String { return p.ylab; });
	rt.add_field<ScriptPlot>("summary", [](ScriptPlot &p) -> Handle<Dataset> {
		if (!p.summary_dataset) p.summary_dataset = summaryDataset(p.summary);
		return p.summary_dataset;
	});

	// ── plot(formula, data [, kind] [, options]) ──
	rt.add_function("plot", [](Isolate &iso, const String &formula, DataTable &data) -> Handle<ScriptPlot> {
		return dataPlot(iso, formula, data, String("auto"), nullptr);
	});
	rt.add_function("plot", [](Isolate &iso, const String &formula, DataTable &data, const String &kind) -> Handle<ScriptPlot> {
		return dataPlot(iso, formula, data, kind, nullptr);
	});
	rt.add_function("plot", [](Isolate &iso, const String &formula, DataTable &data, const Table &options) -> Handle<ScriptPlot> {
		return dataPlot(iso, formula, data, String("auto"), &options);
	});
	rt.add_function("plot", [](Isolate &iso, const String &formula, DataTable &data, const String &kind,
	                           const Table &options) -> Handle<ScriptPlot> {
		return dataPlot(iso, formula, data, kind, &options);
	});

	// ── plot(model, data [, kind] [, options]) ──
	rt.add_function("plot", [](Isolate &iso, const stats::Model &m, DataTable &data) -> Handle<ScriptPlot> {
		return modelPlot(iso, m, data, String("effects"), nullptr);
	});
	rt.add_function("plot", [](Isolate &iso, const stats::Model &m, DataTable &data, const String &kind) -> Handle<ScriptPlot> {
		return modelPlot(iso, m, data, kind, nullptr);
	});
	rt.add_function("plot", [](Isolate &iso, const stats::Model &m, DataTable &data, const Table &options) -> Handle<ScriptPlot> {
		return modelPlot(iso, m, data, String("effects"), &options);
	});
	rt.add_function("plot", [](Isolate &iso, const stats::Model &m, DataTable &data, const String &kind,
	                           const Table &options) -> Handle<ScriptPlot> {
		return modelPlot(iso, m, data, kind, &options);
	});

	// ── summarize(plot), view(plot), export_figure(plot, path [, options]) ──
	rt.add_function("summarize", [](Isolate &iso, const ScriptPlot &p) {
		iso.write_output(summaryText(p));
	});
	rt.add_function("view", [view](Isolate &iso, const ScriptPlot &p) {
		guarded(iso, [&] { view(p); return 0; });
	});
	rt.add_function("export_figure", [](Isolate &iso, const ScriptPlot &p, const String &path) {
		exportPlot(iso, p, path, nullptr);
	});
	rt.add_function("export_figure", [](Isolate &iso, const ScriptPlot &p, const String &path, const Table &options) {
		exportPlot(iso, p, path, &options);
	});
	rt.add_function("export_figure", [](Isolate &iso, const List &figures, const String &path) {
		exportPage(iso, figures, path, nullptr);
	});
	rt.add_function("export_figure", [](Isolate &iso, const List &figures, const String &path, const Table &options) {
		exportPage(iso, figures, path, &options);
	});
}

} // namespace phonometrica
