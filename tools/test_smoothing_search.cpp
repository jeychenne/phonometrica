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
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: ctest case smoothing_search. The smoothing parameters of GAMs are selected by a Newton search on the       *
 * analytic derivatives of the criterion, with the derivative-free search of earlier versions as its fallback (see     *
 * phon/analysis/regression.cpp, "Derivative-based smoothing-parameter search"). This test checks, on simulated data   *
 * with a spline smooth, a random smooth s(x, g, bs=fs) and a tensor product interaction ti(x, z):                     *
 *   1. the analytic gradient (and, for the Gaussian family, the Hessian) of every criterion against central           *
 *      differences of the criterion itself (PHON_DIAG_SMOOTH_DERIVS), at the start and at the end of the search:      *
 *      Gaussian REML and GCV (with and without AR(1) residuals), the Laplace REML of the Poisson, binomial, negative  *
 *      binomial, beta and Student-t families, and UBRE (Poisson, binomial);                                           *
 *   2. that the Newton search ends at a criterion no higher than the old search's (PHON_DIAG_SMOOTH_SEARCH=old), to   *
 *      1e-9 relative, on the same models.                                                                             *
 *                                                                                                                     *
 * Usage: test_smoothing_search                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include <phon/analysis/regression.hpp>
#include <phon/analysis/smooth.hpp>

using namespace phonometrica;
using namespace phonometrica::stats;

namespace {

int failures = 0, checks = 0;

void expect(bool ok, const std::string &what)
{
	checks++;
	if (!ok)
	{
		failures++;
		std::printf("FAIL: %s\n", what.c_str());
	}
}

struct Design
{
	Array<double> X;
	intptr_t n_parametric = 1;
	std::vector<SmoothColumnRange> ranges;
};

// Appends the columns of a basis as a smooth range (penalties scaled as fit() scales them).
void add_basis(std::vector<std::vector<double>> &cols, std::vector<SmoothColumnRange> &ranges, const SmoothBasis &b,
               const char *label, const char *factor = "")
{
	SmoothColumnRange r;
	r.col_start = (intptr_t) cols.size();
	r.col_count = b.k_eff;
	r.variable = String(label);
	r.basis = b.type;
	r.k = b.k;
	r.label = String(label);
	r.factor = String(factor);
	for (size_t m = 0; m < b.S.size(); m++)
	{
		Array<double> S = b.S[m];
		const double scale = m < b.S_scale.size() ? b.S_scale[m] : 1.0;
		for (intptr_t i = 0; i < S.size(); i++) S.data()[i] *= scale;
		r.penalties.push_back(S);
	}
	const intptr_t n = b.B.nrow();
	for (intptr_t j = 0; j < b.k_eff; j++)
	{
		std::vector<double> c((size_t) n);
		for (intptr_t i = 0; i < n; i++) c[(size_t) i] = b.B(i, j);
		cols.push_back(std::move(c));
	}
	ranges.push_back(std::move(r));
}

Design make_design(const std::vector<double> &x, const std::vector<double> &z, const Array<String> &levels,
                   const std::vector<intptr_t> &level, bool tensor)
{
	const intptr_t n = (intptr_t) x.size();
	std::vector<std::vector<double>> cols;
	cols.emplace_back((size_t) n, 1.0);
	Design d;
	add_basis(cols, d.ranges, build_cr_basis(x, 8), "s(x)");
	if (tensor) add_basis(cols, d.ranges, build_ti_basis({x, z}, {5, 5}), "ti(x,z)");
	add_basis(cols, d.ranges, build_fs_basis(x, levels, level, 5), "s(x, g, bs=fs)", "g");
	d.X = Array<double>(n, (intptr_t) cols.size(), 0.0);
	for (size_t j = 0; j < cols.size(); j++)
		for (intptr_t i = 0; i < n; i++) d.X(i, (intptr_t) j) = cols[j][(size_t) i];
	return d;
}

void set_env(const char *name, const char *value)
{
#ifdef _WIN32
	_putenv_s(name, value ? value : "");
#else
	if (value) setenv(name, value, 1);
	else unsetenv(name);
#endif
}

struct Case
{
	std::string name;
	std::string family;   // "gaussian" or a Family name
	bool reml = true;
	bool tensor = false;
	double ar_rho = 0;
	const Array<double> *y = nullptr;
};

Model run(const Case &c, const Design &d, const std::vector<intptr_t> &ar_starts)
{
	if (c.family == "gaussian")
		return penalized_lm(*c.y, d.X, d.n_parametric, d.ranges, nullptr, Array<double>(), c.reml, c.ar_rho, ar_starts);
	Family f = Family::from_name(String(c.family.c_str()));
	return penalized_glm(*c.y, d.X, f, d.n_parametric, d.ranges, nullptr, 50, Array<double>(), c.reml);
}

} // namespace

