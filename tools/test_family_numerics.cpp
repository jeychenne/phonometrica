/**********************************************************************************************************************
 *                                                                                                                    *
 * Copyright (C) 2019-2026 Julien Eychenne <jeychenne@gmail.com>                                                      *
 *                                                                                                                    *
 * The contents of this file are subject to the Mozilla Public License Version 2.0 (the "License"); you may not use   *
 * this file except in compliance with the License. You may obtain a copy of the License at                           *
 * http://www.mozilla.org/MPL/.                                                                                       *
 *                                                                                                                    *
 * Created: 11/12/2026                                                                                                *
 *                                                                                                                    *
 * Purpose: check the pointwise functions of phon/statistics/family.hpp against high-precision references (audit     *
 * findings A1-F3, A1-F7, A1-F8): the NB2 log-density for every θ, the Bernoulli log-likelihood and its derivatives   *
 * computed from η, and the closed-form third derivative of the beta log-likelihood. The references are written by    *
 * test/statistics/frequentist/gen_reference_family_numerics.R (Rmpfr, 300 and 400 bits) to test/data/family_numerics. *
 * Also the Gauss-Hermite rule of the likelihood by quadrature (gauss_hermite_rule in hyper_rule.hpp), against rules  *
 * with 2 to 203 nodes computed with mpmath (gen_reference_gauss_hermite.py, gauss_hermite.tsv).                        *
 *                                                                                                                    *
 **********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <phon/statistics/family.hpp>
#include <phon/statistics/hyper_rule.hpp>

using namespace phonometrica;
using namespace phonometrica::stats;

static int g_failures = 0;

static ColVector<double> v1(double x)
{
	ColVector<double> v(1);
	v[0] = x;
	return v;
}

// Rows of a tab-separated file with a header line, as numbers.
static std::vector<std::vector<double>> read_tsv(const std::string &path)
{
	std::ifstream in(path);
	if (!in)
	{
		std::fprintf(stderr, "FAILED: cannot open %s\n", path.c_str());
		++g_failures;
		return {};
	}
	std::vector<std::vector<double>> rows;
	std::string line;
	std::getline(in, line);   // header
	while (std::getline(in, line))
	{
		if (line.empty()) continue;
		std::istringstream ss(line);
		std::vector<double> row;
		std::string cell;
		while (std::getline(ss, cell, '\t')) row.push_back(std::stod(cell));
		rows.push_back(std::move(row));
	}
	return rows;
}

static double rel_err(double obs, double ref)
{
	if (ref == 0) return std::abs(obs);
	return std::abs(obs - ref) / std::abs(ref);
}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: test_family_numerics <test/data/family_numerics>\n");
		return 2;
	}
	const std::string dir = argv[1];

	// ── NB2 log-density (A1-F3) ────────────────────────────────────
	// |error| ≤ 1e-9 where that is above the resolution of a double at the
	// value (|log f| < 4e6), within 4 ulp of the value elsewhere.
	{
		auto rows = read_tsv(dir + "/negbin.tsv");
		double worst = 0;
		for (auto &r : rows)
		{
			const double y = r[0], mu = r[1], theta = r[2], ref = r[3];
			const double obs = Family::negbin(theta).loglik(v1(y), v1(mu));
			const double ulp = std::ldexp(1.0, std::ilogb(std::abs(ref)) - 52);
			const double tol = std::abs(ref) < 4e6 ? 1e-9 : 4 * ulp;
			const double err = std::abs(obs - ref);
			if (!(err <= tol))
			{
				std::fprintf(stderr, "FAILED: negbin y=%g mu=%g theta=%g: %.17g against %.17g\n", y, mu, theta, obs, ref);
				++g_failures;
			}
			if (std::abs(ref) < 4e6) worst = std::max(worst, err);
		}
		std::printf("negbin: %zu points, max abs error %.3g where |log f| < 4e6\n", rows.size(), worst);
	}

	// ── Bernoulli, from η (A1-F7) ──────────────────────────────────
	{
		auto rows = read_tsv(dir + "/bernoulli.tsv");
		Family B = Family::binomial();
		double worst = 0;
		for (auto &r : rows)
		{
			const double y = r[0], eta = r[1];
			auto Y = v1(y), E = v1(eta);
			ColVector<double> score, weight;
			B.derivs_eta(Y, E, &score, &weight);
			const double obs[4] = {B.loglik_at(Y, E, B.linkinv(E)), score[0], weight[0],
			                       B.loglik_d3(Y, B.linkinv(E), E)[0]};
			const char *what[4] = {"loglik", "score", "weight", "d3"};
			for (int k = 0; k < 4; k++)
			{
				const double ref = r[2 + k], e = rel_err(obs[k], ref);
				worst = std::max(worst, e);
				if (!(e <= 1e-14))
				{
					std::fprintf(stderr, "FAILED: bernoulli %s y=%g eta=%g: %.17g against %.17g\n", what[k], y, eta,
					             obs[k], ref);
					++g_failures;
				}
			}
		}
		std::printf("bernoulli: %zu points, max relative error %.3g\n", rows.size(), worst);
	}

	// ── Beta, third derivative in η (A1-F8) ────────────────────────
	{
		auto rows = read_tsv(dir + "/beta_d3.tsv");
		double worst = 0;
		for (auto &r : rows)
		{
			const double y = r[0], eta = r[1], phi = r[2], ref = r[3];
			Family F = Family::beta(phi);
			auto E = v1(eta);
			const double obs = F.loglik_d3(v1(y), F.linkinv(E), E)[0];
			const double e = rel_err(obs, ref);
			worst = std::max(worst, e);
			if (!(e <= 1e-10))
			{
				std::fprintf(stderr, "FAILED: beta d3 y=%g eta=%g phi=%g: %.17g against %.17g\n", y, eta, phi, obs, ref);
				++g_failures;
			}
		}
		std::printf("beta d3: %zu points, max relative error %.3g\n", rows.size(), worst);
	}

	// ── Gauss–Hermite rules (the "quadrature" option of mixed models) ──
	// Nodes and log weights of the rules with 2 to 203 nodes against mpmath:
	// errors of 2e-16 (nodes, relative to max(1, |x|)) and 6e-14 (log weights,
	// absolute, which is the relative error of a weight) measured. The weights
	// of the outer nodes are tiny (e^-144 for 203 nodes), and an adaptive rule
	// gives them the same importance as the others.
	{
		auto rows = read_tsv(dir + "/gauss_hermite.tsv");
		double worst_x = 0, worst_w = 0;
		size_t at = 0;
		int rules = 0;
		while (at < rows.size())
		{
			const int m = (int) rows[at][0];
			std::vector<double> x, lw;
			gauss_hermite_rule(m, x, lw);
			bool symmetric = true;
			for (int k = 0; k < m; k++)
			{
				const auto &row = rows[at + (size_t) k];
				if ((int) row[0] != m)
				{
					std::fprintf(stderr, "FAILED: gauss_hermite.tsv: rule of %d nodes is incomplete\n", m);
					++g_failures;
					break;
				}
				worst_x = std::max(worst_x, std::abs(x[(size_t) k] - row[1]) / std::max(1.0, std::abs(row[1])));
				worst_w = std::max(worst_w, std::abs(lw[(size_t) k] - row[2]));
				symmetric = symmetric && x[(size_t) k] == -x[(size_t) (m - 1 - k)] && lw[(size_t) k] == lw[(size_t) (m - 1 - k)];
			}
			if (!symmetric)
			{
				std::fprintf(stderr, "FAILED: Gauss-Hermite rule of %d nodes is not symmetric\n", m);
				++g_failures;
			}
			at += (size_t) m;
			rules++;
		}
		if (rules != 9 || !(worst_x < 1e-12) || !(worst_w < 1e-11))
		{
			std::fprintf(stderr, "FAILED: Gauss-Hermite rules: %d rules, worst node error %.3g, worst log-weight error %.3g\n",
			             rules, worst_x, worst_w);
			++g_failures;
		}
		else std::printf("Gauss-Hermite rules: %d rules, worst node error %.2g, worst log-weight error %.2g\n", rules, worst_x,
		                 worst_w);
	}

	if (g_failures) std::fprintf(stderr, "%d failure(s)\n", g_failures);
	else std::printf("all family numerics checks passed\n");
	return g_failures ? 1 : 0;
}
