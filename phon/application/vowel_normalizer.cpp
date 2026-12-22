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
 * Created: 11/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <set>
#include <unordered_map>
#include <stdexcept>
#include <limits>
#include <phon/application/vowel_normalizer.hpp>

namespace phonometrica {

// ─────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────

namespace {

// Result for a missing formant, which must not look like a measurement.
constexpr double missing = std::numeric_limits<double>::quiet_NaN();

struct PerFormantStats
{
	double sum = 0;
	double sum_sq = 0;
	int n = 0;

	// Missing values (NaN) are left out: one of them must not spoil the statistics of the whole speaker.
	void add(double x) { if (std::isnan(x)) return; sum += x; sum_sq += x * x; ++n; }
	double mean() const { return n > 0 ? sum / n : 0; }
};

// Statistics of one formant of one speaker, in which each vowel category has the same weight. Without vowel labels, all the
// tokens are in a single category, which gives the ordinary mean and standard deviation.
struct BalancedStats
{
	std::unordered_map<std::string, PerFormantStats> categories;
	int n = 0;

	void add(const std::string &category, double x)
	{
		if (std::isnan(x)) return;
		categories[category].add(x);
		++n;
	}

	// Missing without any value: 0 would leave the formant as it is, which must not look like a normalized value.
	double mean() const
	{
		if (n == 0) return missing;
		double sum = 0;
		for (auto &[label, c] : categories) sum += c.mean();
		return sum / (double) categories.size();
	}

