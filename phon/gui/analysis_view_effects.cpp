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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The Effects tab of the analysis view: the choice of the predictors and the plot of the effects predicted   *
 * by the current model. See analysis_view.hpp.                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <map>
#include <memory>
#include <numeric>
#include <QScopeGuard>
#include <QStandardItemModel>
#include <phon/statistics/fitting.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/application/dataset.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/back_transform.hpp>
#include <phon/gui/effects_points.hpp>
#include <phon/gui/theme/segmented_control.hpp>

namespace phonometrica {

// =====================================================================
// Effects tab
// =====================================================================
//
// Numeric focal → line + CI ribbon (100-point grid across the observed
// range); categorical focal → markers + error bars (one per level); two
// numeric predictors → surface with contour lines. All other categorical
// predictors held at their reference level (vi.levels[0]); other numerics
// held at their observed mean. The By-factor draws one curve (or surface)
// per level of a categorical predictor, and is selected automatically for
// a by-factor smooth. Mixed models and random smooths, frequentist or
// Bayesian, are drawn at the population level, or for the levels of a
// grouping factor chosen in Random. A plot that cannot be drawn is replaced
// by a message in the plot area.

namespace {

// Iterate the source DataTable and compute, for each numeric column,
// the mean of parseable values together with the observed range
// (min/max) used to lay out the focal grid. Empty / "nan" / "NaN" /
// "NA" cells are skipped. Categorical columns are not summarised here:
// they are held at their reference level (vi.levels[0]), which the
// model already knows about and which matches ggpredict's default.
struct SourceStats
{
	std::map<std::string, double> numeric_mean;
	std::map<std::string, double> numeric_lo;
	std::map<std::string, double> numeric_hi;
};

// Cell (r, col) as a number, at the precision the table stores it (get_cell() rounds a concordance's cells for
// display). False if the cell is missing or not numeric.
static bool cell_number(const DataTable &dt, intptr_t r, intptr_t col, double &out)
{
	out = dt.get_number(r, col);
	return !std::isnan(out);
}

// The rows of the source data that the model was fitted to. All rows if the model does not know them (a model saved by
// an earlier version), or if they are not rows of this table.
static std::vector<intptr_t> fitted_rows(const stats::Model &m, const DataTable &dt)
{
	const intptr_t nr = dt.row_count();
	std::vector<intptr_t> rows = m.source_rows;
	bool valid = !rows.empty();
	for (intptr_t r : rows) valid = valid && r >= 0 && r < nr;
	if (!valid)
	{
		rows.resize((size_t) nr);
		std::iota(rows.begin(), rows.end(), intptr_t(0));
	}
	return rows;
}

// Over the rows of the fit: a row left out (a missing value in another variable) has no weight in the model, and its
// values would move the means at which predictors are held, and stretch the curves beyond the data of the model.
static SourceStats compute_source_stats(const DataTable &dt, const std::vector<intptr_t> &rows,
                                        const std::vector<String> &numeric_cols)
{
	SourceStats s;

	auto find_col = [&](const String &name) -> intptr_t {
		intptr_t nc = dt.column_count();
		for (intptr_t j = 0; j < nc; j++) {
			if (dt.get_header(j) == name) return j;
		}
		return -1;
	};

	for (auto &name : numeric_cols)
	{
		intptr_t col = find_col(name);
		if (col < 0) continue;
		std::string key(name.data(), name.size());

		double sum = 0;
		intptr_t cnt = 0;
		double lo = 1e300, hi = -1e300;

		for (intptr_t r : rows)
		{
			double v;
			if (!cell_number(dt, r, col, v)) continue;
			sum += v;
			cnt++;
			if (v < lo) lo = v;
			if (v > hi) hi = v;
		}
		if (cnt > 0) {
			s.numeric_mean[key] = sum / (double) cnt;
			s.numeric_lo[key]   = lo;
			s.numeric_hi[key]   = hi;
		}
	}

	return s;
}

// By-factor smooths s(x, by=f) are stored as one SmoothResult per level of
// f. The levels of f in slice order, or empty if `f` is not the by-factor
// of any smooth.
static Array<String> by_smooth_levels(const stats::Model &m, const String &f)
{
	Array<String> levels;
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (!key.is_by_factor() || key.by != f) continue;
		bool seen = false;
		for (intptr_t k = 0; k < levels.size(); k++)
			if (levels[k] == key.level) { seen = true; break; }
		if (!seen) levels.append(key.level);
		// Difference smooths have no slice for the reference level: it comes first.
		if (key.is_difference())
		{
			bool have_ref = false;
			for (intptr_t k = 0; k < levels.size(); k++)
				if (levels[k] == key.difference_from) { have_ref = true; break; }
			if (!have_ref)
			{
				Array<String> with_ref;
				with_ref.append(key.difference_from);
				for (intptr_t k = 0; k < levels.size(); k++) with_ref.append(levels[k]);
				levels = std::move(with_ref);
			}
		}
	}
	return levels;
}

// The by-factor of the first by-factor smooth of covariate x (or with x
// among its te() margins), or empty.
static String by_factor_of(const stats::Model &m, const String &x)
{
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (!key.is_by_factor()) continue;
		auto cov = key.covariates();
		for (intptr_t c = 0; c < cov.size(); c++)
			if (cov[c] == x) return key.by;
	}
	return String();
}

// Random-effect smooths s(g, bs=re) and random smooths s(x, g, bs=fs): the
// fitted levels of g, or empty if `g` is not the grouping factor of any.
static Array<String> re_smooth_levels(const stats::Model &m, const String &g)
{
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto &sm = m.smooth_terms[i];
		if (sm.basis_data.type == "re" && sm.variable == g) return sm.basis_data.levels;
		if (sm.basis_data.type == "fs" && sm.factor == g) return sm.basis_data.levels;
	}
	return Array<String>();
}

// The offset of a model in the grid of an effect plot: a column at the mean
// of the offset over the rows of the fit, as emmeans holds it (audit A7-F3).
// Returns the words for the caption, empty for a model without an offset.
// Throws if the offset's values were not saved with the model.
static QString addOffsetColumn(const stats::Model &m, Dataset &grid, intptr_t n_rows)
{
	const double v = stats::offset_reference_value(m);
	if (std::isnan(v)) return {};
	const String name = stats::Formula::parse(m.formula).offset;
	if (grid.find_column(name) < 0) grid.add_numeric_column(name, std::vector<double>((size_t) n_rows, v));
	return AnalysisView::tr("offset %1 at its mean (%2)")
	    .arg(QString::fromUtf8(name.data(), (int) name.size()), QString::number(v, 'g', 4));
}

static bool has_re_smooths(const stats::Model &m)
{
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		if (stats::smooth_term_key(m.smooth_terms[i]).is_random()) return true;
	return false;
}

} // anonymous namespace


