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
 * Purpose: see explore_plot.hpp. The code was moved here from AnalysisView, which now builds an ExploreSpec from its  *
 * widgets.                                                                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <set>
#include <tuple>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSet>
#include <boost/math/distributions/chi_squared.hpp>
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <phon/analysis/speech_utils.hpp>
#include <phon/application/data_table.hpp>
#include <phon/gui/explore_plot.hpp>

namespace phonometrica {

QString withUnit(const QString &name, const QString &unit)
{
	return unit.isEmpty() ? name : QStringLiteral("%1 (%2)").arg(name, unit);
}

// The least-squares line of y on x, if it is defined (at least two points, which do not share the same x).
struct FittedLine
{
	bool valid = false;
	double intercept = 0, slope = 0, r2 = 0;
};

static FittedLine fitLine(const std::vector<double> &x, const std::vector<double> &y)
{
	FittedLine line;
	size_t n = x.size();
	if (n < 2) return line;
	double sx = 0, sy = 0;
	for (size_t i = 0; i < n; i++) { sx += x[i]; sy += y[i]; }
	double mx = sx / n, my = sy / n;
	double sxy = 0, sxx = 0, syy = 0;
	for (size_t i = 0; i < n; i++) {
		double dx = x[i] - mx;
		double dy = y[i] - my;
		sxy += dx * dy;
		sxx += dx * dx;
		syy += dy * dy;
	}
	if (PlotWidget::varies(sxx, mx, n))
	{
		line.slope = sxy / sxx;
		line.intercept = my - line.slope * mx;
		line.r2 = PlotWidget::varies(syy, my, n) ? (sxy * sxy) / (sxx * syy) : 0.0;
		line.valid = true;
	}
	return line;
}

// The label of a pooled point: the most frequent one among its rows (the first in alphabetical order if several are).
static QString mostFrequentLabel(const std::map<QString, int> &counts)
{
	QString label;
	int best = 0;
	for (auto &kv : counts)
		if (kv.second > best) { label = kv.first; best = kv.second; }
	return label;
}

ExplorePlotter::ExplorePlotter(const ExploreSpec &spec, const DataTable *data, VirtualColumns virtual_columns) :
	m_spec(spec), m_data(data), m_virtual_columns(std::move(virtual_columns))
{
	// A boxplot of a single variable can be requested through either X or Y; when only Y is set, it is read as X, so
	// that the plot and the summary only handle "X alone".
	m_x = spec.x;
	m_y = spec.y;
	if (spec.type == ExplorePlotType::BoxPlot && m_x.isEmpty() && !m_y.isEmpty())
	{
		m_x = m_y;
		m_y.clear();
	}
	const auto [scalable_x, scalable_y] = scalableAxes(spec, data);
	if (scalable_x) m_x_scale = spec.x_scale;
	if (scalable_y) m_y_scale = spec.y_scale;
	m_x_value_scale = (effectiveType(spec, data) == ExplorePlotType::BoxPlot && m_y.isEmpty()) ? m_y_scale : m_x_scale;
	m_xlim = userRange(spec.custom.x_min, spec.custom.x_max, m_x_scale);
	m_ylim = userRange(spec.custom.y_min, spec.custom.y_max, m_y_scale);
	m_y_title = m_y;
}

// ── Scales of the axes ──────────────────────────────────────────────

std::pair<bool, bool> ExplorePlotter::scalableAxes(const ExploreSpec &spec, const DataTable *data)
{
	switch (effectiveType(spec, data))
	{
	case ExplorePlotType::Histogram:  return { true, false };
	case ExplorePlotType::Scatter:    return { true, true };
	case ExplorePlotType::BoxPlot:
	case ExplorePlotType::Means:
	case ExplorePlotType::Trajectory: return { false, true };
	case ExplorePlotType::Proportion: return { proportionIsNumeric(data, spec.x), false };
	default:                          return { false, false };
	}
}

std::optional<ExplorePlotter::Range> ExplorePlotter::userRange(const std::optional<double> &lo, const std::optional<double> &hi,
                                                               AxisScale scale) const
{
	if (!lo || !hi) return std::nullopt;
	if (scale != AxisScale::Log) return Range(*lo, *hi);
	const Range range(toAxisScale(scale, *lo), toAxisScale(scale, *hi));
	if (!std::isfinite(range.first) || !std::isfinite(range.second)) return std::nullopt;
	return range;
}

PlotReferences ExplorePlotter::scaledReferences(PlotReferences references, AxisScale x_scale, AxisScale y_scale)
{
	auto convert = [](double &value, AxisScale scale) {
		if (scale == AxisScale::Log) value = toAxisScale(scale, value);
		return std::isfinite(value);
	};
	std::erase_if(references.horizontal, [&](ReferenceLine &line) { return !convert(line.value, y_scale); });
	std::erase_if(references.vertical, [&](ReferenceLine &line) { return !convert(line.value, x_scale); });
	std::erase_if(references.notes, [&](PlotNote &note) { return !convert(note.x, x_scale) || !convert(note.y, y_scale); });
	return references;
}

QString ExplorePlotter::axisUnit(const QString &column, AxisScale scale) const
{
	if (scale == AxisScale::Semitones) return tr("semitones re 100 Hz");
	const intptr_t j = m_data->find_column(String(column.toUtf8().constData()));
	const String value = (j >= 0) ? m_data->get_unit(j) : String();
	const QString unit = QString::fromUtf8(value.data(), (int) value.size());
	if (scale == AxisScale::Linear) return unit;
	return unit.isEmpty() ? tr("log scale") : tr("%1, log scale").arg(unit);
}

QString ExplorePlotter::axisLabel(const QString &label, AxisScale scale) const
{
	if (!m_data || (m_data->find_column(String(label.toUtf8().constData())) < 0 && !isVirtualColumn(label))) return label;
	// A formant chart in Bark or ERB shows that unit instead of the column's.
	if (formantScale() == FormantScale::Bark) return withUnit(label, QStringLiteral("Bark"));
	if (formantScale() == FormantScale::Erb) return withUnit(label, QStringLiteral("ERB"));
	return withUnit(label, axisUnit(label, scale));
}

QString ExplorePlotter::meanText(AxisScale scale) const
{
	return scale == AxisScale::Log ? tr("Geometric mean") : tr("Mean");
}

static void addNote(QString &notes, const QString &note)
{
	if (note.isEmpty() || notes.contains(note)) return;
	notes = notes.isEmpty() ? note : notes + QLatin1Char(' ') + note;
}

void ExplorePlotter::checkScale(const QString &variable, AxisScale scale)
{
	if (scale == AxisScale::Linear || variable.isEmpty()) return;
	const intptr_t j = m_data->find_column(String(variable.toUtf8().constData()));
	const Array<String> cells = (j < 0) ? buildVirtualEdaCells(variable) : Array<String>();
	if (j < 0 && cells.empty()) return;
	intptr_t n = 0;
	for (intptr_t r = 0; r < m_data->row_count(); r++)
	{
		const double v = (j >= 0) ? m_data->get_number(r, j) : DataTable::parse_numeric_cell(cells[r].view());
		if (std::isfinite(v) && v <= 0) n++;
	}
	if (n == 0) return;
	addNote(m_note, n == 1 ? tr("One row is left out: its value of %1 is zero or negative, which this scale cannot show.").arg(variable)
	                       : tr("%1 rows are left out: their value of %2 is zero or negative, which this scale cannot show.").arg(n).arg(variable));
}

// ── Panels ──────────────────────────────────────────────────────────

QString ExplorePlotter::PanelList::name(size_t panel) const
{
	return keys(panel).join(QStringLiteral(" × "));
}

QStringList ExplorePlotter::PanelList::keys(size_t panel) const
{
	QStringList levels;
	if (!columns.empty()) levels << columns[panel % columns.size()];
	if (!rows.empty()) levels << rows[panel / columnCount()];
	return levels;
}

std::vector<size_t> ExplorePlotter::PanelList::byColumn() const
{
	std::vector<size_t> panels;
	for (size_t column = 0; column < columnCount(); column++)
		for (size_t row = 0; row < rowCount(); row++) panels.push_back(row * columnCount() + column);
	return panels;
}

ExplorePlotter::Panels::Panels(PlotWidget::FacetInnerMode mode, const PanelList &list_) : list(list_)
{
	plot.mode = mode;
	plot.cells.resize(list.count());
	for (size_t i = 0; i < plot.cells.size(); i++) plot.cells[i].label = list.name(i);
	if (!list.rows.empty())
	{
		plot.columns = int(list.columnCount());
		plot.column_labels = list.columns;
		plot.row_labels = list.rows;
	}
}

void ExplorePlotter::setLimits(Panels &panels) const
{
	const size_t columns = panels.list.columnCount();
	const bool table = !panels.list.rows.empty();
	auto limits = [&](const std::vector<Extent> &extents, const std::optional<Extent> &all, bool free, bool horizontal,
	                  const Panels::Limits &function, size_t panel) -> std::optional<Range> {
		if (extents.empty() || !function) return std::nullopt;
		Extent whole, own;
		for (size_t i = 0; i < extents.size(); i++)
		{
			whole.add(extents[i]);
			const bool same_axis = !table ? i == panel : horizontal ? i % columns == panel % columns : i / columns == panel / columns;
			if (same_axis) own.add(extents[i]);
		}
		if (all) whole = *all;
		return function(free && !own.empty() ? own : whole);
	};
	for (size_t i = 0; i < panels.plot.cells.size(); i++)
	{
		auto &cell = panels.plot.cells[i];
		cell.x_range = limits(panels.x, panels.all_x, m_spec.free_x, true, panels.x_limits, i);
		cell.y_range = limits(panels.y, panels.all_y, m_spec.free_y, false, panels.y_limits, i);
		// The limits chosen by the user are those of numeric axes.
		if (m_xlim && panels.plot.categories.empty()) cell.x_range = m_xlim;
		if (m_ylim) cell.y_range = m_ylim;
	}
}

void ExplorePlotter::showPanels(Panels panels)
{
	setLimits(panels);
	if (m_part)
	{
		panels.plot.x_label = axisLabel(panels.plot.x_label, m_x_scale);
		panels.plot.y_label = axisLabel(panels.plot.y_label, m_y_scale);
		m_panels = std::move(panels);
		return;
	}
	m_plot->setFacetedData(std::move(panels.plot));
	applyCustomization();
}

void ExplorePlotter::applyCustomization()
{
	const auto &custom = m_spec.custom;
	if (!custom.title.isEmpty()) m_plot->setTitle(custom.title);
	if (!custom.x_label.isEmpty()) m_plot->setXLabel(custom.x_label);
	if (!custom.y_label.isEmpty()) m_plot->setYLabel(custom.y_label);
	if (m_xlim) m_plot->setForcedXRange(m_xlim->first, m_xlim->second);
	else m_plot->clearForcedXRange();
	if (m_ylim) m_plot->setForcedYRange(m_ylim->first, m_ylim->second);
	else m_plot->clearForcedYRange();
	m_plot->setFacetNColsOverride(custom.facet_ncols);
}

bool ExplorePlotter::isVirtualColumn(const QString &name)
{
	return name == QStringLiteral("(fitted)")
	    || name == QStringLiteral("(residuals)")
	    || name == QStringLiteral("(scaled residuals)");
}

Array<String> ExplorePlotter::buildVirtualEdaCells(const QString &name) const
{
	return m_virtual_columns ? m_virtual_columns(name) : Array<String>();
}

bool ExplorePlotter::columnIsNumeric(const DataTable *dt, const String &col_name)
{
	if (!dt) return false;
	intptr_t nc = dt->column_count();
	intptr_t col = -1;
	for (intptr_t j = 0; j < nc; j++) {
		if (dt->get_header(j) == col_name) { col = j; break; }
	}
	if (col < 0) return false;

	// The rule of the models: a column is numeric if all its cells are numbers or missing values. Reading the number
	// first avoids converting each cell to text.
	intptr_t nr = dt->row_count();
	bool found = false;
	for (intptr_t r = 0; r < nr; r++)
	{
		if (!std::isnan(dt->get_number(r, col))) {
			found = true;
			continue;
		}
		auto val = dt->get_cell(r, col);
		if (!DataTable::is_missing_value_token(val.view())) return false;
	}
	return found;
}

bool ExplorePlotter::isColumnNumeric(const String &col_name) const
{
	// Virtual model columns are always numeric.
	if (isVirtualColumn(QString::fromUtf8(col_name.data(), (int) col_name.size()))) return true;
	return columnIsNumeric(m_data, col_name);
}

FormantScale ExplorePlotter::formantScale() const
{
	return (m_spec.type == ExplorePlotType::FormantChart) ? m_spec.formant_scale : FormantScale::Hz;
}

bool ExplorePlotter::hasSeries() const
{
	// Tracks and alignment need series: a Series column, or the matches of a concordance in long layout.
	return !m_spec.series.isEmpty() || (m_data && m_data->row_count() > 0 && m_data->row_series(0) >= 0);
}

intptr_t ExplorePlotter::drawnRowCount() const
{
	if (!m_data || m_drawn_type == ExplorePlotType::Auto) return 0;
	const DataTable *dt = m_data;
	auto find = [dt](const QString &name) -> intptr_t {
		return name.isEmpty() ? -1 : dt->find_column(String(name.toUtf8().constData()));
	};
	const String x_name(m_x.toUtf8().constData()), y_name(m_y.toUtf8().constData());
	bool x_numeric, y_numeric;
	edaNumericTypes(m_spec.type, x_name, !m_y.isEmpty(), y_name, x_numeric, y_numeric);

	std::vector<intptr_t> text_cols, number_cols;
	auto use = [&](const QString &name, bool numeric) -> bool {
		intptr_t j = find(name);
		if (j < 0) return false;
		(numeric ? number_cols : text_cols).push_back(j);
		return true;
	};
	if (!use(m_x, x_numeric)) return 0;   // a virtual column: not counted
	// With several measurements, the rows that have at least one of them.
	std::vector<intptr_t> measured;
	if (hasSeveralMeasurements())
	{
		for (auto &name : measurements(m_spec)) if (intptr_t j = find(name); j >= 0) measured.push_back(j);
		if (measured.empty()) return 0;
	}
	else if (!m_y.isEmpty() && !use(m_y, y_numeric)) return 0;
	if (m_ctl.z_combo) use(m_spec.z, true);
	if (m_ctl.group_combo) use(m_spec.group, false);
	if (m_ctl.facet_combo) use(m_spec.facet, false);
	if (m_ctl.facet_rows_combo) use(m_spec.facet_rows, false);
	if (m_ctl.pool_combo) use(m_spec.pool, false);
	if (m_ctl.style_combo) use(m_spec.style, false);
	if (m_ctl.label_combo) use(m_spec.label, false);
	if (m_ctl.color_combo && colorColumn(m_drawn_type) >= 0) use(m_spec.color, true);
	if (m_drawn_type == ExplorePlotType::Heatmap && valueColumn() >= 0) use(m_spec.value, true);
	if (m_ctl.path_combo) use(m_spec.path, isColumnNumeric(String(m_spec.path.toUtf8().constData())));

	intptr_t count = 0;
	const intptr_t x_col = find(m_x), y_col = find(m_y);
	for (intptr_t r = 0; r < dt->row_count(); r++)
	{
		bool ok = true;
		for (intptr_t j : text_cols)
			if (dt->get_cell(r, j).empty()) { ok = false; break; }
		for (intptr_t j : number_cols)
		{
			const AxisScale scale = (j == x_col) ? m_x_value_scale : (j == y_col) ? m_y_scale : AxisScale::Linear;
			if (ok && !std::isfinite(toAxisScale(scale, dt->get_number(r, j)))) ok = false;
		}
		if (ok && !measured.empty())
			ok = std::any_of(measured.begin(), measured.end(), [&](intptr_t j) {
				return std::isfinite(toAxisScale(m_y_scale, dt->get_number(r, j)));
			});
		if (ok) count++;
	}
	return count;
}

Handle<Dataset> summaryDataset(const ExploreSummary &table)
{
	const intptr_t nrow = (intptr_t) table.rows.size();
	auto ds = Dataset::create_empty(nrow);
	QSet<QString> used;
	for (int j = 0; j < table.headers.size(); j++)
	{
		// Column names must be unique.
		QString name = table.headers[j].isEmpty() ? QStringLiteral("V%1").arg(j + 1) : table.headers[j];
		for (int n = 2; used.contains(name); n++)
			name = QStringLiteral("%1 (%2)").arg(table.headers[j]).arg(n);
		used.insert(name);

		auto cell = [&](intptr_t i) -> QString {
			const auto &row = table.rows[size_t(i)];
			return (j < row.size()) ? row[j] : QString();
		};
		// Statistics are numbers; "—" (not computable) is a missing value. Key columns, and columns with text, are text.
		bool numeric = j >= table.key_count;
		std::vector<double> numbers((size_t) nrow, std::nan(""));
		for (intptr_t i = 0; numeric && i < nrow; i++)
		{
			QString s = cell(i).trimmed();
			if (s.isEmpty() || s == QStringLiteral("—")) continue;
			if (s.endsWith(QLatin1Char('%'))) s.chop(1);
			bool ok = false;
			double d = s.toDouble(&ok);
			if (ok) numbers[size_t(i)] = d;
			else numeric = false;
		}
		if (numeric)
		{
			ds->add_numeric_column(String(name.toUtf8().constData()), numbers);
		}
		else
		{
			std::vector<String> texts;
			for (intptr_t i = 0; i < nrow; i++) texts.push_back(String(cell(i).toUtf8().constData()));
			ds->add_text_column(String(name.toUtf8().constData()), texts);
		}
	}
	ds->set_label(String("plot summary"), false);
	return ds;
}

ExploreSummary ExplorePlotter::summary() const
{
	ExploreSummary result;
	computeSummary(result);
	return result;
}

bool ExplorePlotter::proportionIsNumeric(const DataTable *data, const QString &x)
{
	const String name(x.toUtf8().constData());
	return isVirtualColumn(x) || (columnIsNumeric(data, name) && !columnIsBinary(data, name));
}

bool ExplorePlotter::columnIsBinary(const DataTable *data, const String &col_name)
{
	QString qname = QString::fromUtf8(col_name.data(), (int)col_name.size());
	if (isVirtualColumn(qname) || !data) return false;
	auto *dt = data;
	intptr_t nc = dt->column_count();
	intptr_t col = -1;
	for (intptr_t j = 0; j < nc; j++) {
		if (dt->get_header(j) == col_name) { col = j; break; }
	}
	if (col < 0) return false;

	// Unlike isColumnNumeric, scan every row: a single 2 makes the column a count, not a binary factor.
	intptr_t nr = dt->row_count();
	bool any = false;
	for (intptr_t r = 0; r < nr; r++)
	{
		auto val = dt->get_cell(r, col);
		if (val.empty() || val == "nan" || val == "NaN" || val == "NA") continue;
		double d = dt->get_number(r, col);   // as stored: a concordance rounds its cells for display
		if (std::isnan(d) || (d != 0.0 && d != 1.0)) return false;
		any = true;
	}
	return any;
}

void ExplorePlotter::edaNumericTypes(ExplorePlotType ptype, const String &x_name, bool has_y, const String &y_name,
                                   bool &x_numeric, bool &y_numeric) const
{
	x_numeric = isColumnNumeric(x_name);
	y_numeric = has_y && isColumnNumeric(y_name);

	// Slots in which the plot type needs a categorical variable. Auto keeps reading 0/1 columns as numeric: it
	// infers the plot from the variable types, so a binary X with a numeric Y stays a scatter plot. A boxplot of
	// X alone plots X's values, so X is only categorical there when Y is set.
	bool x_cat_slot = false, y_cat_slot = false;
	switch (ptype)
	{
	case ExplorePlotType::BarChart:   x_cat_slot = true; break;
	case ExplorePlotType::BoxPlot:    x_cat_slot = has_y; break;
	case ExplorePlotType::Proportion: x_cat_slot = has_y; break;
	case ExplorePlotType::Means:      x_cat_slot = has_y; break;
	case ExplorePlotType::Heatmap:    x_cat_slot = has_y; y_cat_slot = has_y; break;
	default: break;
	}
	if (x_numeric && x_cat_slot && isColumnBinary(x_name)) x_numeric = false;
	if (y_numeric && y_cat_slot && isColumnBinary(y_name)) y_numeric = false;
}

std::vector<QString> ExplorePlotter::chosenOrder(const QString &variable, const std::vector<QString> &values) const
{
	if (m_levels.contains(variable)) return m_levels[variable];
	if (!m_spec.order.contains(variable)) return {};
	std::vector<QString> levels;
	QSet<QString> seen;
	for (auto &value : values)
	{
		if (seen.contains(value)) continue;
		seen.insert(value);
		levels.push_back(value);
	}
	return arrange(variable, levels);
}

// Number the levels again after `labels`, their labels, were arranged in another order.
static void arrangeIndexed(const LevelOrders &orders, const QString &variable, std::vector<int> &index, std::vector<QString> &labels)
{
	auto it = orders.find(variable);
	if (it == orders.end()) return;
	const auto positions = levelPositions(*it, labels);
	std::vector<int> rank(labels.size());
	for (size_t i = 0; i < positions.size(); i++) rank[positions[i]] = int(i);
	for (int &i : index)
		if (i >= 0) i = rank[size_t(i)];
	labels = permuted(labels, positions);
}

void ExplorePlotter::indexLevels(const QString &variable, const std::function<String(intptr_t)> &cell,
                                 const std::vector<bool> &used, std::vector<int> &index, std::vector<QString> &labels) const
{
	const intptr_t nr = m_data->row_count();
	std::map<QString, int> seen;
	index.assign(size_t(nr), -1);
	for (intptr_t r = 0; r < nr; r++)
	{
		if (!used.empty() && !used[size_t(r)]) continue;
		String value = cell(r);
		if (value.empty()) continue;
		auto q = QString::fromUtf8(value.data(), (int) value.size());
		auto it = seen.find(q);
		if (it == seen.end()) {
			it = seen.emplace(q, (int) labels.size()).first;
			labels.push_back(q);
		}
		index[size_t(r)] = it->second;
	}
	if (m_levels.contains(variable))
	{
		// The levels of the whole plot. A row whose level is not among them cannot be drawn.
		const auto &all = m_levels[variable];
		std::vector<int> position;
		for (auto &label : labels)
		{
			const auto it = std::find(all.begin(), all.end(), label);
			position.push_back(it == all.end() ? -1 : int(it - all.begin()));
		}
		for (int &i : index)
			if (i >= 0) i = position[size_t(i)];
		labels = all;
		return;
	}
	arrangeIndexed(m_spec.order, variable, index, labels);
}

int ExplorePlotter::indexPanels(const EdaColumns &cols, const std::vector<bool> &used, std::vector<int> &index,
                                PanelList &list) const
{
	index.clear();
	list = PanelList();
	if (cols.facet < 0) return 1;
	indexLevels(m_spec.facet, [&](intptr_t r) { return m_data->get_cell(r, cols.facet); }, used, index, list.columns);
	if (cols.facet_rows >= 0)
	{
		std::vector<int> row;
		indexLevels(m_spec.facet_rows, [&](intptr_t r) { return m_data->get_cell(r, cols.facet_rows); }, used, row, list.rows);
		for (size_t r = 0; r < index.size(); r++)
			index[r] = (index[r] >= 0 && row[r] >= 0) ? row[r] * int(list.columns.size()) + index[r] : -1;
	}
	return int(list.columns.size() * std::max<size_t>(list.rows.size(), 1));
}

void ExplorePlotter::indexCurves(const EdaColumns &cols, const std::vector<bool> &used, std::vector<int> &index,
                                 EdaLevels &out) const
{
	index.clear();
	out.curves.clear();
	if (cols.group < 0)
	{
		out.curves.push_back({});
		return;
	}
	indexLevels(m_spec.group, [&](intptr_t r) { return m_data->get_cell(r, cols.group); }, used, index, out.group_levels);
	if (cols.style < 0)
	{
		for (size_t g = 0; g < out.group_levels.size(); g++) out.curves.push_back({ int(g), -1 });
		return;
	}

	// One curve per combination of a group and a style that exists in the data: groups first, then styles.
	std::vector<int> style;
	indexLevels(m_spec.style, [&](intptr_t r) { return m_data->get_cell(r, cols.style); }, used, style, out.style_levels);
	std::map<std::pair<int, int>, int> combinations;
	for (size_t r = 0; r < index.size(); r++)
		if (index[r] >= 0 && style[r] >= 0) combinations[{ index[r], style[r] }] = 0;
	for (auto &[key, position] : combinations)
	{
		position = int(out.curves.size());
		out.curves.push_back({ key.first, key.second });
	}
	for (size_t r = 0; r < index.size(); r++)
		index[r] = (index[r] >= 0 && style[r] >= 0) ? combinations[{ index[r], style[r] }] : -1;
}

ExplorePlotter::EdaColumns ExplorePlotter::edaColumns(ExplorePlotType type) const
{
	auto find = [this](const QString &name) -> intptr_t {
		return name.isEmpty() ? -1 : m_data->find_column(String(name.toUtf8().constData()));
	};
	EdaColumns cols;
	cols.group = find(m_spec.group);
	cols.facet = find(m_spec.facet);
	if (cols.facet >= 0) cols.facet_rows = find(m_spec.facet_rows);
	const bool lines = type == ExplorePlotType::Means || type == ExplorePlotType::Proportion
	                || type == ExplorePlotType::Trajectory || type == ExplorePlotType::FormantChart;   // its paths
	if (lines && cols.group >= 0) cols.style = find(m_spec.style);
	// There is nothing to average in bars of counts.
	if (lines || type == ExplorePlotType::BoxPlot || (type == ExplorePlotType::BarChart && !m_y.isEmpty()))
		cols.pool = find(m_spec.pool);
	if (type == ExplorePlotType::Heatmap && m_spec.cells == eda::CellValue::Mean)
		cols.pool = find(m_spec.pool);
	cols.color = colorColumn(type);
	return cols;
}

intptr_t ExplorePlotter::colorColumn(ExplorePlotType type) const
{
	if (!m_data || m_spec.color.isEmpty()) return -1;
	auto find = [this](const QString &name) -> intptr_t {
		return name.isEmpty() ? -1 : m_data->find_column(String(name.toUtf8().constData()));
	};
	// The colors are those of the groups if there are some.
	if (find(m_spec.group) >= 0) return -1;
	switch (type)
	{
	case ExplorePlotType::Scatter:
		break;
	case ExplorePlotType::FormantChart:
		if (m_spec.formant_pair == FormantPair::F1F2F3 || pathColumn() >= 0) return -1;
		break;
	case ExplorePlotType::Trajectory:
		// The colors are those of the tracks.
		if (!m_spec.tracks || (!hasSeries() && find(m_spec.pool) < 0)) return -1;
		break;
	default:
		return -1;
	}
	return find(m_spec.color);
}

intptr_t ExplorePlotter::valueColumn() const
{
	if (!m_data || m_spec.cells != eda::CellValue::Mean || m_spec.value.isEmpty()) return -1;
	return m_data->find_column(String(m_spec.value.toUtf8().constData()));
}

QString ExplorePlotter::nameWithUnit(const QString &name) const
{
	const intptr_t j = m_data->find_column(String(name.toUtf8().constData()));
	const String unit = (j >= 0) ? m_data->get_unit(j) : String();
	return unit.empty() ? name : withUnit(name, QString::fromUtf8(unit.data(), (int) unit.size()));
}

void ExplorePlotter::setColorScale(double lo, double hi, const QString &label, PlotWidget::ColorScale::Kind kind, bool from_zero)
{
	PlotWidget::ColorScale scale;
	scale.lo = lo;
	scale.hi = hi;
	if (m_spec.custom.color_min && m_spec.custom.color_max)
	{
		scale.lo = *m_spec.custom.color_min;
		scale.hi = *m_spec.custom.color_max;
	}
	scale.label = label;
	scale.kind = kind;
	scale.from_zero = from_zero;
	m_plot->setColorScale(scale);
}

QString ExplorePlotter::edaPoolText(const EdaLevels &levels) const
{
	const size_t n = levels.pool_levels.size();
	return (n == 1) ? tr("1 level of %1").arg(m_spec.pool) : tr("%1 levels of %2").arg(n).arg(m_spec.pool);
}

QString ExplorePlotter::edaUnitLabel(const EdaLevels &levels, int unit, const EdaCurve &curve) const
{
	QStringList parts;
	auto add = [&](const QString &variable, const std::vector<QString> &names, int i) {
		if (i >= 0 && i < (int) names.size()) parts << QStringLiteral("%1: %2").arg(variable, names[size_t(i)]);
	};
	add(m_spec.pool, levels.pool_levels, unit);
	add(m_spec.group, levels.group_levels, curve.group);
	add(m_spec.style, levels.style_levels, curve.style);
	return parts.join(QStringLiteral("\n"));
}

QString ExplorePlotter::edaTrackLabel(const EdaLevels &levels, intptr_t row, const EdaCurve &curve) const
{
	const DataTable *dt = m_data;
	auto text = [](const String &v) { return QString::fromUtf8(v.data(), (int) v.size()); };
	const intptr_t s_col = m_spec.series.isEmpty() ? -1 : dt->find_column(String(m_spec.series.toUtf8().constData()));
	const intptr_t file_col = dt->find_column(String("File"));
	const intptr_t start_col = dt->find_column(String("Start time"));
	QStringList parts;
	if (s_col >= 0)
		parts << QStringLiteral("%1: %2").arg(m_spec.series, text(dt->get_cell(row, s_col)));
	else if (file_col >= 0)
	{
		QString where = QFileInfo(text(dt->get_cell(row, file_col))).fileName();
		if (start_col >= 0)
		{
			String unit = dt->get_unit(start_col);
			where += QStringLiteral(" @ ") + text(dt->get_cell(row, start_col));
			if (!unit.empty()) where += QStringLiteral(" ") + text(unit);
		}
		parts << where;
	}
	const QString group = edaUnitLabel(levels, -1, curve);
	if (!group.isEmpty()) parts << group;
	return parts.join(QStringLiteral("\n"));
}

void ExplorePlotter::checkStyleCount(const EdaLevels &levels)
{
	const int n = (int) levels.style_levels.size();
	if (n > PlotWidget::styleCount())
		m_note = tr("%1 has %2 levels, but only %3 types of lines are available: some of them are used twice. Consider "
		            "using Facet for this variable instead of Style.").arg(m_spec.style).arg(n).arg(PlotWidget::styleCount());
}

ExplorePlotter::EdaTrajectoryData ExplorePlotter::computeEdaTrajectories(const std::function<double(intptr_t)> &xn,
                                                                     const std::function<double(intptr_t)> &yn,
                                                                     const EdaColumns &cols) const
{
	EdaTrajectoryData out;
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count();

	eda::TrajectoryInput in;
	in.x.resize(size_t(nr));
	in.y.resize(size_t(nr));
	std::vector<bool> used(size_t(nr), true);
	for (intptr_t r = 0; r < nr; r++)
	{
		in.x[size_t(r)] = xn(r);
		in.y[size_t(r)] = yn(r);
		if (!std::isfinite(in.x[size_t(r)]) || !std::isfinite(in.y[size_t(r)])) used[size_t(r)] = false;
		for (intptr_t c : { cols.group, cols.facet, cols.facet_rows, cols.style, cols.pool })
			if (c >= 0 && dt->get_cell(r, c).empty()) used[size_t(r)] = false;
	}
	if (cols.color >= 0)
	{
		out.colors.resize(size_t(nr));
		for (intptr_t r = 0; r < nr; r++)
		{
			out.colors[size_t(r)] = dt->get_number(r, cols.color);
			if (std::isfinite(out.colors[size_t(r)])) continue;
			used[size_t(r)] = false;
			in.x[size_t(r)] = std::nan("");   // left out
		}
	}

	indexCurves(cols, (cols.style >= 0) ? used : std::vector<bool>(), in.group, out);
	in.group_count = (int) out.curves.size();
	in.facet_count = indexPanels(cols, {}, in.facet, out.panels);   // every panel, even if it is empty
	if (cols.pool >= 0)
		indexLevels(m_spec.pool, [&](intptr_t r) { return dt->get_cell(r, cols.pool); }, used, in.unit, out.pool_levels);

	in.series = seriesIds(true);
	if (cols.color >= 0 && cols.pool >= 0)
	{
		// The value of a unit is the mean of those of its tracks, as in its mean track.
		std::map<std::tuple<int, int, intptr_t>, std::pair<double, int>> tracks;   // facet, unit, series (or row)
		for (intptr_t r = 0; r < nr; r++)
		{
			const int f = in.facet.empty() ? 0 : in.facet[size_t(r)], u = in.unit[size_t(r)];
			if (!used[size_t(r)] || f < 0 || u < 0) continue;
			auto &track = tracks[{ f, u, in.series.empty() ? r : in.series[size_t(r)] }];
			track.first += out.colors[size_t(r)];
			track.second++;
		}
		out.unit_colors.resize(size_t(in.facet_count));
		std::map<std::pair<int, int>, int> counts;
		for (auto &[key, track] : tracks)
		{
			const auto [f, u, s] = key;
			auto &mean = out.unit_colors[size_t(f)][u];
			mean += (track.first / track.second - mean) / ++counts[{ f, u }];
		}
	}

	eda::TrajectoryOptions opt;
	opt.alignment = m_spec.align;
	opt.bins = m_spec.bins;
	if (m_spec.centre == QLatin1String("median"))
		opt.statistic = eda::TrajectoryStatistic::Median;
	out.result = eda::compute_trajectories(in, opt);
	return out;
}

double ExplorePlotter::EdaTrajectoryData::colorOf(const eda::TrajectoryTrace &trace, size_t facet) const
{
	if (colors.empty()) return std::nan("");
	if (trace.unit >= 0 && facet < unit_colors.size())
	{
		auto it = unit_colors[facet].find(trace.unit);
		return it == unit_colors[facet].end() ? std::nan("") : it->second;
	}
	double sum = 0;
	for (intptr_t r : trace.rows) sum += colors[size_t(r)];
	return trace.rows.empty() ? std::nan("") : sum / double(trace.rows.size());
}

double ExplorePlotter::EdaTableData::value(const eda::TableCell &cell, eda::CellValue kind) const
{
	if (cell.n == 0) return std::nan("");
	return (kind == eda::CellValue::Mean && percent) ? 100.0 * cell.mean : cell.value(kind);
}

ExplorePlotter::EdaTableData ExplorePlotter::computeEdaTable(const std::function<String(intptr_t)> &xc,
                                                             const std::function<String(intptr_t)> &yc,
                                                             const EdaColumns &cols) const
{
	EdaTableData out;
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count(), v_col = valueColumn();
	eda::TableInput in;
	std::vector<bool> used(size_t(nr), true);
	if (v_col >= 0) in.value.resize(size_t(nr));
	for (intptr_t r = 0; r < nr; r++)
	{
		if (xc(r).empty() || yc(r).empty()) used[size_t(r)] = false;
		for (intptr_t c : { cols.facet, cols.facet_rows, cols.pool })
			if (c >= 0 && dt->get_cell(r, c).empty()) used[size_t(r)] = false;
		if (v_col < 0) continue;
		in.value[size_t(r)] = dt->get_number(r, v_col);
		if (!std::isfinite(in.value[size_t(r)])) used[size_t(r)] = false;
	}
	indexLevels(m_x, xc, used, in.column, out.columns);
	indexLevels(m_y, yc, used, in.row, out.rows);
	in.column_count = (int) out.columns.size();
	in.row_count = (int) out.rows.size();
	in.facet_count = indexPanels(cols, {}, in.facet, out.panels);   // every panel, even if it is empty
	if (cols.pool >= 0)
		indexLevels(m_spec.pool, [&](intptr_t r) { return dt->get_cell(r, cols.pool); }, used, in.unit, out.pool_levels);
	out.percent = v_col >= 0 && columnIsBinary(dt, String(m_spec.value.toUtf8().constData()));
	out.result = eda::compute_table(in);
	return out;
}

std::vector<intptr_t> ExplorePlotter::seriesIds(bool use_column) const
{
	// Series: a column chosen by the user (each distinct value is a track), or else the matches of a concordance
	// in long layout. Without either, there are no tracks.
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count();
	std::vector<intptr_t> series;
	const intptr_t s_col = (use_column && !m_spec.series.isEmpty())
	                       ? dt->find_column(String(m_spec.series.toUtf8().constData())) : -1;
	if (s_col >= 0)
	{
		std::map<QString, intptr_t> ids;
		series.resize(size_t(nr));
		for (intptr_t r = 0; r < nr; r++)
		{
			// Rows without a series value share one id, as a track of their own.
			const String v = dt->get_cell(r, s_col);
			series[size_t(r)] = ids.emplace(QString::fromUtf8(v.data(), (int) v.size()), (intptr_t) ids.size()).first->second;
		}
	}
	else if (nr > 0 && dt->row_series(0) >= 0)
	{
		series.resize(size_t(nr));
		for (intptr_t r = 0; r < nr; r++) series[size_t(r)] = dt->row_series(r);
	}
	return series;
}

intptr_t ExplorePlotter::pathColumn() const
{
	if (!m_data || m_spec.type != ExplorePlotType::FormantChart || m_spec.formant_pair == FormantPair::F1F2F3
	    || m_spec.path.isEmpty())
		return -1;
	return m_data->find_column(String(m_spec.path.toUtf8().constData()));
}

ExplorePlotType ExplorePlotter::effectiveType(const ExploreSpec &spec, const DataTable *data)
{
	if (spec.type != ExplorePlotType::Auto) return spec.type;
	auto numeric = [data](const QString &name) {
		return isVirtualColumn(name) || columnIsNumeric(data, String(name.toUtf8().constData()));
	};
	const QString &x = spec.x, &y = spec.y;
	if (x.isEmpty() || !data) return ExplorePlotType::Auto;
	if (y.isEmpty()) return numeric(x) ? ExplorePlotType::Histogram : ExplorePlotType::BarChart;
	if (numeric(y)) return numeric(x) ? ExplorePlotType::Scatter : ExplorePlotType::BoxPlot;
	return numeric(x) ? ExplorePlotType::Auto : ExplorePlotType::Heatmap;
}

void ExplorePlotter::cleanOptions(ExploreSpec &spec, const DataTable *data)
{
	// The colors: those of the groups, or those of a scale over the values of a variable. Without groups, there are no
	// means and no ellipses.
	const auto type = effectiveType(spec, data);
	const bool chart = type == ExplorePlotType::Scatter || type == ExplorePlotType::FormantChart;
	if ((!chart && type != ExplorePlotType::Trajectory) || !spec.group.isEmpty()
	    || (type == ExplorePlotType::FormantChart && (!spec.path.isEmpty() || spec.formant_pair == FormantPair::F1F2F3)))
		spec.color.clear();
	if (!spec.color.isEmpty())
	{
		spec.means = false;
		spec.ellipses = false;
	}
	if (type != ExplorePlotType::Heatmap) spec.cells = eda::CellValue::Count;
	if (spec.cells != eda::CellValue::Mean) spec.value.clear();
	if (type == ExplorePlotType::Heatmap && spec.cells != eda::CellValue::Mean) spec.pool.clear();
	if (type != ExplorePlotType::Heatmap && spec.color.isEmpty())
	{
		spec.custom.color_min.reset();
		spec.custom.color_max.reset();
	}

	// The names of the rows of ridgelines are not numbers.
	if (isRidges(spec, data))
	{
		spec.custom.y_min.reset();
		spec.custom.y_max.reset();
	}

	// The contours, and the points, which can be hidden if there is something else to show.
	if (!chart || (type == ExplorePlotType::FormantChart && (!spec.path.isEmpty() || spec.formant_pair == FormantPair::F1F2F3)))
		spec.contours = false;
	if (!canHidePoints(spec, data)) spec.show_points = true;

	// The scales of the axes, the measurements and the panels.
	const auto [scalable_x, scalable_y] = scalableAxes(spec, data);
	if (!scalable_x) spec.x_scale = AxisScale::Linear;
	if (!scalable_y) spec.y_scale = AxisScale::Linear;
	if (!acceptsMeasurements(type) || spec.x.isEmpty() || spec.y.isEmpty()) spec.more_y.clear();
	else spec.more_y = measurements(spec).mid(1);
	if (!canSharePanel(spec, data)) spec.same_panel = false;
	const bool measurement_rows = !spec.more_y.isEmpty() && !spec.same_panel;
	const bool has_facets = !spec.facet.isEmpty()
	                        && !(type == ExplorePlotType::FormantChart && spec.formant_pair == FormantPair::F1F2F3);
	if (!has_facets || measurement_rows || spec.facet_rows == spec.facet) spec.facet_rows.clear();
	if (!has_facets || measurement_rows || type == ExplorePlotType::Heatmap) spec.free_x = spec.free_y = false;
	if (measurement_rows)
	{
		spec.custom.y_min.reset();
		spec.custom.y_max.reset();
		const QStringList names = measurements(spec);
		spec.custom.y_ranges.removeIf([&names](auto it) { return !names.contains(it.key()); });
	}
	else spec.custom.y_ranges.clear();

	if (spec.type == ExplorePlotType::Proportion && !proportionIsNumeric(data, spec.x))
	{
		spec.bins = 0;
		spec.logistic = false;
	}
	if (spec.type != ExplorePlotType::FormantChart) return;
	const ExploreSpec defaults;
	if (spec.formant_pair == FormantPair::F1F2F3) spec.path.clear();
	const bool categorical = !spec.path.isEmpty() && !columnIsNumeric(data, String(spec.path.toUtf8().constData()));
	if (spec.path.isEmpty() || categorical)
	{
		spec.series.clear();
		spec.bins = defaults.bins;
		spec.align = eda::TimeAlignment::Normalized;
	}
	if (spec.path.isEmpty()) spec.centre = defaults.centre;
	const bool series = !spec.series.isEmpty() || (data && data->row_count() > 0 && data->row_series(0) >= 0);
	if (!series) spec.align = eda::TimeAlignment::Normalized;
	if (spec.path.isEmpty() || (spec.pool.isEmpty() && (categorical || !series))) spec.tracks = false;
	if (!spec.path.isEmpty())
	{
		spec.label.clear();
		spec.means = false;
	}
}

ExplorePlotter::EdaPathData ExplorePlotter::computeEdaPaths(const std::function<double(intptr_t)> &xn,
                                                           const std::function<double(intptr_t)> &yn,
                                                           const EdaColumns &cols) const
{
	EdaPathData out;
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count();
	const intptr_t p_col = pathColumn();
	out.categorical = !columnIsNumeric(dt, String(m_spec.path.toUtf8().constData()));

	eda::PathInput in;
	in.categorical = out.categorical;
	in.time.assign(size_t(nr), std::nan(""));
	in.x.resize(size_t(nr));
	in.y.resize(size_t(nr));
	auto combination = [&](intptr_t r) {
		std::vector<std::string> key;
		for (intptr_t c : { cols.group, cols.facet, cols.facet_rows, cols.style, cols.pool })
		{
			const String v = (c >= 0) ? dt->get_cell(r, c) : String();
			key.emplace_back(v.data(), (size_t) v.size());
		}
		return key;
	};
	std::set<std::vector<std::string>> combinations;   // those that have at least one value
	std::vector<bool> candidate(size_t(nr), true);
	for (intptr_t r = 0; r < nr; r++)
	{
		const size_t i = size_t(r);
		in.x[i] = xn(r);
		in.y[i] = yn(r);
		if (!out.categorical) in.time[i] = dt->get_number(r, p_col);
		if (out.categorical ? dt->get_cell(r, p_col).empty() : !std::isfinite(in.time[i])) candidate[i] = false;
		for (intptr_t c : { cols.group, cols.facet, cols.facet_rows, cols.style, cols.pool })
			if (c >= 0 && dt->get_cell(r, c).empty()) candidate[i] = false;
		if (candidate[i] && std::isfinite(in.x[i]) && std::isfinite(in.y[i]))
		{
			out.rows.push_back(r);
			combinations.insert(combination(r));
		}
	}
	// The measurements without both formants are kept if their group is drawn: they have a time, which counts in the
	// alignment of the tracks.
	std::vector<bool> used = candidate;
	for (intptr_t r = 0; r < nr; r++)
		if (used[size_t(r)] && (!std::isfinite(in.x[size_t(r)]) || !std::isfinite(in.y[size_t(r)])))
			used[size_t(r)] = !out.categorical && combinations.count(combination(r)) > 0;

	if (out.categorical)
	{
		std::vector<int> level;
		indexLevels(m_spec.path, [&](intptr_t r) { return dt->get_cell(r, p_col); }, used, level, out.path_levels);
		for (size_t i = 0; i < level.size(); i++)
			if (level[i] >= 0) in.time[i] = level[i];
	}
	indexCurves(cols, used, in.group, out);
	in.group_count = (int) out.curves.size();
	in.facet_count = indexPanels(cols, used, in.facet, out.panels);
	if (cols.pool >= 0)
		indexLevels(m_spec.pool, [&](intptr_t r) { return dt->get_cell(r, cols.pool); }, used, in.unit, out.pool_levels);
	in.series = seriesIds(!out.categorical);

	eda::TrajectoryOptions opt;
	opt.alignment = m_spec.align;
	opt.bins = m_spec.bins;
	if (m_spec.centre == QLatin1String("median"))
		opt.statistic = eda::TrajectoryStatistic::Median;
	out.result = eda::compute_paths(in, opt);
	return out;
}

ExplorePlotter::EdaBarData ExplorePlotter::computeEdaBars(const std::function<String(intptr_t)> &xc,
                                                     const std::function<double(intptr_t)> *yn,
                                                     const EdaColumns &cols) const
{
	EdaBarData out;
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count();

	eda::BarInput in;
	if (yn)
	{
		in.y.resize(size_t(nr));
		for (intptr_t r = 0; r < nr; r++)
		{
			double d = (*yn)(r);
			in.y[size_t(r)] = std::isfinite(d) ? d : std::nan("");
		}
	}

	// Rows that are drawn: a value for X, and for the grouping variables and Y when they are used.
	std::vector<bool> used(size_t(nr), true);
	for (intptr_t r = 0; r < nr; r++)
	{
		if (xc(r).empty() || (yn && std::isnan(in.y[size_t(r)]))) used[size_t(r)] = false;
		for (intptr_t c : { cols.group, cols.facet, cols.facet_rows, cols.style, cols.pool })
			if (c >= 0 && dt->get_cell(r, c).empty()) used[size_t(r)] = false;
	}

	// Levels in first-seen order, among the rows that are drawn.
	indexLevels(m_x, xc, used, in.category, out.categories);
	in.category_count = (int) out.categories.size();
	indexCurves(cols, used, in.group, out);
	in.group_count = (int) out.curves.size();
	in.facet_count = indexPanels(cols, used, in.facet, out.panels);
	if (cols.pool >= 0)
		indexLevels(m_spec.pool, [&](intptr_t r) { return dt->get_cell(r, cols.pool); }, used, in.unit, out.pool_levels);
	out.result = eda::compute_bars(in);
	return out;
}

ExplorePlotter::EdaProportionData ExplorePlotter::computeEdaProportions(const std::function<String(intptr_t)> &xc,
                                                                   const std::function<double(intptr_t)> &yn,
                                                                   const EdaColumns &cols) const
{
	EdaProportionData out;
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count();

	// The success is the larger of the two values of Y, over all the rows: 1 for a variable coded 0/1.
	eda::ProportionInput in;
	in.y.resize(size_t(nr));
	for (intptr_t r = 0; r < nr; r++) in.y[size_t(r)] = yn(r);
	out.binary = eda::binary_values(in.y);
	if (!out.binary.valid()) return out;
	in.success = out.binary.success;

	std::vector<bool> used(size_t(nr), true);
	for (intptr_t r = 0; r < nr; r++)
	{
		if (xc(r).empty() || !std::isfinite(in.y[size_t(r)])) used[size_t(r)] = false;
		for (intptr_t c : { cols.group, cols.facet, cols.facet_rows, cols.style, cols.pool })
			if (c >= 0 && dt->get_cell(r, c).empty()) used[size_t(r)] = false;
	}

	indexLevels(m_x, xc, used, in.category, out.categories);
	in.category_count = (int) out.categories.size();
	indexCurves(cols, used, in.group, out);
	in.group_count = (int) out.curves.size();
	in.facet_count = indexPanels(cols, {}, in.facet, out.panels);   // every panel, even if it is empty
	if (cols.pool >= 0)
		indexLevels(m_spec.pool, [&](intptr_t r) { return dt->get_cell(r, cols.pool); }, used, in.unit, out.pool_levels);
	out.result = eda::compute_proportions(in);
	return out;
}

ExplorePlotter::EdaRateData ExplorePlotter::computeEdaRates(const std::function<double(intptr_t)> &xn,
                                                           const std::function<double(intptr_t)> &yn,
                                                           const EdaColumns &cols) const
{
	EdaRateData out;
	const DataTable *dt = m_data;
	const intptr_t nr = dt->row_count();

	eda::RateInput in;
	in.x.resize(size_t(nr));
	in.y.resize(size_t(nr));
	for (intptr_t r = 0; r < nr; r++)
	{
		in.x[size_t(r)] = xn(r);
		in.y[size_t(r)] = yn(r);
	}
	out.binary = eda::binary_values(in.y);
	if (!out.binary.valid()) return out;
	in.success = out.binary.success;

	std::vector<bool> used(size_t(nr), true);
	for (intptr_t r = 0; r < nr; r++)
	{
		if (!std::isfinite(in.x[size_t(r)]) || !std::isfinite(in.y[size_t(r)])) used[size_t(r)] = false;
		for (intptr_t c : { cols.group, cols.facet, cols.facet_rows, cols.style, cols.pool })
			if (c >= 0 && dt->get_cell(r, c).empty()) used[size_t(r)] = false;
	}
	indexCurves(cols, used, in.group, out);
	in.group_count = (int) out.curves.size();
	in.facet_count = indexPanels(cols, {}, in.facet, out.panels);   // every panel, even if it is empty
	if (cols.pool >= 0)
		indexLevels(m_spec.pool, [&](intptr_t r) { return dt->get_cell(r, cols.pool); }, used, in.unit, out.pool_levels);
	in.bins = m_spec.bins;
	in.logistic = m_spec.logistic;
	out.result = eda::compute_rates(in);
	return out;
}

bool ExplorePlotter::edaDensityWanted() const
{
	return m_spec.hist_show != QLatin1String("bars");
}

bool ExplorePlotter::edaDensityOnly() const
{
	return m_spec.hist_show == QLatin1String("density") || m_spec.hist_show == QLatin1String("ridges");
}

bool ExplorePlotter::canHidePoints(const ExploreSpec &spec, const DataTable *data)
{
	const auto type = effectiveType(spec, data);
	const bool formants = type == ExplorePlotType::FormantChart;
	if (type != ExplorePlotType::Scatter && !formants) return false;
	if (formants && (!spec.path.isEmpty() || spec.formant_pair == FormantPair::F1F2F3)) return false;
	const bool groups = !spec.group.isEmpty();
	if (!groups && !spec.color.isEmpty()) return false;
	return spec.contours || (!formants && (spec.regression || spec.loess)) || (groups && (spec.means || spec.ellipses));
}

bool ExplorePlotter::isRidges(const ExploreSpec &spec, const DataTable *data)
{
	return spec.hist_show == QLatin1String("ridges") && effectiveType(spec, data) == ExplorePlotType::Histogram;
}

QString ExplorePlotter::edaErrorBarCaption(bool pooled, const EdaLevels &levels) const
{
	const auto kind = edaErrorBar();
	if (!pooled)
	{
		switch (kind)
		{
		case eda::ErrorBar::CI: return tr("Error bars: 95% confidence intervals of the means");
		case eda::ErrorBar::SE: return tr("Error bars: ± 1 standard error");
		case eda::ErrorBar::SD: return tr("Error bars: ± 1 standard deviation");
		case eda::ErrorBar::None: break;
		}
		return QString();
	}
	// Means of the units.
	const QString means = tr("Means of %1").arg(edaPoolText(levels));
	switch (kind)
	{
	case eda::ErrorBar::CI: return means + tr("; error bars: 95% confidence intervals");
	case eda::ErrorBar::SE: return means + tr("; error bars: ± 1 standard error");
	case eda::ErrorBar::SD: return means + tr("; error bars: ± 1 standard deviation");
	case eda::ErrorBar::None: break;
	}
	return means;
}

QString ExplorePlotter::edaTrajectoryTimeLabel(const QString &x_name) const
{
	auto alignment = m_spec.align;
	if (!hasSeries() || alignment == eda::TimeAlignment::AsIs)
		return x_name;   // the unit, if any, is added with the other axis labels
	if (alignment == eda::TimeAlignment::Normalized)
		return tr("Normalized time");
	// Time since onset keeps the column's unit.
	const DataTable *dt = m_data;
	intptr_t j = dt ? dt->find_column(String(x_name.toUtf8().constData())) : -1;
	String unit = (j >= 0) ? dt->get_unit(j) : String();
	QString label = tr("%1 from onset").arg(x_name);
	return unit.empty() ? label : withUnit(label, QString::fromUtf8(unit.data(), (int) unit.size()));
}

// ── Several measurements ────────────────────────────────────────────

bool ExplorePlotter::acceptsMeasurements(ExplorePlotType type)
{
	return type == ExplorePlotType::Trajectory || type == ExplorePlotType::Means || type == ExplorePlotType::BoxPlot
	    || type == ExplorePlotType::Scatter;
}

QStringList ExplorePlotter::measurements(const ExploreSpec &spec)
{
	QStringList names;
	for (auto &name : QStringList{ spec.y } + spec.more_y)
		if (!name.isEmpty() && !names.contains(name)) names << name;
	return names;
}

bool ExplorePlotter::canSharePanel(const ExploreSpec &spec, const DataTable *data)
{
	const QStringList names = measurements(spec);
	if (!data || spec.type != ExplorePlotType::Trajectory || names.size() < 2) return false;
	auto unit = [data](const QString &name) {
		const intptr_t j = data->find_column(String(name.toUtf8().constData()));
		return j >= 0 ? data->get_unit(j) : String();
	};
	return std::all_of(names.begin(), names.end(), [&](const QString &name) { return unit(name) == unit(names[0]); });
}

ExplorePlotter ExplorePlotter::measurementPlotter(const QString &name, const CommonLevels &levels) const
{
	ExploreSpec spec = m_spec;
	spec.type = effectiveType(m_spec, m_data);
	spec.y = name;
	spec.more_y.clear();
	spec.same_panel = sharesPanel();
	if (!spec.same_panel)
	{
		// The rows of panels are those of the measurements, and each has a Y axis of its own.
		spec.facet_rows.clear();
		spec.free_x = spec.free_y = false;
		spec.custom.y_min.reset();
		spec.custom.y_max.reset();
		if (auto it = m_spec.custom.y_ranges.find(name); it != m_spec.custom.y_ranges.end())
		{
			spec.custom.y_min = it->first;
			spec.custom.y_max = it->second;
		}
	}
	ExplorePlotter part(spec, m_data, m_virtual_columns);
	part.m_part = true;
	part.m_levels = levels;
	part.m_y_title = measurements(m_spec).join(QStringLiteral(", "));
	return part;
}

ExplorePlotter::CommonLevels ExplorePlotter::commonLevels() const
{
	const DataTable *dt = m_data;
	auto find = [dt](const QString &name) -> intptr_t {
		return name.isEmpty() ? -1 : dt->find_column(String(name.toUtf8().constData()));
	};
	const auto type = effectiveType(m_spec, m_data);
	const intptr_t x_col = find(m_x);
	const bool categorical = type == ExplorePlotType::Means || type == ExplorePlotType::BoxPlot;

	std::vector<std::pair<QString, intptr_t>> variables;   // whose levels are shown
	auto add = [&](const QString &name) { if (intptr_t j = find(name); j >= 0) variables.emplace_back(name, j); };
	if (categorical) add(m_x);
	add(m_spec.group);
	add(m_spec.facet);
	if (sharesPanel() && find(m_spec.facet) >= 0) add(m_spec.facet_rows);
	if (find(m_spec.group) >= 0 && type != ExplorePlotType::BoxPlot) add(m_spec.style);
	std::vector<intptr_t> others{ find(m_spec.pool) };     // which must have a value
	if (type == ExplorePlotType::Scatter) others.push_back(find(m_spec.label));
	const intptr_t color = colorColumn(type);

	std::vector<intptr_t> measured;
	for (auto &name : measurements(m_spec)) measured.push_back(find(name));

	std::vector<std::vector<QString>> levels(variables.size());
	std::vector<QSet<QString>> seen(variables.size());
	for (intptr_t r = 0; r < dt->row_count(); r++)
	{
		if (!categorical && x_col >= 0 && !std::isfinite(toAxisScale(m_x_scale, dt->get_number(r, x_col)))) continue;
		if (color >= 0 && !std::isfinite(dt->get_number(r, color))) continue;
		if (std::any_of(others.begin(), others.end(), [&](intptr_t j) { return j >= 0 && dt->get_cell(r, j).empty(); })) continue;
		if (std::any_of(variables.begin(), variables.end(), [&](auto &v) { return dt->get_cell(r, v.second).empty(); })) continue;
		// A virtual column has a value on every row that the model uses.
		if (std::none_of(measured.begin(), measured.end(), [&](intptr_t j) {
			return j < 0 || std::isfinite(toAxisScale(m_y_scale, dt->get_number(r, j)));
		})) continue;
		for (size_t i = 0; i < variables.size(); i++)
		{
			const String cell = dt->get_cell(r, variables[i].second);
			const QString level = QString::fromUtf8(cell.data(), (int) cell.size());
			if (seen[i].contains(level)) continue;
			seen[i].insert(level);
			levels[i].push_back(level);
		}
	}
	CommonLevels result;
	for (size_t i = 0; i < variables.size(); i++)
		result[variables[i].first] = arrangeLevels(m_spec.order, variables[i].first, levels[i]);
	return result;
}

void ExplorePlotter::renderMeasurements()
{
	if (!m_data) { m_plot->clear(); return; }
	const QStringList names = measurements(m_spec);
	const bool same_panel = sharesPanel();
	const CommonLevels levels = commonLevels();
	std::vector<Panels> parts;
	for (auto &name : names)
	{
		ExplorePlotter part = measurementPlotter(name, levels);
		part.render(m_plot);
		if (parts.empty())
		{
			m_ctl = part.m_ctl;
			m_ctl.same_panel_check = canSharePanel(m_spec, m_data);
			m_level_variables = part.m_level_variables;
		}
		addNote(m_note, part.m_note);
		if (!part.m_hint.isEmpty() || !part.m_panels)
		{
			if (!part.m_hint.isEmpty()) m_hint = QStringLiteral("%1: %2").arg(name, part.m_hint);
			else if (m_data->find_column(String(m_x.toUtf8().constData())) >= 0)
				m_hint = tr("No row has a value for %1 and for the other variables.").arg(name);
			m_plot->clear();
			return;
		}
		parts.push_back(std::move(*part.m_panels));
	}
	m_drawn_type = effectiveType(m_spec, m_data);

	Extent colors;
	for (auto &part : parts) colors.add(part.colors);
	if (colorColumn(m_drawn_type) >= 0 && !colors.empty())
		setColorScale(colors.lo, colors.hi, nameWithUnit(m_spec.color), PlotWidget::ColorScale::Kind::Number, false);

	Panels all = std::move(parts[0]);
	if (same_panel)
	{
		// All the curves on the same axes. The tracks say what they measure.
		auto name_tracks = [](Panels &panels, const QString &name) {
			for (auto &cell : panels.plot.cells)
				for (auto &curve : cell.eff_curves)
					for (auto &trace : curve.traces)
						trace.label = trace.label.isEmpty() ? name : name + QStringLiteral("\n") + trace.label;
		};
		name_tracks(all, names[0]);
		for (size_t i = 1; i < parts.size(); i++)
		{
			name_tracks(parts[i], names[int(i)]);
			for (size_t f = 0; f < all.plot.cells.size(); f++)
			{
				auto &curves = parts[i].plot.cells[f].eff_curves;
				std::move(curves.begin(), curves.end(), std::back_inserter(all.plot.cells[f].eff_curves));
				all.x[f].add(parts[i].x[f]);
				all.y[f].add(parts[i].y[f]);
			}
			if (parts[i].all_x) all.all_x->add(*parts[i].all_x);
			if (parts[i].all_y) all.all_y->add(*parts[i].all_y);
		}
		all.plot.y_label = withUnit(names.join(QStringLiteral(", ")), axisUnit(names[0], m_y_scale));
		if (!all.list.columns.empty())
		{
			showPanels(std::move(all));
			return;
		}
		m_plot->setEffectsPlotData(std::move(all.plot.cells[0].eff_curves), all.plot.x_label, all.plot.y_label, all.plot.title,
		                           all.caption, {}, /*show_ci=*/!m_spec.centre.isEmpty(), /*show_legend=*/!all.plot.group_labels.empty());
		m_plot->setEffectsStyles(all.plot.group_labels, all.plot.style_labels);
		applyCustomization();
		return;
	}

	// A row of panels for each measurement, whose Y axis has its name. The X axis is shared.
	Extent x;
	auto extend = [&x](const Panels &part) {
		for (auto &extent : part.x) x.add(extent);
		if (part.all_x) x.add(*part.all_x);
	};
	extend(all);
	std::vector<QString> labels{ all.plot.y_label };
	for (size_t i = 1; i < parts.size(); i++)
	{
		extend(parts[i]);
		labels.push_back(parts[i].plot.y_label);
		auto &cells = parts[i].plot.cells;
		std::move(cells.begin(), cells.end(), std::back_inserter(all.plot.cells));
	}
	if (!x.empty() && all.x_limits)
	{
		std::optional<Range> range = all.x_limits(x);
		if (m_xlim && all.plot.categories.empty()) range = m_xlim;
		for (auto &cell : all.plot.cells) cell.x_range = range;
	}
	all.plot.columns = int(all.list.columnCount());
	all.plot.column_labels = all.list.columns;
	// With a label for the whole axis, the names of the measurements are those of the rows.
	if (m_spec.custom.y_label.isEmpty()) all.plot.row_names = labels;
	else all.plot.row_labels = std::vector<QString>(names.begin(), names.end());
	all.plot.y_label.clear();
	all.plot.separate_y = true;
	m_plot->setFacetedData(std::move(all.plot));
	applyCustomization();
}

void ExplorePlotter::computeMeasurementsSummary(ExploreSummary &result) const
{
	const CommonLevels levels = commonLevels();
	result.headers << tr("Measurement");
	std::vector<std::pair<QString, ExploreSummary>> parts;
	for (auto &name : measurements(m_spec))
	{
		parts.emplace_back(name, measurementPlotter(name, levels).summary());
		const auto &table = parts.back().second;
		result.key_count = std::max(result.key_count, table.key_count + 1);
		// Some columns may not be in all the tables, such as the number of missing values. A name may be repeated (the same
		// variable as Group and as Facet).
		for (auto &header : table.headers)
			while (result.headers.count(header) < table.headers.count(header)) result.headers << header;
	}
	for (auto &[name, table] : parts)
	{
		std::vector<int> column;
		for (int j = 0; j < table.headers.size(); j++)
		{
			int from = 1;   // after the measurement
			for (int k = 0; k < j; k++)
				if (table.headers[k] == table.headers[j]) from = column[size_t(k)] + 1;
			column.push_back(result.headers.indexOf(table.headers[j], from));
		}
		for (auto &cells : table.rows)
		{
			QStringList row(result.headers.size());
			row[0] = name;
			for (int j = 0; j < cells.size(); j++) row[column[size_t(j)]] = cells[j];
			result.rows.push_back(row);
		}
	}
}

void ExplorePlotter::render(PlotWidget *plot)
{
	m_plot = plot;
	m_plot->setColors(m_spec.custom.colors);
	m_plot->setTextStyle(m_spec.custom.font, m_spec.custom.font_size);
	m_plot->setReferences(scaledReferences(m_spec.custom.references, m_x_scale, m_y_scale));
	m_plot->setColorScale(std::nullopt);
	m_plot->setAxisScales(m_x_scale, m_y_scale);
	m_panels.reset();
	m_hint.clear();
	m_note.clear();
	m_level_variables.clear();
	m_ctl = ExploreControls();
	m_drawn_type = ExplorePlotType::Auto;

	if (!m_part && hasSeveralMeasurements()) {
		renderMeasurements();
		return;
	}

	// Whatever the plot, an axis named after a column with a unit shows it: "F1 (Hz)". Labels set by the user are
	// left as they are.
	auto unit_labels = qScopeGuard([this]() {
		if (!m_data || m_part) return;
		if (m_spec.custom.x_label.isEmpty() && !m_plot->xLabel().isEmpty())
			m_plot->setXLabel(axisLabel(m_plot->xLabel(), m_x_scale));
		if (m_spec.custom.y_label.isEmpty() && !m_plot->yLabel().isEmpty())
			m_plot->setYLabel(axisLabel(m_plot->yLabel(), m_y_scale));
	});

	auto hideAllControls = [&]() {
		// Plot-type combo stays visible — user can keep picking. The hint is cleared because we have no useful
		// diagnostic to show when X itself isn't selected.
		m_ctl = ExploreControls();
		m_hint.clear();
		// A formant chart keeps its choices, which also pick its variables.
		if (m_spec.type == ExplorePlotType::FormantChart) {
			bool three = (m_spec.formant_pair == FormantPair::F1F2F3);
			m_ctl.formant_pair_label = true;
			m_ctl.formant_pair_combo = true;
			m_ctl.scale_label = true;
			m_ctl.scale_combo = true;
			m_ctl.z_slot_label = three;
			m_ctl.z_combo = three;
		}
	};

	// Early-out: no source, or X = (None). A single-variable boxplot may be
	// set through Y alone, which is then read as X (see the constructor).
	if (!m_data || m_x.isEmpty()) {
		m_plot->clear();
		hideAllControls();
		return;
	}

	auto *dt = m_data;
	intptr_t nc = dt->column_count();
	intptr_t nr = dt->row_count();

	// ── Resolve X column ───────────────────────────────────────────
	auto x_name_q = m_x;
	auto x_name = String(x_name_q.toUtf8().constData());
	intptr_t x_col = -1;
	for (intptr_t j = 0; j < nc; j++) {
		if (dt->get_header(j) == x_name) { x_col = j; break; }
	}
	Array<String> x_virtual_cells;
	bool x_virtual = false;
	if (x_col < 0) {
		if (isVirtualColumn(x_name_q)) {
			x_virtual_cells = buildVirtualEdaCells(x_name_q);
			x_virtual = !x_virtual_cells.empty();
		}
		if (!x_virtual) { m_plot->clear(); hideAllControls(); return; }
	}
	auto xc = [&](intptr_t r) -> String {
		return x_virtual ? x_virtual_cells[r] : dt->get_cell(r, x_col);
	};

	// ── Resolve Y column (optional) ─────────────────────────────────
	bool has_y = !m_y.isEmpty();
	QString y_name_q;
	String y_name;
	intptr_t y_col = -1;
	Array<String> y_virtual_cells;
	bool y_virtual = false;
	if (has_y) {
		y_name_q = m_y;
		y_name = String(y_name_q.toUtf8().constData());
		for (intptr_t j = 0; j < nc; j++) {
			if (dt->get_header(j) == y_name) { y_col = j; break; }
		}
		if (y_col < 0) {
			if (isVirtualColumn(y_name_q)) {
				y_virtual_cells = buildVirtualEdaCells(y_name_q);
				y_virtual = !y_virtual_cells.empty();
			}
			if (!y_virtual) { m_plot->clear(); hideAllControls(); return; }
		}
	}
	auto yc = [&](intptr_t r) -> String {
		return y_virtual ? y_virtual_cells[r]
		                 : (y_col >= 0 ? dt->get_cell(r, y_col) : String());
	};

	// Values as numbers, at the precision the table stores them: get_cell() rounds a concordance's measurements for
	// display. Virtual columns hold exact text ("%.17g"). NaN if the cell is missing or not numeric. A formant
	// chart in Bark or ERB converts the frequencies here, so that everything drawn (and its summary) is in that
	// scale.
	const FormantScale fscale = formantScale();
	auto scaled = [fscale](double hz) -> double {
		if (fscale == FormantScale::Bark) return std::isfinite(hz) ? speech::hertz_to_bark(hz) : hz;
		if (fscale == FormantScale::Erb) return std::isfinite(hz) ? speech::hertz_to_erb(hz) : hz;
		return hz;
	};
	auto xn = [&](intptr_t r) -> double {
		return toAxisScale(m_x_value_scale, scaled(x_virtual ? DataTable::parse_numeric_cell(x_virtual_cells[r].view())
		                                                     : dt->get_number(r, x_col)));
	};
	auto yn = [&](intptr_t r) -> double {
		if (y_virtual) return toAxisScale(m_y_scale, scaled(DataTable::parse_numeric_cell(y_virtual_cells[r].view())));
		return (y_col >= 0) ? toAxisScale(m_y_scale, scaled(dt->get_number(r, y_col))) : std::nan("");
	};
	// Third variable of the 3D formant chart.
	const bool chart3d = m_spec.type == ExplorePlotType::FormantChart && m_spec.formant_pair == FormantPair::F1F2F3;
	intptr_t z_col = (chart3d && !m_spec.z.isEmpty())
	                 ? dt->find_column(String(m_spec.z.toUtf8().constData())) : -1;
	QString z_name_q = (z_col >= 0) ? m_spec.z : QString();
	auto zn = [&](intptr_t r) -> double {
		return (z_col >= 0) ? scaled(dt->get_number(r, z_col)) : std::nan("");
	};

	// ── Plot-type + Kind dispatch ───────────────────────────────────
	// `ptype` is the user's intent. "Auto" preserves the original
	// data-driven inference bit-for-bit. Each explicit type maps to a
	// Kind and runs validation against the selected variable types; if
	// validation fails, we set `hint` so the user sees a one-line
	// diagnostic under the plot instead of silently getting an empty
	// canvas. Variable combos stay populated so they can fix it without
	// losing context.
	ExplorePlotType ptype = m_spec.type;

	bool x_numeric, y_numeric;
	edaNumericTypes(ptype, x_name, has_y, y_name, x_numeric, y_numeric);
	// Boxplot of a single numeric variable (X alone, or Y alone read as X):
	// one box of X's values, with no categorical axis.
	bool box_single = false;
	enum Kind { KHistogram, KBarChart, KScatter, KBoxPlot, KHeatmap, KProportion, KTrajectory, KMeans, KScatter3D,
	            KUnsupported };
	Kind kind = KUnsupported;
	QString hint;

	auto type_label = [&]() -> QString {
		switch (ptype) {
		case ExplorePlotType::Histogram:    return tr("Histogram");
		case ExplorePlotType::BarChart:     return tr("Bar chart");
		case ExplorePlotType::BoxPlot:      return tr("Boxplot");
		case ExplorePlotType::Scatter:      return tr("Scatter");
		case ExplorePlotType::FormantChart: return tr("Formant chart");
		case ExplorePlotType::Heatmap:      return tr("Heatmap");
		case ExplorePlotType::Proportion:   return tr("Proportion");
		case ExplorePlotType::Means:        return tr("Means");
		case ExplorePlotType::Trajectory:   return tr("Trajectory");
		case ExplorePlotType::Auto:         return tr("Auto");
		}
		return QString();
	}();

	if (ptype == ExplorePlotType::Auto)
	{
		// Original data-driven inference, extended: when both X and Y are
		// categorical, dispatch to a heatmap of counts instead of leaving
		// the case unsupported. Auto never picks Proportion — proportion
		// of what counts as a success isn't unambiguous from a numeric
		// column without the user opting in.
		if (!has_y) kind = x_numeric ? KHistogram : KBarChart;
		else if (x_numeric && y_numeric) kind = KScatter;
		else if (!x_numeric && y_numeric) kind = KBoxPlot;
		else if (!x_numeric && !y_numeric) kind = KHeatmap;
	}
	else
	{
		switch (ptype)
		{
		case ExplorePlotType::Histogram:
			kind = KHistogram;
			if (has_y) hint = tr("%1 is univariate — clear Y to plot.").arg(type_label);
			else if (!x_numeric) hint = tr("%1 needs a numeric X.").arg(type_label);
			break;
		case ExplorePlotType::BarChart:
			// Counts of X's levels, or with Y, the mean of Y for each level of X.
			kind = KBarChart;
			if (x_numeric) hint = tr("%1 needs a categorical X.").arg(type_label);
			else if (has_y && !y_numeric) hint = tr("%1 of means needs a numeric Y.").arg(type_label);
			break;
		case ExplorePlotType::BoxPlot:
			kind = KBoxPlot;
			if (!has_y) {
				if (x_numeric) box_single = true;
				else hint = tr("%1 needs a single numeric variable, or a categorical X and a numeric Y.").arg(type_label);
			}
			else if (x_numeric) hint = tr("%1 needs a categorical X.").arg(type_label);
			else if (!y_numeric) hint = tr("%1 needs a numeric Y.").arg(type_label);
			break;
		case ExplorePlotType::Scatter:
		case ExplorePlotType::FormantChart:
			kind = chart3d ? KScatter3D : KScatter;
			if (!has_y) hint = tr("%1 needs both X and Y.").arg(type_label);
			else if (!x_numeric) hint = tr("%1 needs a numeric X.").arg(type_label);
			else if (!y_numeric) hint = tr("%1 needs a numeric Y.").arg(type_label);
			else if (chart3d && (z_col < 0 || !isColumnNumeric(String(z_name_q.toUtf8().constData()))))
				hint = tr("A 3D formant chart needs a numeric F3.");
			break;
		case ExplorePlotType::Heatmap:
			kind = KHeatmap;
			if (!has_y) hint = tr("%1 needs both X (categorical) and Y (categorical).").arg(type_label);
			else if (x_numeric) hint = tr("%1 needs a categorical X.").arg(type_label);
			else if (y_numeric) hint = tr("%1 needs a categorical Y.").arg(type_label);
			break;
		case ExplorePlotType::Proportion:
			kind = KProportion;
			if (!has_y) hint = tr("%1 needs both X and Y (binary 0/1 numeric).").arg(type_label);
			else if (!y_numeric) hint = tr("%1 needs a numeric Y (binary 0/1).").arg(type_label);
			break;
		case ExplorePlotType::Means:
			kind = KMeans;
			if (!has_y) hint = tr("%1 needs a categorical X and a numeric Y.").arg(type_label);
			else if (x_numeric) hint = tr("%1 needs a categorical X.").arg(type_label);
			else if (!y_numeric) hint = tr("%1 needs a numeric Y.").arg(type_label);
			break;
		case ExplorePlotType::Trajectory:
			kind = KTrajectory;
			if (!has_y) hint = tr("%1 needs a numeric time and a numeric Y.").arg(type_label);
			else if (!x_numeric) hint = tr("%1 needs a numeric time.").arg(type_label);
			else if (!y_numeric) hint = tr("%1 needs a numeric Y.").arg(type_label);
			break;
		case ExplorePlotType::Auto:
			break;
		}
	}

	bool is_formant_chart = (ptype == ExplorePlotType::FormantChart);

	// The variables of the means of a heatmap and of the color scale.
	if (hint.isEmpty() && kind == KHeatmap && m_spec.cells == eda::CellValue::Mean)
	{
		if (valueColumn() < 0) hint = tr("Choose the variable whose mean the cells show.");
		else if (!isColumnNumeric(String(m_spec.value.toUtf8().constData())))
			hint = tr("The cells cannot show the mean of %1, which is not numeric.").arg(m_spec.value);
	}
	if (hint.isEmpty() && (kind == KScatter || kind == KTrajectory)
	    && colorColumn(kind == KTrajectory ? ExplorePlotType::Trajectory
	                   : is_formant_chart ? ExplorePlotType::FormantChart : ExplorePlotType::Scatter) >= 0
	    && !isColumnNumeric(String(m_spec.color.toUtf8().constData())))
		hint = tr("%1 is not numeric: use Group to show its levels in different colors.").arg(m_spec.color);

	const bool ridges = kind == KHistogram && m_spec.hist_show == QLatin1String("ridges");
	if (hint.isEmpty() && ridges && (m_spec.group.isEmpty() || dt->find_column(String(m_spec.group.toUtf8().constData())) < 0))
		hint = tr("Ridgelines need a Group, whose levels are the rows.");

	// Surface or clear the hint label. Visible only on validation failure.
	if (!hint.isEmpty()) {
		m_hint = hint;
	} else {
		m_hint.clear();
	}

	// Auto-mode KUnsupported (e.g., numeric X with categorical Y) is treated
	// like before — hide controls, bail. For explicit types, kind is always
	// set; we keep controls visible so the user can fix any validation issue.
	if (kind == KUnsupported) {
		m_plot->clear();
		hideAllControls();
		return;
	}

	// ── Resolve Group / Facet ───────────────────────────────────────
	auto resolveCombo = [&](const QString &qname) -> intptr_t {
		if (qname.isEmpty()) return -1;
		String name(qname.toUtf8().constData());
		for (intptr_t j = 0; j < nc; j++) {
			if (dt->get_header(j) == name) return j;
		}
		return -1;
	};
	intptr_t g_col = resolveCombo(m_spec.group);
	intptr_t f_col = resolveCombo(m_spec.facet);
	QString group_name_q = (g_col >= 0) ? m_spec.group : QString();
	intptr_t f2_col = (f_col >= 0) ? resolveCombo(m_spec.facet_rows) : -1;
	// Whether the plot has panels. A part of a plot of several measurements is a row of panels, even without Facet.
	const bool panelled = f_col >= 0 || m_part;
	QString facet_suffix;   // of the title
	if (f_col >= 0) facet_suffix = QStringLiteral(" | facet: ") + m_spec.facet;
	if (f2_col >= 0) facet_suffix += QStringLiteral(" × ") + m_spec.facet_rows;
	if (f_col >= 0 && (m_spec.free_x || m_spec.free_y))
		facet_suffix += m_spec.free_x && m_spec.free_y ? tr(" (free axes)") : m_spec.free_x ? tr(" (free X axis)") : tr(" (free Y axis)");

	// ── Visibility (uniform across all supported modes) ─────────────
	// Heatmap saturates the visual plane with two categorical axes — Group
	// has no defined meaning there (Group + cat × cat would just duplicate
	// Facet semantics) but Facet itself is exposed so the user can split
	// the table into small multiples by a third variable. Proportion uses
	// Group as a colour-dodged second factor and Facet as a panel splitter.
	bool is_heatmap   = (kind == KHeatmap);
	bool is_proportion = (kind == KProportion);
	const bool is_rate = is_proportion && x_numeric;   // proportions against a number
	bool show_group = !is_heatmap;
	// The 3D chart is a single panel.
	bool show_facet = (kind != KScatter3D);
	// The type of plot, and the columns of the grouping variables if it summarizes the observations.
	const bool paths = (kind == KScatter && pathColumn() >= 0);
	const bool numeric_path = paths && isColumnNumeric(String(m_spec.path.toUtf8().constData()));
	const auto summary_type = paths ? ExplorePlotType::FormantChart : is_proportion ? ExplorePlotType::Proportion : (kind == KMeans) ? ExplorePlotType::Means
	                        : (kind == KBoxPlot) ? ExplorePlotType::BoxPlot : (kind == KBarChart) ? ExplorePlotType::BarChart
	                        : (kind == KTrajectory) ? ExplorePlotType::Trajectory : is_heatmap ? ExplorePlotType::Heatmap
	                        : ExplorePlotType::Auto;
	const EdaColumns cols = edaColumns(summary_type);
	// The variable of the color scale. Path by takes the place of the points of a formant chart.
	const bool color_ok = (kind == KScatter && !paths) || kind == KTrajectory;
	const intptr_t c_col = (kind == KTrajectory) ? cols.color
	                     : color_ok ? colorColumn(is_formant_chart ? ExplorePlotType::FormantChart : ExplorePlotType::Scatter) : -1;
	m_ctl.color_label = color_ok;
	m_ctl.color_combo = color_ok;
	m_ctl.color_limits = is_heatmap || c_col >= 0;
	m_ctl.cells_label = is_heatmap;
	m_ctl.cells_combo = is_heatmap;
	m_ctl.value_label = is_heatmap && m_spec.cells == eda::CellValue::Mean;
	m_ctl.value_combo = m_ctl.value_label;
	m_ctl.group_label = (show_group);
	m_ctl.group_combo = (show_group);
	m_ctl.facet_label = (show_facet);
	m_ctl.facet_combo = (show_facet);
	// The rows of a table of panels are those of the measurements if there are several of them.
	m_ctl.facet_rows_label = m_ctl.facet_rows_combo = show_facet && f_col >= 0 && (!m_part || m_spec.same_panel);
	m_ctl.axes_label = m_ctl.axes_combo = m_ctl.facet_rows_combo && !is_heatmap;
	m_ctl.facet_ncols = show_facet && f_col >= 0 && f2_col < 0 && (!m_part || m_spec.same_panel);
	const auto [scalable_x, scalable_y] = scalableAxes(m_spec, m_data);
	m_ctl.x_scale_label = m_ctl.x_scale_combo = scalable_x;
	m_ctl.y_scale_label = m_ctl.y_scale_combo = scalable_y;
	m_ctl.more_y = acceptsMeasurements(effectiveType(m_spec, m_data)) && has_y;
	bool is_trajectory = (kind == KTrajectory);
	// Bins: of the histogram (not drawn with density curves only), or of the time of trajectories.
	bool bins_used = (kind == KHistogram && !edaDensityOnly()) || is_trajectory || numeric_path || is_rate;
	m_ctl.bins_label = (bins_used);
	m_ctl.bins_spin = (bins_used);
	m_ctl.bins_spin_tooltip = (is_trajectory || numeric_path
		? tr("Number of time bins over which the mean is computed (Auto: each distinct time value if there are "
		     "at most 50 of them, as with measurements at fixed percentages of the duration, and 20 bins otherwise)")
		: is_rate
		? tr("Number of bins of X in which the proportions are computed, with the same number of observations in each "
		     "(Auto: each distinct value if there are at most 20 of them, as with the steps of a continuum, and 10 bins otherwise)")
		: tr("Number of histogram bins (0 = automatic)"));
	m_ctl.series_label = (is_trajectory || numeric_path);
	m_ctl.series_combo = (is_trajectory || numeric_path);
	m_ctl.path_label = (is_formant_chart && kind == KScatter);
	m_ctl.path_combo = (is_formant_chart && kind == KScatter);
	{
		// Tracks and alignment need series: a Series column, or the matches of a concordance in long layout.
		bool has_series = !m_spec.series.isEmpty()
		                  || ((m_data != nullptr) && nr > 0 && dt->row_series(0) >= 0);
		m_ctl.align_label = (is_trajectory || numeric_path);
		m_ctl.align_combo = (is_trajectory || numeric_path);
		m_ctl.align_combo_enabled = (has_series);
		// With Pool by, the tracks are the lines of its levels, in means and proportions too.
		const bool pool_tracks = cols.pool >= 0 && (is_trajectory || is_proportion || kind == KMeans || paths);
		m_ctl.tracks_check = (is_trajectory || numeric_path || pool_tracks);
		m_ctl.tracks_check_enabled = (has_series || pool_tracks);
		m_ctl.tracks_check_tooltip = (pool_tracks
			? tr("Draw a thin line for each level of the Pool by variable, for example each speaker")
			: tr("Draw each track as a thin line. Click a track to open its source."));
		m_ctl.smooth_check = (is_trajectory);
		m_ctl.centre_label = (is_trajectory || paths);
		m_ctl.centre_combo = (is_trajectory || paths);
		m_ctl.centre_combo_tooltip = paths
			? tr("The path of each group: its mean or its median position at each point. The median is robust to "
			     "tracking errors.")
			: tr("The central track of each group, with its 95% confidence interval. The median "
			     "is robust to tracking errors, such as pitch halving or doubling.");
	}
	m_plot->setSmoothCurves(is_trajectory && m_spec.smooth);
	{
		// Bars of counts of several groups can be stacked; bars of means have error bars.
		bool bars = (kind == KBarChart);
		bool count_layout = bars && !has_y && g_col >= 0;
		m_ctl.bar_layout_label = (count_layout);
		m_ctl.bar_layout_combo = (count_layout);
		// Means (bars of means, or the Means plot) have error bars.
		bool error_bars = (bars && has_y) || kind == KMeans;
		m_ctl.errbar_label = (error_bars);
		m_ctl.errbar_combo = (error_bars);
		auto layout = m_spec.bar_layout;
		m_plot->setBarLayout(count_layout ? layout : PlotWidget::BarLayout::Dodge);
	}
	{
		bool box = (kind == KBoxPlot);
		m_ctl.points_check = (box);
		m_ctl.violin_check = (box);
		m_plot->setBoxOverlays(box && m_spec.points, box && m_spec.violins);
	}
	{
		// LOESS on scatter plots, as for the regression line (not on formant charts, where y is not a function of x).
		bool loess_ok = (kind == KScatter && !is_formant_chart);
		bool loess_on = loess_ok && m_spec.loess;
		m_ctl.loess_check = (loess_ok);
		m_ctl.span_label = (loess_on);
		m_ctl.span_spin = (loess_on);
		m_plot->setLoess(loess_on, m_spec.span);
	}
	bool density_eligible = (kind == KHistogram);
	m_ctl.hist_show_label = (density_eligible);
	m_ctl.hist_show_combo = (density_eligible);
	m_plot->setHistogramBars(!(density_eligible && edaDensityOnly()));
	{
		bool density_on = density_eligible && edaDensityWanted();
		m_ctl.bw_label = (density_on);
		m_ctl.bw_slider = (density_on);
		m_ctl.bw_spin = (density_on);
	}
	m_ctl.regline_check = (kind == KScatter && !is_formant_chart);
	const bool contours_ok = kind == KScatter && !paths;
	const bool contours = contours_ok && m_spec.contours;
	{
		m_ctl.contour_check = contours_ok;
		QStringList shares;
		auto levels = m_spec.contour_levels;
		std::sort(levels.begin(), levels.end());
		for (double share : levels) shares << QStringLiteral("%1%").arg(100 * share);
		const QString text = shares.size() < 2 ? shares.join(QString())
		                     : tr("%1 and %2").arg(shares.mid(0, shares.size() - 1).join(QStringLiteral(", ")), shares.last());
		m_ctl.contour_check_tooltip = tr("Outline the smallest regions that contain %1 of the estimated distribution of the "
		                                 "points, whatever its shape (kernel density)").arg(text);
		if (contours) m_ctl.bw_label = m_ctl.bw_slider = m_ctl.bw_spin = true;
		m_ctl.show_points_check = canHidePoints(m_spec, m_data);
		m_plot->setPointsVisible(!m_ctl.show_points_check || m_spec.show_points);
	}
	m_ctl.logistic_check = is_rate;
	// Pool by applies to the plots that average observations: not to counts.
	const bool pool_ok = kind == KScatter || kind == KScatter3D || kind == KBoxPlot || kind == KMeans || is_proportion
	                  || is_trajectory || (kind == KBarChart && has_y) || (is_heatmap && m_spec.cells == eda::CellValue::Mean);
	m_ctl.pool_label = (pool_ok);
	m_ctl.pool_combo = (pool_ok);
	const bool style_ok = g_col >= 0 && (kind == KScatter || kind == KMeans || is_proportion || is_trajectory);
	m_ctl.style_label = (style_ok);
	m_ctl.style_combo = (style_ok);
	// Paths take the place of the points, and hence of their labels and means.
	m_ctl.label_label = ((kind == KScatter && !paths) || kind == KScatter3D);
	m_ctl.label_combo = ((kind == KScatter && !paths) || kind == KScatter3D);
	// For FormantChart we want Mean and Ellipse exposed even with no Group
	// — a global formant centroid + CI is meaningful, and applyEdaPlotType
	// Defaults turned them on so the user must be able to see/toggle them.
	m_ctl.mean_check = (kind == KBoxPlot || kind == KScatter3D
	                             || (kind == KScatter && !paths && (g_col >= 0 || (is_formant_chart && c_col < 0))));
	m_ctl.mean_check_tooltip = (kind == KBoxPlot ? tr("Mark the mean of each box with a red diamond")
		: tr("Show the mean of each group"));
	m_ctl.ellipse_check = (kind == KScatter3D || (kind == KScatter && (g_col >= 0 || (is_formant_chart && c_col < 0))));
	m_ctl.ellipse_spin = m_ctl.ellipse_check;
	m_ctl.ellipse_check_text = (kind == KScatter3D ? tr("Ellipsoids") : tr("Ellipses"));
	m_ctl.ellipse_check_tooltip = (kind == KScatter3D
		? tr("Show the confidence ellipsoid of each group (its outline on screen and its three principal rings)")
		: tr("Show confidence ellipses around each group"));
	// Formant checkbox is hidden when the plot type is explicitly
	// FormantChart — the formant flag is implied by that selection,
	// so a redundant checkbox would just confuse users.
	m_ctl.formant_check = (kind == KScatter && !is_formant_chart);
	// Formant chart: the pair of formants, the scale, and the third formant of the 3D chart.
	m_ctl.formant_pair_label = (is_formant_chart);
	m_ctl.formant_pair_combo = (is_formant_chart);
	m_ctl.scale_label = (is_formant_chart);
	m_ctl.scale_combo = (is_formant_chart);
	m_ctl.z_slot_label = (chart3d);
	m_ctl.z_combo = (chart3d);

	// The variables whose levels the plot shows (not the virtual columns, which are numeric).
	{
		auto add = [this](const QString &name) { if (!name.isEmpty() && !m_level_variables.contains(name)) m_level_variables << name; };
		if (is_heatmap || (is_proportion && !is_rate) || kind == KBarChart || kind == KMeans || (kind == KBoxPlot && !box_single)) add(x_name_q);
		if (is_heatmap) add(y_name_q);
		if (show_group) add(group_name_q);
		if (style_ok && resolveCombo(m_spec.style) >= 0) add(m_spec.style);
		if (paths && !numeric_path) add(m_spec.path);
		if (show_facet && f_col >= 0) add(m_spec.facet);
		if (show_facet && f2_col >= 0) add(m_spec.facet_rows);
	}
	checkScale(x_name_q, m_x_value_scale);
	if (has_y) checkScale(y_name_q, m_y_scale);
	if ((m_spec.custom.x_min && m_x_scale == AxisScale::Log && !m_xlim) || (m_spec.custom.y_min && m_y_scale == AxisScale::Log && !m_ylim))
		addNote(m_note, tr("The limits of a logarithmic axis must be greater than zero: those of the data are used."));

	// Effective formant flag: implicit for FormantChart, explicit for Scatter.
	bool formant = is_formant_chart
		|| (kind == KScatter && m_spec.formant);
	int nbins = m_spec.bins;

	// On validation failure, keep the visibility set above so the user can
	// fix the variable selection without losing form state — but don't
	// render anything.
	if (!hint.isEmpty()) {
		m_plot->clear();
		return;
	}

	// The type of plot drawn (what Auto picked).
	switch (kind)
	{
	case KHistogram:   m_drawn_type = ExplorePlotType::Histogram; break;
	case KBarChart:    m_drawn_type = ExplorePlotType::BarChart; break;
	case KScatter:     m_drawn_type = is_formant_chart ? ExplorePlotType::FormantChart : ExplorePlotType::Scatter; break;
	case KScatter3D:   m_drawn_type = ExplorePlotType::FormantChart; break;
	case KBoxPlot:     m_drawn_type = ExplorePlotType::BoxPlot; break;
	case KHeatmap:     m_drawn_type = ExplorePlotType::Heatmap; break;
	case KProportion:  m_drawn_type = ExplorePlotType::Proportion; break;
	case KTrajectory:  m_drawn_type = ExplorePlotType::Trajectory; break;
	case KMeans:       m_drawn_type = ExplorePlotType::Means; break;
	case KUnsupported: break;
	}

	// ── Helper: build one KDE curve from a sample ──
	// Pure curve-builder. The optional bin_lo/bin_hi clip the kernel
	// support to the histogram's shared bin edges (used in the faceted
	// path where panels share X); when not supplied, the curve runs from
	// data_min-3h to data_max+3h. The optional ref_n is the count used to
	// scale density → counts; defaults to the actual sample size. For
	// grouped overlays each group passes its own count so its curve
	// matches its bar heights.
	// Density only: the curves are densities (area 1) over their whole support, rather than counts over the bins.
	const bool density_only = (kind == KHistogram) && edaDensityOnly();
	auto buildDensityCurve = [&](std::vector<double> vals_copy, int nbins_,
	                              double clip_lo, double clip_hi,
	                              int ref_n, int color_index) -> PlotWidget::DensityCurve {
		if (density_only) clip_lo = clip_hi = std::nan("");
		PlotWidget::DensityCurve out;
		out.color_index = color_index;
		size_t n = vals_copy.size();
		if (n < 2) return out;
		double sum = 0, sum2 = 0;
		for (double v : vals_copy) { sum += v; sum2 += v * v; }
		double mean = sum / n;
		double var = sum2 / n - mean * mean;
		double sd = std::sqrt(std::max(var, 0.0));
		std::sort(vals_copy.begin(), vals_copy.end());
		double q1 = vals_copy[n / 4];
		double q3 = vals_copy[3 * n / 4];
		double iqr = q3 - q1;
		double s = std::min(sd, iqr / 1.34);
		if (s < 1e-15) s = sd;
		if (s < 1e-15) s = 1.0;
		double h = 0.9 * s * std::pow((double)n, -0.2);
		double adjust = m_spec.bandwidth;
		h *= adjust;
		double xlo = vals_copy.front() - 3.0 * h;
		double xhi = vals_copy.back() + 3.0 * h;
		// Clip the support to the shared histogram x-range when one is
		// supplied; without this, two curves in a faceted layout might
		// span different x-ranges and look misaligned.
		if (std::isfinite(clip_lo)) xlo = std::max(xlo, clip_lo);
		if (std::isfinite(clip_hi)) xhi = std::min(xhi, clip_hi);
		if (xhi <= xlo) return out;
		constexpr int NPTS = 200;
		double dx = (xhi - xlo) / (NPTS - 1);
		double data_lo = vals_copy.front();
		double data_hi = vals_copy.back();
		double data_range = data_hi - data_lo;
		if (data_range < 1e-10) data_range = 1.0;
		int actual_nbins = nbins_;
		if (actual_nbins <= 0)
			actual_nbins = std::max(5, (int)std::ceil(std::log2((double)n) + 1));
		double bin_width = data_range / actual_nbins;
		// Scale to counts: density × N × binwidth, where N is the count
		// the curve should match (group's own count for grouped overlays,
		// total sample for single-series). ref_n <= 0 means "use n".
		double scale_n = (ref_n > 0) ? (double)ref_n : (double)n;
		double scale = density_only ? 1.0 : scale_n * bin_width;
		double inv_h = 1.0 / h;
		double norm = 1.0 / (std::sqrt(2.0 * M_PI) * h * (double)n);
		out.x.resize(NPTS);
		out.y.resize(NPTS);
		for (int i = 0; i < NPTS; i++) {
			double x = xlo + i * dx;
			double f = 0;
			for (size_t j = 0; j < n; j++) {
				double u = (x - vals_copy[j]) * inv_h;
				f += std::exp(-0.5 * u * u);
			}
			out.x[i] = x;
			out.y[i] = f * norm * scale;
		}
		return out;
	};
	auto attachDensityCurve = [&](std::vector<double> vals_copy, int nbins_) {
		// Single-curve convenience wrapper for the ungrouped non-facet
		// path. color_index == -1 → default density color.
		auto curve = buildDensityCurve(std::move(vals_copy), nbins_,
		                                std::nan(""), std::nan(""),
		                                0, -1);
		std::vector<PlotWidget::DensityCurve> v;
		v.push_back(std::move(curve));
		m_plot->setDensityCurves(std::move(v));
	};

	// ── Helper: the panels, and the rows of the table in each of them ──
	PanelList panel_list;
	std::vector<std::vector<intptr_t>> panel_rows;
	auto partitionRows = [&]() {
		std::vector<int> index;
		EdaColumns columns;
		columns.facet = f_col;
		columns.facet_rows = f2_col;
		panel_rows.assign(size_t(indexPanels(columns, {}, index, panel_list)), {});
		for (intptr_t r = 0; r < nr; r++)
			if (const int i = index.empty() ? 0 : index[size_t(r)]; i >= 0) panel_rows[size_t(i)].push_back(r);
	};

	// ── Helper: the categories of X that a panel shows ─────────────
	// All of them (none are given), or with a free X axis, those that the panels with the same X axis have.
	auto panelCategories = [&](const PanelList &list, size_t panel, size_t ncategory,
	                           const std::function<bool(size_t, size_t)> &has) -> std::vector<size_t> {
		std::vector<size_t> all(ncategory), kept;
		std::iota(all.begin(), all.end(), size_t(0));
		if (!m_spec.free_x) return all;
		for (size_t k : all)
			for (size_t f = 0; f < list.count(); f++)
				if ((list.rows.empty() ? f == panel : f % list.columnCount() == panel % list.columnCount()) && has(f, k)) {
					kept.push_back(k);
					break;
				}
		return kept.empty() ? all : kept;
	};
	auto padded = [](double fraction) {
		return [fraction](const Extent &e) -> std::optional<Range> {
			if (e.empty() || !(e.hi > e.lo)) return std::nullopt;
			const double pad = (e.hi - e.lo) * fraction;
			return Range(e.lo - pad, e.hi + pad);
		};
	};
	auto categoricalLimits = [](const Extent &e) -> std::optional<Range> { return Range(e.lo - 0.5, e.hi + 0.5); };

	// ── Helper: the levels of a variable over the panels of a faceted plot ──
	// In the order of the table's rows, as without Facet, so that a level keeps its colour (or its shape) in every
	// panel, and when Facet is set or removed.
	struct LevelOrder
	{
		std::map<QString, intptr_t> first_row;
		void add(const std::vector<QString> &levels, const std::vector<intptr_t> &rows)
		{
			for (size_t i = 0; i < levels.size(); i++)
			{
				auto [it, added] = first_row.emplace(levels[i], rows[i]);
				if (!added) it->second = std::min(it->second, rows[i]);
			}
		}
		std::vector<QString> levels() const
		{
			std::vector<std::pair<intptr_t, QString>> order;
			for (auto &[level, row] : first_row) order.emplace_back(row, level);
			std::sort(order.begin(), order.end());
			std::vector<QString> result;
			for (auto &item : order) result.push_back(item.second);
			return result;
		}
	};

	// ── Helper: the points of a scatter plot or formant chart ──────
	// Of one panel (the rows of a facet level) or of the whole plot. Rows without a number for X and Y, or without a
	// value for a variable in use (Group, Label, Pool by, Style), are left out. With Pool by, there is one point per
	// (pool level, group, style) cell, at the mean of its rows, in first-seen order and with the most frequent label
	// of the cell. `rows` is then empty: a pooled point stands for several rows, so it is not a click target.
	struct ScatterPoints
	{
		std::vector<double> x, y;
		std::vector<double> colors;                    // values on the color scale; empty if it is not in use
		std::vector<QString> groups, labels, styles;   // empty if the variable is not in use
		std::vector<intptr_t> rows;
		std::vector<intptr_t> first_rows;              // the row of each point, or the first of those it stands for
	};
	auto collectScatterPoints = [&](const std::vector<intptr_t> &from, intptr_t l_col, intptr_t p_col,
	                                intptr_t s_col) -> ScatterPoints {
		struct PoolCell { double sx = 0, sy = 0, sc = 0; int n = 0; intptr_t first_row = 0; std::map<QString, int> label_freq; };
		using CellKey = std::tuple<QString, QString, QString>;
		std::map<CellKey, PoolCell> cells;
		std::vector<CellKey> cell_order;
		auto text = [&](intptr_t r, intptr_t col) -> QString {
			if (col < 0) return QString();
			auto v = dt->get_cell(r, col);
			return QString::fromUtf8(v.data(), (int) v.size());
		};
		ScatterPoints pts;
		auto add = [&](double x, double y, double color, const QString &group, const QString &label, const QString &style) {
			pts.x.push_back(x);
			pts.y.push_back(y);
			if (c_col >= 0) pts.colors.push_back(color);
			if (g_col >= 0) pts.groups.push_back(group);
			if (l_col >= 0) pts.labels.push_back(label);
			if (s_col >= 0) pts.styles.push_back(style);
		};
		for (intptr_t r : from)
		{
			if (xc(r).empty() || yc(r).empty()) continue;
			bool skip = false;
			for (intptr_t c : { g_col, l_col, p_col, s_col })
				if (c >= 0 && dt->get_cell(r, c).empty()) { skip = true; break; }
			if (skip) continue;
			double dx = xn(r), dy = yn(r);
			if (!std::isfinite(dx) || !std::isfinite(dy)) continue;
			const double dc = (c_col >= 0) ? dt->get_number(r, c_col) : 0;
			if (!std::isfinite(dc)) continue;
			if (p_col < 0)
			{
				add(dx, dy, dc, text(r, g_col), text(r, l_col), text(r, s_col));
				pts.rows.push_back(r);
				pts.first_rows.push_back(r);
				continue;
			}
			CellKey key{ text(r, p_col), text(r, g_col), text(r, s_col) };
			auto &c = cells[key];
			if (c.n == 0) {
				cell_order.push_back(key);
				c.first_row = r;
			}
			c.sx += dx;
			c.sy += dy;
			c.sc += dc;
			c.n++;
			if (l_col >= 0) c.label_freq[text(r, l_col)]++;
		}
		for (auto &key : cell_order)
		{
			auto &c = cells[key];
			add(c.sx / c.n, c.sy / c.n, c.sc / c.n, std::get<1>(key), mostFrequentLabel(c.label_freq), std::get<2>(key));
			pts.first_rows.push_back(c.first_row);
		}
		return pts;
	};

	// ── Helper: the color scale of points or tracks ────────────────
	// It covers all the values, those of every panel.
	double color_lo = std::numeric_limits<double>::infinity(), color_hi = -color_lo;
	auto extendColors = [&](double v) {
		if (!std::isfinite(v)) return;
		color_lo = std::min(color_lo, v);
		color_hi = std::max(color_hi, v);
	};
	auto applyColorScale = [&]() {
		if (c_col >= 0 && color_lo <= color_hi && !m_part)
			setColorScale(color_lo, color_hi, nameWithUnit(m_spec.color), PlotWidget::ColorScale::Kind::Number, false);
	};

	// ── Helper: the values of a boxplot ────────────────────────────
	// Of one panel or of the whole plot: their box (level of X, and of Group), and the row of each. The boxplot of a
	// single variable has one box, with the values of X, labelled with its name. With Pool by, there is one value per
	// level of that variable in each box, the mean of its rows, which is not a click target (`rows` is empty).
	struct BoxValues
	{
		std::vector<QString> groups, style_groups;
		std::vector<double> vals;
		std::vector<intptr_t> rows;
		std::vector<intptr_t> first_rows;   // the row of each value, or the first of those it stands for
	};
	auto collectBoxValues = [&](const std::vector<intptr_t> &from) -> BoxValues {
		auto text = [&](const String &v) { return QString::fromUtf8(v.data(), (int) v.size()); };
		BoxValues box;
		std::map<std::tuple<QString, QString, QString>, std::pair<size_t, int>> units;   // position and number of rows
		for (intptr_t r : from)
		{
			auto vx = box_single ? String() : xc(r);
			auto vy = box_single ? xc(r) : yc(r);
			if ((!box_single && vx.empty()) || vy.empty()) continue;
			if (g_col >= 0 && dt->get_cell(r, g_col).empty()) continue;
			if (cols.pool >= 0 && dt->get_cell(r, cols.pool).empty()) continue;
			double value = box_single ? xn(r) : yn(r);
			if (!std::isfinite(value)) continue;
			const QString category = box_single ? x_name_q : text(vx);
			const QString group = (g_col >= 0) ? text(dt->get_cell(r, g_col)) : QString();
			if (cols.pool >= 0)
			{
				auto [it, added] = units.emplace(std::make_tuple(category, group, text(dt->get_cell(r, cols.pool))),
				                                 std::make_pair(box.vals.size(), 0));
				it->second.second++;
				if (!added)
				{
					box.vals[it->second.first] += value;   // the sum for now
					continue;
				}
			}
			box.groups.push_back(category);
			if (g_col >= 0) box.style_groups.push_back(group);
			box.vals.push_back(value);
			if (cols.pool < 0) box.rows.push_back(r);
			box.first_rows.push_back(r);
		}
		for (auto &[key, unit] : units) box.vals[unit.first] /= unit.second;
		return box;
	};
	const QString pooled_suffix = QStringLiteral(" [pooled by ") + m_spec.pool + QStringLiteral("]");

	// ====================================================================
	// 3D formant chart — F1 × F2 × F3: F2 across, F1 up (both reversed,
	// as in 2D formant charts), F3 in depth. One colour per Group level,
	// optional text labels and group means. A single panel (no Facet).
	// ====================================================================
	if (kind == KScatter3D)
	{
		intptr_t l_col = (!m_spec.label.isEmpty())
		                 ? dt->find_column(String(m_spec.label.toUtf8().constData())) : -1;
		// Pool by: one point per (group, pool level) cell, at the mean of its rows (e.g. one point per speaker and
		// vowel). Pooled points stand for several rows, so they are not click targets.
		intptr_t p_col = (!m_spec.pool.isEmpty())
		                 ? dt->find_column(String(m_spec.pool.toUtf8().constData())) : -1;
		std::vector<PlotWidget::Scatter3DGroup> groups;
		std::map<QString, size_t> group_index;
		struct Cell { double sum[3] = { 0, 0, 0 }; int n = 0; std::map<QString, int> label_freq; };
		std::vector<std::map<QString, Cell>> cells;          // per group, by pool level
		std::vector<std::vector<QString>> cell_order;        // first-seen order of the pool levels
		auto ensure_group = [&](const QString &label) -> size_t {
			auto it = group_index.find(label);
			if (it != group_index.end()) return it->second;
			size_t gi = groups.size();
			group_index.emplace(label, gi);
			PlotWidget::Scatter3DGroup g;
			g.label = label;
			g.color_index = (int) gi;
			groups.push_back(std::move(g));
			cells.emplace_back();
			cell_order.emplace_back();
			return gi;
		};
		if (g_col < 0) ensure_group(QString());
		for (intptr_t r = 0; r < nr; r++)
		{
			if (g_col >= 0 && dt->get_cell(r, g_col).empty()) continue;
			if (l_col >= 0 && dt->get_cell(r, l_col).empty()) continue;
			if (p_col >= 0 && dt->get_cell(r, p_col).empty()) continue;
			double x = xn(r), y = yn(r), z = zn(r);
			if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) continue;
			size_t gi = 0;
			if (g_col >= 0)
			{
				String vg = dt->get_cell(r, g_col);
				gi = ensure_group(QString::fromUtf8(vg.data(), (int) vg.size()));
			}
			QString symbol;
			if (l_col >= 0)
			{
				String vl = dt->get_cell(r, l_col);
				symbol = QString::fromUtf8(vl.data(), (int) vl.size());
			}
			if (p_col >= 0)
			{
				String vp = dt->get_cell(r, p_col);
				QString key = QString::fromUtf8(vp.data(), (int) vp.size());
				auto &cell = cells[gi][key];
				if (cell.n == 0) cell_order[gi].push_back(key);
				cell.sum[0] += x; cell.sum[1] += y; cell.sum[2] += z;
				cell.n++;
				if (l_col >= 0) cell.label_freq[symbol]++;
				continue;
			}
			auto &g = groups[gi];
			g.x.push_back(x);
			g.y.push_back(y);
			g.z.push_back(z);
			g.source_rows.push_back(r);
			if (l_col >= 0) g.symbols.push_back(symbol);
		}
		if (p_col >= 0)
		{
			for (size_t gi = 0; gi < groups.size(); gi++)
			{
				for (auto &key : cell_order[gi])
				{
					auto &cell = cells[gi][key];
					groups[gi].x.push_back(cell.sum[0] / cell.n);
					groups[gi].y.push_back(cell.sum[1] / cell.n);
					groups[gi].z.push_back(cell.sum[2] / cell.n);
					if (l_col >= 0) groups[gi].symbols.push_back(mostFrequentLabel(cell.label_freq));
				}
			}
		}
		if (g_col >= 0)
		{
			std::vector<QString> levels;
			for (auto &g : groups) levels.push_back(g.label);
			groups = permuted(groups, levelPositions(m_spec.order.value(group_name_q), levels));
			for (size_t gi = 0; gi < groups.size(); gi++) groups[gi].color_index = (int) gi;
		}
		size_t npoints = 0;
		for (auto &g : groups) npoints += g.x.size();
		if (npoints == 0) {
			setHint(tr("No row has numeric values for all three formants."));
			m_plot->clear();
			return;
		}
		// The Z axis is not seen by the unit labelling of X and Y: label it here.
		QString z_label = z_name_q;
		if (fscale == FormantScale::Bark) z_label = withUnit(z_label, QStringLiteral("Bark"));
		else if (fscale == FormantScale::Erb) z_label = withUnit(z_label, QStringLiteral("ERB"));
		else {
			String unit = dt->get_unit(z_col);
			if (!unit.empty()) z_label = withUnit(z_label, QString::fromUtf8(unit.data(), (int) unit.size()));
		}
		QString title = y_name_q + QStringLiteral(" × ") + x_name_q + QStringLiteral(" × ") + z_name_q;
		if (g_col >= 0) title += QStringLiteral(" | ") + group_name_q;
		if (p_col >= 0) title += pooled_suffix;
		// Ellipsoids at the chosen confidence level: sqrt of the chi-squared quantile with 3 degrees of freedom.
		double level = m_spec.ellipse_level / 100.0;
		double ellipsoid_scale = std::sqrt(boost::math::quantile(boost::math::chi_squared_distribution<double>(3.0), level));
		if (std::isfinite(m_spec.yaw) && std::isfinite(m_spec.pitch))
			m_plot->setView3D(m_spec.yaw, m_spec.pitch);
		m_plot->setScatter3DData(std::move(groups), x_name_q, y_name_q, z_label, title,
		                              /*reverse_x=*/true, /*reverse_y=*/true, /*reverse_z=*/false,
		                              m_spec.means, g_col >= 0,
		                              m_spec.ellipses, ellipsoid_scale);
		// Done here: a Facet left from another plot (hidden for this one) must not split it. Axis ranges of the
		// Customize dialog do not apply to the 3D chart; its title and labels do.
		if (!m_spec.custom.title.isEmpty()) m_plot->setTitle(m_spec.custom.title);
		if (!m_spec.custom.x_label.isEmpty()) m_plot->setXLabel(m_spec.custom.x_label);
		if (!m_spec.custom.y_label.isEmpty()) m_plot->setYLabel(m_spec.custom.y_label);
		return;
	}