	// Standard deviation of the tokens, each of which weighs 1 / (number of tokens of its vowel). The factor n / (n - 1)
	// makes it equal to the ordinary standard deviation if the vowels have the same number of tokens.
	double sd() const
	{
		if (n < 2) return 1.0; // avoid division by zero
		double m = mean();
		double sq = 0;
		for (auto &[label, c] : categories) sq += c.sum_sq / c.n;
		double var = (sq / (double) categories.size() - m * m) * n / (n - 1);
		return var > 0 ? std::sqrt(var) : 1.0;
	}
};

// Build a mapping from speaker label → row indices.
std::unordered_map<std::string, std::vector<size_t>>
group_by_speaker(const std::vector<std::string> &speakers)
{
	std::unordered_map<std::string, std::vector<size_t>> groups;
	for (size_t i = 0; i < speakers.size(); i++) {
		groups[speakers[i]].push_back(i);
	}
	return groups;
}

void check_lengths(const std::vector<std::span<const double>> &formants,
                   const std::vector<std::string> &speakers)
{
	if (formants.empty()) {
		throw std::runtime_error("No formant columns provided");
	}
	auto n = formants[0].size();
	for (size_t f = 1; f < formants.size(); f++) {
		if (formants[f].size() != n) {
			throw std::runtime_error("Formant columns have different lengths");
		}
	}
	if (speakers.size() != n) {
		throw std::runtime_error("Speaker column length does not match formant columns");
	}
}

// Statistics of each formant for one speaker. If there are vowel labels, the tokens without a label are left out.
std::vector<BalancedStats> formant_stats(const std::vector<std::span<const double>> &formants, const std::vector<size_t> &rows,
                                         const std::vector<std::string> &vowels, bool use_log)
{
	static const std::string no_label;
	std::vector<BalancedStats> stats(formants.size());

	for (size_t f = 0; f < formants.size(); f++)
	{
		for (size_t i : rows)
		{
			if (!vowels.empty() && vowels[i].empty()) continue;
			double v = formants[f][i];
			if (use_log) v = v > 0 ? std::log(v) : missing;
			stats[f].add(vowels.empty() ? no_label : vowels[i], v);
		}
	}

	return stats;
}

void check_vowels(const std::vector<std::span<const double>> &formants, const std::vector<std::string> &vowels)
{
	if (!vowels.empty() && vowels.size() != formants[0].size()) {
		throw std::runtime_error("Vowel column length does not match formant columns");
	}
}

} // anonymous namespace

// ─────────────────────────────────────────────────────────
// Lobanov (1971)
// ─────────────────────────────────────────────────────────

std::vector<std::vector<double>> VowelNormalizer::lobanov(
	const std::vector<std::span<const double>> &formants,
	const std::vector<std::string> &speakers,
	const std::vector<std::string> &vowels)
{
	check_lengths(formants, speakers);
	check_vowels(formants, vowels);
	auto n = formants[0].size();
	auto nf = formants.size();

	std::vector<std::vector<double>> result(nf, std::vector<double>(n));
	for (auto &[spk, rows] : group_by_speaker(speakers)) {
		auto stats = formant_stats(formants, rows, vowels, false);
		for (size_t f = 0; f < nf; f++) {
			double m = stats[f].mean();
			double sd = stats[f].sd();
			for (size_t i : rows) {
				result[f][i] = (formants[f][i] - m) / sd;
			}
		}
	}

	return result;
}

// ─────────────────────────────────────────────────────────
// Nearey 1 (1978) — per-formant extrinsic
// ─────────────────────────────────────────────────────────

std::vector<std::vector<double>> VowelNormalizer::nearey1(
	const std::vector<std::span<const double>> &formants,
	const std::vector<std::string> &speakers,
	const std::vector<std::string> &vowels)
{
	check_lengths(formants, speakers);
	check_vowels(formants, vowels);
	auto n = formants[0].size();
	auto nf = formants.size();

	std::vector<std::vector<double>> result(nf, std::vector<double>(n));
	for (auto &[spk, rows] : group_by_speaker(speakers)) {
		auto stats = formant_stats(formants, rows, vowels, true);
		for (size_t f = 0; f < nf; f++) {
			double log_mean = stats[f].mean();
			for (size_t i : rows) {
				double v = formants[f][i];
				result[f][i] = v > 0 ? std::log(v) - log_mean : missing;
			}
		}
	}

	return result;
}

// ─────────────────────────────────────────────────────────
// Nearey 2 (1978) — uniform (grand log-mean)
// ─────────────────────────────────────────────────────────

std::vector<std::vector<double>> VowelNormalizer::nearey2(
	const std::vector<std::span<const double>> &formants,
	const std::vector<std::string> &speakers,
	const std::vector<std::string> &vowels)
{
	check_lengths(formants, speakers);
	check_vowels(formants, vowels);
	auto n = formants[0].size();
	auto nf = formants.size();

	std::vector<std::vector<double>> result(nf, std::vector<double>(n));
	for (auto &[spk, rows] : group_by_speaker(speakers)) {
		auto stats = formant_stats(formants, rows, vowels, true);

		// The grand mean is the mean of the formant means: if all the values were pooled, a formant that is missing for
		// some tokens would weigh less than the others and shift the mean.
		double sum = 0;
		size_t measured = 0;
		for (auto &s : stats) {
			if (s.n > 0) { sum += s.mean(); ++measured; }
		}
		if (measured > 0 && measured < nf) {
			// The mean of the other formants is not comparable with the grand mean of the other speakers.
			throw std::runtime_error(std::string("Speaker \"") + spk + "\" has no value for one of the formants: Nearey 2 "
			                         "needs all of them for each speaker");
		}
		double grand_mean = measured > 0 ? sum / (double) nf : missing;

		for (size_t f = 0; f < nf; f++) {
			for (size_t i : rows) {
				double v = formants[f][i];
				result[f][i] = v > 0 ? std::log(v) - grand_mean : missing;
			}
		}
	}

	return result;
}

// ─────────────────────────────────────────────────────────
// Watt & Fabricius (2002)
// ─────────────────────────────────────────────────────────

std::vector<std::vector<double>> VowelNormalizer::watt_fabricius(
	const std::vector<std::span<const double>> &formants,
	const std::vector<std::string> &speakers,
	const std::vector<std::string> &vowels,
	const std::string &label_i,
	const std::string &label_a)
{
	if (formants.size() != 2) {
		throw std::runtime_error("Watt & Fabricius normalization requires exactly 2 formant columns (F1 and F2)");
	}
	check_lengths(formants, speakers);
	if (vowels.size() != formants[0].size()) {
		throw std::runtime_error("Vowel column length does not match formant columns");
	}

	auto n = formants[0].size();
	auto groups = group_by_speaker(speakers);

	// For each speaker, compute the centroid S from the means of /i/ and /a/.
	struct Centroid { double S1 = 0; double S2 = 0; };
	std::unordered_map<std::string, Centroid> centroids;

	for (auto &[spk, rows] : groups)
	{
		// Collect mean F1, F2 for each point vowel within this speaker.
		PerFormantStats i_f1, i_f2, a_f1, a_f2;

		for (size_t idx : rows) {
			auto &v = vowels[idx];
			if (v == label_i) {
				i_f1.add(formants[0][idx]);
				i_f2.add(formants[1][idx]);
			}
			else if (v == label_a) {
				a_f1.add(formants[0][idx]);
				a_f2.add(formants[1][idx]);
			}
		}

		if (i_f1.n == 0 || i_f2.n == 0 || a_f1.n == 0 || a_f2.n == 0) {
			throw std::runtime_error(
				std::string("Speaker \"") + spk + "\" has no measured token of /i/ or /a/");
		}

		// Watt & Fabricius (2002): the third corner u' is hypothetical, with F1[u'] = F2[u'] = F1[i]. The back corner
		// is thus the highest and most back vowel possible (F2 cannot be lower than F1), and /u/ is not used at all.
		double f1_i = i_f1.mean();
		double f2_i = i_f2.mean();
		double f1_a = a_f1.mean();
		double f2_a = a_f2.mean();

		// S = centroid of the triangle (i, a, u').
		centroids[spk] = { (f1_i + f1_a + f1_i) / 3.0,
		                   (f2_i + f2_a + f1_i) / 3.0 };
	}

	// Normalize: F_norm = F / S, so that the centroid is at (1, 1).
	std::vector<std::vector<double>> result(2, std::vector<double>(n));
	for (auto &[spk, rows] : groups) {
		auto &c = centroids[spk];
		for (size_t idx : rows) {
			result[0][idx] = formants[0][idx] / c.S1;
			result[1][idx] = formants[1][idx] / c.S2;
		}
	}

	return result;
}

// ─────────────────────────────────────────────────────────
// Different vowels across speakers
// ─────────────────────────────────────────────────────────

std::string VowelNormalizer::missing_vowels_warning(
	const std::vector<std::span<const double>> &formants,
	const std::vector<std::string> &speakers,
	const std::vector<std::string> &vowels)
{
	if (vowels.empty()) return {};
	check_lengths(formants, speakers);
	check_vowels(formants, vowels);

	constexpr size_t max_lines = 10;
	auto nf = formants.size();
	std::vector<std::set<std::string>> all(nf);   // vowels measured in each formant, all speakers together
	std::unordered_map<std::string, std::vector<std::set<std::string>>> found;
	std::vector<std::string> order;   // speakers, in the order of the table

	for (size_t i = 0; i < speakers.size(); i++)
	{
		if (vowels[i].empty()) continue;
		for (size_t f = 0; f < nf; f++)
		{
			if (!(formants[f][i] > 0)) continue;   // missing (NaN) or not a frequency
			auto [it, is_new] = found.try_emplace(speakers[i], nf);
			if (is_new) order.push_back(speakers[i]);
			it->second[f].insert(vowels[i]);
			all[f].insert(vowels[i]);
		}
	}

	std::string lines;
	size_t count = 0;
	for (auto &spk : order)
	{
		std::set<std::string> lacking;
		for (size_t f = 0; f < nf; f++) {
			for (auto &v : all[f]) {
				if (!found[spk][f].contains(v)) lacking.insert(v);
			}
		}
		if (lacking.empty() || ++count > max_lines) continue;
		lines += "\n" + spk + ": ";
		bool first = true;
		for (auto &v : lacking) {
			if (!first) lines += ", ";
			lines += v;
			first = false;
		}
	}
	if (count == 0) return {};
	if (count > max_lines) {
		auto more = count - max_lines;
		lines += "\n... and " + std::to_string(more) + (more == 1 ? " more speaker" : " more speakers");
	}

	return "Some speakers have no measured token of some of the vowels, so that their normalized values may not be comparable "
	       "with those of the other speakers. Missing vowels:" + lines;
}

// ─────────────────────────────────────────────────────────
// Metadata helpers
// ─────────────────────────────────────────────────────────

const char *VowelNormalizer::method_suffix(VowelNormMethod method)
{
	switch (method) {
		case VowelNormMethod::Lobanov:       return "lob";
		case VowelNormMethod::Nearey1:       return "nr1";
		case VowelNormMethod::Nearey2:       return "nr2";
		case VowelNormMethod::WattFabricius: return "wf";
	}
	return "norm";
}

const char *VowelNormalizer::method_name(VowelNormMethod method)
{
	switch (method) {
		case VowelNormMethod::Lobanov:       return "Lobanov";
		case VowelNormMethod::Nearey1:       return "Nearey 1 (per-formant)";
		case VowelNormMethod::Nearey2:       return "Nearey 2 (uniform)";
		case VowelNormMethod::WattFabricius: return "Watt & Fabricius";
	}
	return "Unknown";
}

} // namespace phonometrica
