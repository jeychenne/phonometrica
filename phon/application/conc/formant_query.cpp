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
 * Created: 27/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/runtime.hpp>
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <phon/application/conc/formant_query.hpp>
#include <phon/application/conc/query_pool.hpp>
#include <phon/application/project.hpp>
#include <phon/application/property.hpp>
#include <phon/application/sound.hpp>
#include <phon/analysis/speech_utils.hpp>
#include <phon/analysis/weenink.hpp>
#include <phon/analysis/formant_selection.hpp>
#include <phon/analysis/fast_track.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

FormantQuery::FormantQuery(Directory *parent, String path) :
		Query(parent, String()) // Pass empty path to avoid vtable issue
{
	// Set the path ourselves and call our own load(), since during base-class construction
	// the vtable still points to Query, not FormantQuery.
	m_path = std::move(path);
	if (!m_path.empty()) {
		load();
	}
}

// Only raw formant + bandwidth fields are stored per measurement point.
// ERB and Bark are computed on the fly by the concordance.
int FormantQuery::fields_per_point() const
{
	return m_nformant + (m_bandwidth ? m_nformant : 0);
}

int FormantQuery::field_count() const
{
	int fpp = fields_per_point();
	int n = 0;

	if (m_method == Method::Midpoint || m_method == Method::Step)
	{
		n = fpp;
	}
	else
	{
		int npoints = (int)m_points.size();
		if (npoints < 1) npoints = 1;
		if (m_series)  n += npoints * fpp;
		if (m_average) n += fpp;
	}

	if (m_automatic) n += 2; // max_freq, lpc_order per match
	else if (override_enabled()) n += 1; // effective max_freq per match (varies by file)
	return n;
}

// Build wide-mode column headers for one measurement point, with suffix.
// Only emits F and B headers (ERB/Bark are handled by the concordance).
Array<String> FormantQuery::build_headers() const
{
	Array<String> headers;

	auto emit_group = [&](const char *suffix)
	{
		for (intptr_t i = 1; i <= m_nformant; i++) {
			headers.append(String::format("F%d%s", (int)i, suffix));
		}
		if (m_bandwidth) {
			for (intptr_t i = 1; i <= m_nformant; i++) {
				headers.append(String::format("B%d%s", (int)i, suffix));
			}
		}
	};

	if (m_method == Method::Midpoint || m_method == Method::Step)
	{
		emit_group("");
	}
	else
	{
		// Time series: one group per measurement point with percentage suffix
		if (m_series)
		{
			for (intptr_t p = 0; p < m_points.size(); p++)
			{
				auto pct = (int)m_points[p];
				char suffix[16];
				snprintf(suffix, sizeof(suffix), "(%d%%)", pct);
				emit_group(suffix);
			}
		}

		// Average: one group with "(avg)" suffix
		if (m_average)
		{
			emit_group("(avg)");
		}
	}

	if (m_automatic) {
		headers.append("Max freq");
		headers.append("LPC order");
	}
	else if (override_enabled()) {
		headers.append("Max freq");
	}

	return headers;
}

// Un-suffixed column names for a single measurement point: F1, F2, ..., [B1, ...].
// Only raw stored columns (no ERB/Bark).
Array<String> FormantQuery::build_base_headers() const
{
	Array<String> headers;

	for (intptr_t i = 1; i <= m_nformant; i++) {
		headers.append(String::format("F%d", (int)i));
	}
	if (m_bandwidth) {
		for (intptr_t i = 1; i <= m_nformant; i++) {
			headers.append(String::format("B%d", (int)i));
		}
	}

	return headers;
}

void FormantQuery::clear()
{
	Query::clear();
	// Back to the values of a new query: the defaults are written once, in the class definition.
	auto d = Handle<FormantQuery>::make(nullptr, String());
	m_points.clear();
	m_step = d->m_step;
	m_method = d->m_method;
	m_nformant = d->m_nformant;
	m_win_size = d->m_win_size;
	m_max_bandwidth = d->m_max_bandwidth;
	m_max_freq = d->m_max_freq;
	m_lpc_order = d->m_lpc_order;
	m_automatic = d->m_automatic;
	m_auto_method = d->m_auto_method;
	m_ft_steps = d->m_ft_steps;
	m_ft_coeffs = d->m_ft_coeffs;
	m_ft_smooth = d->m_ft_smooth;
	m_consensus = d->m_consensus;
	m_speaker_property = d->m_speaker_property;
	m_label_property = d->m_label_property;
	m_label_target = d->m_label_target;
	m_lambda_s = d->m_lambda_s;
	m_max_freq1 = d->m_max_freq1;
	m_max_freq2 = d->m_max_freq2;
	m_freq_step = d->m_freq_step;
	m_lpc_order1 = d->m_lpc_order1;
	m_lpc_order2 = d->m_lpc_order2;
	m_series = d->m_series;
	m_average = d->m_average;
	m_initial_layout = d->m_initial_layout;
	m_bandwidth = d->m_bandwidth;
	m_erb = d->m_erb;
	m_bark = d->m_bark;
	m_output_time = d->m_output_time;
	m_override_category.clear();
	m_override_levels.clear();
}