	// ====================================================================
	// Means and Proportion — the mean of Y, or the proportion of the larger
	// of its two values, for each level of X with error bars: one line per
	// Group level (and Style level), drawn as an effects plot with a
	// categorical focal. With Pool by, they are means over its levels, whose
	// own values are drawn as thin lines. Faceted: one panel per facet level,
	// with the same levels, groups and Y axis in every panel.
	// ====================================================================
	if (kind == KMeans || (is_proportion && !is_rate))
	{
		std::function<double(intptr_t)> y_fn = yn;
		EdaBarData bars;
		EdaProportionData props;
		if (is_proportion)
		{
			props = computeEdaProportions(xc, y_fn, cols);
			if (!props.binary.valid()) {
				setHint(tr("Proportion needs a binary Y (exactly two unique numeric values; "
				           "found %1).").arg(props.binary.count));
				m_plot->clear();
				return;
			}
			if (props.categories.empty()) { m_plot->clear(); return; }
		}
		else
		{
			bars = computeEdaBars(xc, &y_fn, cols);
			if (bars.categories.empty()) {
				setHint(tr("No row has both a value for %1 and a numeric value for %2.").arg(x_name_q, y_name_q));
				m_plot->clear();
				return;
			}
		}
		const EdaLevels &levels = is_proportion ? static_cast<const EdaLevels&>(props)
		                                        : static_cast<const EdaLevels&>(bars);
		const auto &categories = is_proportion ? props.categories : bars.categories;
		const auto &tracks = is_proportion ? props.result.tracks : bars.result.tracks;
		const auto err_kind = edaErrorBar();
		const bool show_err = is_proportion || err_kind != eda::ErrorBar::None;
		const bool pooled = cols.pool >= 0;
		const size_t ncurve = levels.curves.size();
		const size_t ncat = categories.size();
		checkStyleCount(levels);

		// Groups are offset sideways so that their error bars do not overlap: by at most 0.6 of a level's width in
		// total. In a plot of means, 0.15 per gap between groups is enough, so that a few groups stay close to their
		// level's tick. So is it in a pooled plot, where the lines of the units would be hard to follow otherwise.
		const double span = (is_proportion && !pooled) ? 0.60 : std::min(0.60, 0.15 * double(ncurve > 0 ? ncurve - 1 : 0));
		auto dodge = [&](size_t c) -> double {
			if (ncurve <= 1) return 0.0;
			return -span / 2 + span * double(c) / double(ncurve - 1);
		};
		std::vector<size_t> every_category(ncat);
		std::iota(every_category.begin(), every_category.end(), size_t(0));
		// The value of a cell and the bounds of its error bar.
		auto statistics = [&](size_t f, size_t c, size_t k) -> std::tuple<double, double, double> {
			if (is_proportion) {
				const auto &cell = props.result.cells[f][c][k];
				return { cell.p, cell.lower, cell.upper };
			}
			const auto &cell = bars.result.cells[f][c][k];
			auto [lo, hi] = eda::error_bounds(cell, err_kind);
			return { cell.mean, lo, hi };
		};
		auto make_curves = [&](size_t f, const std::vector<size_t> &shown, Extent &extent) {
			auto extend = [&](double v) { extent.add(v); };
			std::vector<PlotWidget::EffectsCurve> curves;
			for (size_t c = 0; c < ncurve; c++)
			{
				PlotWidget::EffectsCurve curve;
				curve.color_index = levels.curves[c].group;
				curve.style_index = levels.curves[c].style;
				if (g_col >= 0) curve.label = levels.group_levels[size_t(levels.curves[c].group)];
				for (size_t position = 0; position < shown.size(); position++)
				{
					auto [value, lo, hi] = statistics(f, c, shown[position]);
					curve.x.push_back(double(position) + dodge(c));
					curve.fit.push_back(value);
					curve.ci_lower.push_back(lo);
					curve.ci_upper.push_back(hi);
					extend(value);
					extend(lo);
					extend(hi);
				}
				if (pooled && m_spec.tracks)
				{
					for (auto &unit : tracks[f][c])
					{
						std::vector<double> values;
						for (size_t k : shown) values.push_back(unit.y[k]);
						for (double v : values) extend(v);
						curve.traces.push_back({ curve.x, std::move(values), {}, edaUnitLabel(levels, unit.unit, levels.curves[c]) });
					}
				}
				curves.push_back(std::move(curve));
			}
			return curves;
		};

		QString y_label, title, caption;
		if (is_proportion)
		{
			y_label = tr("Proportion (%1 = %2)").arg(y_name_q).arg(props.binary.success);
			title = y_label + QStringLiteral(" by ") + x_name_q;
			caption = pooled ? tr("Mean proportions of %1; error bars: 95% confidence intervals").arg(edaPoolText(levels))
			                 : tr("Error bars: 95% Wilson intervals of the proportions");
		}
		else
		{
			y_label = withUnit(tr("%1 of %2").arg(meanText(m_y_scale), y_name_q), axisUnit(y_name_q, m_y_scale));
			title = tr("%1 of %2 by %3").arg(meanText(m_y_scale), m_y_title, x_name_q);
			caption = edaErrorBarCaption(pooled && !panelled, levels);
		}
		if (g_col >= 0) title += QStringLiteral(" | ") + group_name_q;
		if (cols.style >= 0) title += QStringLiteral(" \u00D7 ") + m_spec.style;

		if (panelled)
		{
			Panels panels(PlotWidget::FacetInnerMode::EffectsPlot, levels.panels);
			panels.x.resize(panels.list.count());
			panels.y.resize(panels.list.count());
			auto has = [&](size_t f, size_t k) {
				for (size_t c = 0; c < ncurve; c++)
					if (is_proportion ? props.result.cells[f][c][k].n > 0 : bars.result.cells[f][c][k].n > 0) return true;
				return false;
			};
			for (size_t f = 0; f < panels.list.count(); f++)
			{
				auto &cell = panels.plot.cells[f];
				const auto shown = panelCategories(panels.list, f, ncat, has);
				cell.eff_curves = make_curves(f, shown, panels.y[f]);
				if (m_spec.free_x) cell.categories = permuted(categories, shown);
				panels.x[f].add(0);
				panels.x[f].add(double(shown.size()) - 1);
			}
			if (std::all_of(panels.y.begin(), panels.y.end(), [](auto &e) { return e.empty(); })) { m_plot->clear(); return; }
			panels.x_limits = categoricalLimits;
			panels.y_limits = [is_proportion](const Extent &e) -> std::optional<Range> {
				// All the possible values, with a small margin.
				if (is_proportion) return Range(std::min(0.0, e.lo) - 0.04, std::max(1.0, e.hi) + 0.04);
				const double pad = std::max(e.hi - e.lo, 1e-9) * 0.08;
				return Range(e.lo - pad, e.hi + pad);
			};

			// The panels of a faceted plot have no caption: the kind of error bars goes into the title (it is always the same
			// in a plot of proportions).
			title += facet_suffix;
			if (pooled) title += pooled_suffix;
			if (!caption.isEmpty() && !is_proportion) title += QStringLiteral(" — ") + caption;
			panels.plot.categories = categories;
			panels.plot.group_labels = levels.group_levels;
			panels.plot.style_labels = levels.style_levels;
			panels.plot.x_label = x_name_q;
			panels.plot.y_label = y_label;
			panels.plot.title = title;
			showPanels(std::move(panels));
			return;
		}

		// Single panel: the user's customization is applied at the end of this function, as for the other plots.
		Extent extent;
		m_plot->setEffectsPlotData(make_curves(0, every_category, extent), x_name_q, y_label, title, caption, categories,
		                                /*show_ci=*/show_err, /*show_legend=*/g_col >= 0);
		m_plot->setEffectsStyles(levels.group_levels, levels.style_levels);
	}

