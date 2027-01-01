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
 * Created: 12/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: the layout of the tables is Phonometrica's own; the display of infinite degrees of freedom as "Inf"        *
 * follows the R package emmeans (Russell V. Lenth; GNU GPL version 2 or 3).                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <boost/math/distributions/normal.hpp>
#include <phon/statistics/collinearity.hpp>
#include <phon/statistics/posthoc_text.hpp>
#include <phon/statistics/text_table.hpp>

namespace phonometrica::stats {

namespace {

std::string fmt(const char *format, ...)
#if defined(__GNUC__)
	__attribute__((format(printf, 1, 2)))
#endif
	;

std::string fmt(const char *format, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, format);
	vsnprintf(buf, sizeof(buf), format, args);
	va_end(args);
	return buf;
}

// A number of a table: 4 decimals, "NA" for NaN.
std::string number(double v)
{
	if (std::isnan(v)) return "NA";
	return fmt("%.4f", v);
}

// The df of a row: "Inf" for the standard normal (as R's emmeans prints it),
// "NA" where Satterthwaite's could not be computed.
std::string format_df(double df)
{
	if (std::isnan(df)) return "NA";
	if (std::isinf(df)) return "Inf";
	return fmt("%.2f", df);
}

std::string format_p(double p)
{
	if (std::isnan(p)) return "NA";
	if (p < 0.001) return "< 0.001";
	return fmt("%.4f", p);
}

std::string str(const String &s)
{
	return std::string(s.data(), (size_t) s.size());
}

// The link scale, in words.
std::string link_scale(const Model &model)
{
	if (model.link == "logit") return "the logit (log-odds) scale";
	if (model.link == "log") return "the log scale";
	return "the link scale (" + str(model.link) + ")";
}

// The lines above a table: the fit's warning (audit A7-F10).
void warning_lines(const Model &model, std::string &out)
{
	String w = posthoc_fit_warning(model);
	if (!w.empty()) out += str(w) + "\n";
}

} // anonymous namespace


String format_emm_text(const Model &model, const EMMResult &emm)
{
	const bool trend = !emm.trend.empty();
	const bool bayes = emm.is_bayesian;
	const bool identity = (model.link == "identity");
	std::string out;

	if (trend)
		out += fmt("\nEstimated trends for '%s' by '%s':\n", str(emm.trend).c_str(), str(emm.factor).c_str());
	else
		out += fmt("\nEstimated marginal means for '%s':\n", str(emm.factor).c_str());
	warning_lines(model, out);
	// The scale (audit A7-F13): back-transformed means, link-scale slopes.
	if (!identity)
	{
		if (trend)
			out += "Slopes on " + link_scale(model) + ".\n";
		else if (bayes)
			out += "Posterior means and posterior SDs on the response scale (inverse of the " + str(model.link) +
			       " link); credible intervals back-transformed from " + link_scale(model) + ".\n";
		else
			out += "Means on the response scale (inverse of the " + str(model.link) + " link); intervals " +
			       "back-transformed from " + link_scale(model) + ".\n";
	}
	// The offset (audit A7-F3).
	if (!trend && std::isfinite(emm.offset_value))
	{
		out += fmt("Means at the mean of the offset '%s' over the rows of the fit (%.4g).\n",
		           str(emm.offset_name).c_str(), emm.offset_value);
	}
	if (bayes)
	{
		if (identity || trend) out += "Posterior means, posterior SDs and credible intervals.\n";
		if (!emm.posterior_note.empty()) out += str(emm.posterior_note) + "\n";
	}
	out += "\n";

	const char *value_header = trend ? "trend" : "emmean";
	// The labels are appended on their own here and below: fmt() counts bytes,
	// and has a buffer of limited size.
	const size_t width = label_column_width(emm.levels, 16);
	if (bayes)
	{
		out += pad_label("Level", width) + fmt(" %12s %10s %12s %12s\n", value_header, "SD", "lower.CrI", "upper.CrI");
		for (intptr_t i = 0; i < emm.levels.size(); i++)
		{
			out += pad_label(emm.levels[i], width);
			out += fmt(" %12s %10s %12s %12s\n", number(emm.emmean[i]).c_str(), number(emm.se[i]).c_str(),
			           number(emm.lower_ci[i]).c_str(), number(emm.upper_ci[i]).c_str());
		}
	}
	else
	{
		out += pad_label("Level", width) + fmt(" %12s %10s %8s %12s %12s\n", value_header, "SE", "df", "lower.CL", "upper.CL");
		for (intptr_t i = 0; i < emm.levels.size(); i++)
		{
			double df = (i < emm.dfs.size()) ? emm.dfs[i] : emm.df;
			out += pad_label(emm.levels[i], width);
			out += fmt(" %12s %10s %8s %12s %12s\n", number(emm.emmean[i]).c_str(), number(emm.se[i]).c_str(),
			           format_df(df).c_str(), number(emm.lower_ci[i]).c_str(), number(emm.upper_ci[i]).c_str());
		}
	}
	out += "\n";
	return String(out);
}