void AnalysisView::populateEffectsFocalCombo()
{
	m_effects_focal_combo->blockSignals(true);
	m_effects_by_combo->blockSignals(true);
	m_effects_y_combo->blockSignals(true);
	m_effects_re_combo->blockSignals(true);
	m_effects_re_levels->blockSignals(true);
	m_effects_focal_combo->clear();
	m_effects_by_combo->clear();
	m_effects_y_combo->clear();
	m_effects_re_combo->clear();
	m_effects_re_levels->setItems(QStringList());
	m_effects_re_levels->setEnabled(false);
	m_effects_by_combo->addItem(tr("(None)"));
	m_effects_y_combo->addItem(tr("(None)"));
	m_effects_re_combo->addItem(tr("(None)"));

	if (m_current_model < 0 || m_current_model >= m_analysis->model_count()) {
		m_effects_focal_combo->blockSignals(false);
		m_effects_by_combo->blockSignals(false);
		m_effects_y_combo->blockSignals(false);
		m_effects_re_combo->blockSignals(false);
		m_effects_re_levels->blockSignals(false);
		populateEffectsDataCombo();
		return;
	}

	auto &m = m_analysis->model(m_current_model);

	// Focal: fixed-effects predictors (categorical with ≥ 2 levels, or numeric).
	for (intptr_t i = 0; i < m.variable_info.size(); i++)
	{
		auto &vi = m.variable_info[i];
		if (!vi.numeric && vi.levels.size() < 2) continue;
		auto qname = QString::fromUtf8(vi.name.data(), (int) vi.name.size());
		m_effects_focal_combo->addItem(qname);
	}

	// Focal: smooth covariates. Not in variable_info (fitting.cpp expands
	// only the fixed-effects loop into variable_info), but they are valid
	// focal predictors — the smooth basis is replayed by predict().
	// Skip names already added.
	// A by-factor smooth s(x, by=f) contributes x (its SmoothResult names
	// are "x:level"); a random-slope smooth s(g, by=z, bs=re) contributes
	// the numeric z, and a random-intercept smooth nothing (g is a grouping
	// factor, offered under Random instead).
	QString first_smooth_x;
	QString first_smooth_by;
	// A tensor product smooth te(x, z) contributes each of its margins.
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		Array<String> xs;
		if (key.random_effect) xs.append(key.by);
		else xs = key.covariates();
		for (intptr_t c = 0; c < xs.size(); c++)
		{
			const String &x = xs[c];
			if (x.empty()) continue;
			auto qname = QString::fromUtf8(x.data(), (int) x.size());
			if (!key.random_effect && first_smooth_x.isEmpty()) {
				first_smooth_x = qname;
				if (key.is_by_factor())
					first_smooth_by = QString::fromUtf8(key.by.data(), (int) key.by.size());
			}
			if (m_effects_focal_combo->findText(qname) < 0) {
				m_effects_focal_combo->addItem(qname);
			}
		}
	}

	// By: every categorical predictor with ≥ 2 levels (whether or not the
	// formula contains an interaction with the focal). For purely additive
	// models this produces parallel curves — informative as a visual sanity
	// check that there's no interaction.
	for (intptr_t i = 0; i < m.variable_info.size(); i++)
	{
		auto &vi = m.variable_info[i];
		if (vi.numeric || vi.levels.size() < 2) continue;
		auto qname = QString::fromUtf8(vi.name.data(), (int) vi.name.size());
		m_effects_by_combo->addItem(qname);
	}
	// By-factors of s(x, by=f) smooths, even when f has no parametric term.
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (!key.is_by_factor()) continue;
		auto qname = QString::fromUtf8(key.by.data(), (int) key.by.size());
		if (m_effects_by_combo->findText(qname) < 0)
			m_effects_by_combo->addItem(qname);
	}

	// Second axis (surface plot): every numeric predictor, fixed or smooth.
	for (intptr_t i = 0; i < m_effects_focal_combo->count(); i++)
	{
		QString qname = m_effects_focal_combo->itemText((int) i);
		String name(qname.toUtf8().constData());
		bool numeric = true;
		for (intptr_t k = 0; k < m.variable_info.size(); k++)
			if (m.variable_info[k].name == name) { numeric = m.variable_info[k].numeric; break; }
		if (numeric) m_effects_y_combo->addItem(qname);
	}

	// For a GAM, open on the first smooth: its covariate as focal and, for a
	// by-factor smooth, one curve per level of the factor. If the model has
	// a tensor product smooth te() or ti(), open on its surface instead: the
	// first two margins of the first one, as focal and second axis.
	bool opened_surface = false;
	for (intptr_t i = 0; i < m.smooth_terms.size() && !opened_surface; i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (key.random_effect || key.margins.size() < 2) continue;
		QString qx = QString::fromUtf8(key.margins[0].data(), (int) key.margins[0].size());
		QString qy = QString::fromUtf8(key.margins[1].data(), (int) key.margins[1].size());
		int ix = m_effects_focal_combo->findText(qx), iy = m_effects_y_combo->findText(qy);
		if (ix < 0 || iy < 0) continue;
		m_effects_focal_combo->setCurrentIndex(ix);
		m_effects_y_combo->setCurrentIndex(iy);
		if (key.is_by_factor())
			m_effects_by_combo->setCurrentIndex(m_effects_by_combo->findText(
				QString::fromUtf8(key.by.data(), (int) key.by.size())));
		opened_surface = true;
	}
	if (!opened_surface && !first_smooth_x.isEmpty())
	{
		m_effects_focal_combo->setCurrentIndex(m_effects_focal_combo->findText(first_smooth_x));
		if (!first_smooth_by.isEmpty())
			m_effects_by_combo->setCurrentIndex(m_effects_by_combo->findText(first_smooth_by));
	}

	// Random: every random-effects group on the model. Only meaningful for
	// mixed-effects models; for fixed-effects-only models the combo stays at
	// "(None)". Switching to a group repopulates the levels checklist via
	// onEffectsRandomChanged().
	for (intptr_t g = 0; g < m.random_effects.size(); g++)
	{
		auto &re = m.random_effects[g];
		auto qname = QString::fromUtf8(re.group_name.data(), (int) re.group_name.size());
		m_effects_re_combo->addItem(qname);
	}
	// GAM random-effect smooths s(g, bs=re) and random smooths s(x, g, bs=fs):
	// their grouping factors (for a random smooth, the curves of the chosen
	// levels of g: population curve plus the level's random curve).
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (!key.is_random()) continue;
		const String &gname = key.factor_smooth ? key.factor : key.variable;
		auto qname = QString::fromUtf8(gname.data(), (int) gname.size());
		if (m_effects_re_combo->findText(qname) < 0)
			m_effects_re_combo->addItem(qname);
	}

	m_effects_focal_combo->blockSignals(false);
	m_effects_by_combo->blockSignals(false);
	m_effects_y_combo->blockSignals(false);
	m_effects_re_combo->blockSignals(false);
	m_effects_re_levels->blockSignals(false);

	// The list above holds every numeric predictor, so that the defaults
	// could be picked by name; now leave out the focal.
	m_effects_prev_focal = m_effects_focal_combo->currentText();
	refreshEffectsSecondAxis();
	populateEffectsDataCombo();
}


// The data that can be shown behind the predictions of the current model. The choice is kept from one model to the next
// if it is available for both.
void AnalysisView::populateEffectsDataCombo()
{
	QSignalBlocker blocker(m_effects_data_combo);
	const QString keep = m_effects_data_combo->currentData().toString();
	m_effects_data_combo->clear();
	auto add = [this](const QString &text, const QString &id, const QString &tip, const QString &unavailable = {}) {
		m_effects_data_combo->addItem(text, id);
		const int i = m_effects_data_combo->count() - 1;
		m_effects_data_combo->setItemData(i, unavailable.isEmpty() ? tip : unavailable, Qt::ToolTipRole);
		if (unavailable.isEmpty()) return;
		if (auto *items = qobject_cast<QStandardItemModel *>(m_effects_data_combo->model())) items->item(i)->setEnabled(false);
	};
	add(tr("None"), QString(), tr("The predictions only"));
	if (m_current_model >= 0 && m_current_model < m_analysis->model_count())
	{
		auto &m = m_analysis->model(m_current_model);
		add(tr("Observations"), QStringLiteral("observations"),
		    m.family == "binomial" ? tr("The observed proportions, with their 95% Wilson intervals")
		                           : tr("The observations used by the model"),
		    EffectsPoints::unavailable(m, EffectsData::Observations));
		for (auto &group : EffectsPoints::groupingFactors(m))
			add(tr("Means by %1").arg(group), QStringLiteral("means:") + group, tr("One mean of the observations per level of %1").arg(group),
			    EffectsPoints::unavailable(m, EffectsData::Means));
		add(tr("Partial residuals"), QStringLiteral("partial"),
		    tr("The prediction at the value of each observation, plus its residual: the observations with the other predictors "
		       "and the random effects held as they are for the curve"),
		    EffectsPoints::unavailable(m, EffectsData::PartialResiduals));
	}
	selectEffectsData(keep);
}