	// ====================================================================
	// Proportion with a numeric X — the proportion of the larger of the two
	// values of Y at each value of X, or in bins, with error bars. The points
	// of a group are connected by a line, or go with its logistic curve. With
	// Pool by, they are means over its levels, whose own values are drawn as
	// thin lines.
	// ====================================================================
	if (is_rate)
	{
		auto data = computeEdaRates(xn, yn, cols);
		const auto &res = data.result;
		if (!data.binary.valid()) {
			setHint(tr("Proportion needs a binary Y (exactly two unique numeric values; "
			           "found %1).").arg(data.binary.count));
			m_plot->clear();
			return;
		}
		if (res.bins.count() == 0) {
			setHint(tr("No row has a numeric value for both %1 and %2.").arg(x_name_q, y_name_q));
			m_plot->clear();
			return;
		}
		const bool pooled = cols.pool >= 0;
		const bool logistic = m_spec.logistic;
		checkStyleCount(data);

		std::vector<Extent> xs(data.panels.count()), ys(data.panels.count());
		QStringList overlap, single;   // the groups without a curve
		auto make_curves = [&](size_t f) {
			std::vector<PlotWidget::EffectsCurve> curves;
			for (size_t c = 0; c < data.curves.size(); c++)
			{
				PlotWidget::EffectsCurve curve;
				curve.color_index = data.curves[c].group;
				curve.style_index = data.curves[c].style;
				if (g_col >= 0) curve.label = data.group_levels[size_t(data.curves[c].group)];
				curve.points.kind = PlotWidget::EffectsPoints::Kind::Statistics;
				for (size_t b = 0; b < size_t(res.bins.count()); b++)
				{
					const auto &cell = res.proportions.cells[f][c][b];
					if (cell.n == 0) continue;
					curve.points.x.push_back(res.x[f][c][b]);
					curve.points.y.push_back(cell.p);
					curve.points.lower.push_back(cell.lower);
					curve.points.upper.push_back(cell.upper);
					xs[f].add(res.x[f][c][b]);
					for (double v : { cell.p, cell.lower, cell.upper }) ys[f].add(v);
				}
				if (logistic)
				{
					const auto &fit = res.curves[f][c];
					if (fit.fitted())
					{
						curve.x = fit.x;
						curve.fit = fit.p;
						// The band would treat the observations of a speaker as independent.
						curve.ci_lower = pooled ? std::vector<double>(fit.x.size(), std::nan("")) : fit.lower;
						curve.ci_upper = pooled ? std::vector<double>(fit.x.size(), std::nan("")) : fit.upper;
						for (double v : fit.x) xs[f].add(v);
						for (auto *values : { &curve.fit, &curve.ci_lower, &curve.ci_upper })
							for (double v : *values) ys[f].add(v);
					}
					else if (fit.status != eda::LogisticCurve::Status::Empty)
					{
						QStringList name;
						if (f_col >= 0) name << data.panels.keys(f);
						if (g_col >= 0) name << curve.label;
						if (curve.style_index >= 0) name << data.style_levels[size_t(curve.style_index)];
						(fit.status == eda::LogisticCurve::Status::Separated ? overlap : single) << name.join(QStringLiteral(" × "));
					}
				}
				else
				{
					curve.x = curve.points.x;
					curve.fit = curve.points.y;
					curve.ci_lower = curve.ci_upper = std::vector<double>(curve.x.size(), std::nan(""));
				}
				if (pooled && m_spec.tracks)
				{
					const auto &tracks = res.proportions.tracks[f][c];
					for (size_t t = 0; t < tracks.size(); t++)
					{
						PlotWidget::EffectsTrace trace;
						trace.label = edaUnitLabel(data, tracks[t].unit, data.curves[c]);
						for (size_t b = 0; b < tracks[t].y.size(); b++)
						{
							// A line goes on over the bins in which its level has no observation.
							if (std::isnan(tracks[t].y[b])) continue;
							trace.x.push_back(res.track_x[f][c][t].y[b]);
							trace.y.push_back(tracks[t].y[b]);
							xs[f].add(trace.x.back());
							ys[f].add(trace.y.back());
						}
						curve.traces.push_back(std::move(trace));
					}
				}
				curves.push_back(std::move(curve));
			}
			return curves;
		};

		const QString y_label = tr("Proportion (%1 = %2)").arg(y_name_q).arg(data.binary.success);
		QString title = y_label + QStringLiteral(" by ") + x_name_q;
		if (g_col >= 0) title += QStringLiteral(" | ") + group_name_q;
		if (cols.style >= 0) title += QStringLiteral(" × ") + m_spec.style;
		QString caption = pooled ? tr("Mean proportions of %1").arg(edaPoolText(data)) : tr("Proportions");
		if (res.bins.binned) caption += tr(" in %1 bins").arg(res.bins.count());
		caption += pooled ? tr(", 95% confidence intervals") : tr(" with 95% Wilson intervals");
		if (logistic) caption += pooled ? tr("; curves of all the observations") : tr("; logistic curves with 95% confidence bands");

		Panels panels(PlotWidget::FacetInnerMode::EffectsPlot, data.panels);
		std::vector<PlotWidget::EffectsCurve> curves;
		if (f_col < 0) curves = make_curves(0);
		else
			for (size_t f = 0; f < data.panels.count(); f++) panels.plot.cells[f].eff_curves = make_curves(f);
		{
			QStringList notes;
			auto add = [&](const QStringList &groups, const QString &one, const QString &several) {
				if (groups.isEmpty()) return;
				if (groups.size() == 1 && groups[0].isEmpty()) notes << one;
				else notes << several.arg(QStringList(groups.mid(0, 5)).join(QStringLiteral(", ")) + (groups.size() > 5 ? QStringLiteral("…") : QString()));
			};
			add(overlap, tr("No logistic curve: the two values of %1 do not overlap along %2, and the slope is infinite.").arg(y_name_q, x_name_q),
			    tr("No logistic curve for %3: the two values of %1 do not overlap along %2, and the slope is infinite.").arg(y_name_q, x_name_q, QStringLiteral("%1")));
			add(single, tr("No logistic curve: %1 or %2 has a single value.").arg(y_name_q, x_name_q),
			    tr("No logistic curve for %3: %1 or %2 has a single value.").arg(y_name_q, x_name_q, QStringLiteral("%1")));
			if (!notes.isEmpty()) m_note = (m_note.isEmpty() ? QString() : m_note + QLatin1Char(' ')) + notes.join(QLatin1Char(' '));
		}

		if (f_col >= 0)
		{
			if (std::all_of(ys.begin(), ys.end(), [](auto &e) { return e.empty(); })) { m_plot->clear(); return; }
			panels.x = std::move(xs);
			panels.y = std::move(ys);
			panels.x_limits = [](const Extent &e) -> std::optional<Range> {
				const double pad = e.hi > e.lo ? (e.hi - e.lo) * 0.04 : 1.0;
				return Range(e.lo - pad, e.hi + pad);
			};
			panels.y_limits = [](const Extent &) -> std::optional<Range> { return Range(-0.04, 1.04); };
			title += facet_suffix;
			if (pooled) title += pooled_suffix;
			panels.plot.group_labels = data.group_levels;
			panels.plot.style_labels = data.style_levels;
			panels.plot.x_label = x_name_q;
			panels.plot.y_label = y_label;
			panels.plot.title = title;
			showPanels(std::move(panels));
			return;
		}

		// Single panel: the user's customization is applied at the end of this function, as for the other plots.
		m_plot->setEffectsPlotData(std::move(curves), x_name_q, y_label, title, caption, {},
		                                /*show_ci=*/true, /*show_legend=*/g_col >= 0);
		m_plot->setEffectsStyles(data.group_levels, data.style_levels);
	}

