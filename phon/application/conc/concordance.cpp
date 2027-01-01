// Phonometrica — implementation of concordance.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <cmath>
#include <algorithm>
#include <iterator>
#include <numeric>
#include <set>
#include <unordered_set>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/protocol_apply.hpp>
#include <phon/speech/speech_utils.hpp>
#include <phon/utils/xlsx.hpp>
#include <phon/utils/xml.hpp>

namespace phonometrica {

static constexpr const char *EVENT_SEPARATOR = " ";
// file, layer, start time, end time
static const int FILE_INFO_COLUMN_COUNT = 4;
// Global counter for unique default concordance names.
static int s_concordance_id = 0;

int Concordance::next_id() { return ++s_concordance_id; }

// The same measurement points, in percent (files written before version 1.0 round them to one decimal).
static bool same_measurement_points(const Array<double> &a, const Array<double> &b)
{
	return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](double x, double y) { return std::abs(x - y) < 0.05; });
}


Concordance::Concordance(Directory *parent, const String &path) :
		DataTable(parent, path)
{
	preload();
}

Concordance::Concordance(intptr_t target_count, Context ctx, intptr_t context_length, Array <AutoMatch> matches, Directory *parent, const String &path) :
		DataTable(parent, path), m_matches(std::move(matches))
{
	m_target_count = (int) target_count;
	m_context_type = ctx;
	m_context_length = (int) context_length;
	m_context.reserve(m_matches.size());
	find_context();
	m_loaded = true;
	m_content_modified = true; // New concordance — prompt to save on close.
}

Concordance::Concordance(const Concordance &other) :
		DataTable(other.parent(), String())
{
	m_target_count = other.m_target_count;
	m_context_type = other.m_context_type;
	m_context_length = other.m_context_length;
	m_extra_headers = other.m_extra_headers;
	m_measurement_points = other.m_measurement_points;
	m_base_headers = other.m_base_headers;
	m_has_average = other.m_has_average;
	m_has_series = other.m_has_series;
	m_measurement_step = other.m_measurement_step;
	m_row_offsets = other.m_row_offsets;
	m_layout = other.m_layout;

	m_nformant = other.m_nformant;
	m_has_bandwidth = other.m_has_bandwidth;
	m_has_erb = other.m_has_erb;
	m_has_bark = other.m_has_bark;
	m_has_auto_params = other.m_has_auto_params;
	m_has_per_match_max_freq = other.m_has_per_match_max_freq;
	m_per_match_max_freq_available = other.m_per_match_max_freq_available;
	m_has_per_match_pitch_range = other.m_has_per_match_pitch_range;
	m_per_match_pitch_range_available = other.m_per_match_pitch_range_available;
	m_header_aliases = other.m_header_aliases;
	m_unit_overrides = other.m_unit_overrides;

	m_is_pitch = other.m_is_pitch;
	m_has_semitones = other.m_has_semitones;
	m_semitone_ref = other.m_semitone_ref;
	m_has_pitch_erb = other.m_has_pitch_erb;

	m_is_intensity = other.m_is_intensity;

	m_is_spectral_moments = other.m_is_spectral_moments;
	m_sm_cog = other.m_sm_cog;
	m_sm_spread = other.m_sm_spread;
	m_sm_skewness = other.m_sm_skewness;
	m_sm_kurtosis = other.m_sm_kurtosis;
	m_sm_flatness = other.m_sm_flatness;
	m_sm_flatness_linear = other.m_sm_flatness_linear;

	m_is_voice_quality      = other.m_is_voice_quality;
	m_vq_num_pulses         = other.m_vq_num_pulses;
	m_vq_voicing            = other.m_vq_voicing;
	m_vq_mean_period        = other.m_vq_mean_period;
	m_vq_mean_f0            = other.m_vq_mean_f0;
	m_vq_jitter_local       = other.m_vq_jitter_local;
	m_vq_jitter_local_abs   = other.m_vq_jitter_local_abs;
	m_vq_jitter_rap         = other.m_vq_jitter_rap;
	m_vq_jitter_ppq5        = other.m_vq_jitter_ppq5;
	m_vq_jitter_ddp         = other.m_vq_jitter_ddp;
	m_vq_shimmer_local      = other.m_vq_shimmer_local;
	m_vq_shimmer_local_db   = other.m_vq_shimmer_local_db;
	m_vq_shimmer_apq3       = other.m_vq_shimmer_apq3;
	m_vq_shimmer_apq5       = other.m_vq_shimmer_apq5;
	m_vq_shimmer_apq11      = other.m_vq_shimmer_apq11;
	m_vq_hnr                = other.m_vq_hnr;
	m_vq_h1h2               = other.m_vq_h1h2;
	m_vq_h1h2_corrected     = other.m_vq_h1h2_corrected;

	m_has_duration = other.m_has_duration;
	m_duration_in_ms = other.m_duration_in_ms;
	m_highlight_targets = other.m_highlight_targets;

	m_has_time = other.m_has_time;

	m_aux_columns = other.m_aux_columns;
	m_aux_pitch_st = other.m_aux_pitch_st;
	m_aux_pitch_erb = other.m_aux_pitch_erb;
	m_aux_formant_erb = other.m_aux_formant_erb;
	m_aux_formant_bark = other.m_aux_formant_bark;

	m_label = other.m_label;

	m_matches.reserve(other.m_matches.size());

	for (auto &m : other.m_matches) {
		m_matches.append(std::make_unique<QueryMatch>(*m));
	}

	m_context = other.m_context;

	m_loaded = true;
	m_content_modified = true;
}

bool Concordance::empty() const
{
	return m_matches.empty();
}

// ── Formant metadata ─────────────────────────────────────────────────────────

void Concordance::set_formant_meta(int nformant, bool bandwidth, bool erb, bool bark, bool auto_params)
{
	m_nformant = nformant;
	m_has_bandwidth = bandwidth;
	m_has_erb = erb;
	m_has_bark = bark;
	m_has_auto_params = auto_params;
	// Caller (FormantQuery::execute) sets m_has_per_match_max_freq and the
	// availability flag explicitly after this call. Reset here so a re-used
	// Concordance doesn't carry stale state.
	m_has_per_match_max_freq = false;
	m_per_match_max_freq_available = false;
}