bool AnalysisView::selectEffectsData(const QString &id)
{
	QSignalBlocker blocker(m_effects_data_combo);
	const int i = m_effects_data_combo->findData(id);
	auto *items = qobject_cast<QStandardItemModel *>(m_effects_data_combo->model());
	const bool available = i >= 0 && (!items || items->item(i)->isEnabled());
	m_effects_data_combo->setCurrentIndex(available ? i : 0);
	return available;
}


std::pair<EffectsData, QString> AnalysisView::effectsData() const
{
	const QString id = m_effects_data_combo->currentData().toString();
	if (id == QLatin1String("observations")) return { EffectsData::Observations, QString() };
	if (id == QLatin1String("partial")) return { EffectsData::PartialResiduals, QString() };
	if (id.startsWith(QLatin1String("means:"))) return { EffectsData::Means, id.mid(6) };
	return { EffectsData::None, QString() };
}


void AnalysisView::refreshEffectsSecondAxis()
{
	QString focal = m_effects_focal_combo->currentText();
	bool had_choice = m_effects_y_combo->currentIndex() > 0;
	QString keep = had_choice ? m_effects_y_combo->currentText() : QString();
	// The focal moved onto the second axis's variable: swap the axes.
	if (had_choice && keep == focal) keep = m_effects_prev_focal;

	m_effects_y_combo->blockSignals(true);
	m_effects_y_combo->clear();
	m_effects_y_combo->addItem(tr("(None)"));
	if (m_current_model >= 0 && m_current_model < m_analysis->model_count())
	{
		auto &m = m_analysis->model(m_current_model);
		for (int i = 0; i < m_effects_focal_combo->count(); i++)
		{
			QString qname = m_effects_focal_combo->itemText(i);
			if (qname == focal) continue;
			String name(qname.toUtf8().constData());
			bool numeric = true;
			for (intptr_t k = 0; k < m.variable_info.size(); k++)
				if (m.variable_info[k].name == name) { numeric = m.variable_info[k].numeric; break; }
			if (numeric) m_effects_y_combo->addItem(qname);
		}
	}
	int idx = keep.isEmpty() ? 0 : m_effects_y_combo->findText(keep);
	m_effects_y_combo->setCurrentIndex(idx < 0 ? 0 : idx);
	m_effects_y_combo->blockSignals(false);
	m_effects_prev_focal = focal;
}


void AnalysisView::onEffectsRandomChanged()
{
	// Repopulate the levels checklist based on the chosen group, toggle the
	// By-combo enabled state (Random and By are mutually exclusive faceting
	// modes), set a sensible default for the Show CI checkbox, and refresh
	// the plot.
	m_effects_re_levels->blockSignals(true);
	m_effects_re_levels->setItems(QStringList());

	bool re_active = (m_effects_re_combo->currentIndex() > 0);

	if (!re_active) {
		// Population-level mode: levels disabled, By enabled, CI default on,
		// legend default on (typically 1-2 curves, well within the readable
		// legend threshold).
		m_effects_re_levels->setEnabled(false);
		m_effects_by_combo->setEnabled(true);
		m_effects_show_ci_check->blockSignals(true);
		m_effects_show_ci_check->setChecked(true);
		m_effects_show_ci_check->blockSignals(false);
		m_effects_show_legend_check->blockSignals(true);
		m_effects_show_legend_check->setChecked(true);
		m_effects_show_legend_check->blockSignals(false);
	}
	else {
		// Conditional mode: populate levels (all checked), disable By,
		// default CI off (busy plots). Legend default is auto-rule based
		// on level count: ≤ 8 → on, > 8 → off. Once the user expresses
		// an opinion (toggles the checkbox), we don't override it again
		// until they switch random group or back to (None).
		intptr_t n_levels_default = 0;
		if (m_current_model >= 0 && m_current_model < m_analysis->model_count())
		{
			auto &m = m_analysis->model(m_current_model);
			QString gname = m_effects_re_combo->currentText();

			intptr_t found = -1;
			for (intptr_t g = 0; g < m.random_effects.size(); g++) {
				auto &re = m.random_effects[g];
				QString rg_q = QString::fromUtf8(re.group_name.data(),
				                                (int) re.group_name.size());
				if (rg_q == gname) { found = g; break; }
			}
			Array<String> level_names;
			if (found >= 0) {
				level_names = m.random_effects[found].level_names;
			} else {
				// GAM random-effect smooth s(g, bs=re).
				level_names = re_smooth_levels(m, String(gname.toUtf8().constData()));
			}
			if (!level_names.empty()) {
				QStringList lvls;
				for (intptr_t l = 0; l < level_names.size(); l++) {
					lvls << QString::fromUtf8(level_names[l].data(),
					                          (int) level_names[l].size());
				}
				m_effects_re_levels->setItems(lvls);
				m_effects_re_levels->setCheckedItems(lvls);
				n_levels_default = (intptr_t) lvls.size();
			}
		}
		m_effects_re_levels->setEnabled(true);
		m_effects_by_combo->setEnabled(false);
		m_effects_show_ci_check->blockSignals(true);
		m_effects_show_ci_check->setChecked(false);
		m_effects_show_ci_check->blockSignals(false);
		m_effects_show_legend_check->blockSignals(true);
		m_effects_show_legend_check->setChecked(n_levels_default <= 8);
		m_effects_show_legend_check->blockSignals(false);
	}

	m_effects_re_levels->blockSignals(false);
	updateEffectsPlot();
}


void AnalysisView::onEffectsFocalChanged()
{
	updateEffectsPlot();
}