	// ====================================================================
	// Bar chart — counts of X's levels (side by side, stacked or 100 %
	// when grouped), or with Y, the mean of Y for each level of X with
	// error bars. Faceted: one panel per facet level, with the same
	// categories, groups and Y axis in every panel.
	// ====================================================================
	if (kind == KBarChart)
	{
		std::function<double(intptr_t)> y_fn = yn;
		auto bars = computeEdaBars(xc, has_y ? &y_fn : nullptr, cols);
		const auto &res = bars.result;
		if (bars.categories.empty()) {
			if (has_y) setHint(tr("No row has both a value for %1 and a numeric value for %2.").arg(x_name_q, y_name_q));
			m_plot->clear();
			return;
		}
		const bool means = res.means;
		const auto layout = m_spec.bar_layout;
		const bool fill = !means && g_col >= 0 && layout == PlotWidget::BarLayout::Fill;
		const bool stack = !means && g_col >= 0 && layout == PlotWidget::BarLayout::Stack;
		const auto err_kind = edaErrorBar();
		const size_t ng = bars.group_levels.empty() ? 1 : bars.group_levels.size();
		const size_t ncat = bars.categories.size();

		// The bars of one panel: counts or means, and the bounds of the error bars of means. Under 100 %, the
		// renderer rescales the counts of each category to percentages.
		struct Panel { std::vector<std::vector<double>> values, lo, hi; };
		auto make_panel = [&](const std::vector<std::vector<eda::BarCell>> &groups) {
			Panel panel;
			panel.values.assign(ng, std::vector<double>(ncat, std::nan("")));
			if (means && err_kind != eda::ErrorBar::None) {
				panel.lo.assign(ng, std::vector<double>(ncat, std::nan("")));
				panel.hi.assign(ng, std::vector<double>(ncat, std::nan("")));
			}
			for (size_t g = 0; g < ng; g++)
			{
				for (size_t c = 0; c < ncat; c++)
				{
					const auto &cell = groups[g][c];
					if (means) {
						panel.values[g][c] = cell.mean;
						if (!panel.lo.empty())
							std::tie(panel.lo[g][c], panel.hi[g][c]) = eda::error_bounds(cell, err_kind);
					} else {
						panel.values[g][c] = cell.n;
					}
				}
			}
			return panel;
		};

		QString y_label = means ? tr("Mean of %1").arg(y_name_q) : fill ? tr("Percent") : tr("Count");
		if (means) y_label = withUnit(y_label, axisUnit(y_name_q, AxisScale::Linear));
		QString title = means ? tr("Mean of %1 by %2").arg(y_name_q, x_name_q) : x_name_q;
		if (g_col >= 0) title += (means ? QStringLiteral(" | ") : QStringLiteral(" by ")) + group_name_q;
		if (fill) title = tr("Share of %1 within each %2").arg(group_name_q, x_name_q);
		QString caption = means ? edaErrorBarCaption(cols.pool >= 0 && f_col < 0, bars) : QString();
		std::vector<QString> group_labels = (g_col >= 0) ? bars.group_levels : std::vector<QString>{};

		if (f_col >= 0)
		{
			// The Y axis goes from 0 (or below, for negative means) to the tallest bar, stack or error bar.
			Panels panels(PlotWidget::FacetInnerMode::BarChart, bars.panels);
			panels.y.resize(panels.list.count());
			auto has = [&](size_t f, size_t c) {
				return std::any_of(res.cells[f].begin(), res.cells[f].end(), [c](auto &group) { return group[c].n > 0; });
			};
			for (size_t f = 0; f < res.cells.size(); f++)
			{
				auto panel = make_panel(res.cells[f]);
				auto &extent = panels.y[f];
				extent.add(0);
				for (size_t c = 0; c < ncat; c++)
				{
					double pos = 0;
					for (size_t g = 0; g < ng; g++)
					{
						double v = panel.values[g][c];
						if (!std::isfinite(v)) continue;
						pos += std::max(v, 0.0);
						extent.add(v);
						if (!panel.lo.empty()) extent.add(panel.lo[g][c]);
						if (!panel.hi.empty()) extent.add(panel.hi[g][c]);
					}
					if (stack) extent.add(pos);
				}
				const auto shown = panelCategories(panels.list, f, ncat, has);
				auto select = [&shown](const std::vector<std::vector<double>> &groups) {
					std::vector<std::vector<double>> selection;
					for (auto &values : groups) selection.push_back(permuted(values, shown));
					return selection;
				};
				auto &cell = panels.plot.cells[f];
				cell.bar_labels = permuted(bars.categories, shown);
				cell.bar_values = select(panel.values);
				cell.bar_err_lo = select(panel.lo);
				cell.bar_err_hi = select(panel.hi);
			}
			panels.y_limits = [fill](const Extent &e) -> std::optional<Range> {
				if (fill) return Range(0.0, 100.0);
				const double span = std::max(e.hi - e.lo, 1e-9);
				Range range{ e.lo < 0 ? e.lo - span * 0.08 : 0.0, e.hi > 0 ? e.hi + span * 0.08 : 0.0 };
				if (range.second <= range.first) range.second = range.first + 1;
				return range;
			};

			title += facet_suffix;
			if (cols.pool >= 0) title += pooled_suffix;
			if (!caption.isEmpty()) title += QStringLiteral(" — ") + caption;
			panels.plot.group_labels = group_labels;
			panels.plot.x_label = x_name_q;
			panels.plot.y_label = y_label;
			panels.plot.title = title;
			showPanels(std::move(panels));
			return;
		}

		// Single panel: the user's customization is applied at the end of this function, as for the other plots.
		auto panel = make_panel(res.cells[0]);
		m_plot->setBarValueData(bars.categories, std::move(group_labels), std::move(panel.values),
		                             std::move(panel.lo), std::move(panel.hi), x_name_q, y_label, title, caption);
	}