Handle<Concordance> FormantQuery::execute()
{
	// Optional: warn about parameter-override coverage before doing any measurement.
	// Messages are routed through the runtime's error callback so they render in
	// red in the console panel (and fall back to print if no error sink is set).
	if (override_enabled())
	{
		auto &rt = Project::get()->runtime();
		auto emit_msg = [&](const String &msg) {
			rt.print_error(msg);
		};

		auto known = Property::get_values(m_override_category);
		if (known.empty())
		{
			emit_msg(String::format(
				"Warning: parameter override category \"%s\" has no known values "
				"in the project; all matches will use the default parameters.",
				m_override_category.data()));
		}
		else
		{
			Array<String> uncovered;
			for (auto &v : known) {
				if (m_override_levels.find(v) == m_override_levels.end()) {
					uncovered.append(v);
				}
			}
			if (!uncovered.empty())
			{
				String msg = String::format(
					"Warning: parameter override is enabled on category \"%s\" "
					"but the following level(s) have no override and will fall "
					"back to the default parameters: ",
					m_override_category.data());
				for (intptr_t i = 0; i < uncovered.size(); i++) {
					if (i > 0) msg.append(", ");
					msg.append(uncovered[i]);
				}
				emit_msg(msg);
			}
		}
	}

	// Phase 1: text search (reuse the base class search engine)
	auto matches = search();

	// Phase 2: formant measurement on each match
	if (m_automatic && m_auto_method == AutoMethod::Intrinsic && m_consensus)
	{
		// Corpus-level two-pass selection (cells + EM) before filling.
		measure_matches_with_consensus(matches);
	}
	else
	{
		measure_matches(matches, [this](QueryMatch &m) {
			try
			{
				measure_match(m);
			}
			catch (std::exception &)
			{
				// If measurement fails for a single match (e.g. sound file not bound),
				// fill with NaN and continue rather than aborting the whole query.
				fill_missing(m);
			}
		});
	}

	// Fast Track: flag the files whose matches pile up at an edge of the range.
	m_range_edges.clear();
	if (m_automatic && m_auto_method == AutoMethod::FastTrack) {
		check_range_edges(matches);
	}

	// Build concordance with formant metadata
	auto conc = Handle<Concordance>::make(m_constraints.size(), m_context, m_context_length, std::move(matches), nullptr);

	// Duration columns
	if (m_include_duration) {
		conc->set_has_duration(true);
		conc->set_duration_in_ms(m_duration_in_ms);
	}

	// Set formant metadata — ERB/Bark are computed on the fly by the concordance
	conc->set_formant_meta(m_nformant, m_bandwidth, m_erb, m_bark, m_automatic);
	// Tell the concordance about the per-match Max freq trailing column when
	// we're in manual mode with per-property overrides active (auto mode already
	// emits Max freq + LPC order via set_formant_meta's last arg).
	conc->set_has_per_match_max_freq(!m_automatic && override_enabled() && m_show_params);
	conc->set_per_match_max_freq_available(!m_automatic && override_enabled());

	// Measurement-time column(s)
	conc->set_has_time(m_output_time);

	// Provide measurement metadata so the concordance can toggle between wide and long layout.
	if (m_method == Method::NPoint)
	{
		conc->set_measurement_info(m_points, m_average);
		conc->set_has_series(m_series);
		conc->set_layout(m_initial_layout);
	}
	else if (m_method == Method::Step)
	{
		// Variable number of points per match: long layout only.
		conc->set_measurement_step(m_step);
	}

	// Build all display headers from the metadata
	conc->rebuild_extra_headers();

	auto lbl = this->label();
	if (lbl.starts_with("Query ")) {
		lbl = String::format("Concordance %d", Concordance::next_id());
	}
	conc->set_label(lbl, false);
	Project::get()->add_temp_concordance(conc);

	return conc;
}