String format_contrast_text(const Model &model, const EMMResult &emm, const ContrastResult &con, double conf_level)
{
	const bool trend = !emm.trend.empty();
	const bool identity = (model.link == "identity");
	std::string out;
	const char *what = trend ? " of trends" : "";

	if (con.is_bayesian)
	{
		// pd is the posterior probability that the contrast has the sign of
		// its estimate: not a p-value, and not adjusted (audit A7-F2).
		out += fmt("Pairwise contrasts%s (probability of direction, pd; no adjustment applies to pd):\n", what);
	}
	else
	{
		out += fmt("Pairwise contrasts%s (p-value adjustment: %s):\n", what, str(con.adjustment).c_str());
	}
	// The scale of the differences (audit A7-F13).
	if (!identity)
	{
		if (trend)
			out += "Differences between slopes on " + link_scale(model) + ".\n";
		else if (model.link == "log")
			out += "Differences on the log scale: exp(estimate) is the ratio of the two means.\n";
		else if (model.link == "logit")
			out += "Differences on the logit (log-odds) scale: exp(estimate) is the odds ratio.\n";
		else
			out += "Differences on " + link_scale(model) + ".\n";
	}
	out += "\n";

	const size_t width = label_column_width(con.label, 24);
	if (con.is_bayesian)
	{
		// The credible interval of each contrast from the posterior of the
		// coefficient table (audit A7-F9); the normal approximation only for a
		// result that does not carry it.
		const double z = boost::math::quantile(boost::math::normal(), 0.5 + 0.5 * conf_level);
		if (!con.posterior_note.empty()) out += str(con.posterior_note) + "\n";
		out += pad_label("Contrast", width) +
		       fmt(" %12s %10s %12s %12s %8s\n", "estimate", "SD", "lower.CrI", "upper.CrI", "pd");
		for (intptr_t i = 0; i < con.label.size(); i++)
		{
			const bool zero = (size_t) i < con.identical.size() && con.identical[(size_t) i];
			const double nan = std::nan("");
			const bool stored = i < con.lower.size() && i < con.upper.size();
			double lo = zero ? nan : stored ? con.lower[i] : con.estimate[i] - z * con.se[i];
			double hi = zero ? nan : stored ? con.upper[i] : con.estimate[i] + z * con.se[i];
			out += pad_label(con.label[i], width);
			out += fmt(" %12s %10s %12s %12s %8s\n", number(con.estimate[i]).c_str(), number(con.se[i]).c_str(),
			           number(lo).c_str(), number(hi).c_str(), number(con.p_value[i]).c_str());
		}
	}
	else
	{
		// t against the df of each row, or z against the standard normal.
		const char *stat = std::isinf(con.df) ? "z.ratio" : "t.ratio";
		out += pad_label("Contrast", width) +
		       fmt(" %12s %10s %8s %10s %12s\n", "estimate", "SE", "df", stat, "p.value");
		for (intptr_t i = 0; i < con.label.size(); i++)
		{
			double df = (i < con.dfs.size()) ? con.dfs[i] : con.df;
			out += pad_label(con.label[i], width);
			out += fmt(" %12s %10s %8s %10s %12s\n", number(con.estimate[i]).c_str(), number(con.se[i]).c_str(),
			           format_df(df).c_str(), number(con.stat[i]).c_str(), format_p(con.p_value[i]).c_str());
		}
	}
	if (!con.note.empty()) out += str(con.note) + "\n";
	out += "\n";
	return String(out);
}


