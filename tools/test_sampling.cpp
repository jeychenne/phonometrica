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
 * Purpose: ctest sampling_streams (audit A8-F10). The random streams and samplers of phon/statistics/sampling.hpp:    *
 *   - std::mt19937_64 against the value the C++ standard prescribes;                                                  *
 *   - the first draws of every sampler from a fixed stream, so that a change of algorithm, of the order of the        *
 *     draws or of platform behaviour is seen: integer and uniform draws exactly, continuous draws to 1e-12 (they      *
 *     go through log, exp or pow, whose last bit the C library does not fix);                                         *
 *   - the mean and variance of 200,000 draws of each sampler against their closed forms (within 5 standard errors).  *
 * The full verification of the samplers (Kolmogorov-Smirnov and chi-square tests over the parameter ranges of the     *
 * families) is in the hand-over note of fix batch 12.                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include <phon/statistics/sampling.hpp>

using namespace phonometrica::stats;

static int g_failures = 0;

static void check(bool ok, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), ok ? "ok" : "FAILED");
	if (!ok) g_failures++;
}

static void fixed(const char *name, std::function<double(RandomStream &)> draw, std::vector<double> expected, double rtol)
{
	RandomStream r(stream_key(42, 1, 0));
	bool ok = true;
	std::string got;
	for (double e : expected)
	{
		const double v = draw(r);
		char buf[40];
		std::snprintf(buf, sizeof buf, " %.17g", v);
		got += buf;
		if (rtol == 0 ? v != e : std::fabs(v - e) > rtol * std::max(1.0, std::fabs(e))) ok = false;
	}
	check(ok, std::string("first draws of ") + name + (ok ? "" : ":" + got));
}

static void moments(const char *name, std::function<double(RandomStream &)> draw, double mean, double var, uint64_t key)
{
	const int N = 200000;
	RandomStream r(stream_key(7, 2, key));
	double s = 0, s2 = 0;
	std::vector<double> x(N);
	for (auto &v : x) { v = draw(r); s += v; }
	const double m = s / N;
	double s4 = 0;
	for (double v : x) { const double d = v - m; s2 += d * d; s4 += d * d * d * d; }
	const double v = s2 / (N - 1);
	const double z_mean = (m - mean) / std::sqrt(var / N);
	const double z_var = (v - var) / std::sqrt(std::max(s4 / N - v * v, 1e-300) / N);
	char buf[200];
	std::snprintf(buf, sizeof buf, "moments of %s: mean %.5g (%.5g, z %+.2f), variance %.5g (%.5g, z %+.2f)", name, m,
	              mean, z_mean, v, var, z_var);
	check(std::fabs(z_mean) < 5 && std::fabs(z_var) < 5, buf);
}

