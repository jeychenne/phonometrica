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
 * Purpose: ctest component_covariances (fix batch 23b). The covariances that the components of the posterior of a     *
 * Bayesian GAM keep (phon/statistics/component_covariances.hpp), on random matrices: every covariance but those       *
 * between two levels of the same factor, whatever the order of the coefficients; a covariance that is left out is     *
 * NaN, and a linear function that needs one is refused; the size.                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>
#include <Eigen/Dense>
#include <phon/statistics/component_covariances.hpp>

using phonometrica::stats::ComponentCovariances;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// `levels`: the structure; `entries`: the number of covariances kept.
static void test(const std::string &name, const ComponentCovariances::Levels &levels, intptr_t entries)
{
	const intptr_t p = (intptr_t) levels.factor.size(), K = 3;
	std::mt19937_64 gen(5);
	std::uniform_real_distribution<double> u(-1, 1);
	ComponentCovariances c(levels);
	std::vector<Eigen::MatrixXd> S;
	for (intptr_t k = 0; k < K; k++)
	{
		const Eigen::MatrixXd A = Eigen::MatrixXd::NullaryExpr(p, p, [&]() { return u(gen); });
		const Eigen::MatrixXd V = A * A.transpose();
		S.push_back(V.selfadjointView<Eigen::Lower>());
		c.append(S.back());
	}
	check(c.dim() == p && c.components() == K && c.entries() == entries && (intptr_t) c.values().size() == K * entries,
	      name + ": " + std::to_string(c.entries()) + " covariances per component");
	bool values = true, missing = true, forms = true, refused = true;
	intptr_t kept = 0;
	std::vector<double> l((size_t) p, 0.0), v;
	for (intptr_t i = 0; i < p; i++)
	{
		for (intptr_t j = 0; j < p; j++)
		{
			const size_t a = (size_t) i, b = (size_t) j;
			const bool left_out = levels.factor[a] >= 0 && levels.factor[a] == levels.factor[b] && levels.level[a] != levels.level[b];
			l.assign((size_t) p, 0.0);
			l[a] += 1.5;
			l[b] -= 0.5;
			const bool ok = c.quadratic_forms(l.data(), p, v);
			if (left_out)
			{
				missing = missing && !c.keeps(i, j) && std::isnan(c.at(1, i, j));
				refused = refused && !ok && v.empty();
				continue;
			}
			if (i >= j) kept++;
			Eigen::Map<const Eigen::VectorXd> lv(l.data(), p);
			forms = forms && ok && (intptr_t) v.size() == K;
			for (intptr_t k = 0; k < K; k++)
			{
				values = values && c.keeps(i, j) && c.at(k, i, j) == S[(size_t) k](i, j);
				forms = forms && std::abs(v[(size_t) k] - lv.dot(S[(size_t) k] * lv)) < 1e-12;
			}
		}
	}
	check(values && kept == entries, name + ": the covariances kept are those of the matrices, each once");
	check(missing, name + ": the others are NaN");
	check(forms && refused, name + ": the variance of a linear function, or a refusal when one of them is needed");

	ComponentCovariances copy(levels);
	check(!copy.set_values(std::vector<double>((size_t) (K * entries + 1))) && copy.empty() && copy.set_values(c.values())
	      && copy.at(2, p - 1, p - 1) == c.at(2, p - 1, p - 1), name + ": set again from its values; a wrong number of them is refused");
	c.scale(4.0);
	check(c.at(0, p - 1, p - 1) == 4.0 * S[0](p - 1, p - 1), name + ": scaled");
}

int main()
{
	auto add = [](ComponentCovariances::Levels &l, intptr_t count, intptr_t factor, intptr_t level) {
		for (intptr_t i = 0; i < count; i++) { l.factor.push_back(factor); l.level.push_back(level); }
	};
	ComponentCovariances::Levels l;
	add(l, 7, -1, -1);
	test("no level", l, 28);

	// 4 coefficients of no level, then 5 speakers x 3: 10 + 5 (3 x 4 + 6).
	l = {};
	add(l, 4, -1, -1);
	for (int j = 0; j < 5; j++) add(l, 3, 0, j);
	test("one factor", l, 100);

	// Two terms of the same factor, 1 and 2 coefficients per level, the second with its levels in another order, and a
	// coefficient of no level at the end: the same 100 covariances.
	l = {};
	add(l, 3, -1, -1);
	for (int j = 0; j < 5; j++) add(l, 1, 0, j);
	for (int j = 4; j >= 0; j--) add(l, 2, 0, j);
	add(l, 1, -1, -1);
	test("two terms of one factor", l, 100);

	// Speakers and words crossed: 3 of no level (6), 4 speakers x 2 (4 (2 x 3 + 3)), 5 words x 1 (5 (3 + 8 + 1)).
	l = {};
	add(l, 3, -1, -1);
	for (int j = 0; j < 5; j++) add(l, 1, 1, j);
	for (int j = 0; j < 4; j++) add(l, 2, 0, j);
	test("two factors", l, 102);

	// Levels only, and a single level.
	l = {};
	for (int j = 0; j < 6; j++) add(l, 1, 0, j);
	test("levels only", l, 6);
	l = {};
	add(l, 2, -1, -1);
	add(l, 3, 0, 0);
	test("a factor with one level", l, 15);

	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