void Concordance::set_has_erb(bool b)
{
	if (m_has_erb == b) return;
	m_has_erb = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_has_bark(bool b)
{
	if (m_has_bark == b) return;
	m_has_bark = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_has_per_match_max_freq(bool b)
{
	if (m_has_per_match_max_freq == b) return;
	m_has_per_match_max_freq = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_has_per_match_pitch_range(bool b)
{
	if (m_has_per_match_pitch_range == b) return;
	m_has_per_match_pitch_range = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_pitch_meta(bool semitones, double st_ref, bool erb)
{
	m_is_pitch = true;
	m_has_semitones = semitones;
	m_semitone_ref = st_ref;
	m_has_pitch_erb = erb;
	// Caller (PitchQuery::execute) sets m_has_per_match_pitch_range and the
	// availability flag explicitly after this call. Reset here so a re-used
	// Concordance doesn't carry stale state.
	m_has_per_match_pitch_range = false;
	m_per_match_pitch_range_available = false;
}

void Concordance::set_has_semitones(bool b)
{
	if (m_has_semitones == b) return;
	m_has_semitones = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_has_pitch_erb(bool b)
{
	if (m_has_pitch_erb == b) return;
	m_has_pitch_erb = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_has_time(bool b)
{
	if (m_has_time == b) return;
	m_has_time = b;
	rebuild_extra_headers();
	m_content_modified = true;
}

void Concordance::set_intensity_meta()
{
	m_is_intensity = true;
}

void Concordance::set_spectral_moments_meta(bool cog, bool spread, bool skewness, bool kurtosis, bool flatness,
                                            bool flatness_linear)
{
	m_is_spectral_moments = true;
	m_sm_cog = cog;
	m_sm_spread = spread;
	m_sm_skewness = skewness;
	m_sm_kurtosis = kurtosis;
	m_sm_flatness = flatness;
	m_sm_flatness_linear = flatness_linear;
}

void Concordance::set_voice_quality_meta(bool num_pulses, bool voicing, bool mean_period, bool mean_f0,
                                          bool jitter_local, bool jitter_local_abs,
                                          bool jitter_rap, bool jitter_ppq5, bool jitter_ddp,
                                          bool shimmer_local, bool shimmer_local_db,
                                          bool shimmer_apq3, bool shimmer_apq5, bool shimmer_apq11,
                                          bool hnr, bool h1h2, bool h1h2_corrected)
{
	m_is_voice_quality      = true;
	m_vq_num_pulses         = num_pulses;
	m_vq_voicing            = voicing;
	m_vq_mean_period        = mean_period;
	m_vq_mean_f0            = mean_f0;
	m_vq_jitter_local       = jitter_local;
	m_vq_jitter_local_abs   = jitter_local_abs;
	m_vq_jitter_rap         = jitter_rap;
	m_vq_jitter_ppq5        = jitter_ppq5;
	m_vq_jitter_ddp         = jitter_ddp;
	m_vq_shimmer_local      = shimmer_local;
	m_vq_shimmer_local_db   = shimmer_local_db;
	m_vq_shimmer_apq3       = shimmer_apq3;
	m_vq_shimmer_apq5       = shimmer_apq5;
	m_vq_shimmer_apq11      = shimmer_apq11;
	m_vq_hnr                = hnr;
	m_vq_h1h2               = h1h2;
	m_vq_h1h2_corrected     = h1h2_corrected;
}

int Concordance::stored_fields_per_point() const
{
	if (m_is_pitch || m_is_intensity) return 1;
	if (m_is_spectral_moments) {
		int n = 0;
		if (m_sm_cog) ++n;
		if (m_sm_spread) ++n;
		if (m_sm_skewness) ++n;
		if (m_sm_kurtosis) ++n;
		if (m_sm_flatness) ++n;
		return (n > 0) ? n : 4;
	}
	if (m_is_voice_quality) {
		int n = 0;
		if (m_vq_num_pulses)       ++n;
		if (m_vq_voicing)          ++n;
		if (m_vq_mean_period)      ++n;
		if (m_vq_mean_f0)          ++n;
		if (m_vq_jitter_local)     ++n;
		if (m_vq_jitter_local_abs) ++n;
		if (m_vq_jitter_rap)       ++n;
		if (m_vq_jitter_ppq5)      ++n;
		if (m_vq_jitter_ddp)       ++n;
		if (m_vq_shimmer_local)    ++n;
		if (m_vq_shimmer_local_db) ++n;
		if (m_vq_shimmer_apq3)     ++n;
		if (m_vq_shimmer_apq5)     ++n;
		if (m_vq_shimmer_apq11)    ++n;
		if (m_vq_hnr)              ++n;
		if (m_vq_h1h2)             ++n;
		if (m_vq_h1h2_corrected)   ++n;
		return (n > 0) ? n : 1;
	}
	return m_nformant + (m_has_bandwidth ? m_nformant : 0);
}

int Concordance::display_fields_per_point() const
{
	int sfpp = stored_fields_per_point();
	int n = sfpp;
	if (m_is_pitch)
	{
		if (m_has_semitones) n++;
		if (m_has_pitch_erb) n++;
	}
	else if (m_is_spectral_moments || m_is_intensity || m_is_voice_quality)
	{
		// No derived columns for spectral moments, intensity, or voice quality.
	}
	else
	{
		if (m_has_erb) n += sfpp;  // ERB of all stored columns (F + B)
		if (m_has_bark) n += sfpp; // Bark of all stored columns (F + B)
	}
	return n;
}

void Concordance::rebuild_extra_headers()
{
	m_extra_headers.clear();
	m_base_headers.clear();

	// The row index depends on the same metadata as the headers (fields per point, trailing columns).
	rebuild_row_index();

	if (m_is_spectral_moments)
	{
		// ── Spectral moments headers ─────────────────────────────────────
		auto emit_sm_group = [&](Array<String> &headers, const char *suffix)
		{
			if (m_sm_cog)      headers.append(String::format("COG%s", suffix));
			if (m_sm_spread)   headers.append(String::format("Spread%s", suffix));
			if (m_sm_skewness) headers.append(String::format("Skewness%s", suffix));
			if (m_sm_kurtosis) headers.append(String::format("Kurtosis%s", suffix));
			if (m_sm_flatness) headers.append(String::format("Flatness%s", suffix));
		};

		// Base headers: prefix with Time when enabled (long-mode: "Time" alongside "Time (normalized)")
		if (m_has_time) m_base_headers.append("Time");
		emit_sm_group(m_base_headers, "");

		if (!has_measurement_data())
		{
			// Midpoint: flat extra headers, optional single Time column first
			if (m_has_time) m_extra_headers.append("Time (s)");
			emit_sm_group(m_extra_headers, "");
		}
		else
		{
			if (m_has_series)
			{
				for (intptr_t p = 0; p < m_measurement_points.size(); p++)
				{
					char suffix[16];
					std::snprintf(suffix, sizeof(suffix), "(%d%%)", (int)m_measurement_points[p]);
					if (m_has_time) m_extra_headers.append(String::format("Time %s", suffix));
					emit_sm_group(m_extra_headers, suffix);
				}
			}
			if (m_has_average)
			{
				// No Time column for the average group: averaging across points has no single meaningful time.
				emit_sm_group(m_extra_headers, "(avg)");
			}
		}
		return;
	}

	if (m_is_voice_quality)
	{
		// ── Voice quality headers ────────────────────────────────────────
		// Always measured over the whole interval — no per-point variants,
		// no measurement-time column. Order matches speech::VoiceReport.
		auto emit_vq_group = [&](Array<String> &headers)
		{
			if (m_vq_num_pulses)       headers.append("Pulses");
			if (m_vq_voicing)          headers.append("Voicing(%)");
			if (m_vq_mean_period)      headers.append("Period(ms)");
			if (m_vq_mean_f0)          headers.append("F0(Hz)");
			if (m_vq_jitter_local)     headers.append("Jitter(%)");
			if (m_vq_jitter_local_abs) headers.append("Jitter(\xC2\xB5s)"); // µs
			if (m_vq_jitter_rap)       headers.append("RAP(%)");
			if (m_vq_jitter_ppq5)      headers.append("PPQ5(%)");
			if (m_vq_jitter_ddp)       headers.append("DDP(%)");
			if (m_vq_shimmer_local)    headers.append("Shimmer(%)");
			if (m_vq_shimmer_local_db) headers.append("Shimmer(dB)");
			if (m_vq_shimmer_apq3)     headers.append("APQ3(%)");
			if (m_vq_shimmer_apq5)     headers.append("APQ5(%)");
			if (m_vq_shimmer_apq11)    headers.append("APQ11(%)");
			if (m_vq_hnr)              headers.append("HNR(dB)");
			if (m_vq_h1h2)             headers.append("H1-H2(dB)");
			if (m_vq_h1h2_corrected)   headers.append("H1*-H2*(dB)");
		};

		emit_vq_group(m_base_headers);
		emit_vq_group(m_extra_headers);

		// Trailing per-match columns when a per-property F0-range override is active.
		// Must be emitted inside the VQ branch — the function returns immediately
		// after, so it never reaches any append further down.
		if (m_has_per_match_pitch_range) {
			m_extra_headers.append("Min pitch");
			m_extra_headers.append("Max pitch");
		}
		return;
	}

	if (m_is_intensity)
	{
		// ── Intensity headers ─────────────────────────────────────────────
		auto emit_intensity_group = [&](Array<String> &headers, const char *suffix)
		{
			headers.append(String::format("Intensity(dB)%s", suffix));
		};

		if (m_has_time) m_base_headers.append("Time");
		emit_intensity_group(m_base_headers, "");

		if (!has_measurement_data())
		{
			if (m_has_time) m_extra_headers.append("Time (s)");
			emit_intensity_group(m_extra_headers, "");
		}
		else
		{
			if (m_has_series)
			{
				for (intptr_t p = 0; p < m_measurement_points.size(); p++)
				{
					char suffix[16];
					std::snprintf(suffix, sizeof(suffix), "(%d%%)", (int)m_measurement_points[p]);
					if (m_has_time) m_extra_headers.append(String::format("Time %s", suffix));
					emit_intensity_group(m_extra_headers, suffix);
				}
			}
			if (m_has_average)
			{
				emit_intensity_group(m_extra_headers, "(avg)");
			}
		}
		return;
	}

	if (m_is_pitch)
	{
		// ── Pitch headers ────────────────────────────────────────────────
		auto emit_pitch_group = [&](Array<String> &headers, const char *suffix)
		{
			headers.append(String::format("F0%s", suffix));
			if (m_has_semitones)
				headers.append(String::format("F0(st)%s", suffix));
			if (m_has_pitch_erb)
				headers.append(String::format("F0(ERB)%s", suffix));
		};

		// Base headers (for long mode): un-suffixed
		if (m_has_time) m_base_headers.append("Time");
		emit_pitch_group(m_base_headers, "");

		if (!has_measurement_data())
		{
			// Midpoint: flat extra headers
			if (m_has_time) m_extra_headers.append("Time (s)");
			emit_pitch_group(m_extra_headers, "");
		}
		else
		{
			if (m_has_series)
			{
				for (intptr_t p = 0; p < m_measurement_points.size(); p++)
				{
					char suffix[16];
					std::snprintf(suffix, sizeof(suffix), "(%d%%)", (int)m_measurement_points[p]);
					if (m_has_time) m_extra_headers.append(String::format("Time %s", suffix));
					emit_pitch_group(m_extra_headers, suffix);
				}
			}
			if (m_has_average)
			{
				emit_pitch_group(m_extra_headers, "(avg)");
			}
		}

		// Trailing per-match columns when a per-property pitch-range override is active.
		// Must be emitted inside the pitch branch — the function returns immediately
		// after, so it never reaches the formant-section append below.
		if (m_has_per_match_pitch_range) {
			m_extra_headers.append("Min pitch");
			m_extra_headers.append("Max pitch");
		}
		return;
	}

	// ── Formant headers ──────────────────────────────────────────────────

	if (m_nformant == 0) return;

	auto emit_group = [&](Array<String> &headers, const char *suffix)
	{
		for (int i = 1; i <= m_nformant; i++)
			headers.append(String::format("F%d%s", i, suffix));
		if (m_has_bandwidth)
			for (int i = 1; i <= m_nformant; i++)
				headers.append(String::format("B%d%s", i, suffix));
		if (m_has_erb)
		{
			for (int i = 1; i <= m_nformant; i++)
				headers.append(String::format("E%d%s", i, suffix));
			if (m_has_bandwidth)
				for (int i = 1; i <= m_nformant; i++)
					headers.append(String::format("E(B%d)%s", i, suffix));
		}
		if (m_has_bark)
		{
			for (int i = 1; i <= m_nformant; i++)
				headers.append(String::format("z%d%s", i, suffix));
			if (m_has_bandwidth)
				for (int i = 1; i <= m_nformant; i++)
					headers.append(String::format("z(B%d)%s", i, suffix));
		}
	};

	// Base headers (for long mode): un-suffixed
	if (m_has_time) m_base_headers.append("Time");
	emit_group(m_base_headers, "");

	if (!has_measurement_data())
	{
		// Midpoint: flat extra headers (same as base, plus auto params)
		if (m_has_time) m_extra_headers.append("Time (s)");
		emit_group(m_extra_headers, "");
	}
	else
	{
		// NPoint wide headers
		if (m_has_series)
		{
			for (intptr_t p = 0; p < m_measurement_points.size(); p++)
			{
				char suffix[16];
				std::snprintf(suffix, sizeof(suffix), "(%d%%)", (int)m_measurement_points[p]);
				if (m_has_time) m_extra_headers.append(String::format("Time %s", suffix));
				emit_group(m_extra_headers, suffix);
			}
		}
		if (m_has_average)
		{
			// No Time column for the average group: averaging across points has no single meaningful time.
			emit_group(m_extra_headers, "(avg)");
		}
	}

	if (m_has_auto_params) {
		m_extra_headers.append("Max freq");
		m_extra_headers.append("LPC order");
	}
	else if (m_has_per_match_max_freq) {
		m_extra_headers.append("Max freq");
	}
}

void Concordance::set_measurement_info(Array<double> points, bool has_average)
{
	m_measurement_points = std::move(points);
	m_has_average = has_average;
}

void Concordance::set_measurement_step(double step)
{
	m_measurement_step = (step > 0) ? step : 0;
	if (is_step_series())
	{
		m_measurement_points.clear();
		m_has_series = true;
		m_has_average = false;
		m_layout = Layout::Long;
	}
	rebuild_row_index();
}

int Concordance::stored_tail_count() const
{
	return (m_has_auto_params ? 2 : 0)
	     + (m_per_match_max_freq_available ? 1 : 0)
	     + (m_per_match_pitch_range_available ? 2 : 0);
}

void Concordance::set_layout(Layout l)
{
	if (is_step_series()) l = Layout::Long;
	else if (!m_measurement_points.empty() && !m_has_series) l = Layout::Wide;
	m_layout = l;
	update_point_columns();
}

intptr_t Concordance::stored_point_count(const QueryMatch &match) const
{
	if (is_step_series())
	{
		// [n * sfpp point fields] [tail] [t0]
		auto size = (intptr_t) match.measurements.size();
		intptr_t sfpp = std::max(stored_fields_per_point(), 1);
		intptr_t n = (size - stored_tail_count() - 1) / sfpp;
		return std::max<intptr_t>(n, 0);
	}
	if (!m_measurement_points.empty()) {
		return m_measurement_points.size();
	}
	return 1;
}

intptr_t Concordance::point_count(intptr_t mi) const
{
	auto &match = *m_matches[mi];
	return match.points.empty() ? stored_point_count(match) : (intptr_t) match.points.size();
}

void Concordance::rebuild_row_index()
{
	m_row_offsets.clear();
	if (!has_measurement_data()) return;
	if (!is_step_series() && std::all_of(m_matches.begin(), m_matches.end(), [](auto &m) { return m->points.empty(); })) {
		return;
	}

	m_row_offsets.reserve(m_matches.size() + 1);
	intptr_t total = 0;
	for (intptr_t mi = 0; mi < m_matches.size(); mi++)
	{
		m_row_offsets.push_back(total);
		total += point_count(mi);
	}
	m_row_offsets.push_back(total);
}

intptr_t Concordance::long_row_count() const
{
	if (!has_measurement_data()) return m_matches.size();
	if (!m_row_offsets.empty()) return m_row_offsets.back();
	return m_matches.size() * m_measurement_points.size();
}

intptr_t Concordance::long_row_offset(intptr_t mi) const
{
	if (!has_measurement_data()) return mi;
	if (!m_row_offsets.empty()) return m_row_offsets[mi];
	return mi * (intptr_t) m_measurement_points.size();
}

intptr_t Concordance::long_row(intptr_t mi, intptr_t pi) const
{
	auto &points = m_matches[mi]->points;
	if (points.empty()) {
		return (pi >= 0 && pi < point_count(mi)) ? long_row_offset(mi) + pi : -1;
	}
	auto it = std::lower_bound(points.begin(), points.end(), pi);
	return (it != points.end() && *it == pi) ? long_row_offset(mi) + (it - points.begin()) : -1;
}

bool Concordance::has_point(intptr_t mi, intptr_t pi) const
{
	return m_matches[mi]->points.empty() || long_row(mi, pi) >= 0;
}

std::vector<int> Concordance::kept_points(intptr_t mi) const
{
	auto &match = *m_matches[mi];
	if (!match.points.empty()) return match.points;
	std::vector<int> all(size_t(stored_point_count(match)));
	std::iota(all.begin(), all.end(), 0);
	return all;
}

bool Concordance::same_points(intptr_t mi, const Concordance &other, intptr_t mj) const
{
	auto &a = *m_matches[mi], &b = *other.m_matches[mj];
	if (is_step_series() != other.is_step_series() || stored_point_count(a) != other.stored_point_count(b)) return false;
	if (is_step_series())
	{
		// Same step, same first point (both are rounded when they are saved).
		if (std::abs(m_measurement_step - other.m_measurement_step) > 1e-5 * m_measurement_step) return false;
		double t1 = point_time(mi, 0), t2 = other.point_time(mj, 0);
		return (std::isnan(t1) && std::isnan(t2)) || std::abs(t1 - t2) < 0.01 * m_measurement_step;
	}
	return same_measurement_points(m_measurement_points, other.m_measurement_points);
}

void Concordance::restrict_points(QueryMatch &match, std::vector<int> kept) const
{
	const intptr_t n = stored_point_count(match);
	const intptr_t sfpp = stored_fields_per_point();
	auto &meas = match.measurements;

	if ((intptr_t) kept.size() == n)
	{
		match.points.clear();
		return;
	}

	auto it = kept.begin();
	for (intptr_t p = 0; p < n; p++)
	{
		if (it != kept.end() && *it == p)
		{
			++it;
			continue;
		}
		for (intptr_t k = p * sfpp; k < (p + 1) * sfpp && k < (intptr_t) meas.size(); k++) {
			meas[k] = std::nan("");
		}
	}
	match.points = std::move(kept);
	update_average(match);
}

void Concordance::update_average(QueryMatch &match) const
{
	// The average can only be computed if the points are there too.
	if (!m_has_average || !m_has_series || is_step_series()) return;

	const intptr_t n = m_measurement_points.size();
	const intptr_t sfpp = stored_fields_per_point();
	auto &meas = match.measurements;
	if ((n + 1) * sfpp > (intptr_t) meas.size()) return;

	// As the queries do: a missing formant at one point makes the average missing; other measures skip missing points.
	const bool skip_missing = m_is_pitch || m_is_intensity || m_is_spectral_moments;
	for (intptr_t k = 0; k < sfpp; k++)
	{
		double sum = 0;
		intptr_t count = 0;
		for (intptr_t p = 0; p < n; p++)
		{
			if (!match.points.empty() && !std::binary_search(match.points.begin(), match.points.end(), int(p))) continue;
			double x = meas[p * sfpp + k];
			if (skip_missing && !std::isfinite(x)) continue;
			sum += x;
			count++;
		}
		meas[n * sfpp + k] = (count > 0) ? sum / double(count) : std::nan("");
	}
}

void Concordance::update_point_columns(intptr_t first_col)
{
	auto same = [](double a, double b) { return a == b || (std::isnan(a) && std::isnan(b)); };

	for (intptr_t c = first_col; c < m_aux_columns.size(); c++)
	{
		if (!std::as_const(m_aux_columns)[c].per_point) continue;
		auto &col = m_aux_columns[c];
		col.varies = false;
		for (intptr_t mi = 0; mi < m_matches.size() && !col.varies; mi++)
		{
			intptr_t first = long_row_offset(mi), last = first + point_count(mi);
			for (intptr_t r = first + 1; r < last && !col.varies; r++)
			{
				if (col.type == AuxColumnType::Text) col.varies = col.text_data[r] != col.text_data[first];
				else col.varies = !same(col.num_data[r], col.num_data[first]);
			}
		}
	}
}

String Concordance::point_suffix(intptr_t pi) const
{
	char suffix[16];
	std::snprintf(suffix, sizeof(suffix), "(%d%%)", (int) m_measurement_points[pi]);
	return String(suffix);
}

double Concordance::point_time(intptr_t mi, intptr_t pi) const
{
	auto &match = *m_matches[mi];
	if (is_step_series())
	{
		auto &meas = match.measurements;
		if (meas.empty()) return std::nan("");
		return meas.back() + double(pi) * m_measurement_step;
	}
	auto *ref = match.reference_target();
	if (!ref) ref = match.get(1);
	if (!ref || pi >= m_measurement_points.size()) return std::nan("");
	double pct = m_measurement_points[pi];
	return ref->start_time + (pct / 100.0) * (ref->end_time - ref->start_time);
}

// ── Column aliases ───────────────────────────────────────────────────────────

bool Concordance::has_column_named(const String &name, intptr_t except_col) const
{
	const intptr_t ncol = column_count();
	for (intptr_t j = 0; j < ncol; j++)
	{
		if (j == except_col) continue;
		if (get_header(j) == name || get_default_header(j) == name) {
			return true;
		}
	}

	// Measurement columns that only exist in the other layout, known by their default name `h` or its alias. The
	// column being renamed (`own`) can appear here too and must not clash with itself.
	if (has_measurement_data())
	{
		String own = (except_col >= 0 && except_col < ncol) ? get_default_header(except_col) : String();
		auto clash = [&](const String &h) {
			if (h == own) return false;
			if (h == name) return true;
			auto it = m_header_aliases.find(h);
			return it != m_header_aliases.end() && it->second == name;
		};
		if (clash("Step") || clash("Time (normalized)")) return true;
		for (auto &h : m_base_headers) if (clash(h)) return true;
		for (auto &h : m_extra_headers) if (clash(h)) return true;

		// Added columns with one value per point have one column per point in the wide layout.
		if (!is_step_series())
		{
			for (auto &col : m_aux_columns)
			{
				if (!col.per_point) continue;
				if (clash(col.header)) return true;
				for (intptr_t p = 0; p < m_measurement_points.size(); p++) {
					if (clash(col.header + point_suffix(p))) return true;
				}
			}
		}
	}

	return false;
}

void Concordance::set_header_alias(const String &default_header, const String &alias)
{
	// Find the column being renamed so that it is not compared with itself.
	intptr_t col = -1;
	for (intptr_t j = 0; j < column_count(); j++)
	{
		if (get_default_header(j) == default_header) { col = j; break; }
	}
	if (alias != default_header && has_column_named(alias, col)) {
		throw error("Cannot rename column \"%\": there is already a column named \"%\" in this concordance",
		            default_header, alias);
	}

	m_header_aliases[default_header] = alias;
	m_content_modified = true;
}

void Concordance::clear_header_alias(const String &default_header)
{
	m_header_aliases.erase(default_header);
	m_content_modified = true;
}

// ── Units ────────────────────────────────────────────────────────────────────

String Concordance::measurement_unit(const String &header) const
{
	std::string h(header.data(), (size_t) header.size());
	auto starts = [&](const char *p) { return h.rfind(p, 0) == 0; };
	// The content of the first parentheses, e.g. "%" in "Voicing(%)".
	auto in_parens = [&]() -> std::string {
		auto open = h.find('(');
		auto close = h.find(')', open);
		return (open == std::string::npos || close == std::string::npos) ? std::string() : h.substr(open + 1, close - open - 1);
	};

	if (h == "Time (normalized)" || h == "Step" || h == "LPC order") return String();
	if (starts("Time")) return "s";
	if (h == "Max freq" || h == "Min pitch" || h == "Max pitch") return "Hz";

	if (m_is_pitch)
	{
		if (starts("F0(st)")) return "st";
		if (starts("F0(ERB)")) return "ERB";
		if (starts("F0")) return "Hz";
		return String();
	}
	if (m_is_intensity)
		return starts("Intensity") ? String("dB") : String();
	if (m_is_spectral_moments)
	{
		if (starts("COG") || starts("Spread")) return "Hz";
		if (starts("Flatness")) return m_sm_flatness_linear ? String() : String("dB");
		return String();
	}
	if (m_is_voice_quality)
	{
		auto unit = in_parens();
		return unit.empty() ? String() : String(unit.c_str());
	}
	if (m_nformant > 0)
	{
		if (starts("E(B") || (h.size() > 1 && h[0] == 'E' && std::isdigit((unsigned char) h[1]))) return "ERB";
		if (starts("z(B") || (h.size() > 1 && h[0] == 'z' && std::isdigit((unsigned char) h[1]))) return "Bark";
		if (h.size() > 1 && (h[0] == 'F' || h[0] == 'B') && std::isdigit((unsigned char) h[1])) return "Hz";
	}
	return String();
}

String Concordance::aux_default_unit(intptr_t c, intptr_t k) const
{
	auto &col = m_aux_columns[c];
	k %= aux_base_width(c);
	switch (col.type)
	{
		case AuxColumnType::PitchHz:
			if (k == 0) return "Hz";
			return (m_aux_pitch_st && k == 1) ? String("st") : String("ERB");
		case AuxColumnType::FormantHz:
		case AuxColumnType::BandwidthHz:
			if (k == 0) return "Hz";
			return (m_aux_formant_erb && k == 1) ? String("ERB") : String("Bark");
		case AuxColumnType::IntensityDb:
			return "dB";
		default:
			return col.unit;
	}
}

String Concordance::default_unit(intptr_t j) const
{
	// The same walk as get_default_header().
	if (j < 0 || j >= column_count()) return String();
	const intptr_t col = j;
	if (j == 2 || j == 3) return "s";  // Start time, End time
	if (j < FILE_INFO_COLUMN_COUNT) return String();
	j -= FILE_INFO_COLUMN_COUNT;
	if (has_context()) j--;
	if (j < m_target_count) return String();
	j -= m_target_count;
	if (has_context())
	{
		if (j == 0) return String();
		j--;
	}
	if (m_has_duration)
	{
		if (j < m_target_count) return m_duration_in_ms ? "ms" : "s";
		j -= m_target_count;
	}
	auto eff = effective_extra_count();
	if (eff > 0)
	{
		if (j < eff)
			return measurement_unit(get_default_header(col));
		j -= eff;
	}
	for (intptr_t c = 0; c < m_aux_columns.size(); c++)
	{
		int dw = aux_col_display_width(c);
		if (j < dw) return aux_default_unit(c, j);
		j -= dw;
	}
	return String();
}

String Concordance::get_unit(intptr_t j) const
{
	auto it = m_unit_overrides.find(get_default_header(j));
	if (it != m_unit_overrides.end())
		return it->second;
	return default_unit(j);
}

ColumnOrigin Concordance::get_origin(intptr_t j) const
{
	intptr_t c = resolve_aux_column(j);
	return c >= 0 ? m_aux_columns[c].origin : ColumnOrigin();
}

void Concordance::set_origin(intptr_t j, const ColumnOrigin &origin)
{
	intptr_t c = resolve_aux_column(j);
	if (c < 0) return;
	m_aux_columns[c].origin = origin;
	m_content_modified = true;
}

void Concordance::set_unit(intptr_t j, const String &unit)
{
	if (j < 0 || j >= column_count() || get_unit(j) == unit) return;

	// Plain added and imported columns keep their unit themselves.
	intptr_t c = resolve_aux_column(j);
	if (c >= 0 && (m_aux_columns[c].type == AuxColumnType::Text || m_aux_columns[c].type == AuxColumnType::Numeric))
	{
		m_aux_columns[c].unit = unit;
		m_unit_overrides.erase(get_default_header(j));
	}
	else
	{
		auto key = get_default_header(j);
		if (unit == default_unit(j))
			m_unit_overrides.erase(key);
		else
			m_unit_overrides[key] = unit;
	}
	m_content_modified = true;
}

// ── Headers ──────────────────────────────────────────────────────────────────

String Concordance::get_default_header(intptr_t j) const
{
	// The logic of this function is the same as that of get_cell(). See comments there.
	if (j == 0) {
		return "File";
	}
	else if (j == 1) {
		return "Layer";
	}
	else if (j == 2) {
		return "Start time";
	}
	else if (j == 3) {
		return "End time";
	}
	else if (j == 4 && has_context()) {
		return "Left context";
	}

	j -= FILE_INFO_COLUMN_COUNT;
	if (has_context()) j--;

	// We are now ready to consume the match: j starts at 0.
	if (j < m_target_count)
	{
		if (m_target_count == 1) {
			return "Target";
		}
		else {
			return String::format("Target %d", (int) (j + 1));
		}
	}

	j -= m_target_count;
	if (has_context())
	{
		if (j == 0) {
			return "Right context";
		}
		j--;
	}

	// Duration columns
	if (m_has_duration)
	{
		if (j < m_target_count)
		{
			auto unit = m_duration_in_ms ? "ms" : "s";
			if (m_target_count == 1) {
				return String::format("Duration (%s)", unit);
			}
			return String::format("Duration %d (%s)", (int) (j + 1), unit);
		}
		j -= m_target_count;
	}

	// Extra columns (formant measurements, etc.) — layout-dependent
	auto eff = effective_extra_count();
	if (eff > 0)
	{
		if (j < eff)
		{
			if (m_layout == Layout::Long && has_measurement_data())
			{
				if (j == 0) return "Step";
				if (j == 1) return "Time (normalized)";
				intptr_t base_end = 2 + m_base_headers.size();
				if (j < base_end) return m_base_headers[j - 2];

				// Trailing per-match columns. The block order matches the rebuild path:
				//   1. auto-params block (Max freq + LPC order) OR Max freq alone
				//   2. pitch-range block (Min pitch + Max pitch)
				intptr_t tail_idx = j - base_end; // 0-based within tail
				intptr_t cursor = 0;
				if (m_has_auto_params) {
					if (tail_idx == cursor) return "Max freq";
					if (tail_idx == cursor + 1) return "LPC order";
					cursor += 2;
				}
				else if (m_has_per_match_max_freq) {
					if (tail_idx == cursor) return "Max freq";
					cursor += 1;
				}
				if (m_has_per_match_pitch_range) {
					if (tail_idx == cursor) return "Min pitch";
					if (tail_idx == cursor + 1) return "Max pitch";
				}
				return String();
			}
			else
			{
				return m_extra_headers[j];
			}
		}
		j -= eff;
	}

	// Auxiliary columns from merge
	if (!m_aux_columns.empty())
	{
		for (intptr_t c = 0; c < m_aux_columns.size(); c++)
		{
			int dw = aux_col_display_width(c);
			if (j < dw) {
				return aux_display_header(c, j);
			}
			j -= dw;
		}
	}

	// We are now ready to consume the properties.
	auto &props = property_columns();
	if (j < props.size()) {
		return props[j];
	}
	assert(j == props.size());

	return "Description";
}

String Concordance::get_header(intptr_t j) const
{
	String default_hdr = get_default_header(j);

	auto it = m_header_aliases.find(default_hdr);
	if (it != m_header_aliases.end()) {
		return it->second;
	}

	return default_hdr;
}

// ── Cell access ──────────────────────────────────────────────────────────────

/// Resolve a display column within a measurement group to a double value.
/// stored_base: offset into match.measurements for the start of this group.
/// within_group: 0-based index within the display fields for one point.
double Concordance::resolve_group_value(const std::vector<double> &meas, int stored_base, int within_group) const
{
	if (m_is_intensity)
	{
		// Intensity: 1 stored value (dB), no computed columns.
		intptr_t idx = stored_base + within_group;
		if (idx < (intptr_t)meas.size()) return meas[idx];
		return std::nan("");
	}

	if (m_is_spectral_moments)
	{
		// Spectral moments: N stored values (COG, Spread, Skewness, Kurtosis), no computed columns.
		intptr_t idx = stored_base + within_group;
		if (idx < (intptr_t)meas.size()) return meas[idx];
		return std::nan("");
	}

	if (m_is_voice_quality)
	{
		// Voice quality: N stored values (in display units), no computed columns.
		intptr_t idx = stored_base + within_group;
		if (idx < (intptr_t)meas.size()) return meas[idx];
		return std::nan("");
	}

	if (m_is_pitch)
	{
		// Pitch: 1 stored value (F0 in Hz), then optional semitones and ERB computed on the fly.
		if (within_group == 0)
		{
			// F0 in Hz — directly stored
			intptr_t idx = stored_base;
			if (idx < (intptr_t)meas.size()) return meas[idx];
			return std::nan("");
		}

		// Derived value: semitones or ERB
		intptr_t idx = stored_base;
		if (idx >= (intptr_t)meas.size()) return std::nan("");
		double f0 = meas[idx];
		if (!std::isfinite(f0) || f0 <= 0) return std::nan("");

		int derived = within_group - 1; // 0-based within derived columns
		if (m_has_semitones && derived == 0) {
			return speech::hertz_to_semitones(f0, m_semitone_ref);
		}
		// ERB is next (whether or not semitones is present)
		return speech::hertz_to_erb(f0);
	}

	// ── Formant path ─────────────────────────────────────────────────────
	int nf = m_nformant;
	int bw = m_has_bandwidth ? nf : 0;
	int sfpp = nf + bw;

	if (within_group < nf)
	{
		// Formant value — directly stored
		intptr_t idx = stored_base + within_group;
		if (idx < (intptr_t)meas.size()) return meas[idx];
		return std::nan("");
	}
	else if (within_group < nf + bw)
	{
		// Bandwidth value — directly stored
		intptr_t idx = stored_base + within_group;
		if (idx < (intptr_t)meas.size()) return meas[idx];
		return std::nan("");
	}
	else
	{
		// Derived value: ERB or Bark of any stored column (formant or bandwidth)
		int erb_count = m_has_erb ? sfpp : 0;
		int derived_offset = within_group - sfpp;

		int source_index; // 0-based index into stored columns (F1..Fn, B1..Bn)
		bool is_erb;

		if (derived_offset < erb_count) {
			// ERB
			source_index = derived_offset;
			is_erb = true;
		}
		else {
			// Bark
			source_index = derived_offset - erb_count;
			is_erb = false;
		}

		intptr_t f_idx = stored_base + source_index;
		if (f_idx >= (intptr_t)meas.size()) return std::nan("");
		double f = meas[f_idx];
		if (!std::isfinite(f)) return f;
		return is_erb ? speech::hertz_to_erb(f) : speech::hertz_to_bark(f);
	}
}

String Concordance::format_measurement(double val, int within_group) const
{
	if (std::isnan(val)) return "nan";

	int sfpp = stored_fields_per_point();

	// Read the global precision setting (0 = round to nearest Hz).
	int hz_dec = 0;
	try { hz_dec = Settings::get_int("display", "hz_decimals"); }
	catch (...) {}

	if (m_is_intensity)
	{
		// Intensity in dB — 1 decimal place
		return String::format("%.1f", val);
	}

	if (m_is_spectral_moments)
	{
		// COG and Spread in Hz — 1 decimal place; Skewness and Kurtosis — 4 decimal places; Flatness in dB — 2
		// decimal places, or as a ratio — 4 significant digits (voiced sounds have ratios well below 0.01). The stored columns are in the order of the m_sm_* flags (see rebuild_extra_headers()).
		int wg = 0;
		if (m_sm_cog)      { if (wg++ == within_group) return String::format("%.1f", val); }
		if (m_sm_spread)   { if (wg++ == within_group) return String::format("%.1f", val); }
		if (m_sm_skewness) { if (wg++ == within_group) return String::format("%.4f", val); }
		if (m_sm_kurtosis) { if (wg++ == within_group) return String::format("%.4f", val); }
		if (m_sm_flatness) {
			if (wg++ == within_group)
				return m_sm_flatness_linear ? String::format("%.4g", val) : String::format("%.2f", val);
		}
		return String::format("%.4f", val);
	}

	if (m_is_voice_quality)
	{
		// Voice quality: column-specific formatting. The order of stored columns
		// (within_group, 0-based) is determined by the m_vq_* flags, in the same
		// order as in rebuild_extra_headers(). We walk the enabled flags to map
		// within_group back to the semantic column type, then format accordingly.
		auto fmt_field = [&](int decimals, bool as_int) -> String {
			if (as_int) return String::format("%d", (int)std::round(val));
			char fmt_buf[16];
			std::snprintf(fmt_buf, sizeof(fmt_buf), "%%.%df", decimals);
			return String::format(fmt_buf, val);
		};

		int wg = 0;
		if (m_vq_num_pulses)       { if (wg++ == within_group) return fmt_field(0, true);  }
		if (m_vq_voicing)          { if (wg++ == within_group) return fmt_field(1, false); }
		if (m_vq_mean_period)      { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_mean_f0)          { if (wg++ == within_group) return fmt_field(1, false); }
		if (m_vq_jitter_local)     { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_jitter_local_abs) { if (wg++ == within_group) return fmt_field(2, false); }
		if (m_vq_jitter_rap)       { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_jitter_ppq5)      { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_jitter_ddp)       { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_shimmer_local)    { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_shimmer_local_db) { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_shimmer_apq3)     { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_shimmer_apq5)     { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_shimmer_apq11)    { if (wg++ == within_group) return fmt_field(3, false); }
		if (m_vq_hnr)              { if (wg++ == within_group) return fmt_field(2, false); }
		if (m_vq_h1h2)             { if (wg++ == within_group) return fmt_field(2, false); }
		if (m_vq_h1h2_corrected)   { if (wg++ == within_group) return fmt_field(2, false); }
		// Fallback (should not happen): default formatting
		return String::format("%.3f", val);
	}

	if (m_is_pitch)
	{
		if (within_group == 0)
		{
			// F0 in Hz
			char fmt[16];
			std::snprintf(fmt, sizeof(fmt), "%%.%df", hz_dec);
			return String::format(fmt, val);
		}
		// Semitones or ERB — hz_dec + 2 extra decimal places
		char fmt[16];
		std::snprintf(fmt, sizeof(fmt), "%%.%df", hz_dec + 2);
		return String::format(fmt, val);
	}

	if (within_group < sfpp)
	{
		// Formant or bandwidth in Hz
		char fmt[16];
		std::snprintf(fmt, sizeof(fmt), "%%.%df", hz_dec);
		return String::format(fmt, val);
	}
	// ERB or Bark — hz_dec + 2 extra decimal places
	char fmt[16];
	std::snprintf(fmt, sizeof(fmt), "%%.%df", hz_dec + 2);
	return String::format(fmt, val);
}

String Concordance::get_cell(intptr_t i, intptr_t j) const
{
	return cell_value(i, j, nullptr);
}

bool Concordance::numeric_cell(intptr_t i, intptr_t j, double &value) const
{
	NumericCell num;
	cell_value(i, j, &num);
	value = num.value;
	return num.numeric;
}

double Concordance::get_number(intptr_t i, intptr_t j) const
{
	NumericCell num;
	String text = cell_value(i, j, &num);
	return num.numeric ? num.value : parse_numeric_cell(text.view());
}

String Concordance::csv_cell(intptr_t i, intptr_t j) const
{
	NumericCell num;
	String text = cell_value(i, j, &num);
	if (!num.numeric) return text;
	double val = num.value;
	if (std::isnan(val)) return get_cell(i, j);   // "nan", or empty where the display leaves the cell blank
	return std::isfinite(val) ? exact_number(val) : String::convert(val);
}

void Concordance::write_xlsx_cell(intptr_t i, intptr_t j, utils::XlsxRowWriter &row) const
{
	NumericCell num;
	String text = cell_value(i, j, &num);
	if (num.numeric)
	{
		row.number(num.value);
		return;
	}
	if (j == 1) // the number of the layer
	{
		row.number(parse_numeric_cell(text.view()));
		return;
	}
	// The properties have a type.
	if (auto property = text.empty() ? Property() : cell_property(i, j); property.valid())
	{
		if (property.type() == typeid(double))
		{
			row.number(property.numeric_value());
			return;
		}
		if (property.type() == typeid(bool))
		{
			row.boolean(property.boolean_value());
			return;
		}
	}
	row.text(text.view());
}

Property Concordance::cell_property(intptr_t i, intptr_t j) const
{
	auto &props = property_columns();
	intptr_t k = j - (column_count() - 1 - props.size()); // the properties are before the description
	if (k < 0 || k >= props.size()) return Property();
	intptr_t mi = (m_layout == Layout::Long && has_measurement_data()) ? match_for_row(i) : i;
	return m_matches[mi]->annotation()->get_property(props[k]);
}

Concordance::CellType Concordance::cell_type(intptr_t i, intptr_t j) const
{
	double x;
	if (j == 1 || numeric_cell(i, j, x)) return CellType::Number; // column 1 is the number of the layer
	if (get_cell(i, j).empty()) return CellType::Empty;
	if (auto property = cell_property(i, j); property.valid())
	{
		if (property.type() == typeid(double)) return CellType::Number;
		if (property.type() == typeid(bool)) return CellType::Boolean;
	}
	return CellType::Text;
}

String Concordance::cell_value(intptr_t i, intptr_t j, NumericCell *num) const
{
	// A numeric cell: with `num`, hand back the value as stored; otherwise format it for display.
	auto number = [num](double value, auto &&format) -> String {
		if (num) {
			num->numeric = true;
			num->value = value;
			return String();
		}
		return format();
	};

	// In long mode, map display row to match index and point index.
	intptr_t mi = (m_layout == Layout::Long && has_measurement_data()) ? match_for_row(i) : i;

	// First handle information columns: these are fixed.
	if (j == 0) {
		return m_matches[mi]->annotation()->browser_label();
	}
	else if (j == 1) {
		auto *ref = m_matches[mi]->reference_target();
		// Layer numbers are displayed 1-based.
		return String::convert((ref ? ref->layer : m_matches[mi]->get_layer(1)) + 1);
	}
	else if (j == 2) {
		auto *ref = m_matches[mi]->reference_target();
		double t = ref ? ref->start_time : m_matches[mi]->get_start_time(1);
		return number(t, [&] { return String::format("%.4f", t); });
	}
	else if (j == 3) {
		auto *ref = m_matches[mi]->reference_target();
		double t = ref ? ref->end_time : m_matches[mi]->get_end_time(1);
		return number(t, [&] { return String::format("%.4f", t); });
	}
	else if (j == 4 && has_context()) {
		return get_left_context(mi);
	}

	// At this point, j == 4 if we have no context or 5 if we have one because we consumed the left context.
	j -= FILE_INFO_COLUMN_COUNT;
	if (has_context()) j--;

	// We are now ready to consume the match: j starts at 0.
	if (j < m_target_count) {
		return m_matches[mi]->get_value(j + 1);
	}

	// We now consume the right context if we have one
	j -= m_target_count;
	if (has_context())
	{
		if (j == 0) {
			return get_right_context(mi);
		}
		j--;
	}

	// Duration columns
	if (m_has_duration)
	{
		if (j < m_target_count)
		{
			auto *target = m_matches[mi]->get(j + 1);
			if (target) {
				double dur = target->end_time - target->start_time;
				if (m_duration_in_ms) dur *= 1000.0;
				return number(dur, [&] { return String::format(m_duration_in_ms ? "%.1f" : "%.4f", dur); });
			}
			return String();
		}
		j -= m_target_count;
	}

	// Extra columns (formant measurements, etc.) — layout-dependent
	auto eff = effective_extra_count();
	if (eff > 0)
	{
		if (j < eff)
		{
			auto &meas = m_matches[mi]->measurements;

			if (m_layout == Layout::Long && has_measurement_data())
			{
				// Long mode: Step, Time(normalized), [Time(abs) if m_has_time], then measurement group for this point,
				// then trailing per-match columns (auto-mode Max freq/LPC order, or override Max freq).
				intptr_t pi = point_for_row(i); // 0-based point index

				// Trailing per-match columns: live past the base_headers group, identical on every row of a match.
				intptr_t base_end = 2 + m_base_headers.size();
				if (j >= base_end)
				{
					intptr_t tail_idx = j - base_end; // 0-based within tail
					int ngroups;
					if (is_step_series()) {
						ngroups = (int) stored_point_count(*m_matches[mi]);
					}
					else {
						int series_points = m_has_series ? (int)m_measurement_points.size() : 0;
						ngroups = series_points + (m_has_average ? 1 : 0);
					}
					int sfpp_local = stored_fields_per_point();
					intptr_t idx = (intptr_t)ngroups * sfpp_local + tail_idx;
					double val = (idx < (intptr_t)meas.size()) ? meas[idx] : std::nan("");
					// Trailing per-match columns are integer-valued (Max freq / LPC order).
					return number(val, [&] { return std::isnan(val) ? String("nan") : String::convert(intptr_t(val)); });
				}

				if (j == 0) {
					return number(double(pi + 1), [&] { return String::convert(intptr_t(pi + 1)); });
				}
				if (j == 1) {
					// Time (normalized): fraction within the event [0,1]
					if (!is_step_series()) {
						double x = m_measurement_points[pi] / 100.0;
						return number(x, [&] { return String::format("%.4f", x); });
					}
					auto *ref = m_matches[mi]->reference_target();
					if (!ref) ref = m_matches[mi]->get(1);
					double dur = ref ? (ref->end_time - ref->start_time) : 0.0;
					double x = (dur > 0) ? (point_time(mi, pi) - ref->start_time) / dur : std::nan("");
					return number(x, [&] { return std::isnan(x) ? String("nan") : String::format("%.4f", x); });
				}
				if (m_has_time && j == 2) {
					// Time (absolute seconds)
					double t = point_time(mi, pi);
					return number(t, [&] { return std::isnan(t) ? String() : String::format("%.4f", t); });
				}
				// j >= 2 (or >= 3 when has_time): measurement within the point
				int within = (int)(j - 2 - (m_has_time ? 1 : 0)); // 0-based
				int stored_base = (int)(pi * stored_fields_per_point());

				double val = resolve_group_value(meas, stored_base, within);
				return number(val, [&] { return format_measurement(val, within); });
			}
			else
			{
				// Wide mode (or midpoint): walk the extras structure.
				int d0 = (int)j; // 0-based within extra columns
				int dfpp = display_fields_per_point();
				int sfpp = stored_fields_per_point();

				if (dfpp > 0)
				{
					// Auto params (formant auto mode) live at the very end of the extras block.
					// Plus, when manual mode + per-property override is active, a single
					// trailing "Max freq" column. Both end-of-block columns are integer-valued.
					int auto_count = (m_has_auto_params ? 2 : 0)
					               + (m_has_per_match_max_freq ? 1 : 0)
					               + (m_has_per_match_pitch_range ? 2 : 0);
					int total_display = (int)m_extra_headers.size();
					if (auto_count > 0 && d0 >= total_display - auto_count)
					{
						int series_points = (has_measurement_data() && m_has_series)
							? (int)m_measurement_points.size() : 0;
						int ngroups = series_points + (m_has_average ? 1 : 0);
						if (!has_measurement_data()) ngroups = 1; // midpoint
						int auto_base = ngroups * sfpp;
						int auto_idx = d0 - (total_display - auto_count);
						intptr_t idx = auto_base + auto_idx;
						double val = (idx < (intptr_t)meas.size()) ? meas[idx] : std::nan("");
						// Auto-params Max freq / LPC order and override Max freq are integer-valued.
						return number(val, [&] { return std::isnan(val) ? String("nan") : String::convert(intptr_t(val)); });
					}

					// Per-point groups (with optional Time column) then an average group (without Time).
					//   point group layout:  [Time?] [F1 F2 F3 ... B ... E ... z ...]   (size = dfpp + has_time)
					//   avg group layout:    [F1 F2 F3 ... B ... E ... z ...]           (size = dfpp; no Time)
					const int DFPP = dfpp + (m_has_time ? 1 : 0);

					if (!has_measurement_data())
					{
						// Midpoint: a single implicit group of size DFPP
						if (m_has_time && d0 == 0) {
							auto *ref = m_matches[mi]->reference_target();
							if (!ref) ref = m_matches[mi]->get(1);
							if (!ref) return String();
							double t = (ref->start_time + ref->end_time) / 2.0;
							return number(t, [&] { return String::format("%.4f", t); });
						}
						int within_group = d0 - (m_has_time ? 1 : 0);
						double val = resolve_group_value(meas, 0, within_group);
						return number(val, [&] { return format_measurement(val, within_group); });
					}

					// N-point: point groups first, then optional avg group
					int npoints_in_series = m_has_series ? (int)m_measurement_points.size() : 0;
					int point_block = npoints_in_series * DFPP;
					if (d0 < point_block)
					{
						int gi = d0 / DFPP;
						int wp = d0 % DFPP;
						if (m_has_time && wp == 0) {
							auto *ref = m_matches[mi]->reference_target();
							if (!ref) ref = m_matches[mi]->get(1);
							if (!ref) return String();
							if (!has_point(mi, gi)) return number(std::nan(""), [] { return String("nan"); });
							double pct = m_measurement_points[gi];
							double t = ref->start_time + (pct / 100.0) * (ref->end_time - ref->start_time);
							return number(t, [&] { return String::format("%.4f", t); });
						}
						int within_group = wp - (m_has_time ? 1 : 0);
						int stored_base = gi * sfpp;
						double val = resolve_group_value(meas, stored_base, within_group);
						return number(val, [&] { return format_measurement(val, within_group); });
					}
					// Average group (no Time column)
					int avg_d0 = d0 - point_block;
					if (m_has_average && avg_d0 < dfpp)
					{
						int stored_base = npoints_in_series * sfpp;
						double val = resolve_group_value(meas, stored_base, avg_d0);
						return number(val, [&] { return format_measurement(val, avg_d0); });
					}
				}

				// Fallback for non-formant extra columns (shouldn't happen with current architecture)
				intptr_t idx = j; // 0-based
				double val = (idx < (intptr_t)meas.size()) ? meas[idx] : std::nan("");
				return number(val, [&] { return std::isnan(val) ? String("nan") : String::format("%.1f", val); });
			}
		}
		j -= eff;
	}

	// Auxiliary columns from merge
	if (!m_aux_columns.empty())
	{
		for (intptr_t c = 0; c < m_aux_columns.size(); c++)
		{
			int dw = aux_col_display_width(c);
			if (j < dw) {
				return aux_display_value(c, i, j, num);
			}
			j -= dw;
		}
	}

	// We are now ready to consume the properties.
	auto &props = property_columns();
	if (j < props.size()) {
		return m_matches[mi]->annotation()->get_property_value(props[j]);
	}

	// We now reach the description
	assert(j == props.size());

	return m_matches[mi]->annotation()->description();
}

// ── Cell editing ─────────────────────────────────────────────────────────────

intptr_t Concordance::stored_index_for_column(intptr_t extra_j, intptr_t row) const
{
	if (m_nformant == 0 && !m_is_pitch && !m_is_intensity && !m_is_spectral_moments && !m_is_voice_quality) return -1;

	int sfpp = stored_fields_per_point();
	int dfpp = display_fields_per_point();
	if (dfpp == 0) return -1;

	if (m_layout == Layout::Long && has_measurement_data())
	{
		// Long mode: extra_j 0=Step, 1=Time(norm), [2=Time(abs) if has_time], then measurement slots
		int reserved = 2 + (m_has_time ? 1 : 0);
		if (extra_j < reserved) return -1;
		int within = (int)(extra_j - reserved); // 0-based
		if (within >= sfpp) return -1; // derived or out of range
		intptr_t pi = point_for_row(row); // 0-based
		return pi * sfpp + within;
	}

	// Wide mode (or midpoint)
	int d0 = (int)extra_j; // 0-based

	// Auto params at the end: not editable
	int auto_count = (m_has_auto_params ? 2 : 0)
	               + (m_has_per_match_max_freq ? 1 : 0)
	               + (m_has_per_match_pitch_range ? 2 : 0);
	int total = (int)m_extra_headers.size();
	if (auto_count > 0 && d0 >= total - auto_count) return -1;

	const int DFPP = dfpp + (m_has_time ? 1 : 0);

	if (!has_measurement_data())
	{
		// Midpoint: single group
		if (m_has_time && d0 == 0) return -1; // Time column not editable
		int within_group = d0 - (m_has_time ? 1 : 0);
		if (within_group < 0 || within_group >= sfpp) return -1;
		return within_group;
	}

	int npoints_in_series = m_has_series ? (int)m_measurement_points.size() : 0;
	int point_block = npoints_in_series * DFPP;
	if (d0 < point_block)
	{
		int gi = d0 / DFPP;
		int wp = d0 % DFPP;
		if (m_has_time && wp == 0) return -1; // Time column not editable
		int within_group = wp - (m_has_time ? 1 : 0);
		if (within_group < 0 || within_group >= sfpp) return -1;
		return gi * sfpp + within_group;
	}
	// Average group (no Time column)
	int avg_d0 = d0 - point_block;
	if (m_has_average && avg_d0 < dfpp)
	{
		if (avg_d0 >= sfpp) return -1; // derived
		return npoints_in_series * sfpp + avg_d0;
	}
	return -1;
}

void Concordance::set_cell(intptr_t i, intptr_t j, const String &value)
{
	// ── Aux column path ──────────────────────────────────────────────
	// Aux base-display columns (k == 1) are editable: Numeric/Text plus merged
	// measurement types (FormantHz, BandwidthHz, PitchHz, IntensityDb). Derived
	// display columns (ERB, Bark, ST) are computed on-the-fly and read-only.
	if (is_editable_aux(j))
	{
		intptr_t c = resolve_aux_column(j);
		assert(c >= 0);
		auto &col = m_aux_columns[c];

		// The stored values behind this cell: one, except in the wide layout for a column that has one value per point
		// but shows them as one because they are all the same.
		intptr_t aux_start = 0;
		while (resolve_aux_column(aux_start) != c) aux_start++;
		intptr_t first = aux_value_index(c, i, j - aux_start);
		if (first < 0) {
			throw error("Cannot edit this cell: its measurement point is not in the concordance");
		}
		intptr_t count = (col.per_point && !is_long_layout() && !aux_is_split(c)) ? point_count(i) : 1;

		if (col.type == AuxColumnType::Text)
		{
			if (first + count > col.text_data.size()) {
				throw error("Row % out of bounds for aux text column", i);
			}
			for (intptr_t r = first; r < first + count; r++) col.text_data[r] = value;
		}
		else
		{
			// All other aux types are numeric. Empty string or a missing-value
			// token ("nan", "NaN", "NA", "undefined", "--undefined--") => NaN.
			if (first + count > col.num_data.size()) {
				throw error("Row % out of bounds for aux numeric column", i);
			}
			auto trimmed = value;
			trimmed.trim();
			double val;
			if (is_missing_value_token(trimmed.view())) {
				val = std::nan("");
			}
			else {
				bool ok;
				val = trimmed.to_float(&ok);
				if (!ok) {
					throw error("Invalid numeric value: %", value);
				}
			}
			for (intptr_t r = first; r < first + count; r++) col.num_data[r] = val;
		}
		// One point of a match was edited: its values may now differ. The exact state is found when the layout changes.
		if (col.per_point && is_long_layout()) col.varies = true;
		modify();
		return;
	}

	// ── Measurement path (unchanged) ─────────────────────────────────
	if (!is_editable_measurement(j)) {
		throw error("Cannot edit column %", j);
	}

	bool ok;
	double val = value.to_float(&ok);
	if (!ok) {
		throw error("Invalid numeric value: %", value);
	}

	// Map display row to match index
	intptr_t mi = (m_layout == Layout::Long && has_measurement_data()) ? match_for_row(i) : i;

	// Compute extra column index: strip file info, context, targets, context, duration
	intptr_t extra_j = j - FILE_INFO_COLUMN_COUNT;
	if (has_context()) extra_j--;
	extra_j -= m_target_count;
	if (has_context()) extra_j--;
	extra_j -= duration_column_count();

	intptr_t stored_idx = stored_index_for_column(extra_j, i);
	if (stored_idx < 0) {
		throw error("Cannot edit this cell");
	}

	// Wide layout: the point of this column may have been left out of the concordance for this match.
	if (!is_long_layout() && has_measurement_data() && m_has_series)
	{
		intptr_t pi = stored_idx / stored_fields_per_point();
		if (pi < m_measurement_points.size() && !has_point(mi, pi)) {
			throw error("Cannot edit this cell: its measurement point is not in the concordance");
		}
	}

	auto &meas = m_matches[mi]->measurements;
	if (stored_idx < (intptr_t)meas.size()) {
		meas[stored_idx] = val;
		modify();
	}
}

bool Concordance::is_editable_measurement(intptr_t col) const
{
	if (m_nformant == 0 && !m_is_pitch && !m_is_intensity && !m_is_spectral_moments && !m_is_voice_quality) return false;
	if (!is_measurement_column(col)) return false;

	// Compute extra column index
	intptr_t extra_j = col - (FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count());

	int sfpp = stored_fields_per_point();
	int dfpp = display_fields_per_point();
	if (dfpp == 0) return false;

	if (m_layout == Layout::Long && has_measurement_data())
	{
		// Long mode: Step, Time(norm), [Time(abs) if has_time], then measurement slots
		int reserved = 2 + (m_has_time ? 1 : 0);
		if (extra_j < reserved) return false;
		int within = (int)(extra_j - reserved);
		return within < sfpp;
	}

	int d0 = (int)extra_j;
	int auto_count = (m_has_auto_params ? 2 : 0)
	               + (m_has_per_match_max_freq ? 1 : 0)
	               + (m_has_per_match_pitch_range ? 2 : 0);
	int total = (int)m_extra_headers.size();
	if (auto_count > 0 && d0 >= total - auto_count) return false;

	const int DFPP = dfpp + (m_has_time ? 1 : 0);

	if (!has_measurement_data())
	{
		if (m_has_time && d0 == 0) return false;
		int within_group = d0 - (m_has_time ? 1 : 0);
		return within_group >= 0 && within_group < sfpp;
	}

	int npoints_in_series = m_has_series ? (int)m_measurement_points.size() : 0;
	int point_block = npoints_in_series * DFPP;
	if (d0 < point_block)
	{
		int wp = d0 % DFPP;
		if (m_has_time && wp == 0) return false;
		int within_group = wp - (m_has_time ? 1 : 0);
		return within_group >= 0 && within_group < sfpp;
	}
	int avg_d0 = d0 - point_block;
	if (m_has_average && avg_d0 < dfpp)
	{
		return avg_d0 < sfpp;
	}
	return false;
}

bool Concordance::is_editable_aux(intptr_t col) const
{
	if (m_aux_columns.empty()) return false;

	intptr_t c = resolve_aux_column(col);
	if (c < 0) return false;

	// Compute the 0-based display position k within the aux column group.
	// Only the base column (k == 0) stores raw data; derived ERB/Bark/ST columns
	// are computed on-the-fly and must remain read-only.
	intptr_t aux_start = FILE_INFO_COLUMN_COUNT + context_column_count()
	                   + m_target_count + duration_column_count()
	                   + effective_extra_count();
	intptr_t j = col - aux_start; // 0-based position within the aux region

	for (intptr_t cc = 0; cc < m_aux_columns.size(); cc++)
	{
		int dw = aux_col_display_width(cc);
		if (j < dw) {
			return j % aux_base_width(cc) == 0; // base column only (one per point if the column is split)
		}
		j -= dw;
	}
	return false;
}

bool Concordance::is_editable_cell(intptr_t col) const
{
	return is_editable_measurement(col) || is_editable_aux(col);
}

bool Concordance::is_left_context(intptr_t col) const
{
	return has_context() && col == FILE_INFO_COLUMN_COUNT;
}

bool Concordance::is_right_context(intptr_t col) const
{
	return has_context() && col == FILE_INFO_COLUMN_COUNT + 1 + m_target_count;
}

bool Concordance::is_time(intptr_t col) const
{
	return col == 2 || col == 3;
}

intptr_t Concordance::row_count() const
{
	return is_long_layout() ? long_row_count() : m_matches.size();
}

intptr_t Concordance::column_count() const
{
	// Add 1 for description.
	return FILE_INFO_COLUMN_COUNT + context_column_count() + m_target_count + duration_column_count() + effective_extra_count() + aux_display_column_count() + property_columns().size() + 1;
}


void Concordance::preload()
{
	xml_document doc;
	xml_node root;
	using str = std::string_view;

	try
	{
		root = read_xml(doc, m_path);
	}
	catch (...)
	{
		throw error("Cannot open text query \"%\"", m_path);
	}

	if (root.name() != str("Phonometrica")) {
		throw error("Invalid XML project root in %", m_path);
	}

	auto attr = root.attribute("class");

	if (!attr || class_name() != attr.as_string()) {
		throw error("Expected a concordance, got a % file instead", attr.as_string());
	}
	attr = root.attribute("label");
	if (attr && attr.value()[0] != '\0') {
		set_label(attr.value(), false);
	}

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Metadata"))
		{
			// Read only Document-level metadata (description, properties) from
			// the .phon-conc file. Filter rules live exclusively in the project
			// file — see metadata_to_xml in Concordance::write below for the
			// matching write side. This avoids the .phon-conc reasserting stale
			// or accumulated filter rules over the project's authoritative state.
			Document::metadata_from_xml(node);
		}
	}
}


void Concordance::load()
{
	xml_document doc;
	xml_node root;
	using str = std::string_view;

	try
	{
		root = read_xml(doc, m_path);
	}
	catch (...)
	{
		throw error("Cannot open text query \"%\"", m_path);
	}

	if (root.name() != str("Phonometrica")) {
		throw error("Invalid XML project root in %", m_path);
	}

	auto attr = root.attribute("class");

	if (!attr || class_name() != attr.as_string()) {
		throw error("Expected a concordance, got a % file instead", attr.as_string());
	}

	// Clear existing data so load() is idempotent on reload.
	m_label.clear();
	m_matches.clear();

	// Restore label from file if present.
	{
		auto lattr = root.attribute("label");
		if (lattr && lattr.value()[0] != '\0') {
			m_label = lattr.value();
		}
	}
	m_context.clear();
	m_extra_headers.clear();
	m_measurement_points.clear();
	m_base_headers.clear();
	m_header_aliases.clear();
	m_unit_overrides.clear();
	m_aux_columns.clear();
	m_nformant = 0;
	m_has_bandwidth = false;
	m_has_erb = false;
	m_has_bark = false;
	m_has_auto_params = false;
	m_has_per_match_max_freq = false;
	m_per_match_max_freq_available = false;
	m_has_per_match_pitch_range = false;
	m_per_match_pitch_range_available = false;
	m_has_series = true;
	m_has_average = false;
	m_measurement_step = 0;
	m_row_offsets.clear();
	m_is_pitch = false;
	m_has_semitones = false;
	m_semitone_ref = 100;
	m_has_pitch_erb = false;
	m_is_intensity = false;
	m_is_spectral_moments = false;
	m_sm_cog = true;
	m_sm_spread = true;
	m_sm_skewness = true;
	m_sm_kurtosis = true;
	m_sm_flatness = false;
	m_sm_flatness_linear = false;
	m_is_voice_quality      = false;
	m_vq_num_pulses         = false;
	m_vq_voicing            = false;
	m_vq_mean_period        = false;
	m_vq_mean_f0            = false;
	m_vq_jitter_local       = false;
	m_vq_jitter_local_abs   = false;
	m_vq_jitter_rap         = false;
	m_vq_jitter_ppq5        = false;
	m_vq_jitter_ddp         = false;
	m_vq_shimmer_local      = false;
	m_vq_shimmer_local_db   = false;
	m_vq_shimmer_apq3       = false;
	m_vq_shimmer_apq5       = false;
	m_vq_shimmer_apq11      = false;
	m_vq_hnr                = false;
	m_vq_h1h2               = false;
	m_vq_h1h2_corrected     = false;
	m_has_duration = false;
	m_duration_in_ms = false;
	m_highlight_targets = true;
	m_has_time = false;
	m_aux_pitch_st = false;
	m_aux_pitch_erb = false;
	m_aux_formant_erb = false;
	m_aux_formant_bark = false;
	m_target_count = 0;
	m_context_length = 0;
	m_context_type = Context::None;
	m_layout = Layout::Wide;

	// Temporary storage for old-format fields_per_point (used during migration)
	int loaded_fpp = 0;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Options"))
		{
			parse_options_from_xml(node);
		}
		else if (node.name() == str("ExtraHeaders"))
		{
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("Header")) {
					m_extra_headers.append(child.text().get());
				}
			}
		}
		else if (node.name() == str("MeasurementInfo"))
		{
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("Points"))
				{
					auto text = String(child.text().get());
					auto parts = text.split(" ");
					for (auto &s : parts)
					{
						bool ok;
						double v = s.to_float(&ok);
						if (ok) m_measurement_points.append(v);
					}
				}
				else if (child.name() == str("BaseHeaders"))
				{
					for (auto hdr = child.first_child(); hdr; hdr = hdr.next_sibling())
					{
						if (hdr.name() == str("Header")) {
							m_base_headers.append(hdr.text().get());
						}
					}
				}
				else if (child.name() == str("FieldsPerPoint"))
				{
					loaded_fpp = child.text().as_int(0);
				}
				else if (child.name() == str("HasAverage"))
				{
					m_has_average = child.text().as_bool(false);
				}
				else if (child.name() == str("Layout"))
				{
					auto val = str(child.text().get());
					m_layout = (val == "long") ? Layout::Long : Layout::Wide;
				}
				else if (child.name() == str("HasSeries"))
				{
					m_has_series = child.text().as_bool(true);
				}
				else if (child.name() == str("Step"))
				{
					m_measurement_step = std::max(child.text().as_double(0), 0.0);
				}
			}
		}
		else if (node.name() == str("FormantMeta"))
		{
			// New format: explicit formant metadata
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("NFormant"))
					m_nformant = child.text().as_int(0);
				else if (child.name() == str("HasBandwidth"))
					m_has_bandwidth = child.text().as_bool(false);
				else if (child.name() == str("HasERB"))
					m_has_erb = child.text().as_bool(false);
				else if (child.name() == str("HasBark"))
					m_has_bark = child.text().as_bool(false);
				else if (child.name() == str("HasAutoParams"))
					m_has_auto_params = child.text().as_bool(false);
				else if (child.name() == str("HasPerMatchMaxFreq"))
					m_has_per_match_max_freq = child.text().as_bool(false);
				else if (child.name() == str("PerMatchMaxFreqAvailable"))
					m_per_match_max_freq_available = child.text().as_bool(false);
				else if (child.name() == str("HasSeries"))
					m_has_series = child.text().as_bool(true);
			}
		}
		else if (node.name() == str("PitchMeta"))
		{
			m_is_pitch = true;
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("HasSemitones"))
					m_has_semitones = child.text().as_bool(false);
				else if (child.name() == str("SemitoneReference"))
					m_semitone_ref = child.text().as_double(100);
				else if (child.name() == str("HasERB"))
					m_has_pitch_erb = child.text().as_bool(false);
				else if (child.name() == str("HasPerMatchPitchRange"))
					m_has_per_match_pitch_range = child.text().as_bool(false);
				else if (child.name() == str("PerMatchPitchRangeAvailable"))
					m_per_match_pitch_range_available = child.text().as_bool(false);
				else if (child.name() == str("HasSeries"))
					m_has_series = child.text().as_bool(true);
			}
		}
		else if (node.name() == str("IntensityMeta"))
		{
			m_is_intensity = true;
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("HasSeries"))
					m_has_series = child.text().as_bool(true);
			}
		}
		else if (node.name() == str("SpectralMomentsMeta"))
		{
			m_is_spectral_moments = true;
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("HasCOG"))
					m_sm_cog = child.text().as_bool(true);
				else if (child.name() == str("HasSpread"))
					m_sm_spread = child.text().as_bool(true);
				else if (child.name() == str("HasSkewness"))
					m_sm_skewness = child.text().as_bool(true);
				else if (child.name() == str("HasKurtosis"))
					m_sm_kurtosis = child.text().as_bool(true);
				else if (child.name() == str("HasFlatness"))
					m_sm_flatness = child.text().as_bool(false);
				else if (child.name() == str("FlatnessScale"))
					m_sm_flatness_linear = (str(child.text().get()) == "linear");
				else if (child.name() == str("HasSeries"))
					m_has_series = child.text().as_bool(true);
			}
		}
		else if (node.name() == str("VoiceQualityMeta"))
		{
			m_is_voice_quality = true;
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if      (child.name() == str("HasNumPulses"))      m_vq_num_pulses        = child.text().as_bool(false);
				else if (child.name() == str("HasVoicing"))        m_vq_voicing           = child.text().as_bool(false);
				else if (child.name() == str("HasMeanPeriod"))     m_vq_mean_period       = child.text().as_bool(false);
				else if (child.name() == str("HasMeanF0"))         m_vq_mean_f0           = child.text().as_bool(false);
				else if (child.name() == str("HasJitterLocal"))    m_vq_jitter_local      = child.text().as_bool(false);
				else if (child.name() == str("HasJitterLocalAbs")) m_vq_jitter_local_abs  = child.text().as_bool(false);
				else if (child.name() == str("HasJitterRap"))      m_vq_jitter_rap        = child.text().as_bool(false);
				else if (child.name() == str("HasJitterPpq5"))     m_vq_jitter_ppq5       = child.text().as_bool(false);
				else if (child.name() == str("HasJitterDdp"))      m_vq_jitter_ddp        = child.text().as_bool(false);
				else if (child.name() == str("HasShimmerLocal"))   m_vq_shimmer_local     = child.text().as_bool(false);
				else if (child.name() == str("HasShimmerLocalDb")) m_vq_shimmer_local_db  = child.text().as_bool(false);
				else if (child.name() == str("HasShimmerApq3"))    m_vq_shimmer_apq3      = child.text().as_bool(false);
				else if (child.name() == str("HasShimmerApq5"))    m_vq_shimmer_apq5      = child.text().as_bool(false);
				else if (child.name() == str("HasShimmerApq11"))   m_vq_shimmer_apq11     = child.text().as_bool(false);
				else if (child.name() == str("HasHnr"))            m_vq_hnr               = child.text().as_bool(false);
				else if (child.name() == str("HasH1H2"))           m_vq_h1h2              = child.text().as_bool(false);
				else if (child.name() == str("HasH1H2Corrected"))  m_vq_h1h2_corrected    = child.text().as_bool(false);
			}
		}
		else if (node.name() == str("ColumnAliases"))
		{
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				if (child.name() == str("Alias"))
				{
					auto key_attr = child.attribute("key");
					if (key_attr) {
						m_header_aliases[String(key_attr.value())] = String(child.text().get());
					}
				}
			}
		}
		else if (node.name() == str("ColumnUnits"))
		{
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				auto key_attr = child.attribute("key");
				if (child.name() == str("Unit") && key_attr)
					m_unit_overrides[String(key_attr.value())] = String(child.text().get());
			}
		}
		else if (node.name() == str("AuxColumns"))
		{
			m_aux_pitch_st = node.attribute("pitch_st").as_bool(false);
			m_aux_pitch_erb = node.attribute("pitch_erb").as_bool(false);
			m_aux_formant_erb = node.attribute("formant_erb").as_bool(false);
			m_aux_formant_bark = node.attribute("formant_bark").as_bool(false);

			for (auto col_node = node.first_child(); col_node; col_node = col_node.next_sibling())
			{
				if (col_node.name() != str("Column")) continue;
				auto hdr_attr = col_node.attribute("header");
				if (!hdr_attr) continue;

				AuxColumn col;
				col.header = String(hdr_attr.value());
				col.unit = String(col_node.attribute("unit").value());
				col.origin.expression = String(col_node.attribute("origin").value());
				col.origin.source = String(col_node.attribute("origin_source").value());
				col.origin.source_unit = String(col_node.attribute("origin_unit").value());
				read_origin_inputs(col_node, col.origin);

				auto type_attr = col_node.attribute("type");
				std::string_view type_str = type_attr ? type_attr.value() : "text";
				if (type_str == "numeric")        col.type = AuxColumnType::Numeric;
				else if (type_str == "formant_hz") col.type = AuxColumnType::FormantHz;
				else if (type_str == "bandwidth_hz") col.type = AuxColumnType::BandwidthHz;
				else if (type_str == "pitch_hz")   col.type = AuxColumnType::PitchHz;
				else if (type_str == "intensity_db") col.type = AuxColumnType::IntensityDb;
				else                               col.type = AuxColumnType::Text;

				if (col.type == AuxColumnType::PitchHz) {
					col.semitone_ref = col_node.attribute("semitone_ref").as_double(100);
				}

				col.per_point = col_node.attribute("per_point").as_bool(false);

				for (auto cell = col_node.first_child(); cell; cell = cell.next_sibling())
				{
					if (cell.name() != str("Cell")) continue;
					if (col.type == AuxColumnType::Text) {
						col.text_data.append(String(cell.text().get()));
					} else {
						col.num_data.append(parse_numeric_cell(cell.text().get()));
					}
				}
				m_aux_columns.append(std::move(col));
			}
		}
		// Note: Metadata (description, properties, filter rules) is NOT re-read here.
		// It was already loaded by preload() for standalone files and by from_xml()
		// for project-loaded files. Re-reading from the concordance file would overwrite
		// project-level filter rules with potentially stale data.
		else if (node.name() == str("Matches"))
		{
			parse_matches_from_xml(node);
			m_property_columns_valid = false;
		}
	}

	find_context();

	// After loading all data, normalize the measurement format.
	normalize_after_load();

	// Measurement points kept in each match: ignore invalid ones.
	for (auto &match : m_matches)
	{
		auto &points = match->points;
		if (points.empty()) continue;
		intptr_t n = has_measurement_data() ? stored_point_count(*match) : 0;
		std::sort(points.begin(), points.end());
		points.erase(std::unique(points.begin(), points.end()), points.end());
		std::erase_if(points, [n](int p) { return p < 0 || p >= n; });
		if ((intptr_t) points.size() == n) points.clear();
	}
	rebuild_row_index();

	for (auto &col : m_aux_columns)
	{
		intptr_t size = (col.type == AuxColumnType::Text) ? col.text_data.size() : col.num_data.size();
		// Columns added in long layout used to be saved with one value per row, like now, but without saying so.
		if (!col.per_point && has_measurement_data() && size != m_matches.size() && size == long_row_count()) {
			col.per_point = true;
		}
		if (col.per_point && size != long_row_count()) {
			throw error("Column \"%\" has % values in concordance \"%\", but % were expected", col.header, size, m_path,
			            long_row_count());
		}
	}
	update_point_columns();
}