int main()
{
	// The standard ([rand.predef]): the 10000th consecutive invocation of a default-constructed std::mt19937_64.
	std::mt19937_64 g;
	for (int i = 1; i < 10000; i++) g();
	check(g() == 9981545732273789042ull, "std::mt19937_64: the value the C++ standard prescribes");
	check(stream_key(42, 7, 3) == 17680642119211242809ull, "stream_key(42, 7, 3)");

	fixed("uniform", [](RandomStream &r) { return r.uniform(); },
	      { 0.32515257904064521, 0.00043102944965212053, 0.081161523666884561, 0.41330243364413388 }, 0);
	fixed("normal", [](RandomStream &r) { return r.normal(); },
	      { -0.77389926129099873, -0.1601934548753568, 0.73803591122269563, 1.2073652229186231 }, 1e-12);
	fixed("gamma(0.3)", [](RandomStream &r) { return r.gamma(0.3); },
	      { 0.15445911604721344, 0.0045167394781820119, 0.8590614126301005, 0.45954618812867004 }, 1e-12);
	fixed("gamma(4.5)", [](RandomStream &r) { return r.gamma(4.5); },
	      { 2.7781814531289322, 3.8481525379435544, 3.2717346909301335, 2.0267645615421084 }, 1e-12);
	fixed("beta(0.4, 2.5)", [](RandomStream &r) { return r.beta(0.4, 2.5); },
	      { 0.10426921021739044, 0.13892454602396664, 0.22001133515244714, 0.017704435321838456 }, 1e-12);
	fixed("beta(3, 7)", [](RandomStream &r) { return r.beta(3, 7); },
	      { 0.20271326613162627, 0.33917747290814276, 0.29913687140140977, 0.26808438695987924 }, 1e-12);
	fixed("student t(4)", [](RandomStream &r) { return r.student_t(4); },
	      { -0.80511564894993937, 0.84080044243911356, -0.53776756465692277, -0.084426982871508488 }, 1e-12);
	fixed("Poisson(3.2)", [](RandomStream &r) { return r.poisson(3.2); }, { 2, 0, 1, 3 }, 0);
	fixed("Poisson(250)", [](RandomStream &r) { return r.poisson(250); }, { 242, 223, 257, 245 }, 0);
	fixed("negative binomial(6, 1.5)", [](RandomStream &r) { return r.negative_binomial(6, 1.5); }, { 3, 2, 10, 8 }, 0);
	fixed("negative binomial(6, 0.2)", [](RandomStream &r) { return r.negative_binomial(6, 0.2); }, { 2, 1, 0, 0 }, 0);
	fixed("Bernoulli(0.35)", [](RandomStream &r) { return r.bernoulli(0.35); }, { 1, 1, 1, 0 }, 0);

	uint64_t k = 0;
	moments("normal", [](RandomStream &r) { return r.normal(); }, 0, 1, k++);
	for (double a : { 0.05, 0.7, 1.0, 30.0 })
		moments(("gamma(" + std::to_string(a) + ")").c_str(), [a](RandomStream &r) { return r.gamma(a); }, a, a, k++);
	for (auto ab : std::vector<std::pair<double, double>>{ { 0.2, 0.5 }, { 2, 18 }, { 40, 4 } })
	{
		const double a = ab.first, b = ab.second;
		moments(("beta(" + std::to_string(a) + ", " + std::to_string(b) + ")").c_str(),
		        [a, b](RandomStream &r) { return r.beta(a, b); }, a / (a + b), a * b / ((a + b) * (a + b) * (a + b + 1)), k++);
	}
	for (double nu : { 5.0, 30.0, 1000.0 })
		moments(("student t(" + std::to_string(nu) + ")").c_str(), [nu](RandomStream &r) { return r.student_t(nu); }, 0,
		        nu / (nu - 2), k++);
	for (double mu : { 0.01, 2.5, 9.99, 10.0, 80.0, 1e5 })
		moments(("Poisson(" + std::to_string(mu) + ")").c_str(), [mu](RandomStream &r) { return r.poisson(mu); }, mu, mu, k++);
	for (auto mt : std::vector<std::pair<double, double>>{ { 3, 0.1 }, { 3, 2 }, { 50, 1e4 } })
	{
		const double mu = mt.first, th = mt.second;
		moments(("negative binomial(" + std::to_string(mu) + ", " + std::to_string(th) + ")").c_str(),
		        [mu, th](RandomStream &r) { return r.negative_binomial(mu, th); }, mu, mu + mu * mu / th, k++);
	}
	moments("Bernoulli(0.02)", [](RandomStream &r) { return r.bernoulli(0.02); }, 0.02, 0.02 * 0.98, k++);

	// log_gamma_fn: log(k!) at a few points against the exact values.
	check(std::fabs(log_gamma_fn(11.0) - std::log(3628800.0)) < 1e-12, "log_gamma_fn(11) = log(10!)");
	check(std::fabs(log_gamma_fn(0.5) - 0.5 * std::log(M_PI)) < 1e-13, "log_gamma_fn(1/2) = log(sqrt(pi))");
	check(std::fabs(log_gamma_fn(1001.0) - 5912.1281784881633) < 1e-9, "log_gamma_fn(1001) = log(1000!)");

	std::printf("\n%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