// Fill match.measurements with raw formant and bandwidth values only.
// ERB and Bark are computed on the fly by Concordance::get_cell().
void FormantQuery::measure_match(QueryMatch &match, double forced_ceiling, int forced_order) const
{
	using namespace speech;

	// Bound by reference, not by value: several matches from one annotation are measured at the
	// same time, and copying either Handle would update a refcount that is not atomic.
	auto &annot = match.annotation();
	auto &sound = annot->sound();
	if (!sound)
	{
		throw error("Cannot measure formants in annotation \"%\" because it is not bound to any sound file", annot->path());
	}

	// Get the reference target's time boundaries
	auto *target = match.reference_target();
	if (!target) {
		target = match.get(1);
	}
	double t1 = target->start_time;
	double t2 = target->end_time;

	// Per-file parameter override lookup. We compute *local* copies of the parameters
	// for this match so the const member fields stay untouched and concurrent matches
	// (should we parallelize later) remain safe.
	double local_max_freq = m_max_freq;
	auto [local_max_freq1, local_max_freq2] = automatic_range(*annot);

	if (override_enabled() && !m_automatic)
	{
		auto value = annot->get_property_value(m_override_category);
		if (!value.empty())
		{
			auto it = m_override_levels.find(value);
			if (it != m_override_levels.end() && it->second.max_freq > 0) {
				local_max_freq = it->second.max_freq;
			}
		}
	}

	// Determine LPC parameters (manual or automatic)
	double max_freq;
	int lpc_order;
	speech::FastTrackResult fast_track; // Fast Track: the winning analysis's smooth model

	if (m_automatic)
	{
		if (m_auto_method == AutoMethod::FastTrack)
		{
			speech::FastTrackSettings fs;
			fs.lowest_ceiling = local_max_freq1;
			fs.highest_ceiling = local_max_freq2;
			fs.nsteps = m_ft_steps;
			fs.ncoeff = m_ft_coeffs;
			fs.nformant = std::clamp(m_nformant, 3, 4);
			fs.window_size = m_win_size;
			fast_track = speech::fast_track(*sound, channel(), t1, t2, fs);
			// A failed selection leaves max_freq at 0, which yields NaN below, as for the other methods.
			max_freq = fast_track.ok ? fast_track.ceiling() : 0.0;
			lpc_order = fs.lpc_order;
		}
		else if (forced_ceiling > 0)
		{
			// Parameters chosen upstream (e.g. by the consensus pass); skip per-match selection.
			max_freq = forced_ceiling;
			lpc_order = forced_order;
		}
		else
		{
			std::pair<double, double> params;
			if (m_auto_method == AutoMethod::Weenink)
			{
				params = find_lpc_parameters(sound.get(), channel(), m_nformant, m_win_size,
				                             t1, t2, local_max_freq1, local_max_freq2, m_freq_step,
				                             m_lpc_order1, m_lpc_order2);
			}
			else
			{
				params = speech::select_analysis_intrinsic(sound.get(), channel(), m_nformant, m_win_size,
				                                            t1, t2, local_max_freq1, local_max_freq2, m_freq_step,
				                                            m_lpc_order1, m_lpc_order2);
			}
			max_freq = params.first;
			lpc_order = (int)params.second;
		}
	}
	else
	{
		max_freq = local_max_freq;
		lpc_order = m_lpc_order;
	}

	auto nf = m_nformant;

	// Formants (nf x 2: frequency, bandwidth) at time t. With Fast Track in smooth mode, the frequencies of the
	// formants it modelled (3 or 4) come from the winning analysis's smooth tracks; bandwidths, and any formant
	// beyond those, are raw LPC values at the winning ceiling.
	const bool smooth = m_automatic && m_auto_method == AutoMethod::FastTrack && m_ft_smooth && fast_track.ok;
	auto formants_at = [&](double t) {
		auto data = sound->get_formants(channel(), t, nf, max_freq, m_win_size, lpc_order);
		if (smooth)
		{
			auto &model = fast_track.best();
			int modelled = std::min<int>(nf, int(model.coefficients.size()));
			for (int i = 0; i < modelled; i++) {
				data(i, 0) = model.predict(i, t);
			}
		}
		return data;
	};

	if (m_method == Method::Step)
	{
		// [F1..Fn, B1..Bn at each point] [Max freq, LPC order | Max freq] [time of the first point]
		intptr_t npoints;
		double t0;
		step_grid(t1, t2, m_step, npoints, t0);
		int fpp = fields_per_point();
		auto &meas = match.measurements;
		meas.assign(npoints * fpp + step_tail_count(), std::nan(""));
		meas.push_back(t0);

		// If the automatic selection failed, leave everything as NaN (as for the other methods).
		if (max_freq == 0) {
			return;
		}

		int idx = 0;
		for (intptr_t k = 0; k < npoints; k++)
		{
			double t = t0 + double(k) * m_step;
			auto data = formants_at(t);
			for (int i = 0; i < nf; i++) {
				meas[idx++] = data(i, 0);
			}
			if (m_bandwidth) {
				for (int i = 0; i < nf; i++) {
					meas[idx++] = data(i, 1);
				}
			}
		}
		if (m_automatic) {
			meas[idx++] = max_freq;
			meas[idx++] = (double)lpc_order;
		}
		else if (override_enabled()) {
			meas[idx++] = max_freq;
		}
		return;
	}

	int total = field_count();
	match.measurements.resize(total, std::nan(""));

	// If Weenink's method failed to find suitable parameters, leave as NaN
	if (max_freq == 0)
	{
		return;
	}

	int idx = 0;

	// Helper: fill one measurement point's worth of columns from an nformant×2 data matrix.
	// Layout per point: F1..Fn, [B1..Bn]. No ERB/Bark — they are computed on the fly.
	auto fill_point = [&](const Array<double> &data)
	{
		for (int i = 0; i < nf; i++) {
			match.measurements[idx++] = data(i, 0);
		}
		if (m_bandwidth) {
			for (int i = 0; i < nf; i++) {
				match.measurements[idx++] = data(i, 1);
			}
		}
	};

	if (m_method == Method::Midpoint)
	{
		double t = (t1 + t2) / 2.0;
		auto data = formants_at(t);
		fill_point(data);
	}
	else
	{
		// Measure at each point individually
		double duration = t2 - t1;
		int npoints = (int)m_points.size();

		// We always need per-point data (either for the series output or to compute the average).
		// Collect all per-point matrices.
		Array<Array<double>> point_data;
		for (auto p : m_points)
		{
			double t = t1 + (p / 100.0) * duration;
			point_data.append(formants_at(t));
		}

		// Time series: output each point's data
		if (m_series)
		{
			for (intptr_t k = 0; k < npoints; k++) {
				fill_point(point_data[k]);
			}
		}

		// Average: compute mean across the per-point data and output one group
		if (m_average)
		{
			// Build an averaged nformant×2 matrix
			Array<double> avg(nf, 2, 0.0);
			for (intptr_t k = 0; k < npoints; k++)
			{
				for (int i = 0; i < nf; i++) {
					for (int j = 0; j < 2; j++) {
						avg(i, j) += point_data[k](i, j);
					}
				}
			}
			for (int i = 0; i < nf; i++) {
				for (int j = 0; j < 2; j++) {
					avg(i, j) /= npoints;
				}
			}
			fill_point(avg);
		}
	}

	// Per-match LPC parameters (automatic mode) or effective Max freq (manual + override)
	if (m_automatic) {
		match.measurements[idx++] = max_freq;
		match.measurements[idx++] = (double)lpc_order;
	}
	else if (override_enabled()) {
		match.measurements[idx++] = max_freq;
	}
}