	// ====================================================================
	// Trajectory — tracks over time (one per series) and the mean track of
	// each group with its confidence ribbon, drawn as an effects plot with
	// a numeric focal. Faceted: one panel per facet level, with shared axes
	// and every group in every panel so the colours match.
	// ====================================================================
	if (kind == KTrajectory)
	{
		auto traj = computeEdaTrajectories(xn, yn, cols);
		const auto &res = traj.result;
		if (res.point_count == 0) {
			setHint(tr("No row has a numeric value for both %1 and %2.").arg(x_name_q, y_name_q));
			m_plot->clear();
			return;
		}
		// With Pool by, the tracks are the mean tracks of its levels.
		const bool pooled = cols.pool >= 0;
		const bool has_tracks = res.has_series || pooled;
		bool show_tracks = has_tracks && m_spec.tracks;
		bool show_mean = !m_spec.centre.isEmpty();
		bool median = m_spec.centre == QLatin1String("median");
		if (!show_tracks && !show_mean) {
			setHint(has_tracks ? tr("Check Tracks or choose a Line to draw the trajectories.")
			                   : tr("Choose a Line to draw the trajectories, or a Series to draw tracks."));
			m_plot->clear();
			return;
		}

		checkStyleCount(traj);
		if (m_note.isEmpty() && c_col < 0 && g_col < 0 && !m_spec.color.isEmpty())
			m_note = has_tracks ? tr("Check Tracks to show %1 by the color of the tracks.").arg(m_spec.color)
			                    : tr("%1 is shown by the color of the tracks: choose a Series or a Pool by variable to draw them.")
			                      .arg(m_spec.color);

		std::vector<Extent> xs(traj.panels.count()), ys(traj.panels.count());   // what the panels show
		auto make_curves = [&](size_t f) {
			const auto &groups = res.cells[f];
			std::vector<PlotWidget::EffectsCurve> curves;
			curves.reserve(groups.size());
			for (size_t g = 0; g < groups.size(); g++)
			{
				PlotWidget::EffectsCurve curve;
				curve.color_index = traj.curves[g].group;
				curve.style_index = traj.curves[g].style;
				if (g_col >= 0) curve.label = traj.group_levels[size_t(curve.color_index)];
				if (show_mean)
				{
					for (auto &m : groups[g].mean)
					{
						curve.x.push_back(m.x);
						curve.fit.push_back(m.centre);
						curve.ci_lower.push_back(m.lower);
						curve.ci_upper.push_back(m.upper);
						xs[f].add(m.x);
						for (double v : { m.centre, m.lower, m.upper }) ys[f].add(v);
					}
				}
				if (show_tracks)
				{
					for (auto &t : groups[g].traces)
					{
						QString label = pooled ? edaUnitLabel(traj, t.unit, traj.curves[g])
						              : t.rows.empty() ? QString() : edaTrackLabel(traj, t.rows[0], traj.curves[g]);
						const double color = traj.colorOf(t, f);
						extendColors(color);
						for (double v : t.x) xs[f].add(v);
						for (double v : t.y) ys[f].add(v);
						curve.traces.push_back({ t.x, t.y, t.rows, label, color });
					}
				}
				curves.push_back(std::move(curve));
			}
			return curves;
		};

		QString x_label = edaTrajectoryTimeLabel(x_name_q);
		QString title = m_y_title + QStringLiteral(" ~ ") + x_label;
		if (g_col >= 0) title += QStringLiteral(" | ") + group_name_q;
		if (cols.style >= 0) title += QStringLiteral(" \u00D7 ") + m_spec.style;
		QString caption;
		if (!show_mean && pooled)
		{
			caption = tr("Mean tracks of %1").arg(edaPoolText(traj));
			if (res.binned) caption += tr(", over %1 time bins").arg(res.grid_size);
		}
		if (show_mean)
		{
			if (pooled)
				caption = (median ? tr("Median over %1 with 95% confidence interval")
				                  : tr("%1 over %2 with 95% confidence interval").arg(meanText(m_y_scale), QStringLiteral("%1"))).arg(edaPoolText(traj));
			else if (median)
				caption = res.has_series ? tr("Median over tracks with 95% confidence interval")
				                         : tr("Median with 95% confidence interval");
			else
				caption = res.has_series ? tr("%1 over tracks with 95% confidence interval").arg(meanText(m_y_scale))
				                         : tr("%1 with 95% confidence interval").arg(meanText(m_y_scale));
			if (res.binned) caption += tr(", over %1 time bins").arg(res.grid_size);
		}

		if (panelled)
		{
			Panels panels(PlotWidget::FacetInnerMode::EffectsPlot, traj.panels);
			for (size_t f = 0; f < res.cells.size(); f++) panels.plot.cells[f].eff_curves = make_curves(f);
			// Shared axes: the tracks' range when they are drawn, the mean and its interval otherwise.
			auto extend = [](std::optional<Extent> &extent, double lo, double hi) {
				if (std::isnan(lo)) return;
				if (!extent) extent.emplace();
				extent->add(lo);
				extent->add(hi);
			};
			if (show_tracks) extend(panels.all_y, res.trace_y_min, res.trace_y_max);
			if (show_mean) extend(panels.all_y, res.mean_y_min, res.mean_y_max);
			if (!panels.all_y) { m_plot->clear(); return; }
			extend(panels.all_x, res.x_min, res.x_max);
			panels.x = std::move(xs);
			panels.y = std::move(ys);
			auto limits = [](double fraction) {
				return [fraction](const Extent &e) -> std::optional<Range> {
					const double pad = std::max(e.hi - e.lo, 1e-9) * fraction;
					return Range(e.lo - pad, e.hi + pad);
				};
			};
			panels.x_limits = limits(0.04);
			panels.y_limits = limits(0.08);

			title += facet_suffix;
			if (pooled) title += pooled_suffix;
			applyColorScale();
			panels.colors.lo = color_lo;
			panels.colors.hi = color_hi;
			panels.caption = caption;
			panels.plot.group_labels = traj.group_levels;
			panels.plot.style_labels = traj.style_levels;
			panels.plot.x_label = x_label;
			panels.plot.y_label = y_name_q;
			panels.plot.title = title;
			showPanels(std::move(panels));
			return;
		}

		// Single panel: the user's customization is applied at the end of this function, as for the other plots.
		m_plot->setEffectsPlotData(make_curves(0), x_label, y_name_q, title, caption, {},
		                                /*show_ci=*/show_mean, /*show_legend=*/g_col >= 0);
		m_plot->setEffectsStyles(traj.group_levels, traj.style_levels);
		applyColorScale();
	}