String format_joint_tests_text(const Model &model, const JointTestsResult &tests)
{
	std::string out = "\nJoint tests of the terms:\n";
	warning_lines(model, out);
	out += "Each term is tested on average over the other factors (equal weights) and at the means of the other "
	       "covariates.\n";
	if (tests.chi_square)
		out += "Wald chi-square tests.\n\n";
	else if (model.is_gaussian() && model.has_random_effects())
		out += "F tests on Satterthwaite's degrees of freedom.\n\n";
	else
		out += "F tests.\n\n";

	const size_t width = label_column_width(tests.term, 16);
	if (tests.chi_square)
	{
		out += pad_label("Term", width) + fmt(" %6s %12s %12s\n", "df", "Chisq", "p.value");
		for (intptr_t i = 0; i < tests.term.size(); i++)
		{
			out += pad_label(tests.term[i], width);
			out += fmt(" %6.0f %12s %12s\n", tests.df1[i], number(tests.stat[i] * tests.df1[i]).c_str(),
			           format_p(tests.p_value[i]).c_str());
		}
	}
	else
	{
		out += pad_label("Term", width) + fmt(" %6s %10s %12s %12s\n", "df1", "df2", "F.ratio", "p.value");
		for (intptr_t i = 0; i < tests.term.size(); i++)
		{
			out += pad_label(tests.term[i], width);
			out += fmt(" %6.0f %10s %12s %12s\n", tests.df1[i], format_df(tests.df2[i]).c_str(),
			           number(tests.stat[i]).c_str(), format_p(tests.p_value[i]).c_str());
		}
	}
	out += "\n";
	return String(out);
}


String format_summary_terms_text(const Model &model)
{
	std::string out;

	if (const auto high = high_vif_terms(model); !high.empty())
	{
		out += "Collinearity: high variance inflation factor (10 or more): ";
		for (intptr_t i = 0; i < high.size(); i++) out += (i > 0 ? ", " : "") + str(high[i]);
		out += "\n\n";
	}

	const auto tests = summary_joint_tests(model);
	if (tests.term.empty()) return String(out);

	const bool chi = tests.chi_square;
	if (chi)
		out += "Tests of the terms (Wald chi-square tests):\n";
	else if (model.has_random_effects() || model.has_gam_satterthwaite())
		out += "Tests of the terms (F tests, Satterthwaite's degrees of freedom):\n";
	else
		out += "Tests of the terms (F tests):\n";

	const size_t width = label_column_width(tests.term, 24, 2);
	if (chi)
		out += pad_label("", width) + fmt(" %8s %12s %12s\n", "df", "Chisq", "Pr(>Chisq)");
	else
		out += pad_label("", width) + fmt(" %8s %10s %12s %12s\n", "df1", "df2", "F value", "Pr(>F)");
	for (intptr_t i = 0; i < tests.term.size(); i++)
	{
		const double p = tests.p_value[i];
		const char *stars = p < 0.001 ? " ***" : p < 0.01 ? " **" : p < 0.05 ? " *" : p < 0.1 ? " ." : "";
		out += pad_label(tests.term[i], width);
		if (chi)
			out += fmt(" %8.0f %12.3f %12s%s\n", tests.df1[i], tests.stat[i] * tests.df1[i], format_p(p).c_str(), stars);
		else
			out += fmt(" %8.0f %10s %12.3f %12s%s\n", tests.df1[i], format_df(tests.df2[i]).c_str(), tests.stat[i],
			           format_p(p).c_str(), stars);
	}
	out += "---\n";
	out += "Signif. codes: 0 '***' 0.001 '**' 0.01 '*' 0.05 '.' 0.1 ' ' 1\n";
	out += "Each term is tested on average over the other factors and at the means of the other covariates.\n\n";
	return String(out);
}

} // namespace phonometrica::stats