// ── Backward compatibility: detect and migrate old measurement format ─────────

void Concordance::normalize_after_load()
{
	// Fixed-step series are long-only, whatever the file says.
	if (is_step_series()) {
		m_measurement_points.clear();
		m_layout = Layout::Long;
	}
	else if (!m_measurement_points.empty() && !m_has_series) {
		m_layout = Layout::Wide;
	}

	if (m_nformant > 0)
	{
		// New format: formant metadata was loaded from XML. Just rebuild display headers.
		rebuild_extra_headers();
		return;
	}

	if (m_is_pitch)
	{
		// Pitch metadata was loaded from XML. Just rebuild display headers.
		rebuild_extra_headers();
		return;
	}

	if (m_is_intensity)
	{
		// Intensity metadata was loaded from XML. Just rebuild display headers.
		rebuild_extra_headers();
		return;
	}

	if (m_is_spectral_moments)
	{
		// Spectral moments metadata was loaded from XML. Just rebuild display headers.
		rebuild_extra_headers();
		return;
	}

	if (m_is_voice_quality)
	{
		// Voice quality metadata was loaded from XML. Just rebuild display headers.
		rebuild_extra_headers();
		return;
	}

	// ── Old format detection ──────────────────────────────────────────────
	// Detect formant metadata from the headers that were loaded.

	// Try base_headers first (NPoint mode), then extra_headers (midpoint).
	const Array<String> &headers = m_base_headers.empty() ? m_extra_headers : m_base_headers;
	if (headers.empty()) return; // No formant data at all (pure text concordance).

	int nf = 0;
	bool has_bw = false, has_erb = false, has_bark = false, has_auto = false;

	for (intptr_t i = 0; i < headers.size(); i++)
	{
		const String &h = headers[i];
		if (h.empty()) continue;

		// For extra_headers in wide mode, strip the suffix: "F1(25%)" → 'F'
		if (h.starts_with('F')) nf++;
		else if (h.starts_with('B')) has_bw = true;
		else if (h.starts_with('E')) has_erb = true;
		else if (h.starts_with('z')) has_bark = true;
		else if (h == "Max freq") { has_auto = true; break; }
	}

	// For NPoint base_headers, nf is the number of F-prefixed headers.
	// For midpoint extra_headers with suffixes, nf is also the count of F-prefixed headers.
	if (nf == 0) return;

	m_nformant = nf;
	m_has_bandwidth = has_bw;
	m_has_erb = has_erb;
	m_has_bark = has_bark;
	m_has_auto_params = has_auto;

	// ── Migrate measurement vectors if ERB/Bark are baked in ──────────────
	// Strip derived (E, z) values from each match's measurement vector,
	// keeping only raw F and B values (plus auto params at the end).

	int old_fpp = nf + (has_bw ? nf : 0) + (has_erb ? nf : 0) + (has_bark ? nf : 0);
	int new_fpp = nf + (has_bw ? nf : 0);

	if (old_fpp != new_fpp)
	{
		// Determine how many groups (points) are stored
		int ngroups;
		if (has_measurement_data()) {
			ngroups = (m_has_series ? (int)m_measurement_points.size() : 0)
					+ (m_has_average ? 1 : 0);
		}
		else {
			ngroups = 1; // midpoint
		}

		for (auto &match : m_matches)
		{
			std::vector<double> new_meas;
			auto &old = match->measurements;
			new_meas.reserve(ngroups * new_fpp + (has_auto ? 2 : 0));

			for (int g = 0; g < ngroups; g++)
			{
				int base = g * old_fpp;
				for (int k = 0; k < new_fpp; k++)
				{
					intptr_t idx = base + k;
					new_meas.push_back(idx < (intptr_t)old.size() ? old[idx] : std::nan(""));
				}
			}

			// Copy auto params (at the end of the old vector)
			if (has_auto)
			{
				int auto_base = ngroups * old_fpp;
				for (int k = 0; k < 2; k++)
				{
					intptr_t idx = auto_base + k;
					new_meas.push_back(idx < (intptr_t)old.size() ? old[idx] : std::nan(""));
				}
			}

			match->measurements = std::move(new_meas);
		}
	}

	// Rebuild display headers from the new metadata.
	rebuild_extra_headers();
}


