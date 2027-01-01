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
 * Created: 17/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the covariance matrices of the coefficients in the components of the posterior of a Bayesian model         *
 * (PosteriorForm, model.hpp), without the covariances between two levels of the same grouping factor (fix batch       *
 * 23b).                                                                                                               *
 *                                                                                                                     *
 * A Bayesian GAM has several hundred components, and a random smooth s(x, speaker, bs=fs) one block of coefficients   *
 * per speaker: the full matrices grow with the square of the number of speakers (1.2 GB in the file of a model with   *
 * 40 speakers). Almost all of it is the covariance between two speakers, which no function of the program uses: a     *
 * row of predictions has one level of each factor, and marginal means, contrasts, posterior densities and the         *
 * posterior predictive check leave the random smooths out or draw them afresh. What is kept, in one triangle:         *
 *                                                                                                                     *
 *   - the covariances among the coefficients that belong to no level (parametric terms, ordinary smooths);            *
 *   - between those and the coefficients of every level;                                                              *
 *   - among the coefficients of one level, whatever the terms they come from: s(speaker, bs=re) and s(x, speaker,     *
 *     bs=fs) share the levels of speaker;                                                                             *
 *   - between the levels of different factors (a speaker and a word).                                                 *
 *                                                                                                                     *
 * A covariance that is not kept is never read as 0: at() gives NaN, and quadratic_forms() refuses a linear function   *
 * that needs one. All reading goes through these functions.                                                           *
 *                                                                                                                     *
 * Layout of one component. The coefficients are put in the order u: those of no level, then factor by factor and      *
 * level by level, each in the order of the model. Row u of the lower triangle holds the columns [0, F) and [A, u], F  *
 * the first coefficient of its factor and A the first of its level (F = A = 0 for a coefficient of no level): the     *
 * gap [F, A) is the earlier levels of the same factor. The rows follow one another. Without random smooths this is    *
 * the packed lower triangle.                                                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_COMPONENT_COVARIANCES_HPP
#define PHONOMETRICA_COMPONENT_COVARIANCES_HPP

#include <algorithm>
#include <cstdint>
#include <limits>
#include <numeric>
#include <vector>

namespace phonometrica::stats {

class ComponentCovariances
{
public:

	// The grouping factor of each coefficient and its level in it: numbers from 0, -1 for a coefficient of no level.
	struct Levels
	{
		std::vector<intptr_t> factor, level;
	};

	ComponentCovariances() = default;

	// p coefficients, none of which belongs to a level: the whole matrices are kept.
	explicit ComponentCovariances(intptr_t p) : ComponentCovariances(Levels{std::vector<intptr_t>((size_t) p, -1), std::vector<intptr_t>((size_t) p, -1)}) { }

