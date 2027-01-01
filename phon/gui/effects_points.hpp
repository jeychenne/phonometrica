// Phonometrica — the data behind the predictions of a model, for the Effects tab: the observations used by the model,
// their means for each level of a grouping factor (e.g. each speaker), or the partial residuals.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The points are computed on the scale of the response, as the predictions are, before any variable is shown on its
// original scale.

#ifndef PHONOMETRICA_GUI_EFFECTS_POINTS_HPP
#define PHONOMETRICA_GUI_EFFECTS_POINTS_HPP

#include <functional>
#include <vector>
#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <phon/statistics/model.hpp>
#include <phon/application/data_table.hpp>
#include <phon/gui/plot_widget.hpp>

namespace phonometrica {

enum class EffectsData
{
	None,
	Observations,       // the responses; for a binary response, proportions with their Wilson intervals
	Means,              // one mean per level of a grouping factor of the model
	PartialResiduals    // prediction at the X of the row, plus its residual
};

class EffectsPoints final
{
	// Same translation context as the tab, whose texts these are.
	Q_DECLARE_TR_FUNCTIONS(AnalysisView)

public:

	// The predictions of each curve at some values of the focal predictor.
	using Predictions = std::function<std::vector<std::vector<double>>(const std::vector<double> &)>;

	EffectsPoints(const stats::Model &model, const DataTable &data) : m_model(model), m_data(data) { }

	// The grouping factors of a model: those of its random effects and of its random smooths.
	static QStringList groupingFactors(const stats::Model &model);

	// Whether a kind of data can be shown for the model: an empty string, or the reason why not.
	static QString unavailable(const stats::Model &model, EffectsData kind);

	// The predictor on the X axis, with its levels in the order of the plot if it is categorical.
	void setFocal(const String &name, bool numeric, const Array<String> &levels);

	// The variable that distinguishes the curves, with the level of each: a factor, or a grouping factor.
	void setCurves(const String &name, const Array<String> &levels, bool grouping_factor);

	// The horizontal shift of a curve when the focal is categorical, so that the points of the curves are side by side.
	double dodge(size_t curve) const;

	// The points of each curve. `unit` is the grouping factor of the means. The predictions are needed by partial residuals
	// (the values are those of the focal, or the positions of its levels). Throws if the data are not those of the model.
	std::vector<PlotWidget::EffectsPoints> compute(EffectsData kind, const QString &unit, const Predictions &predict);

	// A short description of the points, for the caption. After compute().
	const QString &description() const { return m_description; }

private:

	// The level of a grouping factor for each observation of the model, with the names of the levels.
	std::vector<int> groupingIndex(const String &name, std::vector<QString> &names) const;
	// The response of each observation, at the mean offset if the model has one.
	std::vector<double> responses() const;
	intptr_t row(size_t i) const { return m_model.source_rows[i]; }

	const stats::Model &m_model;
	const DataTable &m_data;
	String m_focal;
	bool m_numeric = true;
	Array<String> m_focal_levels;
	String m_curve_name;
	Array<String> m_curve_levels;
	bool m_curves_grouped = false;
	QString m_description;
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_EFFECTS_POINTS_HPP