void Concordance::parse_options_from_xml(xml_node root)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Context"))
		{
			auto attr = node.attribute("type");

			if (attr.value() == str("labels"))
			{
				m_context_type = Context::Labels;
			}
			else if (attr.value() == str("kwic"))
			{
				m_context_type = Context::KWIC;
				attr = node.attribute("length");
				if (!attr) {
					throw error("KWIC context in concordance requires a length attribute");
				}
				m_context_length = attr.as_int();
				if (m_context_length < 1) {
					throw error("Invalid context length in KWIC concordance: %", m_context_length);
				}
			}
			else if (attr.value() == str("event"))
			{
				m_context_type = Context::WithinEvent;
			}
			else
			{
				m_context_type = Context::None;
			}
		}
		else if (node.name() == str("Duration"))
		{
			auto attr = node.attribute("enabled");
			m_has_duration = attr && attr.as_bool();
			auto unit_attr = node.attribute("unit");
			m_duration_in_ms = unit_attr && unit_attr.value() == str("ms");
		}
		else if (node.name() == str("HighlightTargets"))
		{
			auto attr = node.attribute("enabled");
			m_highlight_targets = !attr || attr.as_bool(); // default true
		}
		else if (node.name() == str("MeasurementTime"))
		{
			auto attr = node.attribute("enabled");
			m_has_time = attr && attr.as_bool();
		}
		else
		{
			throw error("Invalid option for concordance: %", node.name());
		}
	}
}