	// ====================================================================
	// Paths of a formant chart — the mean position of each group at each
	// time point (or level of a variable) in order, with an arrow, in place
	// of the points.
	// ====================================================================
	if (paths)
	{
		auto data = computeEdaPaths(xn, yn, cols);
		const auto &res = data.result;
		if (res.point_count == 0) {
			setHint(numeric_path ? tr("No row has a numeric value for %1, %2 and %3.").arg(x_name_q, y_name_q, m_spec.path)
			                     : tr("No row has a numeric value for both %1 and %2, and a value for %3.")
			                       .arg(x_name_q, y_name_q, m_spec.path));
			m_plot->clear();
			return;
		}
		const bool pooled = cols.pool >= 0;
		const bool has_tracks = res.moving || pooled;
		const bool show_tracks = has_tracks && m_spec.tracks;
		const bool show_line = !m_spec.centre.isEmpty();
		if (!show_tracks && !show_line) {
			setHint(has_tracks ? tr("Check Tracks or choose a Line to draw the paths.") : tr("Choose a Line to draw the paths."));
			m_plot->clear();
			return;
		}
		checkStyleCount(data);

		// The ellipses are those of the formant chart without paths: of all the points of a group, or of the means of the
		// units.
		const bool show_ellipses = m_spec.ellipses;
		const double chi2_scale = -2.0 * std::log(1.0 - m_spec.ellipse_level / 100.0);
		std::vector<std::vector<PlotWidget::GroupData>> ellipses;
		if (show_ellipses)
		{
			std::vector<int> index;
			PanelList list;
			std::vector<std::vector<intptr_t>> panels(size_t(indexPanels(cols, {}, index, list)));
			for (intptr_t r : data.rows)
				if (const int f = index.empty() ? 0 : index[size_t(r)]; f >= 0) panels[size_t(f)].push_back(r);
			for (size_t f = 0; f < res.cells.size(); f++)
			{
				// The panels of the paths, which may be fewer.
				std::vector<intptr_t> rows;
				for (size_t g = 0; g < panels.size(); g++)
					if (list.keys(g) == data.panels.keys(f)) rows = panels[g];
				auto pts = collectScatterPoints(rows, -1, cols.pool, cols.style);
				if (g_col < 0) pts.groups.assign(pts.x.size(), QString());
				ellipses.push_back(PlotWidget::buildGroups(pts.groups, pts.x, pts.y, chi2_scale, {}, pts.styles, {},
				                                           data.group_levels, data.style_levels));
			}
		}

		bool moves = false;
		auto make_groups = [&](size_t f) {
			std::vector<PlotWidget::GroupData> groups;
			for (size_t g = 0; g < res.cells[f].size(); g++)
			{
				const auto &cell = res.cells[f][g];
				const auto &curve = data.curves[g];
				PlotWidget::GroupData gd;
				if (g_col >= 0) gd.path_name = data.group_levels[size_t(curve.group)];
				gd.label = gd.path_name;
				if (curve.style >= 0) gd.label += QChar(0x1F) + data.style_levels[size_t(curve.style)];
				if (show_ellipses)
					for (auto &e : ellipses[f])
						if (e.label == gd.label)
						{
							const QString name = gd.path_name;
							gd = e;
							gd.path_name = name;
							gd.x.clear();
							gd.y.clear();
						}
				gd.color_index = curve.group;
				gd.style_index = std::max(curve.style, 0);
				if (show_line)
					for (auto &pt : cell.points)
					{
						gd.path_x.push_back(pt.x);
						gd.path_y.push_back(pt.y);
					}
				if (cell.points.size() > 1) moves = true;
				if (show_tracks)
					for (auto &t : cell.tracks)
						gd.path_tracks.push_back({ t.x, t.y, t.rows, pooled ? edaUnitLabel(data, t.unit, curve)
						                                           : t.rows.empty() ? QString() : edaTrackLabel(data, t.rows[0], curve) });
				groups.push_back(std::move(gd));
			}
			return groups;
		};

		QString title = y_name_q + QStringLiteral(" ~ ") + x_name_q;
		if (g_col >= 0) title += QStringLiteral(" | ") + group_name_q;
		if (cols.style >= 0) title += QStringLiteral(" \u00D7 ") + m_spec.style;
		title += QStringLiteral(" | ") + tr("path: %1").arg(m_spec.path);
		QString caption;
		if (show_line)
		{
			const bool median = m_spec.centre == QLatin1String("median");
			if (pooled) caption = (median ? tr("Median path over %1") : tr("Mean path over %1")).arg(edaPoolText(data));
			else if (res.moving) caption = median ? tr("Median path over tracks") : tr("Mean path over tracks");
			else caption = median ? tr("Median path") : tr("Mean path");
		}
		else if (pooled)
			caption = tr("Mean paths of %1").arg(edaPoolText(data));
		if (!caption.isEmpty() && res.binned)
			caption += (res.moving ? tr(", over %1 time bins") : tr(", over %1 bins")).arg(res.grid_size);
		if (!caption.isEmpty() && data.path_levels.size() > 1)
			caption += tr(", from %1 to %2").arg(data.path_levels.front(), data.path_levels.back());

		if (f_col >= 0)
		{
			Panels panels(PlotWidget::FacetInnerMode::GroupedScatter, data.panels);
			panels.x.resize(res.cells.size());
			panels.y.resize(res.cells.size());
			for (size_t f = 0; f < res.cells.size(); f++)
			{
				auto &cell = panels.plot.cells[f];
				cell.group_data = make_groups(f);
				for (auto &gd : cell.group_data)
					gd.extendRange(show_ellipses, panels.x[f].lo, panels.x[f].hi, panels.y[f].lo, panels.y[f].hi);
			}
			panels.x_limits = panels.y_limits = [](const Extent &e) -> std::optional<Range> {
				const double pad = (e.hi > e.lo) ? (e.hi - e.lo) * 0.1 : 0.5;   // with room for the names of the groups
				return Range(e.lo - pad, e.hi + pad);
			};
			title += facet_suffix;
			if (pooled) title += pooled_suffix;
			panels.plot.group_labels = data.group_levels;
			panels.plot.style_labels = data.style_levels;
			panels.plot.reverse_axes = true;
			panels.plot.show_ellipses = show_ellipses;
			panels.plot.x_label = x_name_q;
			panels.plot.y_label = y_name_q;
			panels.plot.title = title;
			showPanels(std::move(panels));
		}
		else
		{
			// Single panel: the user's customization is applied at the end of this function, as for the other plots.
			m_plot->setPathData(make_groups(0), data.group_levels, data.style_levels, x_name_q, y_name_q, title, caption,
			                    show_ellipses, true, true);
		}
		if (!moves && m_note.isEmpty())
			m_note = (g_col >= 0) ? tr("%1 has a single value in each group: there is no movement to show.").arg(m_spec.path)
			                      : tr("%1 has a single value: there is no movement to show.").arg(m_spec.path);
		if (f_col >= 0) return;
	}

	// ====================================================================
	// Heatmap — the table of two categorical variables: counts, percentages
	// of the rows or of the columns, or means of a variable. Faceted: one
	// table per facet level, with the same rows, columns and color scale.
	// ====================================================================
	if (kind == KHeatmap)
	{
		using Kind = PlotWidget::ColorScale::Kind;
		const auto table = computeEdaTable(xc, yc, cols);
		const auto &res = table.result;
		const auto cell_kind = m_spec.cells;
		const bool means = cell_kind == eda::CellValue::Mean;
		if (res.count == 0) {
			if (means) setHint(tr("No row has a value for both %1 and %2, and a numeric value for %3.")
			                   .arg(x_name_q, y_name_q, m_spec.value));
			m_plot->clear();
			return;
		}

		const bool pooled = cols.pool >= 0;
		QString title = means ? (table.percent ? tr("%1 = 1 by %2 and %3") : tr("Mean of %1 by %2 and %3"))
		                        .arg(m_spec.value, y_name_q, x_name_q)
		                      : y_name_q + QStringLiteral(" ~ ") + x_name_q;
		title += facet_suffix;
		if (pooled) title += pooled_suffix;

		const double unit = (means && table.percent) ? 100 : 1;
		const double hi = unit * res.maximum(cell_kind);
		switch (cell_kind)
		{
		case eda::CellValue::Count:
			setColorScale(0, hi, tr("Count"), Kind::Count, true);
			break;
		case eda::CellValue::RowPercent:
			setColorScale(0, hi, tr("Percent of the row"), Kind::Percent, true);
			break;
		case eda::CellValue::ColumnPercent:
			setColorScale(0, hi, tr("Percent of the column"), Kind::Percent, true);
			break;
		case eda::CellValue::Mean:
			setColorScale(unit * res.minimum(cell_kind), hi,
			              table.percent ? tr("Percent of %1 = 1").arg(m_spec.value) : tr("Mean of %1").arg(nameWithUnit(m_spec.value)),
			              table.percent ? Kind::Percent : Kind::Number, false);
			break;
		}

		auto values = [&](size_t f) {
			std::vector<std::vector<double>> rows;
			for (auto &line : res.cells[f])
			{
				rows.emplace_back();
				for (auto &cell : line) rows.back().push_back(table.value(cell, cell_kind));
			}
			return rows;
		};
		if (f_col < 0)
		{
			// Single panel: the user's customization is applied at the end of this function, as for the other plots.
			m_plot->setHeatmapData(table.columns, table.rows, values(0), x_name_q, y_name_q, title);
		}
		else
		{
			Panels panels(PlotWidget::FacetInnerMode::Heatmap, table.panels);
			for (size_t f = 0; f < res.cells.size(); f++) panels.plot.cells[f].heatmap_values = values(f);
			panels.plot.categories = table.columns;
			panels.plot.heatmap_rows = table.rows;
			panels.plot.x_label = x_name_q;
			panels.plot.y_label = y_name_q;
			panels.plot.title = title;
			showPanels(std::move(panels));
			return;
		}
	}

	// ====================================================================
	// Ridgelines: the density curve of each level of Group on its own row,
	// in one panel or in several of them.
	// ====================================================================
	if (ridges)
	{
		partitionRows();
		const size_t npanel = panel_rows.size();
		std::vector<std::map<QString, std::vector<double>>> values(npanel);
		LevelOrder group_order;
		for (size_t f = 0; f < npanel; f++)
			for (intptr_t r : panel_rows[f])
			{
				const auto group = dt->get_cell(r, g_col);
				if (xc(r).empty() || group.empty()) continue;
				const double d = xn(r);
				if (!std::isfinite(d)) continue;
				const QString level = QString::fromUtf8(group.data(), (int) group.size());
				values[f][level].push_back(d);
				group_order.add({ level }, { r });
			}
		const auto levels = arrange(group_name_q, group_order.levels());
		if (levels.empty()) { m_plot->clear(); return; }

		Panels panels(PlotWidget::FacetInnerMode::Ridges, panel_list);
		panels.x.resize(npanel);
		panels.y.resize(npanel);
		double peak = 0;
		const size_t ncol = panel_list.columnCount();
		for (size_t f = 0; f < npanel; f++)
		{
			// With a free Y axis, the rows are the levels of the panels with this axis.
			auto &cell = panels.plot.cells[f];
			std::vector<size_t> rows;
			for (size_t k = 0; k < levels.size(); k++)
			{
				bool shown = !m_spec.free_y;
				for (size_t g = 0; g < npanel && !shown; g++)
					shown = (panel_list.rows.empty() ? g == f : g / ncol == f / ncol) && values[g].count(levels[k]);
				if (shown) rows.push_back(k);
			}
			if (m_spec.free_y) cell.categories = permuted(levels, rows);
			for (size_t row = 0; row < rows.size(); row++)
			{
				panels.y[f].add(-double(row));
				auto it = values[f].find(levels[rows[row]]);
				if (it == values[f].end()) continue;
				PlotWidget::Ridge ridge;
				ridge.row = int(row);
				ridge.color_index = int(rows[row]);
				const auto [lo, hi] = std::minmax_element(it->second.begin(), it->second.end());
				if (*lo < *hi)
				{
					auto curve = buildDensityCurve(std::move(it->second), 0, std::nan(""), std::nan(""), 0, ridge.color_index);
					ridge.x = std::move(curve.x);
					ridge.y = std::move(curve.y);
					for (double v : ridge.y) peak = std::max(peak, v);
				}
				else ridge.values = { *lo };
				for (double v : ridge.x) panels.x[f].add(v);
				for (double v : ridge.values) panels.x[f].add(v);
				cell.ridges.push_back(std::move(ridge));
			}
		}
		// The same vertical scale in every row of every panel: the highest curve takes the height of 1.6 rows.
		for (size_t f = 0; f < npanel; f++)
			for (auto &ridge : panels.plot.cells[f].ridges)
				for (double &v : ridge.y)
				{
					v *= 1.6 / peak;
					panels.y[f].add(v - ridge.row);
				}
		const QString title = x_name_q + QStringLiteral(" by ") + group_name_q + facet_suffix;
		if (!panelled)
		{
			m_plot->setRidgeData(std::move(panels.plot.cells[0].ridges), levels, x_name_q, group_name_q, title);
			applyCustomization();
			return;
		}
		panels.x_limits = [](const Extent &e) -> std::optional<Range> {
			return e.hi > e.lo ? Range(e.lo, e.hi) : Range(e.lo - 0.5, e.hi + 0.5);
		};
		panels.y_limits = [](const Extent &e) -> std::optional<Range> { return Range(e.lo - 0.3, std::max(e.hi, 0.4) + 0.1); };
		panels.plot.group_labels = levels;
		panels.plot.x_label = x_name_q;
		panels.plot.y_label = group_name_q;
		panels.plot.title = title;
		showPanels(std::move(panels));
		return;
	}

	// ── Helper: the density contours of the points of a scatter plot, or of a group ──
	QStringList no_contours;   // the groups that do not have enough points
	auto contoursOf = [&](const std::vector<double> &x, const std::vector<double> &y, const QString &group) {
		if (!contours || x.empty()) return std::vector<eda::DensityRegion>();
		eda::Density2DOptions options;
		options.regions = m_spec.contour_levels;
		options.adjust = m_spec.bandwidth;
		auto density = eda::density_2d(x, y, options);
		QString name = group;
		name.replace(QChar(0x1F), QStringLiteral(" × "));
		if (!density.valid() && !no_contours.contains(name)) no_contours << name;
		return std::move(density.regions);
	};
	auto groupContours = [&](const PlotWidget::GroupData &gd) { return contoursOf(gd.x, gd.y, gd.label); };
	auto noteContours = [&]() {
		if (no_contours.isEmpty()) return;
		const QString reason = tr("a contour needs at least 20 points that vary in both directions");
		if (g_col < 0)
		{
			addNote(m_note, panelled ? tr("Some panels have no contours: %1.").arg(reason) : tr("There are no contours: %1.").arg(reason));
			return;
		}
		QString names = no_contours.mid(0, 6).join(QStringLiteral(", "));
		if (no_contours.size() > 6) names += QStringLiteral("…");
		addNote(m_note, panelled ? tr("Contours are missing for %1 in some panels: %2.").arg(names, reason)
		                         : tr("There are no contours for %1: %2.").arg(names, reason));
	};