void AnalysisView::updateEffectsPlot()
{
	m_effects_table = ExploreSummary();
	m_effects_level_variables.clear();
	m_effects_plot->setReferences({});
	auto order_guard = qScopeGuard([this]() { m_effects_order_action->setEnabled(!m_effects_level_variables.empty()); });
	// Arrange the levels of a variable in the order chosen by the user. The reference level, at which the variables
	// that are not in the plot are held, does not depend on it.
	auto arrange = [this](const String &name, Array<String> &levels, const QStringList &all = {}) {
		const QString variable = QString::fromUtf8(name.data(), (int) name.size());
		if (m_analysis->data()->find_column(name) < 0) return;   // a nested group
		std::vector<QString> labels;
		for (auto &level : std::as_const(levels)) labels.push_back(QString::fromUtf8(level.data(), (int) level.size()));
		m_effects_level_variables.push_back({ variable, all.isEmpty() ? QStringList(labels.begin(), labels.end()) : all });
		Array<String> arranged;
		for (size_t i : levelPositions(m_level_orders.value(variable), labels)) arranged.append(levels[(intptr_t) i]);
		levels = std::move(arranged);
	};
	auto show_message = [this](const QString &msg) {
		// If the plot is currently detached, reattach it before
		// showing the message — otherwise the user sees an empty
		// floating window and the explanation renders out of view in
		// the home tab. The message label and the plot are mutually
		// exclusive, and the message lives only in the home tab.
		if (m_effects_detach.float_window)
			reattachPlot(m_effects_detach);
		m_effects_plot->clear();
		m_effects_plot->setVisible(false);
		m_effects_message->setText(msg);
		m_effects_message->setVisible(true);
		updateDetachActionsEnabled();
	};
	auto show_plot = [this]() {
		m_effects_message->setVisible(false);
		m_effects_plot->setVisible(true);
		updateDetachActionsEnabled();
	};

	if (m_current_model < 0 || m_current_model >= m_analysis->model_count()) {
		show_message(tr("Select a model to view effects plots."));
		return;
	}

	auto &m = m_analysis->model(m_current_model);

	if (!m_analysis->has_source()) {
		show_message(tr(
			"Effects plots require access to the source data. "
			"Reopen the dataset that was used to fit this model."));
		return;
	}

	if (m_effects_focal_combo->count() == 0
	    || m_effects_focal_combo->currentIndex() < 0) {
		show_message(tr(
			"This model has no predictors that can be used as a focal "
			"variable for an effects plot."));
		return;
	}

	QString focal_qname = m_effects_focal_combo->currentText();
	String focal_name(focal_qname.toUtf8().constData());

	// Resolve focal type (numeric / categorical) and, for categorical, the
	// level set. Smooth covariates are always numeric and not in
	// variable_info, so we have to check both.
	bool focal_is_numeric = true;
	Array<String> focal_levels;

	bool found = false;
	for (intptr_t i = 0; i < m.variable_info.size(); i++) {
		if (m.variable_info[i].name == focal_name) {
			focal_is_numeric = m.variable_info[i].numeric;
			focal_levels = m.variable_info[i].levels;
			found = true;
			break;
		}
	}
	if (!found) {
		// Smooth covariate — numeric by construction.
		focal_is_numeric = true;
	}

	if (!focal_is_numeric) arrange(focal_name, focal_levels);

	auto *src = m_analysis->data();

	// Collect numeric predictor names (we'll need their means / observed
	// ranges from the source data). Categoricals don't need a source-data
	// pass — they are held at vi.levels[0] (the reference level),
	// which is already on the model.
	std::vector<String> all_numeric;
	for (intptr_t i = 0; i < m.variable_info.size(); i++) {
		auto &vi = m.variable_info[i];
		if (vi.numeric) all_numeric.push_back(vi.name);
	}
	// Smooth covariates: x of s(x) and s(x, by=f) (whose SmoothResult names
	// are "x:level"), and the numeric slope z of s(g, by=z, bs=re).
	// Every margin of a tensor product smooth te(x, z) too.
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++) {
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		Array<String> xs;
		if (key.random_effect) xs.append(key.by);
		else xs = key.covariates();
		for (intptr_t c = 0; c < xs.size(); c++) {
			const String &x = xs[c];
			if (x.empty()) continue;
			bool already = false;
			for (auto &n : all_numeric) if (n == x) { already = true; break; }
			if (!already) all_numeric.push_back(x);
		}
	}

	// The variables of random slopes that are not in the fixed part: conditional curves need them.
	if (m_effects_re_combo->currentIndex() > 0)
		for (intptr_t i = 0; i < m.random_variable_info.size(); i++)
			if (m.random_variable_info[i].numeric) all_numeric.push_back(m.random_variable_info[i].name);

	const auto src_rows = fitted_rows(m, *src);
	auto src_stats = compute_source_stats(*src, src_rows, all_numeric);

	// ── Resolve the by-factor (optional categorical predictor) ──────
	// "(None)" at index 0 means no by-factor; everything else is a level
	// from a categorical predictor in variable_info. We refuse silently if
	// the user picked the same variable for focal and by — defensive check;
	// the combo could in principle offer focal=A, by=A simultaneously.
	String by_name;
	Array<String> by_levels;
	bool re_selected = (m_effects_re_combo->currentIndex() > 0);

	// A covariate with a by-factor smooth s(x, by=f) has one curve per level
	// of f: without a by-factor, the plot would silently show the reference
	// level's curve only. Select f in the By combo (unless Random faceting
	// is on, which holds f at its reference level and says so).
	if (!re_selected && m_effects_by_combo->currentIndex() <= 0)
	{
		String f = by_factor_of(m, focal_name);
		int idx = f.empty() ? -1 : m_effects_by_combo->findText(QString::fromUtf8(f.data(), (int) f.size()));
		if (idx > 0) {
			m_effects_by_combo->blockSignals(true);
			m_effects_by_combo->setCurrentIndex(idx);
			m_effects_by_combo->blockSignals(false);
		}
	}

	bool has_by = (m_effects_by_combo->currentIndex() > 0);
	if (has_by)
	{
		String candidate(m_effects_by_combo->currentText().toUtf8().constData());
		if (candidate == focal_name) {
			has_by = false;  // ignore — same variable on both axes
		} else {
			for (intptr_t i = 0; i < m.variable_info.size(); i++) {
				auto &vi = m.variable_info[i];
				if (vi.name == candidate && !vi.numeric && vi.levels.size() >= 2) {
					by_name = vi.name;
					by_levels = vi.levels;
					break;
				}
			}
			if (by_levels.empty()) {
				// By-factor of a smooth with no parametric term of its own.
				by_levels = by_smooth_levels(m, candidate);
				if (!by_levels.empty()) by_name = candidate;
			}
			if (by_levels.empty()) has_by = false;
			else arrange(by_name, by_levels);
		}
	}

	// ── Resolve the random-effects group (optional, mutually exclusive
	//    with the By-factor: when re_active, has_by is forced false). The
	//    selected levels come from the checklist; the predict() call below
	//    receives re_form = re_group_name and includes the group's BLUPs in
	//    each row's prediction. By-curves and RE-curves don't compose in
	//    this release — that's what the deferred "subplots per level"
	//    feature is for.
	bool re_active = (m_effects_re_combo->currentIndex() > 0);
	String re_group_name;
	Array<String> re_selected_levels;
	if (re_active)
	{
		has_by = false;
		by_name = String();
		by_levels = Array<String>();

		QString gname_q = m_effects_re_combo->currentText();
		re_group_name = String(gname_q.toUtf8().constData());

		QStringList sel = m_effects_re_levels->checkedItems();
		if (sel.isEmpty()) {
			show_message(tr(
				"No random-effects levels selected. "
				"Pick at least one level from the Levels list, or set "
				"Random back to (None) for a population-level plot."));
			return;
		}
		for (auto &q : sel) {
			re_selected_levels.append(String(q.toUtf8().constData()));
		}
		arrange(re_group_name, re_selected_levels, m_effects_re_levels->allItems());
	}

	// ── Surface: a second numeric predictor on the y axis ───────────
	// The prediction over a grid of (focal, second) values, as a colour map
	// with contour lines: one panel per by-level, shared colour scale. Other
	// predictors are held fixed as for the curves.
	String surf_name;
	if (m_effects_y_combo->currentIndex() > 0)
	{
		String cand(m_effects_y_combo->currentText().toUtf8().constData());
		if (cand != focal_name) surf_name = cand;
	}
	const bool surface = !surf_name.empty() && focal_is_numeric;
	m_effects_show_ci_check->setEnabled(!surface);
	m_effects_data_combo->setEnabled(!surface);   // a surface has its own dots
	m_effects_show_legend_check->setText(surface ? tr("Color bar") : tr("Legend"));
	if (surface)
	{
		QString surf_qname = m_effects_y_combo->currentText();
		if (re_active) {
			show_message(tr(
				"Surface plots show population-level predictions only. "
				"Set Random back to (None) to draw the surface of %1 and %2.")
				.arg(focal_qname, surf_qname));
			return;
		}

		const intptr_t ns = 50;   // grid points per axis
		std::vector<double> gx((size_t) ns), gy((size_t) ns);
		for (int axis = 0; axis < 2; axis++)
		{
			const String &name = axis == 0 ? focal_name : surf_name;
			std::string key(name.data(), name.size());
			auto lo_it = src_stats.numeric_lo.find(key);
			auto hi_it = src_stats.numeric_hi.find(key);
			if (lo_it == src_stats.numeric_lo.end() || hi_it == src_stats.numeric_hi.end()
			    || hi_it->second <= lo_it->second) {
				show_message(tr("Cannot determine the range of '%1' from the source data.")
					.arg(QString::fromUtf8(name.data(), (int) name.size())));
				return;
			}
			auto &g = axis == 0 ? gx : gy;
			double lo = lo_it->second, step = (hi_it->second - lo) / (double) (ns - 1);
			for (intptr_t i = 0; i < ns; i++) g[(size_t) i] = lo + step * (double) i;
		}

		intptr_t n_panels = has_by ? (intptr_t) by_levels.size() : 1;
		intptr_t block = ns * ns, n_rows_s = block * n_panels;
		auto sgrid = Dataset::create_empty(n_rows_s);
		{
			// Row b * ns² + j * ns + i holds (gx[i], gy[j]) for panel b.
			std::vector<double> cx((size_t) n_rows_s), cy((size_t) n_rows_s);
			for (intptr_t b = 0; b < n_panels; b++)
				for (intptr_t j = 0; j < ns; j++)
					for (intptr_t i = 0; i < ns; i++)
					{
						cx[(size_t) (b * block + j * ns + i)] = gx[(size_t) i];
						cy[(size_t) (b * block + j * ns + i)] = gy[(size_t) j];
					}
			sgrid->add_numeric_column(focal_name, cx);
			sgrid->add_numeric_column(surf_name, cy);
		}
		if (has_by)
		{
			std::vector<String> cb((size_t) n_rows_s);
			for (intptr_t b = 0; b < n_panels; b++)
				for (intptr_t r = 0; r < block; r++) cb[(size_t) (b * block + r)] = by_levels[b];
			sgrid->add_text_column(by_name, cb);
		}
		for (auto &name : all_numeric)
		{
			if (name == focal_name || name == surf_name) continue;
			auto mit = src_stats.numeric_mean.find(std::string(name.data(), name.size()));
			if (mit == src_stats.numeric_mean.end()) {
				show_message(tr("Could not compute mean for '%1' (no numeric values in source).")
					.arg(QString::fromUtf8(name.data(), (int) name.size())));
				return;
			}
			sgrid->add_numeric_column(name, std::vector<double>((size_t) n_rows_s, mit->second));
		}
		for (intptr_t i = 0; i < m.variable_info.size(); i++)
		{
			auto &vi = m.variable_info[i];
			if (vi.numeric || (has_by && vi.name == by_name)) continue;
			if (vi.levels.empty()) {
				show_message(tr("Categorical predictor '%1' has no recorded levels.")
					.arg(QString::fromUtf8(vi.name.data(), (int) vi.name.size())));
				return;
			}
			sgrid->add_text_column(vi.name, std::vector<String>((size_t) n_rows_s, vi.levels[0]));
		}
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		{
			auto key = stats::smooth_term_key(m.smooth_terms[i]);
			// The numeric by-variable z of s(x, by=z): at its mean, as emmeans holds it.
			if (key.by_numeric && sgrid->find_column(key.by) < 0)
				sgrid->add_numeric_column(key.by, std::vector<double>((size_t) n_rows_s, m.smooth_terms[i].basis_data.by_mean));
			if (!key.is_by_factor() || (has_by && key.by == by_name)) continue;
			if (sgrid->find_column(key.by) >= 0) continue;
			sgrid->add_text_column(key.by, std::vector<String>((size_t) n_rows_s, by_smooth_levels(m, key.by)[0]));
		}
		QString soffset;
		try
		{
			soffset = addOffsetColumn(m, *sgrid, n_rows_s);
		}
		catch (std::exception &e)
		{
			show_message(QString::fromUtf8(e.what()));
			return;
		}
		sgrid->mark_loaded();

		stats::PredictOptions sopts;
		sopts.scale = "response";
		sopts.bare = true;
		sopts.re_smooths = "none";
		auto spr = stats::predict_at(m, *sgrid, sopts);
		if (!spr.ok) {
			show_message(QString::fromUtf8(spr.error.data(), (int) spr.error.size()));
			return;
		}

		// Observed (focal, second) pairs, per by-level, from the source data.
		auto find_src_col = [&](const String &name) -> intptr_t {
			for (intptr_t j = 0; j < src->column_count(); j++)
				if (src->get_header(j) == name) return j;
			return -1;
		};
		intptr_t col_x = find_src_col(focal_name), col_y = find_src_col(surf_name);
		intptr_t col_by = has_by ? find_src_col(by_name) : -1;

		std::vector<PlotWidget::SurfacePanel> panels((size_t) n_panels);
		for (intptr_t b = 0; b < n_panels; b++)
		{
			auto &pn = panels[(size_t) b];
			if (has_by) pn.label = QString::fromUtf8(by_levels[b].data(), (int) by_levels[b].size());
			pn.z.resize((size_t) block);
			for (intptr_t r = 0; r < block; r++) pn.z[(size_t) r] = spr.fit.data()[b * block + r];
		}
		if (col_x >= 0 && col_y >= 0)
		{
			for (intptr_t r : src_rows)
			{
				double vx, vy;
				if (!cell_number(*src, r, col_x, vx) || !cell_number(*src, r, col_y, vy))
					continue;
				intptr_t b = 0;
				if (has_by)
				{
					if (col_by < 0) break;
					String lv = src->get_cell(r, col_by);
					b = -1;
					for (intptr_t k = 0; k < n_panels; k++) if (by_levels[k] == lv) { b = k; break; }
					if (b < 0) continue;
				}
				panels[(size_t) b].data_x.push_back(vx);
				panels[(size_t) b].data_y.push_back(vy);
			}
		}

		// Units, and the original scale of transformed variables when asked.
		const QString resp_name = QString::fromUtf8(m.formula.data(), (int) m.formula.size()).section('~', 0, 0).trimmed();
		auto unit_of = [&m](const String &name) -> const stats::UnitInfo * {
			for (intptr_t i = 0; i < m.variable_info.size(); i++)
				if (m.variable_info[i].numeric && m.variable_info[i].name == name) return &m.variable_info[i].unit;
			return nullptr;
		};
		auto qstr = [](const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); };
		const stats::UnitInfo none;
		const stats::UnitInfo &ux = unit_of(focal_name) ? *unit_of(focal_name) : none;
		const stats::UnitInfo &uy = unit_of(surf_name) ? *unit_of(surf_name) : none;
		auto bt_x = backTransformFor(ux, focal_qname), bt_y = backTransformFor(uy, surf_qname);
		auto bt_z = backTransformFor(m.response_unit, resp_name);
		m_effects_scale_box->setVisible(bt_x || bt_y || bt_z);
		const bool original = !m_effects_scale_box->isHidden() && m_effects_scale->currentIndex() == 1;
		QString x_label = withUnit(focal_qname, qstr(ux.unit)), y_label2 = withUnit(surf_qname, qstr(uy.unit));
		QString z_label = tr("Predicted ") + withUnit(resp_name, qstr(m.response_unit.unit));
		if (original)
		{
			if (bt_x) { for (auto &v : gx) v = bt_x(v); for (auto &pn : panels) for (auto &v : pn.data_x) v = bt_x(v); x_label = withUnit(bt_x.name, bt_x.unit); }
			if (bt_y) { for (auto &v : gy) v = bt_y(v); for (auto &pn : panels) for (auto &v : pn.data_y) v = bt_y(v); y_label2 = withUnit(bt_y.name, bt_y.unit); }
			if (bt_z) { for (auto &pn : panels) for (auto &v : pn.z) v = bt_z(v); z_label = tr("Predicted ") + withUnit(bt_z.name, bt_z.unit); }
		}
		QString stitle = has_by
			? tr("Effect of %1 and %2 by %3").arg(focal_qname, surf_qname,
			      QString::fromUtf8(by_name.data(), (int) by_name.size()))
			: tr("Effect of %1 and %2").arg(focal_qname, surf_qname);
		bool sbayes = m.is_bayesian();
		bool smixed = m.has_random_effects() || has_re_smooths(m);
		QString scaption = sbayes
			? tr("Posterior mean")
			: (smixed ? tr("Population-level prediction (random effects = 0)") : tr("Predicted mean"));
		scaption += tr("; contour lines and color on the same scale; dots: observed data; "
		               "other categoricals at reference level, numerics at mean");
		if (!soffset.isEmpty()) scaption += QStringLiteral("; ") + soffset;

		if (original && bt_z)
			scaption += bt_z.isLog() ? tr("; back-transformed from %1: geometric means").arg(qstr(m.response_unit.unit))
			                         : tr("; back-transformed from %1").arg(qstr(m.response_unit.unit));
		// The predictions drawn, for plot() in scripts: one row per grid point (and by-level).
		{
			auto &tab = m_effects_table;
			if (has_by) { tab.headers << QString::fromUtf8(by_name.data(), (int) by_name.size()); tab.key_count = 1; }
			tab.headers << x_label << y_label2 << z_label;
			for (size_t b = 0; b < panels.size(); b++)
				for (intptr_t j = 0; j < ns; j++)
					for (intptr_t i = 0; i < ns; i++)
					{
						QStringList row;
						if (has_by) row << panels[b].label;
						row << QString::number(gx[(size_t) i], 'g', 10) << QString::number(gy[(size_t) j], 'g', 10)
						    << QString::number(panels[b].z[(size_t) (j * ns + i)], 'g', 10);
						tab.rows.push_back(row);
					}
		}
		m_effects_plot->setSurfaceData(std::move(gx), std::move(gy), std::move(panels),
		                               x_label, y_label2, z_label, stitle, scaption,
		                               m_effects_show_legend_check->isChecked());
		show_plot();
		return;
	}

	// ── Build the reference grid ────────────────────────────────────
	// We build a single Dataset with n_grid × n_by_levels rows (or n_grid
	// rows when there's no by-factor). Each "block" of n_grid consecutive
	// rows corresponds to one by-level; the by-column carries that level
	// across all rows in the block. After predict() runs, we slice the
	// returned vectors back into per-curve segments.
	intptr_t n_grid = focal_is_numeric ? 100
	                                   : (intptr_t) focal_levels.size();
	if (n_grid < 2) {
		show_message(tr("Cannot construct a reference grid for this predictor."));
		return;
	}
	intptr_t n_by;
	if (re_active)      n_by = (intptr_t) re_selected_levels.size();
	else if (has_by)    n_by = (intptr_t) by_levels.size();
	else                n_by = 1;

	// The values of the focal, or the positions of its levels.
	std::vector<double> focal_x((size_t) n_grid, 0.0);
	if (focal_is_numeric)
	{
		std::string key(focal_name.data(), focal_name.size());
		auto lo_it = src_stats.numeric_lo.find(key);
		auto hi_it = src_stats.numeric_hi.find(key);
		if (lo_it == src_stats.numeric_lo.end() || hi_it == src_stats.numeric_hi.end()
		    || hi_it->second <= lo_it->second) {
			show_message(tr(
				"Cannot determine the range of '%1' from the source data.")
				.arg(focal_qname));
			return;
		}
		double lo = lo_it->second;
		double hi = hi_it->second;
		double step = (hi - lo) / (double) (n_grid - 1);
		for (intptr_t i = 0; i < n_grid; i++) focal_x[(size_t) i] = lo + step * i;
	}
	else
	{
		for (intptr_t i = 0; i < n_grid; i++) focal_x[(size_t) i] = (double) i;
	}

	// The predictions of all curves at some values of the focal (or positions of its levels), one block per curve. False
	// if they cannot be computed: a message was then shown. Also used by the partial residuals, at the values of the data.
	QString offset_text;
	auto predict_on = [&](const std::vector<double> &values, stats::PredictResult &pr) -> bool
	{
		const intptr_t n_grid = (intptr_t) values.size();
		const intptr_t n_rows = n_grid * n_by;
		auto grid = Dataset::create_empty(n_rows);

		// Focal column (repeated n_by times across blocks).
		if (focal_is_numeric)
		{
			std::vector<double> col_vals((size_t) n_rows);
			for (intptr_t b = 0; b < n_by; b++)
				for (intptr_t i = 0; i < n_grid; i++)
					col_vals[(size_t)(b * n_grid + i)] = values[(size_t) i];
			grid->add_numeric_column(focal_name, col_vals);
		}
		else
		{
			std::vector<String> col_vals((size_t) n_rows);
			for (intptr_t b = 0; b < n_by; b++)
				for (intptr_t i = 0; i < n_grid; i++)
					col_vals[(size_t)(b * n_grid + i)] = focal_levels[intptr_t(values[(size_t) i])];
			grid->add_text_column(focal_name, col_vals);
		}

		// By-factor column: each block fills with that block's by-level.
		if (has_by)
		{
			std::vector<String> col_vals((size_t) n_rows);
			for (intptr_t b = 0; b < n_by; b++) {
				String level = by_levels[b];
				for (intptr_t i = 0; i < n_grid; i++)
					col_vals[(size_t)(b * n_grid + i)] = level;
			}
			grid->add_text_column(by_name, col_vals);
		}
		// Random-effects grouping column: each block carries the level identifier
		// for that block. predict() reads this column to look up the BLUP row to
		// add to η for each grid point (Z·u contribution).
		// A nested group g1:g2 has one column for each of its factors.
		else if (re_active)
		{
			std::vector<String> columns = {re_group_name};
			for (auto &rt : stats::Formula::parse(m.formula).random)
			{
				if (!rt.is_synthetic_group || rt.group != re_group_name) continue;
				columns.clear();
				for (auto &c : QString::fromUtf8(rt.group.data(), (int) rt.group.size()).split(QLatin1Char(':')))
					columns.push_back(String(c.toUtf8().constData()));
				break;
			}
			std::vector<std::vector<String>> cells(columns.size(), std::vector<String>((size_t) n_rows));
			for (intptr_t b = 0; b < n_by; b++)
			{
				const auto parts = stats::split_nested_level(re_selected_levels[b], columns.size());
				if (parts.empty()) {
					show_message(tr("The level '%1' of %2 cannot be read (this model was fitted by an earlier version): "
					                "refit the model.")
						.arg(QString::fromUtf8(re_selected_levels[b].data(), (int) re_selected_levels[b].size()),
						     m_effects_re_combo->currentText()));
					return false;
				}
				for (size_t k = 0; k < columns.size(); k++)
					for (intptr_t i = 0; i < n_grid; i++)
						cells[k][(size_t)(b * n_grid + i)] = parts[k];
			}
			for (size_t k = 0; k < columns.size(); k++)
			{
				if (columns.size() > 1 && columns[k] == focal_name) {
					show_message(tr("The levels of %1 differ by their value of %2: a curve along %2 would join several of "
					                "them. Choose another predictor or another random effect.")
						.arg(m_effects_re_combo->currentText(), focal_qname));
					return false;
				}
				grid->add_text_column(columns[k], cells[k]);
			}
		}

		// Other numeric predictors at their mean (constant across all rows).
		for (auto &name : all_numeric)
		{
			if (name == focal_name) continue;
			std::string key(name.data(), name.size());
			auto mit = src_stats.numeric_mean.find(key);
			if (mit == src_stats.numeric_mean.end()) {
				show_message(tr(
					"Could not compute mean for '%1' (no numeric values in source).")
					.arg(QString::fromUtf8(name.data(), (int) name.size())));
				return false;
			}
			std::vector<double> vals((size_t) n_rows, mit->second);
			grid->add_numeric_column(name, vals);
		}

		// Other categorical predictors at their reference level (vi.levels[0]).
		// Skip the focal and by-variable; for everything else, fill the same
		// reference value across all n_rows.
		for (intptr_t i = 0; i < m.variable_info.size(); i++)
		{
			auto &vi = m.variable_info[i];
			if (vi.numeric) continue;
			if (vi.name == focal_name) continue;
			if (has_by && vi.name == by_name) continue;
			if (re_active && grid->find_column(vi.name) >= 0) continue;   // a factor of the nested group
			if (vi.levels.empty()) {
				show_message(tr(
					"Categorical predictor '%1' has no recorded levels.")
					.arg(QString::fromUtf8(vi.name.data(), (int) vi.name.size())));
				return false;
			}
			std::vector<String> vals((size_t) n_rows, vi.levels[0]);
			grid->add_text_column(vi.name, vals);
		}
		// Factors with random slopes only, at their reference level too.
		for (intptr_t i = 0; re_active && i < m.random_variable_info.size(); i++)
		{
			auto &vi = m.random_variable_info[i];
			if (vi.numeric || vi.levels.empty() || grid->find_column(vi.name) >= 0) continue;
			grid->add_text_column(vi.name, std::vector<String>((size_t) n_rows, vi.levels[0]));
		}
		// By-factors of s(x, by=f) smooths without a parametric term of their
		// own (so not in variable_info): also at their reference (first) level.
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
		{
			auto key = stats::smooth_term_key(m.smooth_terms[i]);
			// The numeric by-variable z of s(x, by=z): at its mean, as emmeans holds it.
			if (key.by_numeric && grid->find_column(key.by) < 0)
				grid->add_numeric_column(key.by, std::vector<double>((size_t) n_rows, m.smooth_terms[i].basis_data.by_mean));
			// The by-factor h of a random smooth s(x, g, by=h, bs=fs) that is not a
			// parametric term: at its reference level (that of the difference
			// smooths) or else the first level with a slice. It only matters when
			// the curves of the levels of g are shown.
			if (key.is_factor_smooth_slice() && key.by != focal_name && !(has_by && key.by == by_name)
			    && grid->find_column(key.by) < 0)
			{
				const String &lv = key.difference_from.empty() ? key.level : key.difference_from;
				grid->add_text_column(key.by, std::vector<String>((size_t) n_rows, lv));
				continue;
			}
			if (!key.is_by_factor() || key.by == focal_name) continue;
			if (has_by && key.by == by_name) continue;
			if (grid->find_column(key.by) >= 0) continue;
			std::vector<String> vals((size_t) n_rows, by_smooth_levels(m, key.by)[0]);
			grid->add_text_column(key.by, vals);
		}
		try
		{
			offset_text = addOffsetColumn(m, *grid, n_rows);
		}
		catch (std::exception &e)
		{
			show_message(QString::fromUtf8(e.what()));
			return false;
		}
		grid->mark_loaded();

		// ── Run predict ─────────────────────────────────────────────────
		stats::PredictOptions opts;
		opts.scale = "response";
		opts.bare = true;
		// GAM random-effect smooths s(g, bs=re): population level (zero) unless
		// g is the selected Random group.
		opts.re_smooths = "none";
		if (re_active) {
			if (!re_smooth_levels(m, re_group_name).empty()) {
				// Include this grouping factor's random-effect smooths (intercepts
				// and slopes) for the level in each row.
				opts.re_smooths = re_group_name;
			} else {
				// Tell predict() to add Z·u from this group's BLUPs per row.
				opts.re_form = re_group_name;
			}
		}
		pr = stats::predict_at(m, *grid, opts);
		if (!pr.ok) {
			show_message(QString::fromUtf8(pr.error.data(), (int) pr.error.size()));
			return false;
		}
		return true;
	};
	stats::PredictResult pr;
	if (!predict_on(focal_x, pr)) return;

	// ── Build the curve list, slicing by block ──────────────────────
	// Each block in the grid produced n_grid prediction rows. We slice
	// pr.fit / ci_lower / ci_upper into one EffectsCurve per block. The
	// curve's label depends on which mode is active: by-level when has_by,
	// random-effects level when re_active, empty otherwise (suppresses
	// legend for the single-curve population-level case).

	std::vector<PlotWidget::EffectsCurve> curves;
	curves.reserve((size_t) n_by);

	for (intptr_t b = 0; b < n_by; b++)
	{
		PlotWidget::EffectsCurve cv;
		if (has_by) {
			cv.label = QString::fromUtf8(by_levels[b].data(),
			                             (int) by_levels[b].size());
		} else if (re_active) {
			cv.label = QString::fromUtf8(re_selected_levels[b].data(),
			                             (int) re_selected_levels[b].size());
		}

		cv.x.resize((size_t) n_grid);
		cv.fit.resize((size_t) n_grid);
		cv.ci_lower.resize((size_t) n_grid);
		cv.ci_upper.resize((size_t) n_grid);

		intptr_t off = b * n_grid;
		for (intptr_t i = 0; i < n_grid; i++) {
			cv.x[(size_t) i] = focal_x[(size_t) i];
			cv.fit[(size_t) i]      = pr.fit.data()[off + i];
			cv.ci_lower[(size_t) i] = pr.ci_lower.data()[off + i];
			cv.ci_upper[(size_t) i] = pr.ci_upper.data()[off + i];
		}
		curves.push_back(std::move(cv));
	}

	// ── Data behind the predictions ─────────────────────────────────
	QString points_text;
	const auto [data_kind, data_unit] = effectsData();
	std::unique_ptr<EffectsPoints> data_points;
	if (data_kind != EffectsData::None)
	{
		try
		{
			data_points = std::make_unique<EffectsPoints>(m, *src);
			data_points->setFocal(focal_name, focal_is_numeric, focal_levels);
			if (has_by) data_points->setCurves(by_name, by_levels, false);
			else if (re_active) data_points->setCurves(re_group_name, re_selected_levels, true);
			auto points = data_points->compute(data_kind, data_unit, [&](const std::vector<double> &values) {
				stats::PredictResult at;
				std::vector<std::vector<double>> fits;
				if (!predict_on(values, at)) throw error("The predictions at the values of the data could not be computed");
				for (intptr_t b = 0; b < n_by; b++)
				{
					const double *first = at.fit.data() + b * (intptr_t) values.size();
					fits.emplace_back(first, first + values.size());
				}
				return fits;
			});
			for (size_t c = 0; c < curves.size(); c++) curves[c].points = std::move(points[c]);
			points_text = data_points->description();
		}
		catch (std::exception &e)
		{
			show_message(QString::fromUtf8(e.what()));
			return;
		}
	}

	// ── Units, and the original scale of transformed variables ─────
	const QString resp_name = QString::fromUtf8(m.formula.data(), (int) m.formula.size()).section('~', 0, 0).trimmed();
	auto qstr = [](const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); };
	stats::UnitInfo focal_unit;
	if (focal_is_numeric)
		for (intptr_t i = 0; i < m.variable_info.size(); i++)
			if (m.variable_info[i].numeric && m.variable_info[i].name == focal_name) focal_unit = m.variable_info[i].unit;
	auto bt_x = focal_is_numeric ? backTransformFor(focal_unit, focal_qname) : BackTransform();
	auto bt_y = backTransformFor(m.response_unit, resp_name);
	m_effects_scale_box->setVisible(bt_x || bt_y);
	const bool original = !m_effects_scale_box->isHidden() && m_effects_scale->currentIndex() == 1;
	QString x_label = focal_is_numeric ? withUnit(focal_qname, qstr(focal_unit.unit)) : focal_qname;
	// With the data, the axis is that of the response.
	const QString y_prefix = data_points ? QString() : tr("Predicted ");
	QString y_label = y_prefix + withUnit(resp_name, qstr(m.response_unit.unit));
	if (data_points && m.family == "binomial")
		y_label = tr("Proportion (%1 = %2)").arg(resp_name, m.response_levels.size() == 2 ? qstr(m.response_levels[1]) : QStringLiteral("1"));
	if (original)
	{
		for (auto &cv : curves)
		{
			if (bt_x)
				for (auto *values : { &cv.x, &cv.points.x })
					for (auto &v : *values) v = bt_x(v);
			if (bt_y)
			{
				for (auto *values : { &cv.points.y, &cv.points.lower, &cv.points.upper })
					for (auto &v : *values) v = bt_y(v);
				for (auto &v : cv.fit) v = bt_y(v);
				for (auto &v : cv.ci_lower) v = bt_y(v);
				for (auto &v : cv.ci_upper) v = bt_y(v);
			}
		}
		if (bt_x) x_label = withUnit(bt_x.name, bt_x.unit);
		if (bt_y) y_label = y_prefix + withUnit(bt_y.name, bt_y.unit);
	}

	// ── Feed PlotWidget ─────────────────────────────────────────────

	QString title;
	if (re_active) {
		title = tr("Effect of %1 by %2 (conditional)")
			.arg(focal_qname)
			.arg(QString::fromUtf8(re_group_name.data(),
			                       (int) re_group_name.size()));
	} else if (has_by) {
		title = tr("Effect of %1 by %2")
			.arg(focal_qname)
			.arg(QString::fromUtf8(by_name.data(), (int) by_name.size()));
	} else {
		title = tr("Effect of %1").arg(focal_qname);
	}
	// Caption adapts to the model type and to whether conditional prediction
	// is active. The "fixed-others" rule (categoricals at reference level,
	// numerics at mean) applies in all cases. Conditional mode displaces the
	// usual population-level wording with a "Conditional on <group>" prefix.
	QString caption;
	bool bayesian = m.is_bayesian();
	bool mixed    = m.has_random_effects() || has_re_smooths(m);
	if (re_active)
	{
		QString gq = QString::fromUtf8(re_group_name.data(),
		                               (int) re_group_name.size());
		int sel = (int) re_selected_levels.size();
		QString head = tr("Conditional on %1 (%2 level%3)")
			.arg(gq).arg(sel).arg(sel == 1 ? QString() : tr("s"));
		QString interval = bayesian
			? tr("posterior mean")
			: tr("predicted mean");
		caption = tr("%1 — %2; other categoricals at reference level; "
		             "numerics at mean")
			.arg(head).arg(interval);
	}
	else if (bayesian && mixed) {
		caption = tr("Population-level posterior mean (95% credible interval); "
		             "other categoricals at reference level; numerics at mean");
	} else if (bayesian) {
		caption = tr("Posterior mean (95% credible interval); "
		             "other categoricals at reference level; numerics at mean");
	} else if (mixed) {
		caption = tr("Population-level (random effects = 0); "
		             "other categoricals at reference level; numerics at mean");
	} else {
		caption = tr("Other categorical predictors at reference level; "
		             "numerics at mean");
	}
	if (!offset_text.isEmpty()) caption += QStringLiteral("; ") + offset_text;

	std::vector<QString> level_labels;
	if (!focal_is_numeric) {
		level_labels.reserve((size_t) n_grid);
		for (intptr_t i = 0; i < focal_levels.size(); i++) {
			level_labels.push_back(QString::fromUtf8(
				focal_levels[i].data(), (int) focal_levels[i].size()));
		}
	}

	if (original && bt_y)
		caption += bt_y.isLog() ? tr("; back-transformed from %1: geometric means").arg(qstr(m.response_unit.unit))
		                        : tr("; back-transformed from %1").arg(qstr(m.response_unit.unit));

	if (!points_text.isEmpty()) caption = points_text + QStringLiteral("; ") + caption.left(1).toLower() + caption.mid(1);

	bool show_ci = m_effects_show_ci_check->isChecked();
	bool show_legend = m_effects_show_legend_check->isChecked();

	// The predictions drawn, for plot() in scripts: one row per point of each curve.
	{
		auto &tab = m_effects_table;
		if (has_by) { tab.headers << QString::fromUtf8(by_name.data(), (int) by_name.size()); tab.key_count = 1; }
		else if (re_active) { tab.headers << QString::fromUtf8(re_group_name.data(), (int) re_group_name.size()); tab.key_count = 1; }
		tab.headers << x_label;
		if (!focal_is_numeric) tab.key_count++;
		tab.headers << QStringLiteral("Fit") << QStringLiteral("CI lower") << QStringLiteral("CI upper");
		for (auto &cv : curves)
		{
			for (size_t i = 0; i < cv.x.size(); i++)
			{
				QStringList row;
				if (has_by || re_active) row << cv.label;
				if (focal_is_numeric) row << QString::number(cv.x[i], 'g', 10);
				else row << (i < level_labels.size() ? level_labels[i] : QString::number(cv.x[i]));
				row << QString::number(cv.fit[i], 'g', 10) << QString::number(cv.ci_lower[i], 'g', 10)
				    << QString::number(cv.ci_upper[i], 'g', 10);
				tab.rows.push_back(row);
			}
		}
	}

	// The curves of a categorical focal are side by side, as their points are.
	if (data_points)
		for (size_t c = 0; c < curves.size(); c++)
			for (auto &v : curves[c].x) v += data_points->dodge(c);

	m_effects_plot->setEffectsPlotData(
		std::move(curves),
		x_label, y_label, title, caption,
		std::move(level_labels), show_ci, show_legend);

	show_plot();
}

} // namespace phonometrica
