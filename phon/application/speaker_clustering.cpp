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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <phon/application/speaker_clustering.hpp>
#include <phon/third_party/Eigen/Dense>

namespace phonometrica {

namespace {

using DenseMatrix = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>;

// Largest number of embeddings given to the spectral clustering; the others go to the nearest centroid.
constexpr int max_spectral = 1000;

// Pruning of the affinity matrix: candidate numbers of neighbours, as fractions of the number of embeddings.
constexpr double neighbour_fractions[] = { 0.01, 0.02, 0.03, 0.05, 0.08, 0.12, 0.18, 0.25 };

constexpr uint32_t kmeans_seed = 1;
constexpr int kmeans_starts = 10;
constexpr int lloyd_iterations = 100;

// Frame length of the speaker turns.
constexpr double frame = 0.01;

// Uniform draw in [0, 1) from the 32 bits of mt19937, whose output is specified by the standard (unlike the standard
// distributions, which differ between standard libraries).
double uniform(std::mt19937 &gen)
{
	return double(gen()) / 4294967296.0;
}

size_t uniform_index(std::mt19937 &gen, size_t n)
{
	return std::min(n - 1, size_t(uniform(gen) * double(n)));
}

double squared_distance(const DenseMatrix &x, Eigen::Index i, const DenseMatrix &c, Eigen::Index j)
{
	return (x.row(i) - c.row(j)).squaredNorm();
}

// Lloyd's algorithm from the given centres. Returns the inertia; `labels` receives the assignment.
double lloyd(const DenseMatrix &x, DenseMatrix &c, std::vector<int> &labels)
{
	const Eigen::Index n = x.rows(), k = c.rows();
	std::vector<int> previous;
	labels.assign(size_t(n), 0);
	for (int iter = 0; iter < lloyd_iterations; iter++)
	{
		for (Eigen::Index i = 0; i < n; i++)
		{
			int best = 0;
			double best_d = squared_distance(x, i, c, 0);
			for (Eigen::Index j = 1; j < k; j++)
			{
				double d = squared_distance(x, i, c, j);
				if (d < best_d)
				{
					best_d = d;
					best = int(j);
				}
			}
			labels[size_t(i)] = best;
		}
		if (labels == previous)
			break;
		previous = labels;
		DenseMatrix sum = DenseMatrix::Zero(k, x.cols());
		std::vector<int> count(size_t(k), 0);
		for (Eigen::Index i = 0; i < n; i++)
		{
			sum.row(labels[size_t(i)]) += x.row(i);
			count[size_t(labels[size_t(i)])]++;
		}
		for (Eigen::Index j = 0; j < k; j++)
			if (count[size_t(j)] > 0)
				c.row(j) = sum.row(j) / double(count[size_t(j)]);
	}
	double inertia = 0;
	for (Eigen::Index i = 0; i < n; i++)
		inertia += squared_distance(x, i, c, labels[size_t(i)]);
	return inertia;
}

// k-means with k-means++ seeding, several starts, lowest inertia kept.
std::vector<int> kmeans(const DenseMatrix &x, int k)
{
	const size_t n = size_t(x.rows());
	std::mt19937 gen(kmeans_seed);
	std::vector<int> best_labels, labels;
	double best_inertia = std::numeric_limits<double>::infinity();
	std::vector<double> d(n);

	for (int start = 0; start < kmeans_starts; start++)
	{
		DenseMatrix c(k, x.cols());
		size_t first = uniform_index(gen, n);
		c.row(0) = x.row(Eigen::Index(first));
		for (size_t i = 0; i < n; i++)
			d[i] = squared_distance(x, Eigen::Index(i), c, 0);
		for (int j = 1; j < k; j++)
		{
			double total = std::accumulate(d.begin(), d.end(), 0.0);
			size_t pick = n - 1;
			if (total > 0)
			{
				double r = uniform(gen) * total, cum = 0;
				for (size_t i = 0; i < n; i++)
				{
					cum += d[i];
					if (d[i] > 0 && cum > r)
					{
						pick = i;
						break;
					}
				}
			}
			else
			{
				pick = uniform_index(gen, n);
			}
			c.row(j) = x.row(Eigen::Index(pick));
			for (size_t i = 0; i < n; i++)
				d[i] = std::min(d[i], squared_distance(x, Eigen::Index(i), c, j));
		}
		double inertia = lloyd(x, c, labels);
		if (inertia < best_inertia)
		{
			best_inertia = inertia;
			best_labels = labels;
		}
	}
	return best_labels;
}

// Unnormalised Laplacian of the cosine affinity pruned to the p largest entries of each row (the diagonal included),
// binarised and symmetrised.
DenseMatrix pruned_laplacian(const DenseMatrix &s, int p)
{
	const Eigen::Index n = s.rows();
	DenseMatrix a = DenseMatrix::Zero(n, n);
	std::vector<Eigen::Index> idx(static_cast<size_t>(n));
	for (Eigen::Index i = 0; i < n; i++)
	{
		std::iota(idx.begin(), idx.end(), 0);
		std::partial_sort(idx.begin(), idx.begin() + p, idx.end(), [&](Eigen::Index u, Eigen::Index v) {
			const double su = s(i, u), sv = s(i, v);
			return su > sv || (su == sv && u < v);
		});
		for (int q = 0; q < p; q++)
			a(i, idx[size_t(q)]) = 1.0;
	}
	DenseMatrix sym = 0.5 * (a + a.transpose());
	DenseMatrix lap = -sym;
	lap.diagonal() += sym.rowwise().sum();
	return lap;
}

// Spectral clustering of the rows of e (n > k >= 2).
std::vector<int> spectral(const DenseMatrix &e, int k)
{
	const Eigen::Index n = e.rows();
	const DenseMatrix s = e * e.transpose();

	std::vector<int> candidates;
	for (double f : neighbour_fractions)
	{
		int p = std::max(2, int(double(n) * f));
		if (p < n && std::find(candidates.begin(), candidates.end(), p) == candidates.end())
			candidates.push_back(p);
	}
	std::sort(candidates.begin(), candidates.end());
	if (candidates.empty())
		candidates.push_back(int(n) - 1);   // n = 2 or 3: every neighbour but one

	// The number of neighbours is chosen on the eigenvalues alone (NME-SC: p/n over the normalised eigengap at k);
	// the eigenvectors are only computed for the chosen one.
	int best_p = candidates.front();
	double best_ratio = std::numeric_limits<double>::infinity();
	for (int p : candidates)
	{
		Eigen::SelfAdjointEigenSolver<DenseMatrix> es(pruned_laplacian(s, p), Eigen::EigenvaluesOnly);
		const auto &w = es.eigenvalues();
		const double gap = (w(k) - w(k - 1)) / std::max(w(n - 1), 1e-9);
		const double ratio = (double(p) / double(n)) / std::max(gap, 1e-9);
		if (ratio < best_ratio)
		{
			best_ratio = ratio;
			best_p = p;
		}
	}
	Eigen::SelfAdjointEigenSolver<DenseMatrix> es(pruned_laplacian(s, best_p), Eigen::ComputeEigenvectors);
	DenseMatrix v = es.eigenvectors().leftCols(k);
	return kmeans(v, k);
}

std::vector<int> renumber_by_first_appearance(const std::vector<int> &labels)
{
	std::vector<int> order, out(labels.size());
	for (size_t i = 0; i < labels.size(); i++)
	{
		auto it = std::find(order.begin(), order.end(), labels[i]);
		if (it == order.end())
		{
			order.push_back(labels[i]);
			it = order.end() - 1;
		}
		out[i] = int(it - order.begin());
	}
	return out;
}

} // namespace


std::vector<std::pair<double, double>> make_speaker_windows(const std::vector<SpeechDetector::Region> &regions,
                                                            double window, double step, double min_region)
{
	if (window <= 0 || step <= 0)
		throw std::invalid_argument("invalid window or step for speaker separation");
	std::vector<std::pair<double, double>> out;
	for (auto &r : regions)
	{
		const double d = r.end - r.start;
		if (d < min_region)
			continue;
		if (d <= window)
		{
			out.emplace_back(r.start, r.end);
			continue;
		}
		const auto n = int64_t(std::floor((d - window) / step)) + 1;
		for (int64_t i = 0; i < n; i++)
			out.emplace_back(r.start + double(i) * step, r.start + double(i) * step + window);
		const double last = r.start + double(n - 1) * step;
		if (last + window < r.end - 1e-6)
			out.emplace_back(r.end - window, r.end);
	}
	return out;
}

std::vector<int> cluster_speakers(std::span<const float> embeddings, int dim, int k)
{
	if (dim <= 0 || embeddings.size() % size_t(dim) != 0)
		throw std::invalid_argument("invalid embeddings for speaker clustering");
	const auto n = Eigen::Index(embeddings.size() / size_t(dim));
	std::vector<int> labels(size_t(n), 0);
	if (k <= 1 || n == 0)
		return labels;
	if (n <= k)
	{
		std::iota(labels.begin(), labels.end(), 0);
		return labels;
	}

	DenseMatrix e(n, dim);
	for (Eigen::Index i = 0; i < n; i++)
		for (int j = 0; j < dim; j++)
			e(i, j) = embeddings[size_t(i) * size_t(dim) + size_t(j)];

	if (n <= max_spectral)
		return renumber_by_first_appearance(spectral(e, k));

	// Evenly spaced sample, clustered; every embedding then goes to the nearest centroid (cosine), and the sample keeps
	// its labels.
	std::vector<Eigen::Index> sample;
	for (int i = 0; i < max_spectral; i++)
	{
		auto j = Eigen::Index(std::llround(double(n - 1) * double(i) / double(max_spectral - 1)));
		if (sample.empty() || sample.back() != j)
			sample.push_back(j);
	}
	DenseMatrix sub(Eigen::Index(sample.size()), dim);
	for (size_t i = 0; i < sample.size(); i++)
		sub.row(Eigen::Index(i)) = e.row(sample[i]);
	auto sub_labels = spectral(sub, k);

	DenseMatrix c = DenseMatrix::Zero(k, dim);
	for (size_t i = 0; i < sample.size(); i++)
		c.row(sub_labels[i]) += sub.row(Eigen::Index(i));
	for (int j = 0; j < k; j++)
	{
		double norm = c.row(j).norm();
		c.row(j) /= std::max(norm, 1e-9);
	}
	DenseMatrix sim = e * c.transpose();
	for (Eigen::Index i = 0; i < n; i++)
	{
		Eigen::Index best;
		sim.row(i).maxCoeff(&best);
		labels[size_t(i)] = int(best);
	}
	for (size_t i = 0; i < sample.size(); i++)
		labels[size_t(sample[i])] = sub_labels[i];
	return renumber_by_first_appearance(labels);
}

std::vector<SpeakerTurn> make_turns(const std::vector<SpeechDetector::Region> &regions,
                                    std::span<const std::pair<double, double>> windows, std::span<const int> labels,
                                    double min_turn)
{
	if (windows.size() != labels.size())
		throw std::invalid_argument("one speaker label is needed per window");
	std::vector<SpeakerTurn> turns;
	if (windows.empty())
		return turns;
	const int k = *std::max_element(labels.begin(), labels.end()) + 1;
	std::vector<double> centres(windows.size());
	for (size_t j = 0; j < windows.size(); j++)
		centres[j] = 0.5 * (windows[j].first + windows[j].second);
	const auto min_frames = int64_t(std::llround(min_turn / frame));

	struct Run { int64_t first, last; int speaker; };   // frames [first, last)
	std::vector<double> votes, nearest;
	std::vector<size_t> inside;

	for (auto &r : regions)
	{
		const double s = r.start, e = r.end;
		inside.clear();
		for (size_t j = 0; j < windows.size(); j++)
			if (windows[j].second > s && windows[j].first < e)
				inside.push_back(j);

		if (inside.empty())
		{
			const double mid = 0.5 * (s + e);
			size_t best = 0;
			for (size_t j = 1; j < centres.size(); j++)
				if (std::abs(centres[j] - mid) < std::abs(centres[best] - mid))
					best = j;
			turns.push_back({ s, e, labels[best] });
			continue;
		}

		// Frame labels: most windows covering the frame; ties (and frames no window covers) to the nearest centre.
		const auto n = std::max<int64_t>(1, std::llround((e - s) / frame));
		votes.assign(size_t(n * k), 0.0);
		nearest.assign(size_t(n * k), std::numeric_limits<double>::infinity());
		for (size_t j : inside)
		{
			const int l = labels[j];
			for (int64_t i = 0; i < n; i++)
			{
				const double t = s + (double(i) + 0.5) * frame;
				if (t >= windows[j].first && t < windows[j].second)
					votes[size_t(i * k + l)] += 1;
				double &nr = nearest[size_t(i * k + l)];
				nr = std::min(nr, std::abs(t - centres[j]));
			}
		}
		std::vector<Run> runs;
		for (int64_t i = 0; i < n; i++)
		{
			int best = 0;
			double best_score = -std::numeric_limits<double>::infinity();
			for (int l = 0; l < k; l++)
			{
				const double score = votes[size_t(i * k + l)] - 1e-3 * std::min(nearest[size_t(i * k + l)], 1e3);
				if (score > best_score)
				{
					best_score = score;
					best = l;
				}
			}
			if (!runs.empty() && runs.back().speaker == best)
				runs.back().last = i + 1;
			else
				runs.push_back({ i, i + 1, best });
		}

		// Runs shorter than min_turn, shortest first, go to the longer neighbour (the left one on a tie).
		while (runs.size() > 1)
		{
			size_t shortest = runs.size();
			for (size_t i = 0; i < runs.size(); i++)
			{
				const int64_t len = runs[i].last - runs[i].first;
				if (len < min_frames && (shortest == runs.size() || len < runs[shortest].last - runs[shortest].first))
					shortest = i;
			}
			if (shortest == runs.size())
				break;
			const size_t i = shortest;
			const bool has_left = i > 0, has_right = i + 1 < runs.size();
			const bool to_left = !has_right || (has_left && runs[i - 1].last - runs[i - 1].first >=
			                                                runs[i + 1].last - runs[i + 1].first);
			if (to_left)
				runs[i - 1].last = runs[i].last;
			else
				runs[i + 1].first = runs[i].first;
			runs.erase(runs.begin() + std::ptrdiff_t(i));
			std::vector<Run> merged;
			for (auto &run : runs)
			{
				if (!merged.empty() && merged.back().speaker == run.speaker)
					merged.back().last = run.last;
				else
					merged.push_back(run);
			}
			runs.swap(merged);
		}

		for (size_t i = 0; i < runs.size(); i++)
		{
			const double a = s + double(runs[i].first) * frame;
			const double b = (i + 1 == runs.size()) ? e : s + double(runs[i].last) * frame;
			turns.push_back({ a, b, runs[i].speaker });
		}
	}
	return turns;
}

} // namespace phonometrica