void Concordance::parse_matches_from_xml(xml_node root)
{
	using str = std::string_view;

#ifdef PHON_TIMING
	auto first_time = clock();
#endif

	auto attr = root.attribute("count");
	if (!attr){
		throw error("Matches node has no 'count' attribute");
	}
	int size = attr.as_int();
	if (size > 0) m_matches.reserve(size);
	auto msg = String("Opening concordance %1").arg(label());
	request_progress(msg, "Loading matches...", size);

	attr = root.attribute("length");
	if (!attr) {
		throw error("Matches node has no 'length' attribute");
	}
	m_target_count = attr.as_int();
	if (m_target_count < 1) {
		throw error("Invalid length in Match node");
	}
	int count = 1;
	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() != str("Match")) {
			throw error("Expected a Match, got a % in concordance", node.name());
		}
		update_progress(count++);

		Handle<Annotation> annot;
		std::unique_ptr<QueryMatch::Target> first_target;
		QueryMatch::Target *last_target = nullptr;
		String path;
		std::vector<double> measurements;
		std::vector<int> points;

		for (auto subnode = node.first_child(); subnode; subnode = subnode.next_sibling())
		{
			if (subnode.name() == str("Annotation"))
			{
				path = subnode.text().get();
				annot = handle_cast<Annotation>(Project::get()->get(path));
			}
			else if (subnode.name() == str("Targets"))
			{
				if (!annot) {
					throw error("A match was found in file '%' but this file is no longer in the current project", path);
				}
				annot->open();

				for (auto target_node = subnode.first_child(); target_node; target_node = target_node.next_sibling())
				{
					attr = target_node.attribute("layer");
					if (!attr) {
						throw error("Missing 'layer' attribute in concordance target");
					}
					// Layer and event indices are serialized 1-based in the XML format.
					int layer = attr.as_int() - 1;
					attr = target_node.attribute("event");
					if (layer < 0 || layer >= annot->size()) {
						throw error("Invalid layer index (%) in match", layer + 1);
					}
					if (!attr) {
						throw error("Missing 'event' attribute in concordance target");
					}
					int index = attr.as_int() - 1;
					auto &events = annot->get_layer_events(layer);
					if (index < 0 || index >= events.size()) {
						throw error("Invalid event index (%) in layer with % events", index + 1, events.size());
					}
					auto event = events[index];
					attr = target_node.attribute("offset");
					if (!attr) {
						throw error("Missing 'offset' attribute in concordance target");
					}
					int offset = attr.as_int();
					attr = target_node.attribute("ref");
					if (!attr) {
						throw error("Missing 'ref' attribute in concordance target");
					}
					bool is_ref = attr.as_bool();
					String value = target_node.text().get();

					if (last_target)
					{
                        last_target->next = std::make_unique<QueryMatch::Target>(event.start, event.end, value, layer, offset, is_ref);
						last_target = last_target->next.get();
					}
					else
					{
                        first_target = std::make_unique<QueryMatch::Target>(event.start, event.end, value, layer, offset, is_ref);
						last_target = first_target.get();
					}
				}
			}
			else if (subnode.name() == str("Measurements"))
			{
				auto text = String(subnode.text().get());
				auto parts = text.split(" ");
				for (auto &s : parts)
				{
					measurements.push_back(parse_numeric_cell(s.view()));
				}
				// The points kept, 1-based, if not all of them (checked once the format of the measurements is known).
				if (auto kept = subnode.attribute("points"))
				{
					for (auto &s : String(kept.value()).split(" "))
					{
						bool ok = false;
						auto p = s.to_int(&ok);
						if (ok) points.push_back(int(p) - 1);
					}
				}
			}
			else
			{
				throw error("Invalid node in Match: %", subnode.name());
			}
		}

		assert(first_target);
		auto match = std::make_unique<QueryMatch>(annot, std::move(first_target));
		match->measurements = std::move(measurements);
		match->points = std::move(points);
		m_matches.append(std::move(match));
	}

#ifdef PHON_TIMING
	auto last_time = clock();
	auto total = double(last_time-first_time) * 1000 / CLOCKS_PER_SEC;
	std::cerr << "Total loading time concordance: " << total << " ms\n";
#endif
}

