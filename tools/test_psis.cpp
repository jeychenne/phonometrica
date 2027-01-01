/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 17/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: PSIS-LOO and the pointwise p_WAIC (statistics/psis.hpp, waic.hpp) against the R package loo on the same    *
 * matrices of log-likelihoods (audit A6-F2: the generalized Pareto distribution was fitted to the logarithms of the   *
 * importance ratios, so that k was near 0 whatever the data). Run as test_psis <test/data/psis>, the folder of        *
 * reference.tsv and engine_draws.tsv, written by test/statistics/bayesian/gen_reference_psis.R, which describes the   *
 * matrices.                                                                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <phon/statistics/psis.hpp>
#include <phon/statistics/waic.hpp>

using namespace phonometrica;
using namespace phonometrica::stats;

static int g_failures = 0;

static void expect(const std::string &what, double got, double want)
{
	// Infinite values must be equal; the others agree to 1e-8, relative to the larger of 1 and the value.
	const bool ok = got == want || std::abs(got - want) <= 1e-8 * std::max(1.0, std::abs(want));
	if (!ok)
	{
		std::printf("FAILED: %s: got %.17g, loo gives %.17g\n", what.c_str(), got, want);
		++g_failures;
	}
}

struct LogLik
{
	intptr_t n = 0, S = 0;
	std::vector<double> values;
};

template <class F>
static LogLik build(intptr_t n, intptr_t S, F f)
{
	LogLik L{n, S, {}};
	for (intptr_t i = 1; i <= n; i++)
		for (intptr_t s = 1; s <= S; s++) L.values.push_back(f(i, s));
	return L;
}

// The point s of sequence `row`: equidistributed on (0, 1).
static double u(intptr_t row, intptr_t s)
{
	const double phi = (std::sqrt(5.0) - 1.0) / 2.0;
	const double v = ((double) s - 0.5) * phi + (double) row * 0.37;
	return v - std::floor(v);
}

int main(int argc, char **argv)
{
	std::setlocale(LC_NUMERIC, "C");
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <test/data/psis>\n", argv[0]);
		return 2;
	}
	const std::string dir = argv[1];

	std::map<std::string, LogLik> mats;
	for (intptr_t S : {25, 100, 1000, 4000})
		for (double k : {0.2, 0.5, 0.7, 0.9, 1.2})
		{
			char name[32];
			std::snprintf(name, sizeof name, "pareto_%ld_%.1f", (long) S, k);
			mats[name] = build(8, S, [&](intptr_t i, intptr_t s) { return k * std::log(u(i, s)); });
		}
	mats["short_15"] = build(1, 15, [](intptr_t, intptr_t s) { return std::log(u(1, s)); });
	mats["constant"] = build(1, 1000, [](intptr_t, intptr_t) { return -1.25; });
	mats["ties"] = build(1, 1000, [](intptr_t, intptr_t s) { return std::nearbyint(-8 * u(2, s)) / 4; });
	mats["two_values"] = build(1, 1000, [](intptr_t, intptr_t s) { return u(3, s) < 0.5 ? -1.0 : -2.0; });
	mats["narrow"] = build(1, 1000, [](intptr_t, intptr_t s) { return -1 - 1e-6 * u(4, s); });
	mats["huge"] = build(1, 1000, [](intptr_t, intptr_t s) { return -5000 * std::pow(u(5, s), 8); });
	mats["bounded"] = build(1, 1000, [](intptr_t, intptr_t s) { return std::log1p(u(6, s)); });
	{
		LogLik &L = mats["engine_draws"];
		std::ifstream in(dir + "/engine_draws.tsv");
		std::string line, name;
		while (std::getline(in, line))
		{
			std::istringstream row(line);
			row >> name;
			for (double v; row >> v;) L.values.push_back(v);
			L.n++;
		}
		L.S = L.n > 0 ? (intptr_t) L.values.size() / L.n : 0;
		if (L.n != 7 || L.S != 1000)
		{
			std::printf("FAILED: engine_draws.tsv has %ld rows of %ld draws\n", (long) L.n, (long) L.S);
			return 1;
		}
	}

	std::map<std::string, Model> results;
	for (auto &[name, L] : mats)
	{
		Model &m = results[name];
		compute_waic_from_loglik(m, L.values, L.n, L.S);
		compute_loo_from_loglik(m, L.values, L.n, L.S);
	}

	std::ifstream in(dir + "/reference.tsv");
	std::string line, name, k, elpd, p;
	std::getline(in, line);
	intptr_t row, rows = 0;
	std::map<std::string, double> looic;
	while (in >> name >> row >> k >> elpd >> p)
	{
		rows++;
		auto it = results.find(name);
		if (it == results.end() || row > it->second.pareto_k.size())
		{
			std::printf("FAILED: no result for %s, row %ld\n", name.c_str(), (long) row);
			++g_failures;
			continue;
		}
		const Model &m = it->second;
		const std::string tag = name + " row " + std::to_string(row);
		expect(tag + " k", m.pareto_k[row - 1], std::strtod(k.c_str(), nullptr));
		expect(tag + " elpd_loo", m.elpd_loo_i[row - 1], std::strtod(elpd.c_str(), nullptr));
		expect(tag + " p_waic", m.p_waic_i[row - 1], std::strtod(p.c_str(), nullptr));
		looic[name] -= 2 * std::strtod(elpd.c_str(), nullptr);
	}
	if (rows != 174)
	{
		std::printf("FAILED: %ld reference rows, expected 174\n", (long) rows);
		++g_failures;
	}
	for (auto &[nm, v] : looic) expect(nm + " LOO-IC", results[nm].loo_ic, v);

	// The threshold of loo: min(1 - 1 / log10(S), 0.7).
	expect("threshold, 1000 draws", results["engine_draws"].pareto_k_threshold, 2.0 / 3.0);
	expect("threshold, 100 draws", results["pareto_100_0.5"].pareto_k_threshold, 0.5);
	expect("threshold, 4000 draws", results["pareto_4000_0.5"].pareto_k_threshold, 0.7);

	// A draw that excludes the observation: no finite estimate, no NaN.
	{
		Model m;
		std::vector<double> L(1000, -1.0);
		L[17] = -std::numeric_limits<double>::infinity();
		compute_loo_from_loglik(m, L, 1, 1000);
		expect("excluded observation, k", m.pareto_k[0], std::numeric_limits<double>::infinity());
		expect("excluded observation, elpd_loo", m.elpd_loo_i[0], -std::numeric_limits<double>::infinity());
	}

	std::printf("%ld rows compared with loo, %d failure(s)\n", (long) rows, g_failures);
	return g_failures ? 1 : 0;
}