	// ====================================================================
	// Faceted dispatch — when Facet is active, partition rows by facet
	// level, build a per-cell data structure, then ship the whole thing
	// to PlotWidget::setFacetedData() which lays them out as small
	// multiples with shared axes. Group remains live inside each panel
	// (overlaid histograms / dodged boxes / grouped scatter).
	// ====================================================================
	if (panelled) {
		partitionRows();
		if (panel_rows.empty()) { m_plot->clear(); return; }

		// The rows of all the panels, in the order of the table: levels found in this order are those of the plot
		// without Facet, so that a group keeps its colour when Facet is set or removed.
		std::vector<intptr_t> all_rows;
		for (auto &rows : panel_rows) all_rows.insert(all_rows.end(), rows.begin(), rows.end());
		std::sort(all_rows.begin(), all_rows.end());

		using Inner = PlotWidget::FacetInnerMode;
		Panels panels(kind == KHistogram ? Inner::Histogram : kind == KBoxPlot ? Inner::BoxPlot
		              : g_col >= 0 ? Inner::GroupedScatter : Inner::Scatter, panel_list);
		const size_t npanel = panel_rows.size();
		panels.x.resize(npanel);
		panels.y.resize(npanel);
		auto &group_labels = panels.plot.group_labels;
		auto &style_labels = panels.plot.style_labels;
		bool show_ellipses = m_spec.ellipses;
		double conf = m_spec.ellipse_level / 100.0;
		double chi2_scale = -2.0 * std::log(1.0 - conf);
		bool pooled = false;   // scatter: the points are means (Pool by)
		bool styled = false;   // scatter: the shapes vary with Style

		if (kind == KHistogram)
		{
			// Pooled values & groups → shared bin edges, stable group order.
			std::vector<double> all_vals;
			std::vector<QString> all_groups;
			for (intptr_t r : all_rows) {
				auto v = xc(r);
				if (v.empty()) continue;
				if (g_col >= 0 && dt->get_cell(r, g_col).empty()) continue;
				double d = xn(r); bool ok = !std::isnan(d);
				if (!ok || !std::isfinite(d)) continue;
				all_vals.push_back(d);
				if (g_col >= 0) {
					auto vg = dt->get_cell(r, g_col);
					all_groups.push_back(QString::fromUtf8(vg.data(), (int)vg.size()));
				}
			}
			if (all_vals.empty()) { m_plot->clear(); return; }

			std::vector<PlotWidget::HistBin> ref_bins;
			if (g_col >= 0) {
				ref_bins = PlotWidget::computeGroupedBins(all_vals, all_groups, group_labels, nbins,
				                                          chosenOrder(group_name_q, all_groups));
			} else {
				ref_bins = PlotWidget::computeBins(all_vals, nbins);
			}
			if (ref_bins.empty()) { m_plot->clear(); return; }
			double rlo = ref_bins.front().lo;
			double rhi = ref_bins.back().hi;
			int rnb = (int)ref_bins.size();
			double rbw = (rhi - rlo) / rnb;
			panels.all_x = Extent{ rlo, rhi };
			panels.x_limits = [](const Extent &e) -> std::optional<Range> { return Range(e.lo, e.hi); };

			// Per-cell binning against the shared edges. Walk row indices
			// directly rather than calling computeBins (which would recompute
			// edges from per-cell mins/maxes — defeats the purpose).
			std::map<QString, int> g_idx;
			for (int i = 0; i < (int)group_labels.size(); i++)
				g_idx[group_labels[i]] = i;
			int ng = (int)group_labels.size();

			bool want_density = edaDensityWanted();

			for (size_t f = 0; f < npanel; f++) {
				auto &cell = panels.plot.cells[f];
				cell.bins.resize(rnb);
				for (int i = 0; i < rnb; i++) {
					cell.bins[i].lo = rlo + i * rbw;
					cell.bins[i].hi = rlo + (i + 1) * rbw;
					cell.bins[i].count = 0;
					if (g_col >= 0) cell.bins[i].group_counts.assign(ng, 0);
				}
				// Density inputs: when density is requested, collect raw
				// values (ungrouped) or per-group raw values (grouped) in
				// the same row pass so we don't iterate the cell's rows
				// twice. Empty when density is off.
				std::vector<double> dens_vals;
				std::vector<std::vector<double>> dens_vals_by_group;
				if (want_density) {
					if (g_col < 0) dens_vals.reserve(panel_rows[f].size());
					else dens_vals_by_group.assign(ng, std::vector<double>{});
				}

				for (intptr_t r : panel_rows[f]) {
					auto v = xc(r);
					if (v.empty()) continue;
					if (g_col >= 0 && dt->get_cell(r, g_col).empty()) continue;
					double d = xn(r); bool ok = !std::isnan(d);
					if (!ok || !std::isfinite(d)) continue;
					int bi = (int)((d - rlo) / rbw);
					if (bi < 0) bi = 0;
					if (bi >= rnb) bi = rnb - 1;
					cell.bins[bi].count++;
					int g_for_density = -1;
					if (g_col >= 0) {
						auto vg = dt->get_cell(r, g_col);
						auto qg = QString::fromUtf8(vg.data(), (int)vg.size());
						auto it = g_idx.find(qg);
						if (it != g_idx.end()) {
							cell.bins[bi].group_counts[it->second]++;
							g_for_density = it->second;
						}
					}
					if (want_density) {
						if (g_col < 0) dens_vals.push_back(d);
						else if (g_for_density >= 0)
							dens_vals_by_group[g_for_density].push_back(d);
					}
				}

				// Build density curve(s) for this cell. Each curve is
				// scaled to the local count so the curve heights match
				// the bars in the SAME cell — densities don't get
				// renormalized across panels.
				if (want_density) {
					if (g_col < 0) {
						if (dens_vals.size() >= 2) {
							int local_n = (int)dens_vals.size();
							auto c = buildDensityCurve(std::move(dens_vals), nbins,
							                            rlo, rhi, local_n, -1);
							if (!c.x.empty()) cell.density_curves.push_back(std::move(c));
						}
					} else {
						for (int gi = 0; gi < ng; gi++) {
							auto &gv = dens_vals_by_group[gi];
							if (gv.size() < 2) continue;
							int gn = (int)gv.size();
							auto c = buildDensityCurve(std::move(gv), nbins,
							                            rlo, rhi, gn, gi);
							if (!c.x.empty()) cell.density_curves.push_back(std::move(c));
						}
					}
				}
				// The bars and the curves of the panel. The curves are not cut by the axis if there are no bars.
				if (!density_only)
					for (auto &bin : cell.bins)
						if (bin.count > 0) {
							panels.x[f].add(bin.lo);
							panels.x[f].add(bin.hi);
							if (bin.group_counts.empty()) panels.y[f].add(bin.count);
							for (int c : bin.group_counts) panels.y[f].add(c);
						}
				for (auto &c : cell.density_curves) {
					if (density_only) {
						for (double v : c.x) panels.x[f].add(v);
						for (double v : c.y) panels.y[f].add(v);
					}
				}
			}
			// Density only: the shared X axis covers the curves, which extend beyond the bins.
			if (density_only)
				for (auto &extent : panels.x) panels.all_x->add(extent);
			panels.y_limits = [density_only](const Extent &e) -> std::optional<Range> {
				if (density_only) return Range(0.0, e.hi > 0 ? e.hi * 1.08 : 1.0);
				return Range(0.0, std::max(e.hi, 1.0) * 1.08);
			};
		}
		else if (kind == KBoxPlot)
		{
			std::vector<BoxValues> values(npanel);
			LevelOrder group_order, category_order;
			for (size_t f = 0; f < npanel; f++) {
				values[f] = collectBoxValues(panel_rows[f]);
				for (double v : values[f].vals) panels.y[f].add(v);
				group_order.add(values[f].style_groups, values[f].first_rows);
				category_order.add(values[f].groups, values[f].first_rows);
			}
			pooled = cols.pool >= 0;
			group_labels = arrange(group_name_q, group_order.levels());
			const auto categories = arrange(x_name_q, category_order.levels());
			panels.plot.categories = categories;
			for (size_t f = 0; f < npanel; f++) {
				auto &cell = panels.plot.cells[f];
				cell.boxes = PlotWidget::computeBoxStats(values[f].groups, values[f].vals, values[f].rows,
				                                         values[f].style_groups, group_labels);
				if (m_spec.free_x)
					cell.categories = permuted(categories, panelCategories(panels.list, f, categories.size(), [&](size_t g, size_t k) {
						return std::find(values[g].groups.begin(), values[g].groups.end(), categories[k]) != values[g].groups.end();
					}));
			}
			panels.y_limits = padded(0.06);
		}
		else if (kind == KScatter)
		{
			intptr_t l_col = resolveCombo(m_spec.label);
			intptr_t p_col = resolveCombo(m_spec.pool);
			intptr_t s_col = (g_col >= 0) ? resolveCombo(m_spec.style) : -1;
			pooled = (p_col >= 0);
			styled = (s_col >= 0);

			// The points of all the panels first: the levels of Group and Style that they have are numbered once, so
			// that a group has the same colour, and a style the same shape, in every panel and in the legend.
			std::vector<ScatterPoints> points;
			LevelOrder group_order, style_order;
			for (auto &rows : panel_rows) {
				points.push_back(collectScatterPoints(rows, l_col, p_col, s_col));
				group_order.add(points.back().groups, points.back().first_rows);
				style_order.add(points.back().styles, points.back().first_rows);
			}
			group_labels = arrange(group_name_q, group_order.levels());
			style_labels = arrange(m_spec.style, style_order.levels());

			for (size_t f = 0; f < npanel; f++) {
				auto &cell = panels.plot.cells[f];
				auto &pts = points[f];
				// The axes show the points as drawn (the means, with Pool by), and their ellipses.
				auto extend = [&](double x, double y, double dx, double dy) {
					for (double v : { x - dx, x + dx }) panels.x[f].add(v);
					for (double v : { y - dy, y + dy }) panels.y[f].add(v);
				};
				for (size_t i = 0; i < pts.x.size(); i++) extend(pts.x[i], pts.y[i], 0, 0);
				auto extendContours = [&](const std::vector<eda::DensityRegion> &regions) {
					eda::extend_range(regions, panels.x[f].lo, panels.x[f].hi, panels.y[f].lo, panels.y[f].hi);
				};
				if (g_col < 0) {
					cell.contours = contoursOf(pts.x, pts.y, QString());
					extendContours(cell.contours);
					if (m_spec.regression) {
						auto line = fitLine(pts.x, pts.y);
						cell.show_regression = line.valid;
						cell.reg_intercept = line.intercept;
						cell.reg_slope = line.slope;
						cell.reg_r2 = line.r2;
					}
					cell.x = std::move(pts.x);
					cell.y = std::move(pts.y);
					cell.point_labels = std::move(pts.labels);
					cell.source_rows = std::move(pts.rows);
					for (double v : pts.colors) extendColors(v);
					cell.point_values = std::move(pts.colors);
				} else {
					cell.group_data = PlotWidget::buildGroups(pts.groups, pts.x, pts.y, chi2_scale, pts.labels, pts.styles,
					                                          pts.rows, group_labels, style_labels);
					for (auto &gd : cell.group_data) {
						gd.contours = groupContours(gd);
						extendContours(gd.contours);
						if (!show_ellipses || !gd.ellipse_valid) continue;
						double c = std::cos(gd.ellipse_angle), s = std::sin(gd.ellipse_angle);
						extend(gd.mean_x, gd.mean_y, std::hypot(gd.ellipse_a * c, gd.ellipse_b * s),
						       std::hypot(gd.ellipse_a * s, gd.ellipse_b * c));
					}
				}
			}
			if (std::all_of(panels.x.begin(), panels.x.end(), [](auto &e) { return e.empty(); })) { m_plot->clear(); return; }
			noteContours();
			applyColorScale();
			panels.colors.lo = color_lo;
			panels.colors.hi = color_hi;
			panels.x_limits = panels.y_limits = padded(0.06);
		}

		// Build axis labels and title.
		QString axis_x_label = box_single ? QString() : x_name_q;
		QString axis_y_label = box_single ? x_name_q
			: (kind == KBoxPlot || kind == KScatter) ? y_name_q : density_only ? tr("Density") : tr("Count");
		QString global_title;
		if ((kind == KScatter || kind == KBoxPlot) && !box_single)
			global_title = m_y_title + QStringLiteral(" ~ ") + x_name_q;
		else
			global_title = x_name_q;
		if (g_col >= 0) global_title += QStringLiteral(" by ") + group_name_q;
		if (styled) global_title += QStringLiteral(" \u00D7 ") + m_spec.style;
		global_title += facet_suffix;
		if (pooled) global_title += pooled_suffix;

		panels.plot.x_label = axis_x_label;
		panels.plot.y_label = axis_y_label;
		panels.plot.title = global_title;
		panels.plot.reverse_axes = formant;
		panels.plot.show_means = m_spec.means;
		panels.plot.show_ellipses = show_ellipses;
		panels.plot.show_regression = m_spec.regression;
		showPanels(std::move(panels));
		return;
	}

	// ====================================================================
	// Non-faceted dispatch — single-panel plot with optional Group.
	// ====================================================================

	if (kind == KHistogram)
	{
		std::vector<double> vals;
		std::vector<QString> groups;
		vals.reserve(nr);
		if (g_col >= 0) groups.reserve(nr);
		for (intptr_t r = 0; r < nr; r++) {
			auto v = xc(r);
			if (v.empty()) continue;
			if (g_col >= 0 && dt->get_cell(r, g_col).empty()) continue;
			double d = xn(r); bool ok = !std::isnan(d);
			if (!ok || !std::isfinite(d)) continue;
			vals.push_back(d);
			if (g_col >= 0) {
				auto vg = dt->get_cell(r, g_col);
				groups.push_back(QString::fromUtf8(vg.data(), (int)vg.size()));
			}
		}
		if (vals.empty()) { m_plot->clear(); return; }

		QString title = x_name_q;
		if (g_col >= 0) title += QStringLiteral(" by ") + group_name_q;

		if (g_col >= 0) {
			bool want_density = edaDensityWanted();
			// Build per-group density curves before moving vals/groups
			// into the plot — each curve uses its group's count for
			// scaling so the curve heights match the (overlaid) bars.
			const auto group_levels = chosenOrder(group_name_q, groups);
			std::vector<PlotWidget::DensityCurve> curves;
			if (want_density) {
				// Discover groups in first-seen order, matching how
				// computeGroupedBins assigns palette slots.
				std::vector<QString> g_order;
				std::map<QString, int> g_idx;
				for (size_t i = 0; i < groups.size(); i++) {
					if (g_idx.find(groups[i]) == g_idx.end()) {
						g_idx[groups[i]] = (int)g_order.size();
						g_order.push_back(groups[i]);
					}
				}
				g_order = arrange(group_name_q, g_order);
				// Pool the X support so every group's curve spans the
				// same range — keeps visual comparison meaningful.
				double pool_lo = *std::min_element(vals.begin(), vals.end());
				double pool_hi = *std::max_element(vals.begin(), vals.end());
				for (int gi = 0; gi < (int)g_order.size(); gi++) {
					std::vector<double> gv;
					for (size_t i = 0; i < vals.size(); i++)
						if (groups[i] == g_order[gi]) gv.push_back(vals[i]);
					if (gv.size() < 2) continue;
					int gn = (int)gv.size();
					auto c = buildDensityCurve(std::move(gv), nbins,
					                            pool_lo, pool_hi, gn, gi);
					if (!c.x.empty()) curves.push_back(std::move(c));
				}
			}
			m_plot->setHistogramData(std::move(vals), std::move(groups),
			                              x_name_q, density_only ? tr("Density") : tr("Count"), title, nbins, group_levels);
			if (!curves.empty()) m_plot->setDensityCurves(std::move(curves));
			else m_plot->clearDensityCurve();
		} else {
			std::vector<double> vals_copy;
			bool want_density = edaDensityWanted() && vals.size() >= 2;
			if (want_density) vals_copy = vals;
			m_plot->setHistogramData(std::move(vals), x_name_q, density_only ? tr("Density") : tr("Count"),
			                              title, nbins);
			if (want_density) attachDensityCurve(std::move(vals_copy), nbins);
			else m_plot->clearDensityCurve();
		}
	}
	else if (kind == KBoxPlot)
	{
		std::vector<intptr_t> all_rows(nr);
		std::iota(all_rows.begin(), all_rows.end(), intptr_t(0));
		auto [groups, style_groups, vals, rows, first_rows] = collectBoxValues(all_rows);
		if (vals.empty()) { m_plot->clear(); return; }
		QString title = box_single ? x_name_q : y_name_q + QStringLiteral(" ~ ") + x_name_q;
		if (g_col >= 0) title += QStringLiteral(" | ") + group_name_q;
		if (cols.pool >= 0) title += pooled_suffix;
		const auto group_levels = box_single ? std::vector<QString>() : chosenOrder(x_name_q, groups);
		const auto style_levels = chosenOrder(group_name_q, style_groups);
		m_plot->setBoxPlotData(std::move(groups), std::move(vals),
		                            box_single ? QString() : x_name_q,
		                            box_single ? x_name_q : y_name_q, title,
		                            std::move(rows), std::move(style_groups),
		                            m_spec.means, group_levels, style_levels);
	}
	else if (kind == KScatter && !paths)
	{
		bool has_label = (!m_spec.label.isEmpty());
		intptr_t l_col = resolveCombo(m_spec.label);
		intptr_t p_col = resolveCombo(m_spec.pool);
		intptr_t s_col = (g_col >= 0) ? resolveCombo(m_spec.style) : -1;
		std::vector<intptr_t> all_rows(nr);
		std::iota(all_rows.begin(), all_rows.end(), intptr_t(0));
		auto pts = collectScatterPoints(all_rows, l_col, p_col, s_col);
		if (pts.x.empty()) { m_plot->clear(); return; }

		if (g_col >= 0)
		{
			// ── Grouped scatter ──
			bool show_means_local = m_spec.means;
			bool show_ellipses_local = m_spec.ellipses;
			bool show_regression_lines = m_spec.regression;
			double conf_local = m_spec.ellipse_level / 100.0;
			double chi2_scale_local = -2.0 * std::log(1.0 - conf_local);

			QString title = y_name_q + QStringLiteral(" ~ ") + x_name_q
				+ QStringLiteral(" | ") + group_name_q;
			if (s_col >= 0)
				title += QStringLiteral(" \u00D7 ") + m_spec.style;
			if (has_label && l_col != g_col)
				title += QStringLiteral(" / ") + m_spec.label;
			if (p_col >= 0)
				title += pooled_suffix;

			const auto group_levels = chosenOrder(group_name_q, pts.groups);
			const auto style_levels = chosenOrder(m_spec.style, pts.styles);
			m_plot->setGroupedScatterData(
				std::move(pts.groups), std::move(pts.x), std::move(pts.y),
				x_name_q, y_name_q, title,
				show_means_local, show_ellipses_local, chi2_scale_local,
				formant, formant,
				std::move(pts.labels), std::move(pts.styles), std::move(pts.rows),
				show_regression_lines, group_levels, style_levels);
			if (contours) m_plot->setGroupContours(groupContours);
		}
		else
		{
			// ── Plain scatter (no Group) ──
			FittedLine line;
			if (m_spec.regression) line = fitLine(pts.x, pts.y);

			auto regions = contoursOf(pts.x, pts.y, QString());
			QString title = y_name_q + QStringLiteral(" ~ ") + x_name_q;
			if (has_label && l_col >= 0)
				title += QStringLiteral(" / ") + m_spec.label;
			if (p_col >= 0)
				title += pooled_suffix;

			m_plot->setData(std::move(pts.x), std::move(pts.y), x_name_q, y_name_q,
			                     title, PlotWidget::RefLine::None, formant, formant,
			                     std::move(pts.labels), std::move(pts.rows));
			for (double v : pts.colors) extendColors(v);
			m_plot->setPointValues(std::move(pts.colors));
			applyColorScale();
			m_plot->setPointContours(std::move(regions));

			if (line.valid)
				m_plot->setRegressionLine(line.intercept, line.slope, line.r2);
			else
				m_plot->clearRegressionLine();
		}
		noteContours();
	}

	// The user's customization is applied at the very end, so that it overrides the title, the labels and the limits set above.
	applyCustomization();
}



// =====================================================================
// EDA descriptive statistics
// =====================================================================

// Compute the median of a sorted vector.
static double sorted_median(const std::vector<double> &v)
{
	if (v.empty()) return 0;
	size_t n = v.size();
	if (n % 2 == 1) return v[n / 2];
	return (v[n / 2 - 1] + v[n / 2]) * 0.5;
}

// Compute Q1 of a sorted vector (lower quartile).
static double sorted_q1(const std::vector<double> &v)
{
	if (v.size() < 2) return v.empty() ? 0 : v[0];
	size_t n = v.size();
	double idx = 0.25 * (n - 1);
	size_t lo = (size_t)std::floor(idx);
	double frac = idx - lo;
	if (lo + 1 >= n) return v[lo];
	return v[lo] * (1.0 - frac) + v[lo + 1] * frac;
}

// Compute Q3 of a sorted vector (upper quartile).
static double sorted_q3(const std::vector<double> &v)
{
	if (v.size() < 2) return v.empty() ? 0 : v[0];
	size_t n = v.size();
	double idx = 0.75 * (n - 1);
	size_t lo = (size_t)std::floor(idx);
	double frac = idx - lo;
	if (lo + 1 >= n) return v[lo];
	return v[lo] * (1.0 - frac) + v[lo + 1] * frac;
}