void Concordance::write()
{
	open();
	xml_document doc;

	auto root = doc.append_child("Phonometrica");
	root.append_attribute("class").set_value(class_name().data());
	// Only write an explicit label if one was set. Otherwise, the filename is used.
	if (!m_label.empty()) {
		root.append_attribute("label").set_value(m_label.data());
	}
	root.append_attribute("type").set_value("text");
	auto metadata_node = root.append_child("Metadata");
	// Skip filter rules in the .phon-conc file: they are view metadata that
	// lives exclusively in the project file. Calling Document::metadata_to_xml
	// directly bypasses DataTable's filter-rule serialization, so the .phon-conc
	// never accumulates stale rules and never overrides the project's
	// authoritative state on reload (see Concordance::preload above).
	Document::metadata_to_xml(metadata_node);

	auto option_node = root.append_child("Options");
	auto ctx_node = option_node.append_child("Context");
	auto type_attr = ctx_node.append_attribute("type");

	switch (m_context_type)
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

	if (m_has_duration) {
		auto dur_node = option_node.append_child("Duration");
		dur_node.append_attribute("enabled").set_value(true);
		dur_node.append_attribute("unit").set_value(m_duration_in_ms ? "ms" : "s");
	}

	if (!m_highlight_targets) {
		option_node.append_child("HighlightTargets").append_attribute("enabled").set_value(false);
	}

	if (m_has_time) {
		option_node.append_child("MeasurementTime").append_attribute("enabled").set_value(true);
	}

	auto matches_node = root.append_child("Matches");
	matches_node.append_attribute("count").set_value(m_matches.size());
	matches_node.append_attribute("length").set_value(m_target_count);

	// ── Formant metadata (new format) ─────────────────────────────────────
	if (m_nformant > 0)
	{
		auto fm = root.append_child("FormantMeta");
		fm.append_child("NFormant").append_child(node_pcdata)
			.set_value(String::convert(intptr_t(m_nformant)).data());
		fm.append_child("HasBandwidth").append_child(node_pcdata)
			.set_value(m_has_bandwidth ? "true" : "false");
		fm.append_child("HasERB").append_child(node_pcdata)
			.set_value(m_has_erb ? "true" : "false");
		fm.append_child("HasBark").append_child(node_pcdata)
			.set_value(m_has_bark ? "true" : "false");
		fm.append_child("HasAutoParams").append_child(node_pcdata)
			.set_value(m_has_auto_params ? "true" : "false");
		fm.append_child("HasPerMatchMaxFreq").append_child(node_pcdata)
			.set_value(m_has_per_match_max_freq ? "true" : "false");
		fm.append_child("PerMatchMaxFreqAvailable").append_child(node_pcdata)
			.set_value(m_per_match_max_freq_available ? "true" : "false");
		fm.append_child("HasSeries").append_child(node_pcdata)
			.set_value(m_has_series ? "true" : "false");
	}

	// ── Pitch metadata ───────────────────────────────────────────────────
	if (m_is_pitch)
	{
		auto pm = root.append_child("PitchMeta");
		pm.append_child("HasSemitones").append_child(node_pcdata)
			.set_value(m_has_semitones ? "true" : "false");
		pm.append_child("SemitoneReference").append_child(node_pcdata)
			.set_value(String::format("%.1f", m_semitone_ref).data());
		pm.append_child("HasERB").append_child(node_pcdata)
			.set_value(m_has_pitch_erb ? "true" : "false");
		pm.append_child("HasPerMatchPitchRange").append_child(node_pcdata)
			.set_value(m_has_per_match_pitch_range ? "true" : "false");
		pm.append_child("PerMatchPitchRangeAvailable").append_child(node_pcdata)
			.set_value(m_per_match_pitch_range_available ? "true" : "false");
		pm.append_child("HasSeries").append_child(node_pcdata)
			.set_value(m_has_series ? "true" : "false");
	}

	// ── Intensity metadata ──────────────────────────────────────────────
	if (m_is_intensity)
	{
		auto im = root.append_child("IntensityMeta");
		im.append_child("HasSeries").append_child(node_pcdata)
			.set_value(m_has_series ? "true" : "false");
	}

	// ── Spectral moments metadata ────────────────────────────────────────
	if (m_is_spectral_moments)
	{
		auto sm = root.append_child("SpectralMomentsMeta");
		sm.append_child("HasCOG").append_child(node_pcdata)
			.set_value(m_sm_cog ? "true" : "false");
		sm.append_child("HasSpread").append_child(node_pcdata)
			.set_value(m_sm_spread ? "true" : "false");
		sm.append_child("HasSkewness").append_child(node_pcdata)
			.set_value(m_sm_skewness ? "true" : "false");
		sm.append_child("HasKurtosis").append_child(node_pcdata)
			.set_value(m_sm_kurtosis ? "true" : "false");
		sm.append_child("HasFlatness").append_child(node_pcdata)
			.set_value(m_sm_flatness ? "true" : "false");
		sm.append_child("FlatnessScale").append_child(node_pcdata)
			.set_value(m_sm_flatness_linear ? "linear" : "dB");
		sm.append_child("HasSeries").append_child(node_pcdata)
			.set_value(m_has_series ? "true" : "false");
	}

	// ── Voice quality metadata ──────────────────────────────────────────
	if (m_is_voice_quality)
	{
		auto vq = root.append_child("VoiceQualityMeta");
		auto emit_flag = [&](const char *name, bool v) {
			vq.append_child(name).append_child(node_pcdata).set_value(v ? "true" : "false");
		};
		emit_flag("HasNumPulses",      m_vq_num_pulses);
		emit_flag("HasVoicing",        m_vq_voicing);
		emit_flag("HasMeanPeriod",     m_vq_mean_period);
		emit_flag("HasMeanF0",         m_vq_mean_f0);
		emit_flag("HasJitterLocal",    m_vq_jitter_local);
		emit_flag("HasJitterLocalAbs", m_vq_jitter_local_abs);
		emit_flag("HasJitterRap",      m_vq_jitter_rap);
		emit_flag("HasJitterPpq5",     m_vq_jitter_ppq5);
		emit_flag("HasJitterDdp",      m_vq_jitter_ddp);
		emit_flag("HasShimmerLocal",   m_vq_shimmer_local);
		emit_flag("HasShimmerLocalDb", m_vq_shimmer_local_db);
		emit_flag("HasShimmerApq3",    m_vq_shimmer_apq3);
		emit_flag("HasShimmerApq5",    m_vq_shimmer_apq5);
		emit_flag("HasShimmerApq11",   m_vq_shimmer_apq11);
		emit_flag("HasHnr",            m_vq_hnr);
		emit_flag("HasH1H2",           m_vq_h1h2);
		emit_flag("HasH1H2Corrected",  m_vq_h1h2_corrected);
	}

	// ── Measurement metadata for wide/long toggle ─────────────────────────
	if (has_measurement_data())
	{
		auto minfo = root.append_child("MeasurementInfo");

		if (is_step_series())
		{
			// Fixed-step series (seconds). The number of points per match is implied by the measurement vectors.
			add_data_node(minfo, "Step", String::format("%.6g", m_measurement_step));
		}
		else
		{
			// Measurement points (percentages)
			String pts;
			for (intptr_t i = 0; i < m_measurement_points.size(); i++)
			{
				if (i > 0) pts.append(' ');
				pts.append(String::format("%.10g", m_measurement_points[i]));
			}
			add_data_node(minfo, "Points", pts);
		}

		minfo.append_child("HasAverage").append_child(node_pcdata)
			.set_value(m_has_average ? "true" : "false");
		minfo.append_child("HasSeries").append_child(node_pcdata)
			.set_value(m_has_series ? "true" : "false");
		minfo.append_child("Layout").append_child(node_pcdata)
			.set_value(m_layout == Layout::Long ? "long" : "wide");
	}

	// ── Column aliases ────────────────────────────────────────────────────
	if (!m_header_aliases.empty())
	{
		auto aliases_node = root.append_child("ColumnAliases");
		for (auto &[key, val] : m_header_aliases)
		{
			auto alias_node = aliases_node.append_child("Alias");
			alias_node.append_attribute("key").set_value(key.data());
			alias_node.append_child(node_pcdata).set_value(val.data());
		}
	}

	// ── Units chosen by the user ──────────────────────────────────────────
	if (!m_unit_overrides.empty())
	{
		auto units_node = root.append_child("ColumnUnits");
		for (auto &[key, val] : m_unit_overrides)
		{
			auto unit_node = units_node.append_child("Unit");
			unit_node.append_attribute("key").set_value(key.data());
			unit_node.append_child(node_pcdata).set_value(val.data());
		}
	}

	// ── Auxiliary columns from merge ──────────────────────────────────────
	if (!m_aux_columns.empty())
	{
		auto aux_node = root.append_child("AuxColumns");
		if (m_aux_pitch_st) aux_node.append_attribute("pitch_st").set_value(true);
		if (m_aux_pitch_erb) aux_node.append_attribute("pitch_erb").set_value(true);
		if (m_aux_formant_erb) aux_node.append_attribute("formant_erb").set_value(true);
		if (m_aux_formant_bark) aux_node.append_attribute("formant_bark").set_value(true);

		for (intptr_t c = 0; c < m_aux_columns.size(); c++)
		{
			auto &col = m_aux_columns[c];
			auto col_node = aux_node.append_child("Column");
			col_node.append_attribute("header").set_value(col.header.data());
			if (!col.unit.empty())
				col_node.append_attribute("unit").set_value(col.unit.data());
			if (!col.origin.empty())
			{
				col_node.append_attribute("origin").set_value(col.origin.expression.data());
				col_node.append_attribute("origin_source").set_value(col.origin.source.data());
				col_node.append_attribute("origin_unit").set_value(col.origin.source_unit.data());
				write_origin_inputs(col_node, col.origin);
			}

			const char *type_str = "text";
			switch (col.type) {
			case AuxColumnType::Numeric:     type_str = "numeric"; break;
			case AuxColumnType::FormantHz:   type_str = "formant_hz"; break;
			case AuxColumnType::BandwidthHz: type_str = "bandwidth_hz"; break;
			case AuxColumnType::PitchHz:     type_str = "pitch_hz"; break;
			case AuxColumnType::IntensityDb: type_str = "intensity_db"; break;
			default: break;
			}
			col_node.append_attribute("type").set_value(type_str);
			if (col.per_point) col_node.append_attribute("per_point").set_value(true);

			if (col.type == AuxColumnType::PitchHz) {
				col_node.append_attribute("semitone_ref").set_value(
					String::format("%.1f", col.semitone_ref).data());
			}

			auto nrows = (col.type == AuxColumnType::Text) ? col.text_data.size() : col.num_data.size();
			for (intptr_t r = 0; r < nrows; r++)
			{
				if (col.type == AuxColumnType::Text) {
					add_data_node(col_node, "Cell", col.text_data[r]);
				} else {
					add_data_node(col_node, "Cell", format_numeric_cell(col.num_data[r]));
				}
			}
		}
	}

	// ── Matches ───────────────────────────────────────────────────────────
	auto msg = String("Writing concordance %1").arg(label());
	request_progress(msg, "Writing matches...", (int)m_matches.size());
	int count = 1;
	int stale_targets = 0;
	for (auto &match : m_matches)
	{
		update_progress(count++);
		stale_targets += match->to_xml(matches_node);
	}

	write_xml(doc, m_path);

	if (stale_targets > 0)
	{
		// These matches were saved with a placeholder event index (1) because
		// their stored start_time no longer maps to an event on the target
		// layer — the referenced annotation was likely edited since the query
		// was run. The file remains loadable, but the placeholder targets
		// will point at the wrong interval; re-running the query is the clean
		// recovery.
		std::cerr << "Warning: " << stale_targets
			<< " match target(s) in concordance \"" << label()
			<< "\" no longer map to any event on their layer and were saved "
			   "with placeholder index 1. The underlying annotation may have "
			   "been edited; consider re-running the query.\n";
	}
}

bool Concordance::has_context() const
{
	return m_context_type != Context::None;
}

void Concordance::find_context()
{
	m_context.clear();

	switch (m_context_type)
	{
		case Context::Labels:
			find_labels_context();
			break;
		case Context::KWIC:
			find_kwic_context();
			break;
		case Context::WithinEvent:
			find_event_context();
			break;
		default:
			break;
	}
}

void Concordance::find_kwic_context()
{
	String sep(EVENT_SEPARATOR);

	for (auto &match : m_matches)
	{
		m_context.append(get_kwic_context(*match, sep));
	}
}

bool Concordance::is_file_info_column(intptr_t col) const
{
	return col < FILE_INFO_COLUMN_COUNT;
}

bool Concordance::is_measurement_time_column(intptr_t col) const
{
	if (!m_has_time) return false;
	auto eff = effective_extra_count();
	if (eff == 0) return false;
	intptr_t lower = FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count();
	if (col < lower || col >= lower + eff) return false;

	// Work in 0-based extras space (d0 = col - lower).
	int d0 = (int)(col - lower);

	if (m_layout == Layout::Long && has_measurement_data())
	{
		// Long mode: extra_j == 3 is Time (abs) when has_time
		return d0 == 2;
	}

	int dfpp = display_fields_per_point();
	int sfpp = stored_fields_per_point();
	if (dfpp == 0) return false;

	// Exclude auto params tail
	int auto_count = (m_has_auto_params ? 2 : 0)
	               + (m_has_per_match_max_freq ? 1 : 0)
	               + (m_has_per_match_pitch_range ? 2 : 0);
	int total = (int)m_extra_headers.size();
	if (auto_count > 0 && d0 >= total - auto_count) return false;

	const int DFPP = dfpp + 1; // has_time is true here

	if (!has_measurement_data())
	{
		// Midpoint: Time is at d0 == 0
		return d0 == 0;
	}

	int npoints_in_series = m_has_series ? (int)m_measurement_points.size() : 0;
	int point_block = npoints_in_series * DFPP;
	if (d0 < point_block)
	{
		int wp = d0 % DFPP;
		return wp == 0; // Time is the first slot in each point group
	}
	// Average group has no Time column
	(void)sfpp;
	return false;
}

const Array<String> &Concordance::property_columns() const
{
	auto revision = Property::revision();
	if (m_property_columns_valid && revision == m_property_revision) {
		return m_property_columns;
	}

	// Categories with a non-empty value in at least one match's file. Many matches share a file: visit each once.
	std::set<String> used;
	std::unordered_set<const Annotation *> seen;
	for (auto &match : m_matches)
	{
		auto *annot = match->annotation().get();
		if (!annot || !seen.insert(annot).second) continue;
		for (auto &p : annot->properties())
		{
			if (!p.value().empty()) used.insert(p.category());
		}
	}

	m_property_columns.clear();
	for (auto &category : Property::get_categories())
	{
		if (used.count(category)) m_property_columns.append(category);
	}
	m_property_revision = revision;
	m_property_columns_valid = true;

	return m_property_columns;
}

bool Concordance::is_metadata_column(intptr_t col) const
{
	intptr_t bound = FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count() + effective_extra_count() + aux_display_column_count();
	return col >= bound;
}

bool Concordance::is_measurement_column(intptr_t col) const
{
	auto eff = effective_extra_count();
	if (eff == 0) return false;
	intptr_t lower = FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count();
	if (col < lower || col >= lower + eff) return false;
	// Time columns are not measurement columns (they're derived, non-editable metadata).
	return !is_measurement_time_column(col);
}

bool Concordance::is_duration_column(intptr_t col) const
{
	if (!m_has_duration) return false;
	intptr_t lower = FILE_INFO_COLUMN_COUNT + context_column_count() + m_target_count;
	return col >= lower && col < lower + m_target_count;
}

void Concordance::find_labels_context()
{
	for (auto &match : m_matches)
	{
		m_context.append(get_labels_context(*match));
	}
}

void Concordance::find_event_context()
{
	for (auto &match : m_matches)
	{
		m_context.append(get_event_context(*match));
	}
}

String Concordance::get_left_context(intptr_t i) const
{
	return has_context() ? m_context[i].first : String();
}

String Concordance::get_right_context(intptr_t i) const
{
	return has_context() ? m_context[i].second : String();
}

bool Concordance::is_target(intptr_t col) const
{
	intptr_t lower = FILE_INFO_COLUMN_COUNT + int(has_context()); // add 1 column for the left context
	intptr_t upper = lower + m_target_count;

	return col >= lower && col < upper;
}

QueryMatch &Concordance::get_match(intptr_t i)
{
	// In long mode, i is a display row — map to the actual match.
	if (m_layout == Layout::Long && has_measurement_data()) {
		return *m_matches[match_for_row(i)];
	}
	return *m_matches[i];
}

int Concordance::match_region_size() const
{
	return m_target_count + context_column_count();
}

int Concordance::context_column_count() const
{
	return has_context() ? 2 : 0;
}

String Concordance::label() const
{
	return m_label.empty() ? Document::label() : m_label;
}

String Concordance::browser_label() const
{
	return m_label.empty() ? Document::browser_label() : m_label;
}

void Concordance::set_label(String value, bool mutate)
{
	m_label = std::move(value);
	if (mutate) m_content_modified = true;
}

void Concordance::modify()
{
	m_content_modified = true;
}

Concordance::RemovedRow Concordance::remove_match(intptr_t mi)
{
	RemovedRow rr;

	// Auxiliary columns: one cell per match, or one per measurement point of the match. Remove them from each column's
	// data so that the next ones stay aligned with the matches.
	for (auto &col : m_aux_columns)
	{
		intptr_t first = col.per_point ? long_row_offset(mi) : mi;
		intptr_t count = col.per_point ? point_count(mi) : 1;
		auto take = [&](auto &data, auto &saved) {
			if (first + count > data.size()) return;
			saved.assign(data.begin() + first, data.begin() + first + count);
			data.remove(first, count);
		};
		rr.aux_text.emplace_back();
		rr.aux_num.emplace_back();
		if (col.type == AuxColumnType::Text) take(col.text_data, rr.aux_text.back());
		else take(col.num_data, rr.aux_num.back());
	}

	rr.match = AutoMatch(m_matches.at(mi).release());
	m_matches.remove_at(mi);

	// Context cache is sized in lock-step with m_matches whenever the
	// concordance has KWIC or labels context. Drop the parallel entry.
	if (mi >= 0 && mi < m_context.size())
	{
		rr.had_context = true;
		rr.context = m_context[mi];
		m_context.remove_at(mi);
	}

	rebuild_row_index();
	m_property_columns_valid = false;
	modify();
	file_modified();

	return rr;
}

void Concordance::restore_match(intptr_t mi, RemovedRow data)
{
	// Restore the aux-column cells, at the rows the match had. The number of aux columns at restore time
	// must match the number captured at remove time; if it differs (e.g. a
	// column was added or removed in the interim) we restore as much as we can.
	const intptr_t first_row = (mi < m_matches.size()) ? long_row_offset(mi) : long_row_count();
	auto n_cols = std::min<intptr_t>(m_aux_columns.size(), (intptr_t) data.aux_text.size());
	for (intptr_t c = 0; c < n_cols; c++)
	{
		auto &col = m_aux_columns[c];
		auto put = [&](auto &cells, auto &saved) {
			intptr_t pos = std::min<intptr_t>(col.per_point ? first_row : mi, cells.size());
			cells.insert(pos, saved.begin(), saved.end());
		};
		if (col.type == AuxColumnType::Text) put(col.text_data, data.aux_text[c]);
		else put(col.num_data, data.aux_num[c]);
	}

	m_matches.insert(mi, std::move(data.match));

	// Restore the context-cache entry. We trust had_context as the source of
	// truth: it is true iff there was an entry to remove at remove time.
	if (data.had_context)
	{
		if (mi >= m_context.size())
			m_context.append(std::move(data.context));
		else
			m_context.insert(mi, std::move(data.context));
	}

	rebuild_row_index();
	m_property_columns_valid = false;
	modify();
	file_modified();
}

void Concordance::check_columns_compatible(const Concordance &other) const
{
	auto n = column_count();
	if (n != other.column_count()) {
		throw error("Cannot combine concordances: they have different numbers of columns (% vs %)", n, other.column_count());
	}
	for (intptr_t j = 0; j < n; j++) {
		auto h1 = get_default_header(j);
		auto h2 = other.get_default_header(j);
		if (h1 != h2) {
			throw error("Cannot combine concordances: column % has different names (\"%\" vs \"%\")", j + 1, h1, h2);
		}
	}
}