// Two-pass corpus-level measurement with cross-token consensus (Phase 2b).
//   Pass 0  build a scored candidate cache per match; provisionally pick the intrinsic argmin.
//   EM      estimate a robust, partially-pooled centre per (speaker x vowel) cell, then re-pick each match as
//           argmin(intrinsic badness + lambda_s * ERB distance to its cell centre); repeat.
//   Fill    measure each match with its finally-selected <ceiling, order> (reuses measure_match's fill logic).
// A light pull (lambda_s ~ 0.5) rescues tokens whose formants scattered off a good cell centre without welding to it;
// it is neutral-to-harmless when there is nothing to pull. It cannot correct systematic errors (a whole cell biased
// the same way) — those remain candidate-generation problems.
void FormantQuery::measure_matches_with_consensus(Array<AutoMatch> &matches)
{
	using namespace speech;
	int count = (int)matches.size();

	struct Entry {
		std::vector<AnalysisCandidate> cands;
		int    sel = -1;              // index of currently selected candidate
		std::string speaker, vowel;   // cell-key parts
		bool   ok = false;
	};
	std::vector<Entry> entries(count);
	IntrinsicWeights w; // shipping defaults (lambdas = 1)

	// Consensus measurement walks the matches twice (pass 0, then the final fill), with a cheap
	// EM in between, so progress is reported over a bar of 2*count: pass 0 fills the first half,
	// the final fill the second.
	const int progress_total = 2 * count;

	freeze_match_metadata(matches);

	// Pass 0 and the final fill both write one entry per match, so both run on the pool; the EM
	// between them is a corpus-level reduction and stays on this thread. `run` reports through
	// on_tick, which is why the two passes offset their progress into one 2*count bar.
	auto pass = [&](int offset, const std::function<void(intptr_t)> &body) {
		if (!use_parallel(count))
		{
			for (int i = 0; i < count; i++)
			{
				query_progress(Stage::Measuring, offset + i, progress_total);
				if (m_cancel_requested.load(std::memory_order_relaxed)) return;
				body(i);
			}
			return;
		}
		QueryPool::get().run(count,
			[&](intptr_t i) {
				if (m_cancel_requested.load(std::memory_order_relaxed)) return;
				body(i);
			},
			[&](intptr_t done) { query_progress(Stage::Measuring, offset + (int) done, progress_total); });
	};

	// ---- Pass 0: build caches + provisional intrinsic selection + resolve cells ----
	pass(0, [&](intptr_t i) {
		auto &match = *matches[i];
		auto &e = entries[i];
		try
		{
			// Bound by reference: matches from one annotation run at the same time here too.
			auto &annot = match.annotation();
			auto &sound = annot->sound();
			if (!sound) return;

			auto *target = match.reference_target();
			if (!target) target = match.get(1);
			double t1 = target->start_time, t2 = target->end_time, tmid = 0.5 * (t1 + t2);

			double c_lo = m_max_freq1, c_hi = m_max_freq2;
			if (override_enabled())
			{
				auto value = annot->get_property_value(m_override_category);
				if (!value.empty())
				{
					auto it = m_override_levels.find(value);
					if (it != m_override_levels.end())
					{
						if (it->second.max_freq_low  > 0) c_lo = it->second.max_freq_low;
						if (it->second.max_freq_high > 0) c_hi = it->second.max_freq_high;
					}
				}
			}

			e.cands = build_intrinsic_candidates(sound.get(), channel(), m_nformant, m_win_size,
			                                     t1, t2, tmid, c_lo, c_hi, m_freq_step,
			                                     m_lpc_order1, m_lpc_order2, w);
			if (e.cands.empty()) return;

			double best = (std::numeric_limits<double>::max)();
			for (int k = 0; k < (int)e.cands.size(); ++k)
				if (e.cands[k].score.badness < best) { best = e.cands[k].score.badness; e.sel = k; }

			if (!m_label_property.empty())
			{
				e.vowel = std::string(annot->get_property_value(m_label_property).data());
			}
			else
			{
				auto *lt = (m_label_target >= 1) ? match.get(m_label_target) : target;
				e.vowel = lt ? std::string(lt->value.data()) : std::string();
			}
			e.speaker = m_speaker_property.empty()
			          ? std::string(annot->path().data())
			          : std::string(annot->get_property_value(m_speaker_property).data());
			e.ok = (e.sel >= 0);
		}
		catch (...) { e.ok = false; }
	});

	// ---- EM: pooled cell centres, re-selection ----
	const int em_iters = 3;
	const double kappa = 2.0, kappa2 = 2.0; // shrinkage toward vowel- and speaker-level pools (helps sparse cells)
	auto key = [](const Entry &e) { return e.speaker + "\x1f" + e.vowel; };
	auto median = [](std::vector<double> v) -> double {
		if (v.empty()) return std::nan("");
		auto m = v.begin() + v.size() / 2;
		std::nth_element(v.begin(), m, v.end());
		double x = *m;
		if (v.size() % 2 == 0) x = 0.5 * (x + *std::max_element(v.begin(), m));
		return x;
	};

	for (int it = 0; it < em_iters; ++it)
	{
		std::map<std::string, std::array<std::vector<double>, 3>> cellv, vowv, spkv;
		for (int i = 0; i < count; ++i)
		{
			auto &e = entries[i];
			if (!e.ok) continue;
			const auto &c = e.cands[e.sel];
			for (int k = 0; k < 3; ++k)
			{
				double f = c.formants[k];
				if (std::isnan(f)) continue;
				cellv[key(e)][k].push_back(f);
				vowv[e.vowel][k].push_back(f);
				spkv[e.speaker][k].push_back(f);
			}
		}

		for (int i = 0; i < count; ++i)
		{
			auto &e = entries[i];
			if (!e.ok) continue;
			double mu[3];
			for (int k = 0; k < 3; ++k)
			{
				auto &cv = cellv[key(e)][k];
				double mc = median(cv), mv = median(vowv[e.vowel][k]), ms = median(spkv[e.speaker][k]);
				double n = (double)cv.size(), num = 0, den = 0;
				if (!std::isnan(mc)) { num += n * mc;      den += n; }
				if (!std::isnan(mv)) { num += kappa * mv;   den += kappa; }
				if (!std::isnan(ms)) { num += kappa2 * ms;  den += kappa2; }
				mu[k] = den > 0 ? num / den : std::nan("");
			}

			double best = (std::numeric_limits<double>::max)();
			int bi = e.sel;
			for (int c = 0; c < (int)e.cands.size(); ++c)
			{
				double b = e.cands[c].score.badness;
				for (int k = 0; k < 3; ++k)
				{
					double f = e.cands[c].formants[k];
					if (!std::isnan(f) && !std::isnan(mu[k]))
						b += m_lambda_s * std::abs(hertz_to_erb(f) - hertz_to_erb(mu[k]));
				}
				if (b < best) { best = b; bi = c; }
			}
			e.sel = bi;
		}
	}

	// ---- Final fill: measure each match with its selected parameters ----
	pass(count, [&](intptr_t i) {
		auto &match = *matches[i];
		auto &e = entries[i];
		if (!e.ok) { fill_missing(match); return; }
		try
		{
			const auto &win = e.cands[e.sel];
			measure_match(match, win.ceiling, win.lpc_order);
		}
		catch (...) { fill_missing(match); }
	});

	query_progress(Stage::Measuring, progress_total, progress_total);
}