int main()
{
	// ── Data: 12 speakers × 50 points, a curve per speaker ────────────
	std::mt19937_64 rng(20261213);
	std::uniform_real_distribution<double> unif(0.0, 1.0);
	std::normal_distribution<double> norm(0.0, 1.0);
	const int J = 12, per = 50;
	const intptr_t n = J * per;
	Array<String> levels(J, String());
	for (int j = 0; j < J; j++) levels[j] = String(("s" + std::to_string(10 + j)).c_str());
	std::vector<double> a(J), b(J), ph(J);
	for (int j = 0; j < J; j++) { a[j] = 0.6 * norm(rng); b[j] = 0.5 * norm(rng); ph[j] = 6.28 * unif(rng); }
	std::vector<double> x((size_t) n), z((size_t) n);
	std::vector<intptr_t> level((size_t) n);
	Array<double> yg(n, 0.0), yc(n, 0.0), yb(n, 0.0), ynb(n, 0.0), ybeta(n, 0.0), yt(n, 0.0);
	std::vector<intptr_t> ar_starts;
	for (intptr_t i = 0; i < n; i++)
	{
		const int j = (int) (i / per);
		if (i % per == 0) ar_starts.push_back(i);
		x[(size_t) i] = std::round(1e4 * ((double) (i % per) / (per - 1) + 0.01 * unif(rng))) / 1e4;
		z[(size_t) i] = std::round(1e4 * unif(rng)) / 1e4;
		level[(size_t) i] = j;
		const double t = x[(size_t) i];
		const double eta = std::sin(2 * M_PI * t) + 0.5 * z[(size_t) i] * t + a[j] + b[j] * t + 0.3 * std::sin(3 * t + ph[j]);
		yg[i] = eta + 0.4 * norm(rng);
		std::poisson_distribution<int> pois(std::exp(0.5 + 0.5 * eta));
		yc[i] = pois(rng);
		yb[i] = unif(rng) < 1.0 / (1.0 + std::exp(-eta)) ? 1.0 : 0.0;
		std::gamma_distribution<double> gam(3.0, std::exp(0.5 + 0.5 * eta) / 3.0);
		std::poisson_distribution<int> pois2(gam(rng));
		ynb[i] = pois2(rng);
		const double mu = 1.0 / (1.0 + std::exp(-0.5 * eta)), phi = 20.0;
		std::gamma_distribution<double> g1(mu * phi, 1.0), g2((1 - mu) * phi, 1.0);
		const double u1 = g1(rng), u2 = g2(rng);
		ybeta[i] = std::clamp(u1 / (u1 + u2), 1e-4, 1 - 1e-4);
		std::student_t_distribution<double> st(4.0);
		yt[i] = eta + 0.3 * st(rng);
	}
	const Design d = make_design(x, z, levels, level, false);
	const Design dt = make_design(x, z, levels, level, true);

	std::vector<Case> cases = {
		{"gaussian REML", "gaussian", true, false, 0, &yg},
		{"gaussian GCV", "gaussian", false, false, 0, &yg},
		{"gaussian REML, ti()", "gaussian", true, true, 0, &yg},
		{"gaussian GCV, ti()", "gaussian", false, true, 0, &yg},
		{"gaussian REML, AR(1)", "gaussian", true, false, 0.4, &yg},
		{"poisson REML", "poisson", true, false, 0, &yc},
		{"poisson UBRE", "poisson", false, false, 0, &yc},
		{"binomial REML", "binomial", true, false, 0, &yb},
		{"binomial UBRE, ti()", "binomial", false, true, 0, &yb},
		{"negative binomial REML", "negbin", true, false, 0, &ynb},
		{"beta REML", "beta", true, false, 0, &ybeta},
		{"student REML", "student", true, false, 0, &yt},
	};

	for (auto &c : cases)
	{
		const Design &dd = c.tensor ? dt : d;
		// 1. Derivatives (Newton search, with the check at its start and end).
		set_env("PHON_DIAG_SMOOTH_SEARCH", "new");
		set_env("PHON_DIAG_SMOOTH_DERIVS", "1");
		clear_smoothing_derivative_checks();
		Model mn = run(c, dd, ar_starts);
		set_env("PHON_DIAG_SMOOTH_DERIVS", nullptr);
		auto &log = smoothing_derivative_checks();
		expect(log.size() == 2, c.name + ": two derivative checks recorded (got " + std::to_string(log.size()) + ")");
		for (auto &r : log)
		{
			// Central differences with steps of 1e-4 (Gaussian) or 1e-3 (P-IRLS fits, whose criterion is converged
			// to about 1e-11 relative) in log10 λ: errors of order 1e-7 and 1e-5 of the gradient's scale.
			const double gtol = (c.family == "gaussian" ? 1e-5 : 1e-3) * std::max(1.0, r.gradient_scale);
			char buf[256];
			std::snprintf(buf, sizeof buf, "%s: gradient error %.3g (scale %.3g)", c.name.c_str(), r.gradient_error,
			              r.gradient_scale);
			expect(r.gradient_error <= gtol, buf);
			if (r.hessian_exact)
			{
				std::snprintf(buf, sizeof buf, "%s: Hessian error %.3g (scale %.3g)", c.name.c_str(), r.hessian_error,
				              r.hessian_scale);
				expect(r.hessian_error <= 1e-4 * std::max(1.0, r.hessian_scale), buf);
			}
			std::printf("%-26s %-13s gradient error %.2e (max |g| %.2e)  Hessian %s error %.2e (max |H| %.2e)\n",
			            c.name.c_str(), r.criterion.c_str(), r.gradient_error, r.gradient_scale,
			            r.hessian_exact ? "exact " : "approx", r.hessian_error, r.hessian_scale);
		}
		// 2. Agreement with the derivative-free search.
		set_env("PHON_DIAG_SMOOTH_SEARCH", "old");
		Model mo = run(c, dd, ar_starts);
		set_env("PHON_DIAG_SMOOTH_SEARCH", nullptr);
		// UBRE is not reported (smoothing_score is NaN): D/n + 2τ/n − 1 from the log-likelihood (D = −2ℓ, up to a
		// constant) and the total EDF τ, as the search computes it.
		auto criterion = [&](const Model &m) {
			if (c.reml || c.family == "gaussian") return m.smoothing_score;
			double tau = (double) d.n_parametric;
			for (intptr_t k = 0; k < m.smooth_terms.size(); k++) tau += m.smooth_terms[k].edf;
			return -2.0 * m.loglik / (double) n + 2.0 * tau / (double) n - 1.0;
		};
		const double vn = criterion(mn), vo = criterion(mo);
		char buf[256];
		std::snprintf(buf, sizeof buf, "%s: Newton criterion %.12g, old %.12g", c.name.c_str(), vn, vo);
		expect(std::isfinite(vn) && vn <= vo + 1e-9 * std::max(1.0, std::abs(vo)), buf);
		double dfit = 0, sd = 0, mean = 0;
		for (intptr_t i = 0; i < n; i++) mean += mo.fitted[i] / (double) n;
		for (intptr_t i = 0; i < n; i++)
		{
			dfit = std::max(dfit, std::abs(mn.fitted[i] - mo.fitted[i]));
			sd += (mo.fitted[i] - mean) * (mo.fitted[i] - mean) / (double) n;
		}
		std::printf("%-26s new - old criterion %+.2e, max |fitted difference| / sd %.1e\n", c.name.c_str(), vn - vo,
		            dfit / std::sqrt(sd));
	}

	std::printf("%d checks, %d failures\n", checks, failures);
	return failures == 0 ? 0 : 1;
}
