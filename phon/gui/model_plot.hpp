// Phonometrica — a plot of a fitted model, as the Effects and Diagnostics tabs of the analysis view draw it, described
// independently of the tabs' widgets (see AnalysisView::setModelPlotSpec and the plot() script function).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_GUI_MODEL_PLOT_HPP
#define PHONOMETRICA_GUI_MODEL_PLOT_HPP

#include <optional>
#include <QString>
#include <QStringList>
#include <phon/gui/explore_plot.hpp>

namespace phonometrica {

struct ModelPlotSpec
{
	// The Effects tab, or a plot of the Diagnostics tab.
	enum class Kind
	{
		Effects,
		Residuals,          // Residuals vs Fitted
		QQ,                 // Normal Q-Q
		ScaledResiduals,    // Scaled Residuals vs Predicted
		ScaledQQ,           // Scaled Residuals Q-Q
		ACF,                // Residual ACF (frequentist GAMs)
		Collinearity,       // Variance inflation factors of the terms
		PPC,                // Posterior Predictive Check (Bayesian)
		Posterior           // Posterior Densities (Bayesian)
	};
	Kind kind = Kind::Effects;

	// Effects: the focal predictor and the second axis of a surface (empty: the tab's default), the factor with one
	// curve per level ("by"), the random-effects group with one curve per level ("per"), and the levels of that
	// group to draw (empty: all).
	QString term;
	QString term2;
	bool term2_given = false;   // term2 set explicitly (an empty term2 then means: no surface)
	QString by;
	QString re_form;
	QStringList levels;

	// Effects: the data behind the predictions ("", "observations", "means" or "partial"), and the grouping factor of the
	// means.
	QString points;
	QString pool;

	// Effects: intervals and legend (unset: the tab's default for the mode), and the original scale of transformed
	// variables rather than the model's.
	std::optional<bool> intervals;
	std::optional<bool> legend;
	bool original_scale = false;

	// Posterior densities: the coefficients drawn (empty: the tab's default).
	QStringList coefficients;

	// Scaled residuals: the number of simulated data sets and the seed (unset: 1000 and 42, as in the tab), and
	// whether the random effects are redrawn for every data set (false in the tab: conditional simulation).
	std::optional<int> nsim;
	std::optional<unsigned int> seed;
	bool redraw_random_effects = false;

	// Effects: the order of the levels of the categorical variables (default: the reference level, then alphabetical).
	LevelOrders order;

	// Title, axis labels and axis ranges, applied over the tab's.
	ExploreCustomization custom;

	bool isEffects() const { return kind == Kind::Effects; }
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_MODEL_PLOT_HPP