void Concordance::copy_metadata_to(Concordance &target) const
{
	target.set_formant_meta(m_nformant, m_has_bandwidth, m_has_erb, m_has_bark, m_has_auto_params);
	target.set_has_per_match_max_freq(m_has_per_match_max_freq);
	target.set_per_match_max_freq_available(m_per_match_max_freq_available);
	if (m_is_pitch) {
		target.set_pitch_meta(m_has_semitones, m_semitone_ref, m_has_pitch_erb);
	}
	// Pitch and voice quality.
	target.set_has_per_match_pitch_range(m_has_per_match_pitch_range);
	target.set_per_match_pitch_range_available(m_per_match_pitch_range_available);
	if (m_is_intensity) {
		target.set_intensity_meta();
	}
	if (m_is_spectral_moments) {
		target.set_spectral_moments_meta(m_sm_cog, m_sm_spread, m_sm_skewness, m_sm_kurtosis, m_sm_flatness,
		                                 m_sm_flatness_linear);
	}
	if (m_is_voice_quality) {
		target.set_voice_quality_meta(
			m_vq_num_pulses, m_vq_voicing, m_vq_mean_period, m_vq_mean_f0,
			m_vq_jitter_local, m_vq_jitter_local_abs,
			m_vq_jitter_rap, m_vq_jitter_ppq5, m_vq_jitter_ddp,
			m_vq_shimmer_local, m_vq_shimmer_local_db,
			m_vq_shimmer_apq3, m_vq_shimmer_apq5, m_vq_shimmer_apq11,
			m_vq_hnr, m_vq_h1h2, m_vq_h1h2_corrected);
	}
	if (is_step_series()) {
		target.set_measurement_step(m_measurement_step);
	}
	else if (has_measurement_data()) {
		target.set_measurement_info(m_measurement_points, m_has_average);
		target.set_has_series(m_has_series);
		target.set_layout(m_layout);
	}
	target.set_has_duration(m_has_duration);
	target.set_duration_in_ms(m_duration_in_ms);
	target.set_has_time(m_has_time);
	target.rebuild_extra_headers();
}

Handle<Concordance> Concordance::derive(Array<AutoMatch> matches, const std::vector<MatchOrigin> &origins,
                                        const String &label, const Concordance *other, bool in_project) const
{
	auto conc = Handle<Concordance>::make(m_target_count, m_context_type, m_context_length, std::move(matches), nullptr);
	conc->set_label(label, false);
	copy_metadata_to(*conc);
	conc->m_header_aliases = m_header_aliases;
	conc->m_unit_overrides = m_unit_overrides;

	// Text of a value of a column that is numeric on one side only.
	auto to_text = [](const AuxColumn &col, intptr_t r) -> String {
		if (col.type == AuxColumnType::Text) return col.text_data[r];
		double x = col.num_data[r];
		if (std::isnan(x)) return String();
		if (x == std::floor(x) && std::abs(x) < 1e15) return String::convert(intptr_t(x));
		return String::convert(x);
	};

	for (intptr_t c = 0; c < m_aux_columns.size(); c++)
	{
		auto &a = m_aux_columns[c];
		auto &b = other ? other->m_aux_columns[c] : a;
		AuxColumn dst;
		dst.header = a.header;
		dst.type = a.type;
		if (b.type != a.type) {
			bool text = a.type == AuxColumnType::Text || b.type == AuxColumnType::Text;
			dst.type = text ? AuxColumnType::Text : AuxColumnType::Numeric;
		}
		dst.per_point = a.per_point || b.per_point;
		dst.semitone_ref = a.semitone_ref;
		dst.unit = a.unit;
		dst.origin = a.origin;

		const intptr_t n = dst.per_point ? conc->long_row_count() : conc->match_count();
		if (dst.type == AuxColumnType::Text) dst.text_data.reserve(n);
		else dst.num_data.reserve(n);

		// Append the value of the match at `origin`, at measurement point `pi` if one of the columns has one per point.
		auto take = [&](const MatchOrigin &origin, intptr_t pi) {
			bool here = origin.here >= 0 && (!dst.per_point || long_row(origin.here, pi) >= 0);
			auto &conc_src = here ? *this : *other;
			auto &src = here ? a : b;
			intptr_t mi = here ? origin.here : origin.there;
			intptr_t r = src.per_point ? conc_src.long_row(mi, pi) : mi;
			if (dst.type == AuxColumnType::Text) dst.text_data.append(to_text(src, r));
			else dst.num_data.append(src.num_data[r]);
		};
		for (intptr_t mi = 0; mi < (intptr_t) origins.size(); mi++)
		{
			if (dst.per_point) {
				for (int p : conc->kept_points(mi)) take(origins[mi], p);
			}
			else {
				take(origins[mi], 0);
			}
		}
		conc->m_aux_columns.append(std::move(dst));
	}
	conc->update_point_columns();

	// Derived columns (ERB, Bark, semitones) that are shown stay shown.
	conc->m_aux_pitch_st     = m_aux_pitch_st     || (other && other->m_aux_pitch_st);
	conc->m_aux_pitch_erb    = m_aux_pitch_erb    || (other && other->m_aux_pitch_erb);
	conc->m_aux_formant_erb  = m_aux_formant_erb  || (other && other->m_aux_formant_erb);
	conc->m_aux_formant_bark = m_aux_formant_bark || (other && other->m_aux_formant_bark);

	if (in_project) Project::get()->data()->append(conc, false);

	return conc;
}

Handle<Concordance> Concordance::unite(const Concordance &other, const String &label) const
{
	check_columns_compatible(other);
	if (m_aux_columns.size() != other.m_aux_columns.size()) {
		throw error("Cannot combine concordances: they have different added columns");
	}
	// The columns of the long layout have the same names whatever the points, but the result has one set of points.
	bool same = same_measurement_points(m_measurement_points, other.m_measurement_points)
	            && std::abs(m_measurement_step - other.m_measurement_step) <= 1e-5 * m_measurement_step
	            && stored_tail_count() == other.stored_tail_count();
	if (!same) {
		throw error("Cannot combine concordances: they have different measurement points or parameters");
	}

	// The matches of both, sorted. If a match is in both, its values come from this concordance, and from the other one
	// for the measurement points that only the other one has.
	std::map<AutoMatch, MatchOrigin, MatchLess> buffer;

	for (intptr_t i = 0; i < m_matches.size(); i++) {
		buffer.try_emplace(std::make_unique<QueryMatch>(*m_matches[i]), MatchOrigin{i, -1});
	}
	for (intptr_t j = 0; j < other.m_matches.size(); j++)
	{
		auto [it, inserted] = buffer.try_emplace(std::make_unique<QueryMatch>(*other.m_matches[j]), MatchOrigin{-1, j});
		auto &origin = it->second;
		if (!inserted && origin.here >= 0 && origin.there < 0 && *it->first == *other.m_matches[j]
		    && same_points(origin.here, other, j))
		{
			origin.there = j;
		}
	}

	Array<AutoMatch> result;
	std::vector<MatchOrigin> origins;
	result.reserve((intptr_t)buffer.size());
	origins.reserve(buffer.size());
	const size_t sfpp = size_t(stored_fields_per_point());
	for (auto &[key, origin] : buffer)
	{
		auto match = std::unique_ptr<QueryMatch>(const_cast<AutoMatch&>(key).release());
		if (origin.here >= 0 && origin.there >= 0 && !match->points.empty())
		{
			// Add the points that only the other concordance has.
			auto &extra = other.m_matches[origin.there]->measurements;
			std::vector<int> all;
			auto mine = kept_points(origin.here), theirs = other.kept_points(origin.there);
			std::set_union(mine.begin(), mine.end(), theirs.begin(), theirs.end(), std::back_inserter(all));
			for (int p : theirs)
			{
				if (std::binary_search(mine.begin(), mine.end(), p)) continue;
				for (size_t k = size_t(p) * sfpp; k < size_t(p + 1) * sfpp && k < extra.size(); k++) {
					match->measurements[k] = extra[k];
				}
			}
			match->points = all;
			update_average(*match);
			restrict_points(*match, std::move(all));
		}
		result.append(std::move(match));
		origins.push_back(origin);
	}

	auto conc = derive(std::move(result), origins, label, &other);

	// Names given to columns in the other concordance only.
	for (auto &[key, val] : other.m_header_aliases) {
		if (m_header_aliases.find(key) == m_header_aliases.end() && !conc->has_column_named(val)) {
			conc->set_header_alias(key, val);
		}
	}

	return conc;
}

Handle<Concordance> Concordance::select_common(const Concordance &other, bool common, const String &label) const
{
	check_columns_compatible(other);

	// The other concordance's matches in order (a subset made by a script can be in any order).
	std::vector<intptr_t> order(size_t(other.m_matches.size()));
	std::iota(order.begin(), order.end(), 0);
	std::stable_sort(order.begin(), order.end(),
	                 [&](intptr_t x, intptr_t y) { return *other.m_matches[x] < *other.m_matches[y]; });
	auto find = [&](const QueryMatch &match) -> intptr_t {
		auto it = std::lower_bound(order.begin(), order.end(), match,
		                           [&](intptr_t x, const QueryMatch &m) { return *other.m_matches[x] < m; });
		for (; it != order.end() && !(match < *other.m_matches[*it]); ++it) {
			if (*other.m_matches[*it] == match) return *it;
		}
		return -1;
	};

	const bool by_row = is_long_layout() && other.is_long_layout();
	Array<AutoMatch> result;
	std::vector<MatchOrigin> origins;

	for (intptr_t i = 0; i < m_matches.size(); i++)
	{
		auto copy = std::make_unique<QueryMatch>(*m_matches[i]);
		intptr_t j = find(*copy);
		if (j >= 0 && by_row && same_points(i, other, j))
		{
			// The rows are the points of the match: keep those that are (or are not) in the other concordance.
			auto mine = kept_points(i), theirs = other.kept_points(j);
			std::vector<int> kept;
			if (common)
				std::set_intersection(mine.begin(), mine.end(), theirs.begin(), theirs.end(), std::back_inserter(kept));
			else
				std::set_difference(mine.begin(), mine.end(), theirs.begin(), theirs.end(), std::back_inserter(kept));
			if (kept.empty()) continue;
			if (kept.size() < mine.size()) restrict_points(*copy, std::move(kept));
		}
		else if ((j >= 0) != common)
		{
			continue;
		}
		result.append(std::move(copy));
		origins.push_back(MatchOrigin{i, -1});
	}

	return derive(std::move(result), origins, label);
}

Handle<Concordance> Concordance::intersect(const Concordance &other, const String &label) const
{
	return select_common(other, true, label);
}

Handle<Concordance> Concordance::complement(const Concordance &other, const String &label) const
{
	return select_common(other, false, label);
}

Handle<Concordance> Concordance::subset(const std::vector<int> &rows_0based, const String &label, bool in_project) const
{
	const intptr_t nrow = row_count();
	const bool long_layout = is_long_layout();
	Array<AutoMatch> result;
	std::vector<MatchOrigin> origins;
	std::vector<int> kept;   // points of the current match, in long layout

	auto finish_match = [&]() {
		if (kept.empty()) return;
		auto match = std::make_unique<QueryMatch>(*m_matches[origins.back().here]);
		if ((intptr_t) kept.size() < point_count(origins.back().here)) restrict_points(*match, kept);
		result.append(std::move(match));
		kept.clear();
	};

	for (int row : rows_0based)
	{
		if (row < 0 || row >= nrow) continue;
		if (!long_layout)
		{
			result.append(std::make_unique<QueryMatch>(*m_matches[row]));
			origins.push_back(MatchOrigin{row, -1});
			continue;
		}
		// Consecutive rows of the same match, in order, stay one match. (A row that goes back, if the rows are not
		// sorted, starts a copy of the match, as a row listed twice does in wide layout.)
		intptr_t mi = match_for_row(row);
		int point = (int) point_for_row(row);
		if (kept.empty() || origins.back().here != mi || point <= kept.back())
		{
			finish_match();
			origins.push_back(MatchOrigin{mi, -1});
		}
		kept.push_back(point);
	}
	finish_match();

	return derive(std::move(result), origins, label, nullptr, in_project);
}

Handle<Dataset> Concordance::select(const std::vector<int> &rows, const std::vector<intptr_t> &columns,
                                    const String &label) const
{
	auto result = Dataset::create_empty(intptr_t(rows.size()));
	result->set_label(label, false);

	// The type of a column depends on all its cells, so that it does not change with the rows selected.
	auto column_type = [this](intptr_t j) -> CellType {
		double x;
		if (row_count() > 0 && numeric_cell(0, j, x)) return CellType::Number;
		auto type = CellType::Empty;
		bool missing = false;
		for (intptr_t i = 0; i < row_count(); i++)
		{
			auto t = cell_type(i, j);
			if (t == CellType::Text) return t;
			if (t == CellType::Empty) missing = true;
			else if (type == CellType::Empty) type = t;
			else if (t != type) return CellType::Text;
		}
		// A Boolean column cannot have missing values.
		return type == CellType::Empty || (type == CellType::Boolean && missing) ? CellType::Text : type;
	};

	for (auto j : columns)
	{
		auto name = get_header(j);
		if (result->find_column(name) >= 0) throw error("The column \"%\" is selected twice", name);

		switch (column_type(j))
		{
		case CellType::Number:
		{
			std::vector<double> values;
			for (int i : rows)
			{
				auto property = cell_property(i, j);
				bool stored = property.valid() && property.type() == typeid(double);
				values.push_back(stored ? property.numeric_value() : get_number(i, j));
			}
			result->add_numeric_column(name, values);
			break;
		}
		case CellType::Boolean:
		{
			std::vector<bool> values;
			for (int i : rows) values.push_back(cell_property(i, j).boolean_value());
			result->add_boolean_column(name, values);
			break;
		}
		default:
		{
			std::vector<String> values;
			for (int i : rows) values.push_back(get_cell(i, j));
			result->add_text_column(name, values);
		}
		}
		auto k = result->column_count() - 1;
		result->set_unit(k, get_unit(j));
		result->set_origin(k, get_origin(j));
	}

	return result;
}

void Concordance::append_new_column(AuxColumn col)
{
	Array<String> names;
	names.append(col.header);
	check_new_column_names(names, "Cannot add column");

	const intptr_t size = (col.type == AuxColumnType::Text) ? col.text_data.size() : col.num_data.size();
	if (size != row_count()) {
		throw error("Cannot add column '%': expected % values, got %", col.header, row_count(), size);
	}

	// In long layout, a row is a measurement point: the values can differ between the points of a match.
	col.per_point = is_long_layout();
	if (col.per_point && !is_step_series())
	{
		// The names the column has in wide layout, if its values do differ.
		for (intptr_t p = 0; p < m_measurement_points.size(); p++) names.append(col.header + point_suffix(p));
		for (intptr_t k = 1; k < names.size(); k++)
		{
			if (has_column_named(names[k])) {
				throw error("Cannot add column \"%\": there is already a column named \"%\"", col.header, names[k]);
			}
		}
	}

	m_aux_columns.append(std::move(col));
	update_point_columns(m_aux_columns.size() - 1);
	modify();
}

void Concordance::add_numeric_column(const String &header, const std::vector<double> &values)
{
	AuxColumn col;
	col.header = header;
	col.type = AuxColumnType::Numeric;
	col.num_data = Array<double>(values.data(), (intptr_t) values.size());
	append_new_column(std::move(col));
}

void Concordance::add_text_column(const String &header, const std::vector<String> &values)
{
	AuxColumn col;
	col.header = header;
	col.type = AuxColumnType::Text;
	col.text_data = Array<String>(values.data(), (intptr_t) values.size());
	append_new_column(std::move(col));
}

void Concordance::append_aux_columns(Array<AuxColumn> columns)
{
	Array<String> names;
	for (auto &col : columns) names.append(col.header);
	check_new_column_names(names, "Cannot add columns");

	for (auto &col : columns)
	{
		intptr_t size = (col.type == AuxColumnType::Text) ? col.text_data.size() : col.num_data.size();
		intptr_t n = col.per_point ? long_row_count() : m_matches.size();
		if (size != n) {
			throw error("Cannot add column '%': expected % values, got %", col.header, n, size);
		}
	}

	const intptr_t first = m_aux_columns.size();
	for (auto &col : columns) {
		m_aux_columns.append(std::move(col));
	}
	update_point_columns(first);
	modify();
}

ProtocolApplyResult Concordance::apply_protocol(intptr_t source_col, const Protocol &protocol, bool translate)
{
	const intptr_t n_cols = column_count();
	if (source_col < 0 || source_col >= n_cols) {
		throw error("Cannot apply protocol: column index % is out of range (0..%)", source_col, n_cols - 1);
	}
	if (is_measurement_column(source_col)) {
		throw error("Cannot apply protocol to a measurement column (column %)", source_col);
	}

	const intptr_t n_rows = row_count();

	// Read displayed text of the source column. get_cell() handles every column type uniformly,
	// so targets, aux text columns, file-info, context, and metadata all work.
	Array<String> source(n_rows);
	for (intptr_t i = 0; i < n_rows; i++) {
		source.append(get_cell(i, source_col));
	}

	// Delegate the actual splitting and recoding to the free function. Explicit namespace
	// qualification is required because the member name here hides the free function.
	ProtocolApplyResult result = phonometrica::apply_protocol(source, protocol, translate);

	// Check every field name before adding anything, so that a clash leaves the concordance unchanged. A field named
	// like an existing column (e.g. "Left context" when the concordance shows context) would create a duplicate column.
	check_new_column_names(result.headers, "Cannot apply protocol");

	// Append each output column as a text aux column. add_text_column calls modify() for each,
	// which is fine — the concordance is dirtied regardless of how many columns we add.
	for (intptr_t j = 0; j < result.headers.size(); j++)
	{
		std::vector<String> col_values;
		col_values.reserve((size_t)result.columns[j].size());
		for (intptr_t i = 0; i < result.columns[j].size(); i++) {
			col_values.push_back(result.columns[j][i]);
		}
		add_text_column(result.headers[j], col_values);
	}

	return result;
}

bool Concordance::matches_equal(const Concordance &other) const
{
	if (m_matches.size() != other.m_matches.size()) return false;

	for (intptr_t i = 0; i < m_matches.size(); i++)
	{
		if (*m_matches[i] != *other.m_matches[i]) return false;
	}
	return true;
}