std::pair<double,double> FormantQuery::automatic_range(const Annotation &annot) const
{
	double low = m_max_freq1, high = m_max_freq2;
	if (override_enabled())
	{
		auto value = annot.get_property_value(m_override_category);
		if (!value.empty())
		{
			auto it = m_override_levels.find(value);
			if (it != m_override_levels.end())
			{
				if (it->second.max_freq_low  > 0) low = it->second.max_freq_low;
				if (it->second.max_freq_high > 0) high = it->second.max_freq_high;
			}
		}
	}
	return { low, high };
}

void FormantQuery::check_range_edges(const Array<AutoMatch> &matches)
{
	std::vector<RangeEdgeReport> files;
	std::map<const Annotation *, size_t> index;

	for (auto &match : matches)
	{
		// The selected maximum frequency is the first of the two trailing values (Max freq, LPC order), which are
		// followed by the time of the first point with the Step method.
		auto &meas = match->measurements;
		size_t offset = (m_method == Method::Step) ? 3 : 2;
		if (meas.size() < offset) continue;
		double ceiling = meas[meas.size() - offset];
		if (!std::isfinite(ceiling) || ceiling <= 0) continue; // not measured

		auto *annot = match->annotation().get();
		auto it = index.find(annot);
		if (it == index.end())
		{
			auto [low, high] = automatic_range(*annot);
			speech::FastTrackSettings fs;
			fs.lowest_ceiling = low;
			fs.highest_ceiling = high;
			fs.nsteps = m_ft_steps;
			auto ceilings = fs.ceilings();
			RangeEdgeReport r;
			r.file = annot->browser_label();
			r.lowest = ceilings.front();
			r.highest = ceilings.back();
			it = index.emplace(annot, files.size()).first;
			files.push_back(std::move(r));
		}
		auto &r = files[it->second];
		r.matches++;
		if (std::abs(ceiling - r.lowest) < 0.5) r.at_lowest++;
		else if (std::abs(ceiling - r.highest) < 0.5) r.at_highest++;
	}

	for (auto &r : files)
	{
		if (r.matches < range_edge_min_matches) continue;
		double threshold = range_edge_min_share * double(r.matches);
		if (double(r.at_lowest) >= threshold || double(r.at_highest) >= threshold) {
			m_range_edges.push_back(std::move(r));
		}
	}
	// Worst files first.
	auto share = [](const RangeEdgeReport &r) { return double(std::max(r.at_lowest, r.at_highest)) / double(r.matches); };
	std::stable_sort(m_range_edges.begin(), m_range_edges.end(),
	                 [&](const RangeEdgeReport &a, const RangeEdgeReport &b) { return share(a) > share(b); });
}

