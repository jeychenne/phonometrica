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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the LOESS smoother of the Explore tab (phon/gui/eda_loess.cpp), against R 4.x:           *
 *   set.seed(1); x <- sort(runif(60, 0, 10)); y <- sin(x) + rnorm(60, 0, 0.3)                                        *
 *   m <- loess(y ~ x, span = 0.75, degree = 2, surface = "direct", statistics = "exact")                              *
 *   predict(m, data.frame(x = c(1, 2.5, 5, 7.5, 9)), se = TRUE)                                                       *
 * and the same with span = 0.4, degree = 1 at x = 1, 5, 9.                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <string>
#include <vector>
#include <phon/gui/eda_loess.hpp>

using namespace phonometrica::eda;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool close(double a, double b, double eps)
{
	return std::abs(a - b) <= eps * std::max(1.0, std::abs(b));
}

int main()
{
	const std::vector<double> x = { 0.13390333158895401, 0.23331202333793, 0.61786270467564497, 0.70679047144949403, 0.99466160172596596, 1.07943625887856, 1.25555095961317, 1.7655675252899501, 1.86217601411045, 2.0168193103745602, 2.0597457489930102, 2.1214252128265798, 2.4479727703146601, 2.6550866314210002, 2.6722066872753198, 3.1627170718275002, 3.4034899668767999, 3.7212389963678998, 3.8003517943434399, 3.82387957070023, 3.8410371821373701, 3.8611409254372102, 4.0683018718846098, 4.1127442964352703, 4.3809710722416604, 4.7723006503656498, 4.7761962213553497, 4.8208011547103498, 4.9354130704887202, 4.9769924208521799, 5.1863426319323498, 5.29719580197707, 5.5303631164133504, 5.7285336335189596, 5.9956582542508796, 6.2911404389888004, 6.4706019381992501, 6.5167376608587801, 6.60797792486846, 6.6200507641769901, 6.6846673819236502, 6.8702284665778297, 6.92731556482613, 7.1761850826442197, 7.2371094604022801, 7.3231373867020002, 7.6984141999855602, 7.7744522131979501, 7.8293276228942004, 7.8935623168945304, 7.9423986072651998, 8.2094629411585593, 8.2737331860698795, 8.6120947683230007, 8.6969084572046995, 8.9838968496769702, 9.0820778999477607, 9.3470523110590893, 9.4467526860535092, 9.9190609483048302 };
	const std::vector<double> y = { 0.54110740556085202, 0.20036475486173999, 0.69559581961654904, 0.63325492164191499, 0.425456792261799, 0.75719359058365199, 0.83243334538594205, 0.96329795893165604, 1.28785605054896, 1.131122566378, 0.83346972183280499, 0.77618713875729395, 0.84841383885155197, 0.63453912992852002, 0.24571203870919101, -0.233371394264316, -0.149539043978139, -0.317168204114814, -0.64583997468740495, -0.36623730459743398, -0.52436097576256402, -0.84265291086866501, -0.69731235541046199, -1.1643451181642299, -0.51567481893173694, -0.40408586311119699, -1.1081314515129499, -1.30736954160696, -0.80431715371349, -1.0057126687748299, -0.169285441941979, -0.84559074414750202, -0.47677919957342402, -0.518246577898552, -0.506563629434025, 0.064592737758197905, -0.35516620035105301, 0.67110134368272101, 0.36508825445787502, 0.98231385473462796, 0.53343585402827098, 0.34091770597439602, 0.78372110634764003, 0.49872705365947401, 0.43960182955353, 0.94981383859189605, 0.85493620923723002, 0.997170807617072, 1.02199850250758, 0.82236050317182097, 0.825493145335642, 0.896925497942755, 1.2666163183325401, 0.26906458174932602, 0.84346438762026799, 0.52662159771276695, 0.65496131955312098, -0.0136077641022066, 0.089032686205261002, -0.39427094345146602 };

	// Degree 2, span 0.75.
	{
		auto c = loess(x, y, {}, { 1, 2.5, 5, 7.5, 9 });
		const double fit[] = { 0.709057439834, 0.248959115259, -0.748647325726, 0.678584749854, 0.475784069848 };
		const double se[] = { 0.0996856003288, 0.0822980016377, 0.0877305610712, 0.0765164664669, 0.1038253857952 };
		bool ok_fit = c.valid && c.fit.size() == 5, ok_se = ok_fit;
		for (size_t i = 0; ok_fit && i < 5; i++)
		{
			ok_fit = ok_fit && close(c.fit[i], fit[i], 1e-8);
			ok_se = ok_se && close(c.se[i], se[i], 1e-8);
		}
		check(ok_fit, "fit as R's loess (degree 2)");
		check(ok_se, "standard errors as R's predict(se = TRUE)");
		check(close(c.residual_scale, 0.342063869495, 1e-9), "residual scale as R");
		check(close(c.one_delta, 54.651151146145, 1e-9), "one.delta as R");
		check(close(c.trace_hat, 4.96519239985, 1e-9), "trace of the smoother matrix as R");
		// The band uses the t quantile with one.delta degrees of freedom (R: one.delta^2 / two.delta = 54.94).
		check(std::abs((c.upper[2] - c.fit[2]) / c.se[2] - 2.0045) < 0.001, "t quantile of the band");
	}

	// Degree 1, span 0.4.
	{
		LoessOptions opt;
		opt.span = 0.4;
		opt.degree = 1;
		auto c = loess(x, y, opt, { 1, 5, 9 });
		const double ref[] = { 0.676941138137, -0.698874985501, 0.387767374819, 0.093624220753, 0.082807029240, 0.098563851390, 0.309156431405 };
		bool ok = c.valid && c.fit.size() == 3;
		for (size_t i = 0; ok && i < 3; i++)
			ok = close(c.fit[i], ref[i], 1e-8) && close(c.se[i], ref[3 + i], 1e-8);
		check(ok, "fit and standard errors as R's loess (degree 1, span 0.4)");
		check(close(c.residual_scale, ref[6], 1e-9), "residual scale as R (degree 1)");
	}

	// A quadratic is reproduced exactly by local quadratics.
	{
		std::vector<double> qx, qy;
		for (int i = 0; i < 40; i++) { qx.push_back(i * 0.25); qy.push_back(1 + 2 * qx.back() - 0.3 * qx.back() * qx.back()); }
		auto c = loess(qx, qy);
		bool ok = c.valid;
		for (size_t i = 0; ok && i < c.x.size(); i++)
			ok = close(c.fit[i], 1 + 2 * c.x[i] - 0.3 * c.x[i] * c.x[i], 1e-9);
		check(ok && c.residual_scale < 1e-9, "quadratic reproduced exactly");
		check(c.x.size() == 100 && close(c.x.front(), 0, 1e-12) && close(c.x.back(), 9.75, 1e-12), "default grid");
	}

	// Subsampled residual scale: close to the exact one.
	{
		std::vector<double> bx, by;
		for (int i = 0; i < 5000; i++)
		{
			double t = i / 500.0;
			bx.push_back(t);
			by.push_back(std::sin(t) + 0.3 * std::sin(i * 12.9898));   // deterministic "noise"
		}
		LoessOptions exact;
		exact.max_points_for_scale = 5000;
		LoessOptions sub;
		sub.max_points_for_scale = 500;
		auto a = loess(bx, by, exact, { 5 });
		auto b = loess(bx, by, sub, { 5 });
		check(a.valid && b.valid && close(a.fit[0], b.fit[0], 1e-12) && std::abs(b.residual_scale / a.residual_scale - 1) < 0.05,
		      "subsampled residual scale within 5% of the exact one");
	}

	// Degenerate input.
	{
		check(!loess({ 1, 2 }, { 1, 2 }).valid, "too few points");
		check(!loess({ 1, 1, 1, 1, 1 }, { 1, 2, 3, 4, 5 }).valid, "no spread in x");
		const double nan = std::numeric_limits<double>::quiet_NaN();
		auto c = loess({ 0, 1, 2, 3, nan, 4, 5 }, { 0, 1, 2, 3, 100, 4, 5 });
		check(c.valid && close(c.fit.back(), 5, 1e-9), "missing values left out");
	}

	// Few points: the curve goes through all of them, or nearly, and the residual degrees of freedom are zero up to their
	// rounding, or a small fraction of one. The quantile of the band was then an exception.
	{
		unsigned state = 1;
		auto draw = [&state]() { state = state * 1103515245u + 12345u; return double((state >> 8) & 0xffff) / 65536; };
		int failures = 0;
		for (int n = 4; n <= 12; n++)
			for (int rep = 0; rep < 500; rep++)
				for (double span : { 0.2, 0.4, 0.5, 0.75 })
				{
					std::vector<double> sx, sy;
					for (int i = 0; i < n; i++) { sx.push_back(100 + 50 * draw()); sy.push_back(500 + 300 * draw()); }
					LoessOptions opt;
					opt.span = span;
					try
					{
						auto c = loess(sx, sy, opt);
						bool ok = c.valid;
						for (size_t i = 0; ok && i < c.x.size(); i++)
							ok = std::isfinite(c.fit[i]) && std::isfinite(c.lower[i]) && std::isfinite(c.upper[i]);
						if (!ok) failures++;
					}
					catch (std::exception &)
					{
						failures++;
					}
				}
		check(failures == 0, "few points: a curve and finite bounds, without an exception");
	}

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