bool Concordance::rows_equal(const Concordance &other) const
{
	if (!matches_equal(other)) return false;
	if (!is_long_layout() && !other.is_long_layout()) return true;
	if (is_long_layout() != other.is_long_layout())
	{
		// One row per match on both sides if the long one has a single point per match.
		auto &conc = is_long_layout() ? *this : other;
		for (intptr_t mi = 0; mi < conc.m_matches.size(); mi++) {
			if (conc.point_count(mi) != 1) return false;
		}
		return true;
	}

	for (intptr_t mi = 0; mi < m_matches.size(); mi++) {
		if (!same_points(mi, other, mi) || kept_points(mi) != other.kept_points(mi)) return false;
	}
	return true;
}

Handle<Concordance> Concordance::merge(const DataTable &other, const String &label,
                                       const Array<std::pair<String, intptr_t>> &columns_to_add) const
{
	if (row_count() != other.row_count()) {
		throw error("Cannot merge: tables have different numbers of rows (% vs %)", row_count(), other.row_count());
	}

	{
		Array<String> names;
		for (auto &entry : columns_to_add) names.append(entry.first);
		check_new_column_names(names, "Cannot merge");
	}

	// Same matches, but other measurement points: the rows do not correspond, whatever their number.
	auto *other_conc = dynamic_cast<const Concordance *>(&other);
	if (other_conc && matches_equal(*other_conc) && !rows_equal(*other_conc)) {
		throw error("Cannot merge: the rows of the two concordances are not the same measurement points");
	}

	// Start with a copy of this concordance.
	auto result = Handle<Concordance>::make(*this);
	result->m_loaded = true;
	result->set_label(label, false);

	const intptr_t nrows = row_count();

	for (intptr_t idx = 0; idx < columns_to_add.size(); idx++)
	{
		auto &[hdr, b_col] = columns_to_add[idx];

		AuxColumn col;
		col.header = hdr;
		col.per_point = is_long_layout();

		// Detect type from source
		if (other_conc && other_conc->is_stored_measurement(b_col))
		{
			col.type = other_conc->get_measurement_type(b_col);
			if (col.type == AuxColumnType::PitchHz) {
				col.semitone_ref = other_conc->semitone_reference();
			}
			col.num_data.resize(nrows);
			for (intptr_t i = 0; i < nrows; i++) {
				col.num_data[i] = other_conc->get_raw_measurement_value(i, b_col);
			}
		}
		else
		{
			// Try to parse as numeric
			bool all_numeric = true;
			Array<double> nums;
			nums.resize(nrows);
			for (intptr_t i = 0; i < nrows; i++)
			{
				auto cell = other.get_cell(i, b_col);
				if (cell == "nan" || cell.empty()) {
					nums[i] = std::nan("");
				} else {
					// The text decides the type; the value is read as stored (not rounded for display).
					bool ok;
					cell.to_float(&ok);
					if (!ok) { all_numeric = false; break; }
					nums[i] = other.get_number(i, b_col);
				}
			}

			if (all_numeric)
			{
				col.type = AuxColumnType::Numeric;
				col.num_data = std::move(nums);
			}
			else
			{
				col.type = AuxColumnType::Text;
				col.text_data.resize(nrows);
				for (intptr_t i = 0; i < nrows; i++) {
					col.text_data[i] = other.get_cell(i, b_col);
				}
			}
		}

		result->m_aux_columns.append(std::move(col));
	}

	result->update_point_columns(m_aux_columns.size());

	auto parent = Project::get()->data().get();
	parent->append(result, false);

	return result;
}

// ── Aux column display logic ────────────────────────────────────────────────

intptr_t Concordance::aux_display_column_count() const
{
	intptr_t total = 0;
	for (intptr_t c = 0; c < m_aux_columns.size(); c++) {
		total += aux_col_display_width(c);
	}
	return total;
}

int Concordance::aux_col_display_width(intptr_t c) const
{
	return aux_base_width(c) * (aux_is_split(c) ? (int) m_measurement_points.size() : 1);
}

bool Concordance::aux_is_split(intptr_t c) const
{
	auto &col = m_aux_columns[c];
	return col.per_point && col.varies && !is_long_layout();
}

bool Concordance::is_point_aux(intptr_t col) const
{
	intptr_t c = resolve_aux_column(col);
	return c >= 0 && m_aux_columns[c].per_point && m_aux_columns[c].varies;
}

intptr_t Concordance::aux_value_index(intptr_t c, intptr_t row, intptr_t k) const
{
	const bool long_layout = is_long_layout();
	if (!m_aux_columns[c].per_point) return long_layout ? match_for_row(row) : row;
	if (long_layout) return row;
	// Wide layout: the point of the sub-column or, if all the points have the same value, the first one.
	return aux_is_split(c) ? long_row(row, k / aux_base_width(c)) : long_row_offset(row);
}

int Concordance::aux_base_width(intptr_t c) const
{
	auto &col = m_aux_columns[c];
	switch (col.type) {
	case AuxColumnType::PitchHz:
		return 1 + (m_aux_pitch_st ? 1 : 0) + (m_aux_pitch_erb ? 1 : 0);
	case AuxColumnType::FormantHz:
	case AuxColumnType::BandwidthHz:
		return 1 + (m_aux_formant_erb ? 1 : 0) + (m_aux_formant_bark ? 1 : 0);
	default:
		return 1;
	}
}

intptr_t Concordance::resolve_aux_column(intptr_t display_col) const
{
	if (m_aux_columns.empty()) return -1;

	// The aux region starts right after measurement/extra columns.
	intptr_t aux_start = FILE_INFO_COLUMN_COUNT + context_column_count()
	                   + m_target_count + duration_column_count()
	                   + effective_extra_count();
	intptr_t aux_end = aux_start + aux_display_column_count();

	if (display_col < aux_start || display_col >= aux_end) return -1;

	// Walk through stored aux columns to find which one owns this display column.
	intptr_t j = display_col - aux_start; // 0-based position within aux region
	for (intptr_t c = 0; c < m_aux_columns.size(); c++)
	{
		int dw = aux_col_display_width(c);
		if (j < dw) return c;
		j -= dw;
	}

	return -1; // shouldn't happen
}

void Concordance::remove_aux_column(intptr_t c)
{
	assert(c >= 0 && c < m_aux_columns.size());
	m_aux_columns.remove_at(c);
	modify();
}

Concordance::AuxColumn Concordance::extract_aux_column(intptr_t c)
{
	assert(c >= 0 && c < m_aux_columns.size());
	auto col = std::move(m_aux_columns[c]);
	m_aux_columns.remove_at(c);
	modify();
	return col;
}

void Concordance::restore_aux_column(intptr_t c, AuxColumn col)
{
	if (c >= m_aux_columns.size())
		m_aux_columns.append(std::move(col));
	else
		m_aux_columns.insert(c, std::move(col));
	modify();
}

String Concordance::aux_display_header(intptr_t c, intptr_t k) const
{
	// One column per measurement point: name it like the measurements.
	if (aux_is_split(c))
	{
		const int width = aux_base_width(c);
		return aux_value_header(c, k % width) + point_suffix(k / width);
	}
	return aux_value_header(c, k);
}

String Concordance::aux_value_header(intptr_t c, intptr_t k) const
{
	auto &col = m_aux_columns[c];
	if (k == 0) return col.header;

	// Derived headers
	int derived = (int)(k - 1); // 0-based within derived columns

	switch (col.type) {
	case AuxColumnType::PitchHz:
		if (m_aux_pitch_st && derived == 0) {
			return col.header + " [ST]";
		}
		return col.header + " [ERB]";
	case AuxColumnType::FormantHz:
	case AuxColumnType::BandwidthHz:
		if (m_aux_formant_erb && derived == 0) {
			return col.header + " [ERB]";
		}
		return col.header + " [Bark]";
	default:
		return col.header;
	}
}

String Concordance::aux_display_value(intptr_t c, intptr_t row, intptr_t k, NumericCell *num) const
{
	// See cell_value(): with `num`, numeric sub-columns hand back their value unformatted.
	auto number = [num](double value, auto &&format) -> String {
		if (num) {
			num->numeric = true;
			num->value = value;
			return String();
		}
		return format();
	};

	auto &col = m_aux_columns[c];
	const intptr_t r = aux_value_index(c, row, k);
	k %= aux_base_width(c);

	if (col.type == AuxColumnType::Text) {
		return (r >= 0 && r < col.text_data.size()) ? col.text_data[r] : String();
	}

	// All other types use num_data
	if (r < 0) return number(std::nan(""), [] { return String("nan"); });
	if (r >= col.num_data.size()) return String();
	double val = col.num_data[r];

	if (k == 0) {
		// Base value
		if (num) return number(val, [] { return String(); });
		if (std::isnan(val)) return "nan";
		if (col.type == AuxColumnType::IntensityDb)
			return String::format("%.1f", val);
		if (col.type == AuxColumnType::Numeric) {
			if (std::isfinite(val) && val == std::floor(val))
				return String::convert(intptr_t(val));
			return String::convert(val);
		}
		// FormantHz, BandwidthHz, PitchHz — format with hz_decimals
		int hz_dec = 1;
		try { hz_dec = Settings::get_int("display", "hz_decimals"); }
		catch (...) { }
		char fmt[16];
		std::snprintf(fmt, sizeof(fmt), "%%.%df", hz_dec);
		return String::format(fmt, val);
	}

	// Derived value
	if (!std::isfinite(val) || val <= 0) return number(std::nan(""), [] { return String("nan"); });

	int derived = (int)(k - 1);

	if (col.type == AuxColumnType::PitchHz) {
		if (m_aux_pitch_st && derived == 0) {
			double st = speech::hertz_to_semitones(val, col.semitone_ref);
			return number(st, [&] { return String::format("%.2f", st); });
		}
		double erb = speech::hertz_to_erb(val);
		return number(erb, [&] { return String::format("%.2f", erb); });
	}

	if (col.type == AuxColumnType::FormantHz || col.type == AuxColumnType::BandwidthHz) {
		if (m_aux_formant_erb && derived == 0) {
			double erb = speech::hertz_to_erb(val);
			return number(erb, [&] { return String::format("%.3f", erb); });
		}
		double bark = speech::hertz_to_bark(val);
		return number(bark, [&] { return String::format("%.3f", bark); });
	}

	return "nan";
}

bool Concordance::has_aux_pitch() const
{
	for (intptr_t c = 0; c < m_aux_columns.size(); c++) {
		if (m_aux_columns[c].type == AuxColumnType::PitchHz) return true;
	}
	return false;
}

bool Concordance::has_aux_formant() const
{
	for (intptr_t c = 0; c < m_aux_columns.size(); c++) {
		auto t = m_aux_columns[c].type;
		if (t == AuxColumnType::FormantHz || t == AuxColumnType::BandwidthHz) return true;
	}
	return false;
}

void Concordance::set_aux_pitch_semitones(bool b) { m_aux_pitch_st = b; }
void Concordance::set_aux_pitch_erb(bool b) { m_aux_pitch_erb = b; }
void Concordance::set_aux_formant_erb(bool b) { m_aux_formant_erb = b; }
void Concordance::set_aux_formant_bark(bool b) { m_aux_formant_bark = b; }

// ── Measurement column introspection (for merge) ────────────────────────────

bool Concordance::is_stored_measurement(intptr_t col) const
{
	if (!is_measurement_column(col)) return false;
	intptr_t extra_j = col - (FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count());
	return stored_index_for_column(extra_j, 0) >= 0;
}

Concordance::AuxColumnType Concordance::get_measurement_type(intptr_t col) const
{
	if (!is_measurement_column(col)) return AuxColumnType::Numeric;

	if (m_is_intensity) return AuxColumnType::IntensityDb;
	if (m_is_pitch) return AuxColumnType::PitchHz;

	// Formant: determine if formant Hz or bandwidth Hz — account for per-point Time
	// columns and non-uniform point/avg groups.
	intptr_t extra_j = col - (FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count());
	int d0 = (int)extra_j; // 0-based within extra columns
	int dfpp = display_fields_per_point();
	int sfpp = stored_fields_per_point();
	if (dfpp == 0) return AuxColumnType::Numeric;

	int within_group = 0;
	if (is_long_layout())
	{
		// Long: Step, Time (normalized), [Time], then one group.
		within_group = d0 - 2 - (m_has_time ? 1 : 0);
	}
	else if (!has_measurement_data())
	{
		// Midpoint: one group, optional leading Time column.
		within_group = d0 - (m_has_time ? 1 : 0);
	}
	else
	{
		const int DFPP = dfpp + (m_has_time ? 1 : 0);
		int npoints_in_series = m_has_series ? (int)m_measurement_points.size() : 0;
		int point_block = npoints_in_series * DFPP;
		if (d0 < point_block) {
			int wp = d0 % DFPP;
			within_group = wp - (m_has_time ? 1 : 0);
		} else {
			// Average group (no Time)
			within_group = d0 - point_block;
		}
	}

	int nf = m_nformant;
	if (within_group < 0) return AuxColumnType::Numeric;
	if (within_group < nf) return AuxColumnType::FormantHz;
	if (m_has_bandwidth && within_group < nf + nf) return AuxColumnType::BandwidthHz;
	(void)sfpp;

	return AuxColumnType::Numeric;
}

double Concordance::get_raw_measurement_value(intptr_t row, intptr_t col) const
{
	if (!is_measurement_column(col)) return std::nan("");

	intptr_t extra_j = col - (FILE_INFO_COLUMN_COUNT + m_target_count + context_column_count() + duration_column_count());
	intptr_t stored_idx = stored_index_for_column(extra_j, row);
	if (stored_idx < 0) return std::nan("");

	intptr_t mi = (m_layout == Layout::Long && has_measurement_data()) ? match_for_row(row) : row;
	auto &meas = m_matches[mi]->measurements;
	if (stored_idx < (intptr_t)meas.size()) return meas[stored_idx];
	return std::nan("");
}

bool Concordance::update_match(intptr_t i, intptr_t target)
{
	bool modified;
	auto result = m_matches[i]->update(target, modified);
	if (modified) modify();

	return result;
}

bool Concordance::is_layer(intptr_t col) const
{
	return col == 1;
}

void Concordance::update_context(intptr_t i)
{
	if (this->has_context())
	{
		if (m_context_type == Context::KWIC)
		{
			m_context[i] = get_kwic_context(*m_matches[i], EVENT_SEPARATOR);
			m_content_modified = true;
		}
		else if (m_context_type == Context::Labels)
		{
			m_context[i] = get_labels_context(*m_matches[i]);
			m_content_modified = true;
		}
		else if (m_context_type == Context::WithinEvent)
		{
			m_context[i] = get_event_context(*m_matches[i]);
			m_content_modified = true;
		}
	}
}

std::pair<String, String> Concordance::get_kwic_context(const QueryMatch &match, const String &sep) const
{
	auto target = match.reference_target();
	auto annot = match.annotation().get();
	std::pair<String, String> ctx;

	if (target)
	{
        auto i = annot->get_event_index(target->layer, target->start_time);
		assert(i >= 0);
		auto offset = target->offset;
		ctx.first = annot->left_context(target->layer, i, offset, m_context_length, sep);
		offset += target->value.size();
		ctx.second = annot->right_context(target->layer, i, offset, m_context_length, sep);
	}

	return ctx;
}

std::pair<String, String> Concordance::get_labels_context(const QueryMatch &match) const
{
	auto target = match.reference_target();
	std::pair<String, String> ctx;

	if (target)
	{
		auto &annot = *match.annotation();
		auto &events = annot.get_layer_events(target->layer);
        auto i = annot.get_event_index(target->layer, target->start_time);
		assert(i >= 0);
        ctx.first = (i == 0) ? String() : events[i-1].text;
        ctx.second = (i == events.size() - 1) ? String() : events[i+1].text;
	}

	return ctx;
}

std::pair<String, String> Concordance::get_event_context(const QueryMatch &match) const
{
	auto target = match.reference_target();
	auto annot = match.annotation().get();
	std::pair<String, String> ctx;

	if (target)
	{
		auto i = annot->get_event_index(target->layer, target->start_time);
		assert(i >= 0);
		auto &label = annot->get_layer_events(target->layer)[i].text;

		// Split the matched event's own label at the match: left = text before the match,
		// right = text after it. Unlike KWIC this never spans neighbouring events, and unlike
		// Labels it stays inside the matched event. Offsets are byte positions (as used by
		// Annotation::left_context / right_context). The bounds are clamped defensively in case
		// the annotation was edited after the query was run, so a stale offset cannot run the
		// iterator past the end of the label.
		auto begin = label.begin();
		auto end = label.end();
		intptr_t span = end - begin;
		intptr_t off = (target->offset < span) ? target->offset : span;
		auto lo = begin + off;
		intptr_t vlen = (intptr_t) target->value.size();
		if (vlen > end - lo) vlen = end - lo;
		auto hi = lo + vlen;
		ctx.first = String(label.mid(begin, lo));
		ctx.second = String(label.mid(hi, end));
	}

	return ctx;
}

std::pair<String, String> Concordance::get_context(intptr_t i) const
{
	if (has_context()) {
		return m_context[i];
	}

	return std::pair<String, String>();
}

intptr_t Concordance::effective_extra_count() const
{
	if (m_layout == Layout::Long && has_measurement_data())
	{
		// Step + Time(normalized) + one group of base headers (un-suffixed) +
		// per-match trailing columns (auto-mode Max freq/LPC order, or override Max freq).
		intptr_t tail = (m_has_auto_params ? 2 : 0)
		              + (m_has_per_match_max_freq ? 1 : 0)
	               + (m_has_per_match_pitch_range ? 2 : 0);
		return 2 + m_base_headers.size() + tail;
	}
	return m_extra_headers.size();
}

intptr_t Concordance::match_for_row(intptr_t i) const
{
	// i is a 0-based display row.
	if (!m_row_offsets.empty())
	{
		// Each match expands to a variable number of rows: find the last match whose first row is <= i.
		// Matches with no point have an empty range and are skipped by upper_bound.
		auto it = std::upper_bound(m_row_offsets.begin(), m_row_offsets.end(), i);
		return intptr_t(it - m_row_offsets.begin()) - 1;
	}
	// Each match expands to npoints rows.
	intptr_t npoints = m_measurement_points.size();
	return i / npoints; // 0-based match index
}

intptr_t Concordance::point_for_row(intptr_t i) const
{
	// i is a 0-based display row. Returns 0-based point index within the match, among the points that were measured.
	if (!m_row_offsets.empty())
	{
		intptr_t mi = match_for_row(i);
		intptr_t k = i - m_row_offsets[mi];
		if (mi >= m_matches.size()) return k;
		auto &points = m_matches[mi]->points;
		return points.empty() ? k : points[size_t(k)];
	}
	intptr_t npoints = m_measurement_points.size();
	return i % npoints;
}

intptr_t Concordance::first_row_for_match(intptr_t mi) const
{
	return is_long_layout() ? long_row_offset(mi) : mi;
}

} // namespace phonometrica