void FormantQuery::fill_missing(QueryMatch &match) const
{
	if (m_method == Method::Step) {
		fill_missing_step(match, m_step, fields_per_point(), step_tail_count());
	}
	else {
		match.measurements.assign(field_count(), std::nan(""));
	}
}

Handle<Query> FormantQuery::copy() const
{
	auto c = Handle<FormantQuery>::make(this->parent(), String());

	// Copy base class fields
	c->m_constraints = m_constraints;
	c->m_metaconstraints = m_metaconstraints;
	c->selected_annotations = selected_annotations;
	c->m_label = m_label;
	c->m_context = m_context;
	c->m_context_length = m_context_length;
	c->m_ref_constraint = m_ref_constraint;
	c->m_include_duration = m_include_duration;
	c->m_duration_in_ms = m_duration_in_ms;

	// Copy formant-specific fields
	c->m_method = m_method;
	c->m_points = m_points;
	c->m_step = m_step;
	c->m_nformant = m_nformant;
	c->m_win_size = m_win_size;
	c->m_max_bandwidth = m_max_bandwidth;
	c->m_max_freq = m_max_freq;
	c->m_lpc_order = m_lpc_order;
	c->m_automatic = m_automatic;
	c->m_auto_method = m_auto_method;
	c->m_consensus = m_consensus;
	c->m_speaker_property = m_speaker_property;
	c->m_label_property = m_label_property;
	c->m_label_target = m_label_target;
	c->m_lambda_s = m_lambda_s;
	c->m_max_freq1 = m_max_freq1;
	c->m_max_freq2 = m_max_freq2;
	c->m_freq_step = m_freq_step;
	c->m_lpc_order1 = m_lpc_order1;
	c->m_lpc_order2 = m_lpc_order2;
	c->m_ft_steps = m_ft_steps;
	c->m_ft_coeffs = m_ft_coeffs;
	c->m_ft_smooth = m_ft_smooth;
	c->m_series = m_series;
	c->m_average = m_average;
	c->m_initial_layout = m_initial_layout;
	c->m_bandwidth = m_bandwidth;
	c->m_erb = m_erb;
	c->m_bark = m_bark;
	c->m_output_time = m_output_time;
	c->m_override_category = m_override_category;
	c->m_override_levels = m_override_levels;
	c->m_show_params = m_show_params;
	c->m_content_modified = true;

	return c;
}

// ── XML serialization ────────────────────────────────────────────────────────