void ExplorePlotter::computeSummary(ExploreSummary &result) const
{

	// X is the primary variable; Y is optional. A single-variable boxplot set
	// through Y alone reads Y as X (see the constructor).
	if (!m_data || m_x.isEmpty())
		return;
	if (!m_part && hasSeveralMeasurements())
	{
		computeMeasurementsSummary(result);
		return;
	}

	auto *dt = m_data;
	intptr_t nc = dt->column_count();
	intptr_t nr = dt->row_count();

	auto find_col = [&](const QString &qname) -> intptr_t {
		String name(qname.toUtf8().constData());
		for (intptr_t j = 0; j < nc; j++) {
			if (dt->get_header(j) == name) return j;
		}
		return -1;
	};
	auto combo_col = [&](const QString &name) -> intptr_t {
		return name.isEmpty() ? -1 : find_col(name);
	};
	auto qstr = [](const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); };

	// ── X and Y (either may be a virtual column) ──
	auto x_name_q = m_x;
	auto x_name = String(x_name_q.toUtf8().constData());
	intptr_t x_col = find_col(x_name_q);
	Array<String> x_virtual_cells;
	bool x_virtual = false;
	if (x_col < 0)
	{
		if (isVirtualColumn(x_name_q))
		{
			x_virtual_cells = buildVirtualEdaCells(x_name_q);
			x_virtual = !x_virtual_cells.empty();
		}
		if (!x_virtual) return;
	}
	auto xc = [&](intptr_t r) -> String {
		return x_virtual ? x_virtual_cells[r] : dt->get_cell(r, x_col);
	};

	bool has_y = !m_y.isEmpty();
	QString y_name_q;
	String y_name;
	intptr_t y_col = -1;
	Array<String> y_virtual_cells;
	bool y_virtual = false;
	if (has_y)
	{
		y_name_q = m_y;
		y_name = String(y_name_q.toUtf8().constData());
		y_col = find_col(y_name_q);
		if (y_col < 0)
		{
			if (isVirtualColumn(y_name_q))
			{
				y_virtual_cells = buildVirtualEdaCells(y_name_q);
				y_virtual = !y_virtual_cells.empty();
			}
			if (!y_virtual) return;
		}
	}
	ExplorePlotType ptype = m_spec.type;
	bool x_numeric, y_numeric;
	edaNumericTypes(ptype, x_name, has_y, y_name, x_numeric, y_numeric);
	auto yc = [&](intptr_t r) -> String {
		return y_virtual ? y_virtual_cells[r] : (y_col >= 0 ? dt->get_cell(r, y_col) : String());
	};
	// Values as numbers, at the precision the table stores them: get_cell() rounds a concordance's measurements for
	// display. Virtual columns hold exact text ("%.17g"). NaN if the cell is missing or not numeric. A formant
	// chart in Bark or ERB converts the frequencies here, so that everything drawn (and its summary) is in that
	// scale.
	const FormantScale fscale = formantScale();
	auto scaled = [fscale](double hz) -> double {
		if (fscale == FormantScale::Bark) return std::isfinite(hz) ? speech::hertz_to_bark(hz) : hz;
		if (fscale == FormantScale::Erb) return std::isfinite(hz) ? speech::hertz_to_erb(hz) : hz;
		return hz;
	};
	auto xn = [&](intptr_t r) -> double {
		return toAxisScale(m_x_value_scale, scaled(x_virtual ? DataTable::parse_numeric_cell(x_virtual_cells[r].view())
		                                                     : dt->get_number(r, x_col)));
	};
	auto yn = [&](intptr_t r) -> double {
		if (y_virtual) return toAxisScale(m_y_scale, scaled(DataTable::parse_numeric_cell(y_virtual_cells[r].view())));
		return (y_col >= 0) ? toAxisScale(m_y_scale, scaled(dt->get_number(r, y_col))) : std::nan("");
	};
	// Third variable of the 3D formant chart.
	const bool chart3d = m_spec.type == ExplorePlotType::FormantChart && m_spec.formant_pair == FormantPair::F1F2F3;
	intptr_t z_col = (chart3d && !m_spec.z.isEmpty())
	                 ? dt->find_column(String(m_spec.z.toUtf8().constData())) : -1;
	QString z_name_q = (z_col >= 0) ? m_spec.z : QString();
	auto zn = [&](intptr_t r) -> double {
		return (z_col >= 0) ? scaled(dt->get_number(r, z_col)) : std::nan("");
	};
	auto to_num = [](double v, double &d) -> bool {
		d = v;
		return std::isfinite(d);
	};

	// ── Which summary, matching the plot ──
	enum class Mode { Histogram, BarChart, MeanBars, Scatter, Scatter3D, Proportion, Rate, BoxPlot, Contingency, Trajectory,
	                  Paths };
	Mode mode;
	if (chart3d) {
		if (!has_y || !x_numeric || !y_numeric || z_col < 0) return;
		mode = Mode::Scatter3D;
	}
	else if (ptype == ExplorePlotType::Trajectory) {
		if (!has_y || !x_numeric || !y_numeric) return;   // no plot, no summary
		mode = Mode::Trajectory;
	}
	else if (ptype == ExplorePlotType::Proportion && has_y && x_numeric && y_numeric) {
		mode = Mode::Rate;
	}
	else if (!has_y) {
		mode = x_numeric ? Mode::Histogram : Mode::BarChart;
	}
	else if (x_numeric && y_numeric) {
		mode = (pathColumn() >= 0) ? Mode::Paths : Mode::Scatter;
	}
	else if (!x_numeric && y_numeric) {
		mode = (ptype == ExplorePlotType::Proportion) ? Mode::Proportion
		     : (ptype == ExplorePlotType::BarChart || ptype == ExplorePlotType::Means) ? Mode::MeanBars : Mode::BoxPlot;
	}
	else if (!x_numeric && !y_numeric) {
		mode = Mode::Contingency;
	}
	else {
		return; // numeric X with categorical Y: no plot, no summary
	}

	// ── Groupings, exactly as the plot applies them ──
	// Facet splits the plot into panels and Group splits each panel (overlaid histograms, dodged bars and boxes,
	// coloured scatter groups and proportion curves; heatmaps have no Group). The statistics are computed for each
	// panel and group, which appear as the leading columns of the table. Like the plot, rows with no value for the
	// Facet or Group variable are left out. The plot also drops rows without a Label or a Pool level (scatter) and
	// without a Style (grouped scatter).
	intptr_t f_col = combo_col(m_spec.facet);
	intptr_t g_col = (mode == Mode::Contingency) ? -1 : combo_col(m_spec.group);
	const EdaColumns cols = edaColumns(mode == Mode::Trajectory ? ExplorePlotType::Trajectory
	                                 : mode == Mode::Paths ? ExplorePlotType::FormantChart
	                                 : (mode == Mode::Proportion || mode == Mode::Rate) ? ExplorePlotType::Proportion
	                                 : mode == Mode::BoxPlot ? ExplorePlotType::BoxPlot
	                                 : mode == Mode::Contingency ? ExplorePlotType::Heatmap
	                                 : (mode == Mode::BarChart || mode == Mode::MeanBars) ? ptype : ExplorePlotType::Auto);
	intptr_t l_col = -1, s_col = cols.style, p_col = cols.pool;
	if (mode == Mode::Scatter)
	{
		l_col = combo_col(m_spec.label);
		p_col = combo_col(m_spec.pool);
		if (g_col >= 0) s_col = combo_col(m_spec.style);
	}
	// The color scale of a scatter plot: its variable is summarized too, and the rows without a value are left out.
	const intptr_t c_col = (mode == Mode::Scatter) ? colorColumn(ptype == ExplorePlotType::FormantChart ? ptype : ExplorePlotType::Scatter)
	                                               : -1;
	const intptr_t f2_col = (f_col >= 0) ? combo_col(m_spec.facet_rows) : -1;
	QString group_name_q = (g_col >= 0) ? m_spec.group : QString();

	// Panels (facet levels) and group levels in first-seen order, as in the plot. Without Facet there is one panel
	// with every row; without Group, one unnamed group.
	struct Panel { QStringList keys; std::vector<intptr_t> rows; };
	std::vector<Panel> panels;
	std::vector<int> panel_index;
	{
		EdaColumns columns;
		columns.facet = f_col;
		columns.facet_rows = f2_col;
		PanelList list;
		std::vector<int> index;
		indexPanels(columns, {}, index, list);
		std::vector<int> position(list.count());
		for (size_t f : list.byColumn())
		{
			position[f] = int(panels.size());
			panels.push_back({ list.keys(f), {} });
		}
		for (int i : index) panel_index.push_back(i < 0 ? -1 : position[size_t(i)]);
	}
	std::vector<QString> group_levels;
	std::map<QString, size_t> group_idx;
	if (g_col < 0) group_levels.push_back(QString());
	for (intptr_t r = 0; r < nr; r++)
	{
		bool skip = false;
		for (intptr_t c : { f_col, f2_col, g_col, l_col, s_col, p_col }) {
			if (c >= 0 && dt->get_cell(r, c).empty()) { skip = true; break; }
		}
		const int panel = panel_index.empty() ? 0 : panel_index[size_t(r)];
		if (skip || panel < 0) continue;
		if (g_col >= 0)
		{
			auto qg = qstr(dt->get_cell(r, g_col));
			if (group_idx.find(qg) == group_idx.end()) {
				group_idx.emplace(qg, group_levels.size());
				group_levels.push_back(qg);
			}
		}
		panels[size_t(panel)].rows.push_back(r);
	}
	if (g_col >= 0) group_levels = arrange(group_name_q, group_levels);
	auto group_of = [&](intptr_t r) -> QString { return (g_col >= 0) ? qstr(dt->get_cell(r, g_col)) : QString(); };

	// ── Table assembly ──
	// Leading key columns (Facet, then the mode's own keys) are left-aligned; statistics are right-aligned.
	QStringList headers;
	int n_keys = 0;
	std::vector<QStringList> out;
	auto num = [](double v) { return std::isfinite(v) ? QString::number(v, 'f', 4) : QStringLiteral("—"); };
	// The statistics are computed on the scales of the axes, and given in the original unit: the mean is then the geometric
	// mean. A standard deviation is a factor on a logarithmic scale, and it is in semitones on a scale of semitones.
	auto xnum = [&](double v) { return num(fromAxisScale(m_x_value_scale, v)); };
	auto ynum = [&](double v) { return num(fromAxisScale(m_y_scale, v)); };
	auto spread = [&](AxisScale scale, double v) { return num(scale == AxisScale::Log ? std::pow(10.0, v) : v); };
	auto mean_header = [](AxisScale scale) { return scale == AxisScale::Linear ? tr("Mean") : tr("Geometric mean"); };
	auto spread_header = [](AxisScale scale, const QString &name) {
		return scale == AxisScale::Log ? tr("Geometric %1").arg(name)
		     : scale == AxisScale::Semitones ? tr("%1 (semitones)").arg(name) : name;
	};
	auto of = [](const QString &statistic, const QString &variable) { return QStringLiteral("%1(%2)").arg(statistic, variable); };
	const QString y_header = m_part ? tr("Y") : y_name_q;
	auto emit_table = [&]() {
		if (out.empty()) return;
		result.headers = headers;
		result.rows = out;
		result.key_count = n_keys;
	};
	auto start_row = [&](const Panel &p) {
		return p.keys;
	};
	if (f_col >= 0) { headers << m_spec.facet; n_keys++; }
	if (f2_col >= 0) { headers << m_spec.facet_rows; n_keys++; }
	// With Pool by, the number of its levels whose values are summarized, next to the number of rows: "N(Speaker)".
	const QString units_header = QStringLiteral("N(%1)").arg(m_spec.pool);

	struct Moments { size_t n = 0; double mean = std::nan(""), sd = std::nan(""); };
	auto moments = [](const std::vector<double> &v) {
		Moments m;
		m.n = v.size();
		if (m.n == 0) return m;
		double s = 0;
		for (double x : v) s += x;
		m.mean = s / m.n;
		double ss = 0;
		for (double x : v) ss += (x - m.mean) * (x - m.mean);
		m.sd = (m.n > 1) ? std::sqrt(ss / (m.n - 1)) : 0.0;
		return m;
	};

	// The levels of X that have a Y value, in the order of the table, as in the plot: the same in every panel.
	auto all_x_levels = [&]() {
		std::map<QString, intptr_t> first_row;
		for (auto &p : panels)
			for (intptr_t r : p.rows)
			{
				auto vx = xc(r);
				double d;
				if (vx.empty() || !to_num(yn(r), d)) continue;
				auto [it, added] = first_row.emplace(qstr(vx), r);
				if (!added) it->second = std::min(it->second, r);
			}
		std::vector<std::pair<intptr_t, QString>> order;
		for (auto &[level, row] : first_row) order.emplace_back(row, level);
		std::sort(order.begin(), order.end());
		std::vector<QString> levels;
		for (auto &item : order) levels.push_back(item.second);
		return arrange(x_name_q, levels);
	};

	switch (mode)
	{
	case Mode::Trajectory:
	{
		// ── The central track drawn in the plot: per panel, group and time point (or bin), the number of tracks
		// with a value there, then their mean, SD and 95% confidence interval, or their median, quartiles and 95%
		// confidence interval of the median ──
		auto traj = computeEdaTrajectories(xn, yn, cols);
		const auto &res = traj.result;
		bool median = m_spec.centre == QLatin1String("median");
		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		if (cols.style >= 0) { headers << m_spec.style; n_keys++; }
		headers << (res.binned ? tr("%1 (bin center)") : QStringLiteral("%1")).arg(edaTrajectoryTimeLabel(x_name_q))
		        << (res.has_series ? tr("Tracks") : tr("N"));
		if (cols.pool >= 0) headers << units_header;
		if (median) headers << tr("Median") << tr("Q1") << tr("Q3");
		else headers << mean_header(m_y_scale) << spread_header(m_y_scale, tr("SD"));
		headers << tr("95% CI lower") << tr("95% CI upper");
		for (size_t f : traj.panels.byColumn())
		{
			for (size_t g = 0; g < res.cells[f].size(); g++)
			{
				for (auto &m : res.cells[f][g].mean)
				{
					if (m.n == 0) continue;
					QStringList row;
					row << traj.panels.keys(f);
					if (g_col >= 0) row << traj.group_levels[size_t(traj.curves[g].group)];
					if (cols.style >= 0) row << traj.style_levels[size_t(traj.curves[g].style)];
					row << num(m.x) << QString::number(m.n);
					if (cols.pool >= 0) row << QString::number(m.units);
					row << ynum(m.centre);
					if (median) row << ynum(m.q1) << ynum(m.q3);
					else row << spread(m_y_scale, m.sd);
					row << ynum(m.lower) << ynum(m.upper);
					out.push_back(row);
				}
			}
		}
		break;
	}
	case Mode::Paths:
	{
		// ── The points of the paths of the plot: per panel, group and time point (or level), the number of tracks with a
		// value there, the mean or median of the two formants, and the length of the path up to this point ──
		auto data = computeEdaPaths(xn, yn, cols);
		const auto &res = data.result;
		const bool median = m_spec.centre == QLatin1String("median");
		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		if (cols.style >= 0) { headers << m_spec.style; n_keys++; }
		QString point = res.moving ? edaTrajectoryTimeLabel(m_spec.path) : m_spec.path;
		if (res.binned) point = tr("%1 (bin center)").arg(point);
		headers << point;
		if (data.categorical) n_keys++;
		headers << (res.has_series ? tr("Tracks") : tr("N"));
		if (cols.pool >= 0) headers << units_header;
		for (const QString &name : { x_name_q, y_name_q })
			headers << (median ? QStringLiteral("Median(%1)") : QStringLiteral("Mean(%1)")).arg(name);
		headers << tr("Path length");
		for (size_t f : data.panels.byColumn())
		{
			for (size_t g = 0; g < res.cells[f].size(); g++)
			{
				for (auto &pt : res.cells[f][g].points)
				{
					QStringList row;
					row << data.panels.keys(f);
					if (g_col >= 0) row << data.group_levels[size_t(data.curves[g].group)];
					if (cols.style >= 0) row << data.style_levels[size_t(data.curves[g].style)];
					row << (data.categorical ? data.path_levels[size_t(std::lround(pt.time))] : num(pt.time));
					row << QString::number(pt.n);
					if (cols.pool >= 0) row << QString::number(pt.units);
					row << num(pt.x) << num(pt.y) << num(pt.length);
					out.push_back(row);
				}
			}
		}
		break;
	}
	case Mode::Histogram:
	{
		// ── Univariate numeric: N, Mean, SD, Min, Q1, Median, Q3, Max, Missing per panel and group ──
		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		headers << tr("N") << mean_header(m_x_value_scale) << spread_header(m_x_value_scale, tr("SD")) << tr("Min") << tr("Q1")
		        << tr("Median") << tr("Q3") << tr("Max") << tr("Missing");
		for (auto &p : panels)
		{
			for (auto &g : group_levels)
			{
				std::vector<double> vals;
				intptr_t missing = 0, seen = 0;
				for (intptr_t r : p.rows)
				{
					if (g_col >= 0 && group_of(r) != g) continue;
					seen++;
					double d;
					if (to_num(xn(r), d)) vals.push_back(d); else missing++;
				}
				if (seen == 0) continue;
				std::sort(vals.begin(), vals.end());
				auto m = moments(vals);
				auto row = start_row(p);
				if (g_col >= 0) row << g;
				row << QString::number(m.n) << xnum(m.mean) << spread(m_x_value_scale, m.sd);
				if (vals.empty()) {
					for (int k = 0; k < 5; k++) row << num(std::nan(""));
				} else {
					row << xnum(vals.front()) << xnum(sorted_q1(vals)) << xnum(sorted_median(vals))
					    << xnum(sorted_q3(vals)) << xnum(vals.back());
				}
				row << QString::number(missing);
				out.push_back(row);
			}
		}
		break;
	}
	case Mode::BarChart:
	case Mode::MeanBars:
	{
		// ── The bars of the plot, per panel, level of X and group: the count and its percentage (of the panel
		// without Group; of the level of X with Group, as in 100 % bars), or for bars of means the count, mean,
		// SD, standard error and 95% confidence interval of the mean ──
		std::function<double(intptr_t)> y_fn = yn;
		auto bars = computeEdaBars(xc, mode == Mode::MeanBars ? &y_fn : nullptr, cols);
		const auto &res = bars.result;
		headers << x_name_q; n_keys++;
		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		if (cols.style >= 0) { headers << m_spec.style; n_keys++; }
		headers << tr("N");
		if (cols.pool >= 0) headers << units_header;
		if (res.means)
			headers << mean_header(m_y_scale) << spread_header(m_y_scale, tr("SD")) << spread_header(m_y_scale, tr("SE"))
			        << tr("95% CI lower") << tr("95% CI upper");
		else
			headers << ((g_col >= 0) ? tr("% of %1").arg(x_name_q) : tr("%"));
		for (size_t f : bars.panels.byColumn())
		{
			int panel_total = 0;
			for (auto &grp : res.cells[f])
				for (auto &cell : grp) panel_total += cell.n;
			for (size_t c = 0; c < bars.categories.size(); c++)
			{
				for (size_t g = 0; g < res.cells[f].size(); g++)
				{
					const auto &cell = res.cells[f][g][c];
					if (cell.n == 0) continue;
					QStringList row;
					row << bars.panels.keys(f);
					row << bars.categories[c];
					if (g_col >= 0) row << bars.group_levels[size_t(bars.curves[g].group)];
					if (cols.style >= 0) row << bars.style_levels[size_t(bars.curves[g].style)];
					row << QString::number(cell.n);
					if (cols.pool >= 0) row << QString::number(cell.units);
					if (res.means)
						row << ynum(cell.mean) << spread(m_y_scale, cell.sd) << spread(m_y_scale, cell.se) << ynum(cell.lower) << ynum(cell.upper);
					else
						row << QString::number(100.0 * ((g_col >= 0) ? cell.share : double(cell.n) / panel_total), 'f', 1);
					out.push_back(row);
				}
			}
		}
		break;
	}
	case Mode::Scatter3D:
	{
		// ── 3D formant chart: per group, N and the mean and SD of the three formants (in the chart's scale). With
		// Pool by, over the pooled points, as plotted: N counts them. ──
		intptr_t pool_col = combo_col(m_spec.pool);
		intptr_t lab_col = combo_col(m_spec.label);
		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		headers << tr("N");
		for (const QString &name : { x_name_q, y_name_q, z_name_q })
			headers << QStringLiteral("Mean(%1)").arg(name) << QStringLiteral("SD(%1)").arg(name);
		std::vector<QString> order;
		std::map<QString, std::vector<std::array<double, 3>>> by_group;
		std::map<std::pair<QString, QString>, std::pair<std::array<double, 3>, int>> pooled;
		std::vector<std::pair<QString, QString>> pooled_order;
		for (intptr_t r = 0; r < nr; r++)
		{
			if (g_col >= 0 && dt->get_cell(r, g_col).empty()) continue;
			if (lab_col >= 0 && dt->get_cell(r, lab_col).empty()) continue;
			if (pool_col >= 0 && dt->get_cell(r, pool_col).empty()) continue;
			double v[3] = { xn(r), yn(r), zn(r) };
			if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) continue;
			QString g = group_of(r);
			if (by_group.find(g) == by_group.end()) { order.push_back(g); by_group[g]; }
			if (pool_col >= 0)
			{
				auto key = std::make_pair(g, qstr(dt->get_cell(r, pool_col)));
				auto it = pooled.find(key);
				if (it == pooled.end()) { it = pooled.emplace(key, std::make_pair(std::array<double, 3>{ 0, 0, 0 }, 0)).first; pooled_order.push_back(key); }
				for (int a = 0; a < 3; a++) it->second.first[a] += v[a];
				it->second.second++;
			}
			else
			{
				by_group[g].push_back({ v[0], v[1], v[2] });
			}
		}
		for (auto &key : pooled_order)
		{
			auto &cell = pooled[key];
			by_group[key.first].push_back({ cell.first[0] / cell.second, cell.first[1] / cell.second, cell.first[2] / cell.second });
		}
		if (g_col >= 0) order = arrange(group_name_q, order);
		for (auto &g : order)
		{
			auto &pts = by_group[g];
			QStringList row;
			if (g_col >= 0) row << g;
			row << QString::number(pts.size());
			for (int a = 0; a < 3; a++)
			{
				std::vector<double> vals;
				for (auto &pt : pts) vals.push_back(pt[a]);
				auto m = moments(vals);
				row << num(m.mean) << num(m.sd);
			}
			out.push_back(row);
		}
		break;
	}
	case Mode::Scatter:
	{
		// ── Two numeric variables: per panel and group N, [r,] means and SDs ──
		// With Pool, statistics are over pool-cell means rather than raw observations, like the plotted points: in
		// each panel, one cell per (pool, group, style) combination. Missing (first row) counts the rows that are
		// not plotted at all.
		bool grouped = (g_col >= 0);
		if (grouped) { headers << group_name_q; n_keys++; }
		headers << tr("N");
		if (!grouped) headers << tr("r");
		for (auto &[name, scale] : { std::pair(x_name_q, m_x_scale), std::pair(y_header, m_y_scale) })
			headers << of(mean_header(scale), name) << spread_header(scale, of(tr("SD"), name));
		if (c_col >= 0) headers << QStringLiteral("Mean(%1)").arg(m_spec.color) << QStringLiteral("SD(%1)").arg(m_spec.color);
		intptr_t plotted = 0;
		for (auto &p : panels)
		{
			for (auto &g : group_levels)
			{
				std::vector<double> xv, yv, cv;
				struct Cell { double sx = 0, sy = 0, sc = 0; int n = 0; };
				std::map<std::pair<QString, QString>, Cell> cells;
				std::vector<std::pair<QString, QString>> cell_order;
				for (intptr_t r : p.rows)
				{
					if (grouped && group_of(r) != g) continue;
					double dx, dy;
					if (!to_num(xn(r), dx) || !to_num(yn(r), dy)) continue;
					const double dc = (c_col >= 0) ? dt->get_number(r, c_col) : 0;
					if (!std::isfinite(dc)) continue;
					plotted++;
					if (p_col >= 0)
					{
						std::pair<QString, QString> key{ qstr(dt->get_cell(r, p_col)),
						                                 s_col >= 0 ? qstr(dt->get_cell(r, s_col)) : QString() };
						if (cells.find(key) == cells.end()) cell_order.push_back(key);
						auto &c = cells[key];
						c.sx += dx; c.sy += dy; c.sc += dc; c.n++;
					}
					else
					{
						xv.push_back(dx);
						yv.push_back(dy);
						cv.push_back(dc);
					}
				}
				for (auto &key : cell_order)
				{
					auto &c = cells[key];
					xv.push_back(c.sx / c.n);
					yv.push_back(c.sy / c.n);
					cv.push_back(c.sc / c.n);
				}
				if (xv.empty()) continue;

				auto mx = moments(xv), my = moments(yv);
				auto row = start_row(p);
				if (grouped) row << g;
				row << QString::number(mx.n);
				if (!grouped)
				{
					double sxx = 0, syy = 0, sxy = 0;
					for (size_t i = 0; i < xv.size(); i++) {
						double dx = xv[i] - mx.mean, dy = yv[i] - my.mean;
						sxx += dx * dx; syy += dy * dy; sxy += dx * dy;
					}
					// No correlation with a constant (shown as a dash).
					bool vary = PlotWidget::varies(sxx, mx.mean, xv.size()) && PlotWidget::varies(syy, my.mean, xv.size());
					double r = vary ? sxy / std::sqrt(sxx * syy) : std::nan("");
					row << num(r);
				}
				row << xnum(mx.mean) << spread(m_x_scale, mx.sd) << ynum(my.mean) << spread(m_y_scale, my.sd);
				if (c_col >= 0)
				{
					const auto mc = moments(cv);
					row << num(mc.mean) << num(mc.sd);
				}
				out.push_back(row);
			}
		}
		intptr_t missing = nr - plotted;
		if (missing > 0 && !out.empty())
		{
			headers << tr("Missing");
			out[0] << QString::number(missing);
		}
		break;
	}
	case Mode::Proportion:
	{
		// ── Proportion of the larger of the two Y values per X level, group and panel: the number of rows (n) and of
		// successes (k), the proportion and its Wilson 95% CI, or with Pool by, the mean of the proportions of its
		// levels and its 95% CI ──
		const auto props = computeEdaProportions(xc, yn, cols);
		if (!props.binary.valid()) return; // the plot already shows the hint

		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		if (cols.style >= 0) { headers << m_spec.style; n_keys++; }
		headers << x_name_q; n_keys++;
		headers << tr("n") << tr("k");
		if (cols.pool >= 0) headers << units_header;
		headers << QStringLiteral("p̂")                       // p-hat
		        << QStringLiteral("CI₂․₅")          // CI 2.5%
		        << QStringLiteral("CI₉₇․₅");   // CI 97.5%
		for (size_t f : props.panels.byColumn())
		{
			const auto &curves = props.result.cells[f];
			for (size_t c = 0; c < curves.size(); c++)
			{
				for (size_t k = 0; k < props.categories.size(); k++)
				{
					// A level of X that this panel does not have.
					if (std::none_of(curves.begin(), curves.end(), [k](auto &cells) { return cells[k].n > 0; })) continue;
					const auto &cell = curves[c][k];
					QStringList row;
					row << props.panels.keys(f);
					if (g_col >= 0) row << props.group_levels[size_t(props.curves[c].group)];
					if (cols.style >= 0) row << props.style_levels[size_t(props.curves[c].style)];
					row << props.categories[k] << QString::number(cell.n) << QString::number(cell.k);
					if (cols.pool >= 0) row << QString::number(cell.units);
					row << num(cell.p) << num(cell.lower) << num(cell.upper);
					out.push_back(row);
				}
			}
		}
		break;
	}
	case Mode::Rate:
	{
		// ── The same with a numeric X: per value of X, or bin (its mean and its limits). The intercept (log-odds), the
		// slope and the 50% point of the logistic curve of a group are repeated on its rows ──
		const auto data = computeEdaRates(xn, yn, cols);
		if (!data.binary.valid()) return;
		const auto &res = data.result;

		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		if (cols.style >= 0) { headers << m_spec.style; n_keys++; }
		headers << x_name_q;
		if (res.bins.binned) headers << tr("From") << tr("To");
		headers << tr("n") << tr("k");
		if (cols.pool >= 0) headers << units_header;
		headers << QStringLiteral("p̂") << QStringLiteral("CI₂․₅") << QStringLiteral("CI₉₇․₅");
		if (m_spec.logistic) headers << tr("Intercept")
			<< (m_x_scale == AxisScale::Log ? tr("Slope (per factor of 10)") : m_x_scale == AxisScale::Semitones ? tr("Slope (per semitone)") : tr("Slope"))
			<< tr("50% point");
		// Slopes may be small, and values of X large.
		auto precise = [](double v) { return std::isfinite(v) ? QString::number(v, 'g', 6) : QStringLiteral("—"); };
		for (size_t f : data.panels.byColumn())
		{
			for (size_t c = 0; c < res.proportions.cells[f].size(); c++)
			{
				for (size_t b = 0; b < size_t(res.bins.count()); b++)
				{
					const auto &cell = res.proportions.cells[f][c][b];
					if (cell.n == 0) continue;
					QStringList row;
					row << data.panels.keys(f);
					if (g_col >= 0) row << data.group_levels[size_t(data.curves[c].group)];
					if (cols.style >= 0) row << data.style_levels[size_t(data.curves[c].style)];
					row << xnum(res.x[f][c][b]);
					if (res.bins.binned) row << xnum(res.bins.from[b]) << xnum(res.bins.to[b]);
					row << QString::number(cell.n) << QString::number(cell.k);
					if (cols.pool >= 0) row << QString::number(cell.units);
					row << num(cell.p) << num(cell.lower) << num(cell.upper);
					if (m_spec.logistic)
					{
						const auto &fit = res.curves[f][c];
						row << precise(fit.intercept) << precise(fit.slope) << precise(fromAxisScale(m_x_scale, fit.midpoint()));
					}
					out.push_back(row);
				}
			}
		}
		break;
	}
	case Mode::BoxPlot:
	{
		// ── Box plot: one row per box (X level, then Group level) in each panel ──
		headers << x_name_q; n_keys++;
		if (g_col >= 0) { headers << group_name_q; n_keys++; }
		// With Pool by, the statistics are those of the means of its levels, like the boxes.
		headers << tr("N");
		if (cols.pool >= 0) headers << units_header;
		headers << mean_header(m_y_scale) << spread_header(m_y_scale, tr("SD")) << tr("Min") << tr("Q1") << tr("Median")
		        << tr("Q3") << tr("Max");
		intptr_t plotted = 0;
		const auto x_levels = all_x_levels();
		for (auto &p : panels)
		{
			std::map<std::pair<QString, QString>, std::vector<double>> boxes;
			std::map<std::pair<QString, QString>, std::map<QString, std::pair<double, int>>> units;
			for (intptr_t r : p.rows)
			{
				auto vx = xc(r);
				double d;
				if (vx.empty() || !to_num(yn(r), d)) continue;
				plotted++;
				boxes[{ qstr(vx), group_of(r) }].push_back(d);
				if (cols.pool >= 0)
				{
					auto &unit = units[{ qstr(vx), group_of(r) }][qstr(dt->get_cell(r, cols.pool))];
					unit.first += d;
					unit.second++;
				}
			}
			for (auto &lvl : x_levels)
			{
				for (auto &g : group_levels)
				{
					auto it = boxes.find({ lvl, g });
					if (it == boxes.end()) continue;
					auto &vals = it->second;
					const size_t n = vals.size();
					if (cols.pool >= 0)
					{
						vals.clear();
						for (auto &[name, unit] : units[{ lvl, g }]) vals.push_back(unit.first / unit.second);
					}
					std::sort(vals.begin(), vals.end());
					auto m = moments(vals);
					auto row = start_row(p);
					row << lvl;
					if (g_col >= 0) row << g;
					row << QString::number(n);
					if (cols.pool >= 0) row << QString::number(m.n);
					row << ynum(m.mean) << spread(m_y_scale, m.sd)
					    << ynum(vals.front()) << ynum(sorted_q1(vals)) << ynum(sorted_median(vals))
					    << ynum(sorted_q3(vals)) << ynum(vals.back());
					out.push_back(row);
				}
			}
		}
		intptr_t missing = nr - plotted;
		if (missing > 0 && !out.empty())
		{
			headers << tr("Missing");
			out[0] << QString::number(missing);
		}
		break;
	}
	case Mode::Contingency:
	{
		// ── Contingency table per panel ──
		// Rows = Y levels (plus a Total row per panel), columns = X levels (shared by all panels) plus Total. Cells
		// show "count (row%)". A final Missing row counts the rows left out of every panel.
		// With percentages of the columns, the cells show them instead. For means, one row per cell: N, mean and SD.
		const auto table = computeEdaTable(xc, yc, cols);
		const auto &res = table.result;
		if (table.columns.empty()) return;
		if (m_spec.cells == eda::CellValue::Mean)
		{
			if (valueColumn() < 0) return;
			headers << y_name_q << x_name_q << tr("N");
			n_keys += 2;
			if (cols.pool >= 0) headers << units_header;
			// The mean of a 0/1 variable is a proportion.
			headers << (table.percent ? tr("Percent") : tr("Mean")) << tr("SD");
			for (size_t f : table.panels.byColumn())
				for (size_t i = 0; i < table.rows.size(); i++)
					for (size_t j = 0; j < table.columns.size(); j++)
					{
						const auto &cell = res.cells[f][i][j];
						if (cell.n == 0) continue;
						QStringList row;
						row << table.panels.keys(f);
						row << table.rows[i] << table.columns[j] << QString::number(cell.n);
						if (cols.pool >= 0) row << QString::number(cell.units);
						const double unit = table.percent ? 100 : 1;
						row << num(unit * cell.mean) << num(unit * cell.sd);
						out.push_back(row);
					}
			const intptr_t missing = nr - res.count;
			if (missing > 0 && !out.empty())
			{
				headers << tr("Missing");
				out[0] << QString::number(missing);
			}
			break;
		}

		const bool by_column = m_spec.cells == eda::CellValue::ColumnPercent;
		QString corner = QStringLiteral("%1 \\ %2").arg(y_name_q, x_name_q);
		if (by_column) corner += tr(" (% of the column)");
		headers << corner; n_keys++;
		for (auto &lvl : table.columns) headers << lvl;
		headers << tr("Total");
		for (size_t f : table.panels.byColumn())
		{
			std::vector<int> col_totals(table.columns.size(), 0);
			int grand_total = 0;
			for (size_t i = 0; i < table.rows.size(); i++)
			{
				const auto &line = res.cells[f][i];
				int row_total = 0;
				for (auto &cell : line) row_total += cell.n;
				if (row_total == 0) continue;   // a level of Y that the panel does not have
				grand_total += row_total;
				QStringList row;
				row << table.panels.keys(f);
				row << table.rows[i];
				for (size_t j = 0; j < line.size(); j++)
				{
					const auto &cell = line[j];
					col_totals[j] += cell.n;
					const double percent = by_column ? cell.column_percent : cell.row_percent;
					row << (std::isnan(percent) ? QString::number(cell.n)
					                            : QStringLiteral("%1 (%2%)").arg(cell.n).arg(percent, 0, 'f', 1));
				}
				row << QString::number(row_total);
				out.push_back(row);
			}
			if (grand_total == 0) continue;
			QStringList total;
			total << table.panels.keys(f);
			total << tr("Total");
			for (int t : col_totals) total << QString::number(t);
			total << QString::number(grand_total);
			out.push_back(total);
		}
		const intptr_t missing = nr - res.count;
		if (missing > 0)
		{
			QStringList row;
			if (f_col >= 0) row << QString();
			if (f2_col >= 0) row << QString();
			row << tr("Missing");
			for (size_t c = 0; c < table.columns.size(); c++) row << QString();
			row << QString::number(missing);
			out.push_back(row);
		}
		break;
	}
	}

	emit_table();
}


} // namespace phonometrica