	explicit ComponentCovariances(Levels levels) : m_levels(std::move(levels))
	{
		const intptr_t p = dim();
		m_levels.level.resize((size_t) p, -1);
		std::vector<intptr_t> order((size_t) p);
		std::iota(order.begin(), order.end(), 0);
		auto factor = [&](intptr_t i) { return std::max<intptr_t>(m_levels.factor[(size_t) i], -1); };
		auto level = [&](intptr_t i) { return factor(i) < 0 ? -1 : m_levels.level[(size_t) i]; };
		std::stable_sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) {
			return factor(a) != factor(b) ? factor(a) < factor(b) : level(a) < level(b);
		});
		m_position.resize((size_t) p);
		m_gap.resize((size_t) p);
		m_resume.resize((size_t) p);
		m_row.resize((size_t) p);
		intptr_t f0 = 0, a0 = 0;   // F and A of the header
		for (intptr_t u = 0; u < p; u++)
		{
			const intptr_t i = order[(size_t) u];
			if (u > 0)
			{
				const intptr_t h = order[(size_t) u - 1];
				const bool new_factor = factor(i) != factor(h);
				if (new_factor) f0 = u;
				if (factor(i) >= 0 && (new_factor || level(i) != level(h))) a0 = u;
			}
			m_position[(size_t) i] = u;
			m_gap[(size_t) u] = factor(i) < 0 ? 0 : f0;
			m_resume[(size_t) u] = factor(i) < 0 ? 0 : a0;
			m_row[(size_t) u] = m_entries;
			m_entries += m_gap[(size_t) u] + (u - m_resume[(size_t) u] + 1);
		}
	}

	intptr_t dim() const { return (intptr_t) m_levels.factor.size(); }

	// Numbers kept for one component.
	intptr_t entries() const { return m_entries; }

	intptr_t components() const { return m_entries > 0 ? (intptr_t) m_values.size() / m_entries : 0; }

	bool empty() const { return m_values.empty(); }

	// Whether the covariance of the coefficients i and j is kept.
	bool keeps(intptr_t i, intptr_t j) const { return place(i, j) >= 0; }

	// The covariance of the coefficients i and j in component k; NaN when it is not kept.
	double at(intptr_t k, intptr_t i, intptr_t j) const
	{
		const intptr_t s = place(i, j);
		return s < 0 ? std::numeric_limits<double>::quiet_NaN() : m_values[(size_t) (k * m_entries + s)];
	}

	// The variances l'S_k l of a linear function in every component; l has `len` entries, those after it are 0. False
	// (and no variance) when l has two coefficients whose covariance is not kept: two levels of the same factor.
	bool quadratic_forms(const double *l, intptr_t len, std::vector<double> &variances) const
	{
		variances.clear();
		std::vector<intptr_t> nz;
		for (intptr_t i = 0; i < std::min(len, dim()); i++)
			if (l[i] != 0.0) nz.push_back(i);
		std::vector<intptr_t> places;
		places.reserve(nz.size() * nz.size());
		for (intptr_t i : nz)
		{
			for (intptr_t j : nz)
			{
				places.push_back(place(i, j));
				if (places.back() < 0) return false;
			}
		}
		const intptr_t K = components();
		variances.resize((size_t) K);
		for (intptr_t k = 0; k < K; k++)
		{
			const double *S = m_values.data() + k * m_entries;
			double v = 0.0;
			size_t s = 0;
			for (intptr_t i : nz)
				for (intptr_t j : nz) v += l[i] * S[places[s++]] * l[j];
			variances[(size_t) k] = v;
		}
		return true;
	}

	// Room for K components.
	void reserve(intptr_t K) { m_values.reserve((size_t) (K * m_entries)); }

	// Adds a component; S(i, j), i >= j, is the covariance of the coefficients i and j.
	template<class Matrix>
	void append(const Matrix &S)
	{
		const intptr_t p = dim();
		const size_t base = m_values.size();
		m_values.resize(base + (size_t) m_entries);
		for (intptr_t j = 0; j < p; j++)
		{
			for (intptr_t i = j; i < p; i++)
			{
				const intptr_t s = place(i, j);
				if (s >= 0) m_values[base + (size_t) s] = S(i, j);
			}
		}
	}

	// Multiplies every covariance by c (a change of unit of the response).
	void scale(double c) { for (auto &v : m_values) v *= c; }

	// For saving and loading: the levels, and the numbers of all the components in the layout of the header.
	const Levels &levels() const { return m_levels; }
	const std::vector<double> &values() const { return m_values; }

	// False (and nothing set) when the number of values is not a whole number of components.
	bool set_values(std::vector<double> values)
	{
		if (m_entries <= 0 || values.empty() || (intptr_t) values.size() % m_entries != 0) return false;
		m_values = std::move(values);
		return true;
	}

private:

	// Place of the covariance of i and j among the entries of a component, -1 when it is not kept.
	intptr_t place(intptr_t i, intptr_t j) const
	{
		intptr_t u = m_position[(size_t) i], v = m_position[(size_t) j];
		if (u < v) std::swap(u, v);
		const intptr_t gap = m_gap[(size_t) u], resume = m_resume[(size_t) u];
		if (v < gap) return m_row[(size_t) u] + v;
		if (v >= resume) return m_row[(size_t) u] + gap + (v - resume);
		return -1;
	}

	Levels m_levels;
	std::vector<intptr_t> m_position;   // coefficient -> u
	std::vector<intptr_t> m_gap;        // u -> F
	std::vector<intptr_t> m_resume;     // u -> A
	std::vector<intptr_t> m_row;        // u -> start of its row
	intptr_t m_entries = 0;
	std::vector<double> m_values;
};

} // namespace phonometrica::stats

#endif // PHONOMETRICA_COMPONENT_COVARIANCES_HPP