void FormantQuery::load()
{
	xml_document doc;
	xml_node root;
	using str = std::string_view;

	try {
		root = read_xml(doc, m_path);
	}
	catch (...) {
		throw error("Cannot open formant query \"%\"", m_path);
	}

	if (root.name() != str("Phonometrica")) {
		throw error("Invalid XML root in %", m_path);
	}

	auto attr = root.attribute("label");
	if (attr) {
		set_label(attr.value(), false);
	}
	else {
		set_label(filesystem::base_name(m_path), false);
	}

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Metadata"))
		{
			metadata_from_xml(node);
		}
		else if (node.name() == str("MetaConstraints"))
		{
			parse_metaconstraints_from_xml(node);
		}
		else if (node.name() == str("Constraints"))
		{
			parse_constraints_from_xml(node);
		}
		else if (node.name() == str("Options"))
		{
			parse_options_from_xml(node);
		}
		else if (node.name() == str("FormantSettings"))
		{
			// Files written before Fast Track was added and without an AutoMethod entry used the intrinsic method,
			// which was the default then: keep it for them, so that their results do not change.
			m_auto_method = AutoMethod::Intrinsic;

			// Parse formant-specific settings
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("Method"))
				{
					auto val = str(child.text().get());
					if (val == "npoint") m_method = Method::NPoint;
					else if (val == "step") m_method = Method::Step;
					else m_method = Method::Midpoint;
				}
				else if (child.name() == str("Step"))
				{
					m_step = child.text().as_double(m_step);
					if (m_step <= 0) m_step = 0.005;
				}
				else if (child.name() == str("Points"))
				{
					m_points.clear();
					auto text = String(child.text().get());
					auto parts = text.split(" ");
					for (auto &p : parts)
					{
						bool ok;
						double v = p.to_float(&ok);
						if (ok) m_points.append(v);
					}
				}
				else if (child.name() == str("Nformant"))
				{
					m_nformant = child.text().as_int(m_nformant);
				}
				else if (child.name() == str("WindowSize"))
				{
					m_win_size = child.text().as_double(m_win_size);
				}
				else if (child.name() == str("MaxBandwidth"))
				{
					m_max_bandwidth = child.text().as_double(m_max_bandwidth);
				}
				else if (child.name() == str("Automatic"))
				{
					m_automatic = child.text().as_bool(m_automatic);
				}
				else if (child.name() == str("AutoMethod"))
				{
					auto val = str(child.text().get());
					if (val == "weenink") m_auto_method = AutoMethod::Weenink;
					else if (val == "fasttrack") m_auto_method = AutoMethod::FastTrack;
					else m_auto_method = AutoMethod::Intrinsic;
				}
				else if (child.name() == str("FastTrackSteps"))
				{
					m_ft_steps = std::max(2, child.text().as_int(m_ft_steps));
				}
				else if (child.name() == str("FastTrackCoefficients"))
				{
					m_ft_coeffs = std::max(0, child.text().as_int(m_ft_coeffs));
				}
				else if (child.name() == str("FastTrackSmooth"))
				{
					m_ft_smooth = child.text().as_bool(m_ft_smooth);
				}
				else if (child.name() == str("Consensus"))
				{
					m_consensus = child.text().as_bool(m_consensus);
				}
				else if (child.name() == str("SpeakerProperty"))
				{
					m_speaker_property = child.text().get();
				}
				else if (child.name() == str("LabelProperty"))
				{
					m_label_property = child.text().get();
				}
				else if (child.name() == str("LabelTarget"))
				{
					m_label_target = child.text().as_int(m_label_target);
				}
				else if (child.name() == str("LambdaS"))
				{
					m_lambda_s = child.text().as_double(m_lambda_s);
				}
				else if (child.name() == str("MaxFrequency"))
				{
					m_max_freq = child.text().as_double(m_max_freq);
				}
				else if (child.name() == str("LpcOrder"))
				{
					m_lpc_order = child.text().as_int(m_lpc_order);
				}
				else if (child.name() == str("MaxFreqLow"))
				{
					m_max_freq1 = child.text().as_double(m_max_freq1);
				}
				else if (child.name() == str("MaxFreqHigh"))
				{
					m_max_freq2 = child.text().as_double(m_max_freq2);
				}
				else if (child.name() == str("FreqStep"))
				{
					m_freq_step = child.text().as_double(m_freq_step);
				}
				else if (child.name() == str("LpcOrderLow"))
				{
					m_lpc_order1 = child.text().as_int(m_lpc_order1);
				}
				else if (child.name() == str("LpcOrderHigh"))
				{
					m_lpc_order2 = child.text().as_int(m_lpc_order2);
				}
				else if (child.name() == str("Series"))
				{
					m_series = child.text().as_bool(m_series);
				}
				else if (child.name() == str("NPointAverage"))
				{
					m_average = child.text().as_bool(m_average);
				}
				else if (child.name() == str("Layout"))
				{
					auto val = str(child.text().get());
					m_initial_layout = (val == "long") ? Concordance::Layout::Long : Concordance::Layout::Wide;
				}
				else if (child.name() == str("Bandwidth"))
				{
					m_bandwidth = child.text().as_bool(m_bandwidth);
				}
				else if (child.name() == str("ERB"))
				{
					m_erb = child.text().as_bool(m_erb);
				}
				else if (child.name() == str("Bark"))
				{
					m_bark = child.text().as_bool(m_bark);
				}
				else if (child.name() == str("OutputTime"))
				{
					m_output_time = child.text().as_bool(m_output_time);
				}
			}
		}
		else if (node.name() == str("ParameterOverride"))
		{
			auto cat_attr = node.attribute("category");
			if (cat_attr) {
				m_override_category = String(cat_attr.value());
			}
			auto show_attr = node.attribute("show");
			if (show_attr) {
				m_show_params = show_attr.as_bool(m_show_params);
			}
			m_override_levels.clear();
			for (auto level = node.first_child(); level; level = level.next_sibling())
			{
				if (level.name() != str("Level")) continue;
				auto val_attr = level.attribute("value");
				if (!val_attr) continue;
				String value(val_attr.value());
				LevelOverride ov;
				for (auto param = level.first_child(); param; param = param.next_sibling())
				{
					if (param.name() != str("Param")) continue;
					auto name_attr = param.attribute("name");
					if (!name_attr) continue;
					std::string_view name = name_attr.value();
					double v = param.text().as_double(0);
					if      (name == "MaxFrequency") ov.max_freq      = v;
					else if (name == "MaxFreqLow")   ov.max_freq_low  = v;
					else if (name == "MaxFreqHigh")  ov.max_freq_high = v;
				}
				m_override_levels[value] = ov;
			}
		}
	}

	m_loaded = true;
}

void FormantQuery::write()
{
	xml_document doc;

	auto root = doc.append_child("Phonometrica");
	root.append_attribute("class").set_value("FormantQuery");
	root.append_attribute("label").set_value(m_label.data());

	auto metadata_node = root.append_child("Metadata");
	metadata_to_xml(metadata_node);

	// MetaConstraints (reuse base class pattern)
	auto meta_node = root.append_child("MetaConstraints");
	auto file_sel_node = meta_node.append_child("FileSelection");
	for (auto &file : selected_annotations) {
		add_data_node(file_sel_node, "File", file->path());
	}
	for (auto &mc : m_metaconstraints) {
		mc->to_xml(meta_node);
	}

	// Options (context)
	auto option_node = root.append_child("Options");
	auto ctx_node = option_node.append_child("Context");
	auto type_attr = ctx_node.append_attribute("type");
	ctx_node.append_attribute("ref").set_value(m_ref_constraint);
	switch (m_context)
	{
		case Context::Labels:
		{
			type_attr.set_value("labels");
		} break;
		case Context::KWIC:
		{
			type_attr.set_value("kwic");
			ctx_node.append_attribute("length").set_value(m_context_length);
		} break;
		case Context::WithinEvent:
		{
			type_attr.set_value("event");
		} break;
		default:
			type_attr.set_value("none");
	}

	if (m_include_duration) {
		auto dur_node = option_node.append_child("Duration");
		dur_node.append_attribute("enabled").set_value(true);
		dur_node.append_attribute("unit").set_value(m_duration_in_ms ? "ms" : "s");
	}

	// Constraints
	auto data_node = root.append_child("Constraints");
	for (auto &constraint : m_constraints) {
		constraint.to_xml(data_node);
	}

	// Formant settings
	auto fs_node = root.append_child("FormantSettings");
	{
		const char *method_name = "midpoint";
		if (m_method == Method::NPoint) method_name = "npoint";
		else if (m_method == Method::Step) method_name = "step";
		add_data_node(fs_node, "Method", method_name);
		if (m_method == Method::Step) {
			add_data_node(fs_node, "Step", String::format("%.6g", m_step));
		}
	}

	if (m_method == Method::NPoint && !m_points.empty())
	{
		String pts;
		for (intptr_t i = 0; i < m_points.size(); i++)
		{
			if (i > 0) pts.append(' ');
			pts.append(String::format("%.1f", m_points[i]));
		}
		add_data_node(fs_node, "Points", pts);
		add_data_node(fs_node, "Series", String::convert(m_series));
		add_data_node(fs_node, "NPointAverage", String::convert(m_average));
		add_data_node(fs_node, "Layout", m_initial_layout == Concordance::Layout::Long ? "long" : "wide");
	}

	add_data_node(fs_node, "Nformant", String::convert((intptr_t)m_nformant));
	add_data_node(fs_node, "WindowSize", String::format("%.4f", m_win_size));
	add_data_node(fs_node, "MaxBandwidth", String::format("%.1f", m_max_bandwidth));
	add_data_node(fs_node, "Automatic", String::convert(m_automatic));

	if (m_automatic)
	{
		const char *auto_method = "intrinsic";
		if (m_auto_method == AutoMethod::Weenink) auto_method = "weenink";
		else if (m_auto_method == AutoMethod::FastTrack) auto_method = "fasttrack";
		add_data_node(fs_node, "AutoMethod", auto_method);
		if (m_auto_method == AutoMethod::FastTrack)
		{
			add_data_node(fs_node, "FastTrackSteps", String::convert((intptr_t)m_ft_steps));
			add_data_node(fs_node, "FastTrackCoefficients", String::convert((intptr_t)m_ft_coeffs));
			add_data_node(fs_node, "FastTrackSmooth", String::convert(m_ft_smooth));
		}
		add_data_node(fs_node, "Consensus", m_consensus ? "true" : "false");
		if (!m_speaker_property.empty()) add_data_node(fs_node, "SpeakerProperty", m_speaker_property);
		if (!m_label_property.empty()) add_data_node(fs_node, "LabelProperty", m_label_property);
		add_data_node(fs_node, "LabelTarget", String::format("%d", m_label_target));
		add_data_node(fs_node, "LambdaS", String::format("%.3f", m_lambda_s));
		add_data_node(fs_node, "MaxFreqLow", String::format("%.1f", m_max_freq1));
		add_data_node(fs_node, "MaxFreqHigh", String::format("%.1f", m_max_freq2));
		add_data_node(fs_node, "FreqStep", String::format("%.1f", m_freq_step));
		add_data_node(fs_node, "LpcOrderLow", String::convert((intptr_t)m_lpc_order1));
		add_data_node(fs_node, "LpcOrderHigh", String::convert((intptr_t)m_lpc_order2));
	}
	else
	{
		add_data_node(fs_node, "MaxFrequency", String::format("%.1f", m_max_freq));
		add_data_node(fs_node, "LpcOrder", String::convert((intptr_t)m_lpc_order));
	}

	add_data_node(fs_node, "Bandwidth", String::convert(m_bandwidth));
	add_data_node(fs_node, "ERB", String::convert(m_erb));
	add_data_node(fs_node, "Bark", String::convert(m_bark));
	add_data_node(fs_node, "OutputTime", String::convert(m_output_time));

	// Per-file parameter override
	if (override_enabled())
	{
		auto ov_node = root.append_child("ParameterOverride");
		ov_node.append_attribute("category").set_value(m_override_category.data());
		ov_node.append_attribute("show").set_value(m_show_params ? "true" : "false");
		for (auto &entry : m_override_levels)
		{
			auto level_node = ov_node.append_child("Level");
			level_node.append_attribute("value").set_value(entry.first.data());
			auto emit_param = [&](const char *name, double v) {
				if (v > 0) {
					auto p = level_node.append_child("Param");
					p.append_attribute("name").set_value(name);
					p.text().set(String::format("%.1f", v).data());
				}
			};
			emit_param("MaxFrequency",  entry.second.max_freq);
			emit_param("MaxFreqLow",    entry.second.max_freq_low);
			emit_param("MaxFreqHigh",   entry.second.max_freq_high);
		}
	}

	write_xml(doc, m_path);
}

} // namespace phonometrica
