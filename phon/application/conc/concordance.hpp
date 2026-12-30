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
 * Created: 08/02/2021                                                                                                 *
 *                                                                                                                     *
 * Purpose: a Concordance represents the result of a query.                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_CONCORDANCE_HPP
#define PHONOMETRICA_CONCORDANCE_HPP

#include <limits>
#include <map>
#include <vector>
#include <phon/application/data_table.hpp>
#include <phon/application/conc/match.hpp>

namespace phonometrica {

// Forward declarations (full definitions in phon/application/protocol.hpp and protocol_apply.hpp).
class Protocol;
struct ProtocolApplyResult;

class Concordance : public DataTable
{
public:

	String class_name() const override { return "Concordance"; }

	enum class Context
	{
		None,       // no context
		Labels,     // labels from surrounding events
		KWIC,       // keyword in context (n characters, spanning neighbouring events)
		WithinEvent // text left/right of the match inside the matched event's own label only
	};

	enum class Layout
	{
		Wide,  // one row per match; per-point data in separate columns
		Long   // one row per time point; Step and Time columns added
	};

	enum class AuxColumnType
	{
		Text,          // generic text
		Numeric,       // generic number (no conversion)
		FormantHz,     // formant in Hz → can toggle ERB, Bark
		BandwidthHz,   // bandwidth in Hz → can toggle ERB, Bark
		PitchHz,       // F0 in Hz → can toggle semitones, ERB-rate
		IntensityDb    // intensity in dB → no derived toggles
	};

	/// A column added to the concordance. It holds one value per match or, when it was added in long layout, one value
	/// per measurement point, i.e. per row of that layout (`per_point`): the values of a computed column can differ
	/// between the points of a match. In wide layout, such a column is shown as one column per point, like the
	/// measurements ("X(10%)", "X(50%)"...), or as a single column if its values never differ within a match.
	struct AuxColumn
	{
		String header;
		AuxColumnType type = AuxColumnType::Text;
		bool per_point = false;    // one value per row of the long layout, rather than per match
		bool varies = false;       // per_point: values differ between the points of some match (see update_point_columns())
		Array<double> num_data;    // used for Numeric and measurement types
		Array<String> text_data;   // used for Text type
		double semitone_ref = 100; // semitone reference Hz (PitchHz only)
		String unit;               // unit of a Text or Numeric column (measurement types have default units)
		ColumnOrigin origin;       // how the column was computed, if by a transformation
	};

	/// Snapshot of everything tied to a single match row, captured by remove_match()
	/// and consumed by restore_match() to support undo. Beyond the match itself we
	/// must save the context cache entry (if any) and the cells of the match in each
	/// auxiliary column (one, or one per point), since all of these are indexed in
	/// lock-step with m_matches or with the rows of the long layout.
	struct RemovedRow
	{
		AutoMatch match;
		bool had_context = false;
		std::pair<String, String> context;
		// One entry per aux column, in column order. Only the field matching the
		// column's type carries data; the other is empty.
		std::vector<std::vector<String>> aux_text;
		std::vector<std::vector<double>> aux_num;
	};

	Concordance(Directory *parent, const String &path);

	Concordance(intptr_t target_count, Context ctx, intptr_t context_length, Array<AutoMatch> matches, Directory *parent,
				const String &path = String());

	Concordance(const Concordance &other);

	intptr_t target_count() const { return m_target_count; }

	String get_header(intptr_t j) const override;

	String get_cell(intptr_t i, intptr_t j) const override;

	/// Numeric cells (times, durations, measurements and the values computed from them, numeric aux columns) are
	/// returned as stored, not rounded to the display precision of get_cell().
	double get_number(intptr_t i, intptr_t j) const override;

	/// True if cell (i, j) holds a number, which is then in `value` (NaN when missing). Whether a column holds
	/// numbers depends on the column, not on its cells: times, durations, measurements, numeric aux columns.
	bool numeric_cell(intptr_t i, intptr_t j, double &value) const;

	/// Numbers are written in full, like a dataset's ("%.15g", integers without decimals), not rounded to the
	/// display precision.
	String csv_cell(intptr_t i, intptr_t j) const override;
	void write_xlsx_cell(intptr_t i, intptr_t j, utils::XlsxRowWriter &row) const override;

	void set_cell(intptr_t i, intptr_t j, const String &value) override;

	intptr_t row_count() const override;

	intptr_t column_count() const override;

	bool empty() const override;

	void find_context();

	bool has_context() const;

	bool is_target(intptr_t col) const;

	bool is_left_context(intptr_t col) const;

	bool is_right_context(intptr_t col) const;

	bool is_time(intptr_t col) const;

	bool is_layer(intptr_t col) const;

	QueryMatch &get_match(intptr_t i);

	bool is_file_info_column(intptr_t col) const;

	bool is_metadata_column(intptr_t col) const;

	/// Property categories shown as columns, in the project's category order: only those that at least one match's
	/// file has a non-empty value for. Recomputed when matches are removed/restored or any file's properties change.
	const Array<String> &property_columns() const;

	bool is_measurement_column(intptr_t col) const;

	bool is_duration_column(intptr_t col) const;

	/// True if column `col` (0-based) is a measurement-time column (derived, non-editable).
	/// Applies to both Wide (per-point or midpoint) and Long (absolute Time) layouts.
	bool is_measurement_time_column(intptr_t col) const;

	/// True if column `col` (0-based) is a stored formant or bandwidth value that can be edited.
	bool is_editable_measurement(intptr_t col) const;

	/// True if column `col` (0-based) is the base (non-derived) display column of an auxiliary
	/// column added via merge() or apply_protocol(). Derived ERB/Bark/ST display columns are
	/// computed from the base value and remain read-only.
	bool is_editable_aux(intptr_t col) const;

	/// True if column `col` (0-based) is editable — either a measurement cell or an aux base cell.
	/// This is the unified predicate the GUI uses to decide whether a cell opens an editor.
	bool is_editable_cell(intptr_t col) const;

	// ── Wide-mode extra columns (formant measurements) ───────────────────

	bool has_extra_columns() const { return !m_extra_headers.empty(); }

	intptr_t extra_column_count() const { return m_extra_headers.size(); }

	// ── Formant metadata ─────────────────────────────────────────────────
	// ERB and Bark values are computed on the fly from stored formant values.
	// Only raw formants (F) and bandwidths (B) are stored in match.measurements.

	int nformant() const { return m_nformant; }
	bool has_bandwidth() const { return m_has_bandwidth; }
	bool has_erb() const { return m_has_erb; }
	bool has_bark() const { return m_has_bark; }
	bool has_auto_params() const { return m_has_auto_params; }

	/// True iff the concordance carries a trailing per-match "Max freq" column
	/// (set when FormantQuery is in manual mode with a per-property override active).
	/// Mutually exclusive with has_auto_params (which is true only in Weenink mode).
	/// This is the *display* flag; toggle via set_has_per_match_max_freq to show/hide.
	bool has_per_match_max_freq() const { return m_has_per_match_max_freq; }

	/// True iff the per-match Max freq data is stored in each match's measurement
	/// vector (set once at query execute time when override is active). This stays
	/// true even after the user hides the column via the Display menu, so they can
	/// re-show it later without re-running the query.
	bool per_match_max_freq_available() const { return m_per_match_max_freq_available; }

	/// True iff the concordance carries two trailing per-match columns "Min pitch"
	/// and "Max pitch" (set when PitchQuery has a per-property pitch-range override active).
	bool has_per_match_pitch_range() const { return m_has_per_match_pitch_range; }

	/// True iff the per-match Min/Max pitch data is stored (see has_per_match_max_freq_available).
	bool per_match_pitch_range_available() const { return m_per_match_pitch_range_available; }

	/// Set formant metadata. Called by FormantQuery::execute() when creating a new concordance.
	void set_formant_meta(int nformant, bool bandwidth, bool erb, bool bark, bool auto_params);

	/// Set the per-match Max freq flag (manual + override case).
	/// When the value changes, rebuilds the extra-headers list and marks the
	/// concordance as modified so the table re-renders. Safe to call during
	/// query execution (it's followed by an explicit rebuild_extra_headers()
	/// in execute(), so the extra rebuild is a no-op refresh).
	void set_has_per_match_max_freq(bool b);

	/// Set the data-availability flag (called at query execute time only).
	void set_per_match_max_freq_available(bool b) { m_per_match_max_freq_available = b; }

	/// Set the per-match pitch range columns flag (pitch override case).
	/// Same behaviour as set_has_per_match_max_freq.
	void set_has_per_match_pitch_range(bool b);

	/// Set the pitch-range data-availability flag (called at query execute time only).
	void set_per_match_pitch_range_available(bool b) { m_per_match_pitch_range_available = b; }

	/// Toggle ERB display columns (recomputed on the fly).
	void set_has_erb(bool b);

	/// Toggle Bark display columns (recomputed on the fly).
	void set_has_bark(bool b);

	/// Number of raw fields stored per measurement point.
	/// Formant: nformant + (has_bandwidth ? nformant : 0). Pitch/Intensity: 1.
	/// Spectral moments: number of enabled moments.
	int stored_fields_per_point() const;

	/// Number of display fields per measurement point: stored + computed (ERB, Bark, semitones).
	int display_fields_per_point() const;

	/// Rebuild m_extra_headers and m_base_headers from measurement metadata.
	/// Must be called after changing display flags or measurement metadata.
	void rebuild_extra_headers();

	// ── Pitch metadata ──────────────────────────────────────────────────
	// Semitones and ERB-rate are computed on the fly from stored F0 values.
	// Only raw F0 in Hz is stored in match.measurements.

	bool is_pitch() const { return m_is_pitch; }
	bool has_semitones() const { return m_has_semitones; }
	bool has_pitch_erb() const { return m_has_pitch_erb; }
	double semitone_reference() const { return m_semitone_ref; }

	/// Set pitch metadata. Called by PitchQuery::execute() when creating a new concordance.
	void set_pitch_meta(bool semitones, double st_ref, bool erb);

	/// Toggle semitone display columns (recomputed on the fly).
	void set_has_semitones(bool b);

	/// Toggle pitch ERB display columns (recomputed on the fly).
	void set_has_pitch_erb(bool b);

	// ── Intensity metadata ──────────────────────────────────────────────
	// Only raw intensity in dB is stored per match. No computed columns.

	bool is_intensity() const { return m_is_intensity; }

	/// Set intensity metadata. Called by IntensityQuery::execute().
	void set_intensity_meta();

	// ── Spectral shape metadata ──────────────────────────────────────────
	// COG, Spread, Skewness, Kurtosis and Flatness are stored per match. No computed columns.

	bool is_spectral_moments() const { return m_is_spectral_moments; }

	/// Set spectral shape metadata. Called by SpectralMomentsQuery::execute().
	void set_spectral_moments_meta(bool cog, bool spread, bool skewness, bool kurtosis, bool flatness,
	                               bool flatness_linear);

	// ── Voice quality metadata ───────────────────────────────────────────
	// Pulses, jitter, shimmer, HNR are stored per match. No computed columns.
	// Values are stored in display units (ms, %, µs, dB, Hz) so CSV exports
	// are immediately readable without per-column scaling.

	bool is_voice_quality() const { return m_is_voice_quality; }

	/// Set voice quality metadata. Called by VoiceQualityQuery::execute().
	void set_voice_quality_meta(bool num_pulses, bool voicing, bool mean_period, bool mean_f0,
	                            bool jitter_local, bool jitter_local_abs,
	                            bool jitter_rap, bool jitter_ppq5, bool jitter_ddp,
	                            bool shimmer_local, bool shimmer_local_db,
	                            bool shimmer_apq3, bool shimmer_apq5, bool shimmer_apq11,
	                            bool hnr, bool h1h2 = false, bool h1h2_corrected = false);

	// ── Duration metadata ───────────────────────────────────────────────

	bool has_duration() const { return m_has_duration; }

	void set_has_duration(bool b) { m_has_duration = b; }

	bool duration_in_ms() const { return m_duration_in_ms; }

	void set_duration_in_ms(bool b) { m_duration_in_ms = b; }

	// ── Measurement time metadata ───────────────────────────────────────
	// Optional "measurement time" columns (absolute seconds). Derived from
	// the reference target's event boundaries and the measurement method
	// (midpoint or per-point percentages); no extra data stored per match.
	// Controlled by the query-level "Add measurement time" option and by
	// the display-menu toggle.

	bool has_time() const { return m_has_time; }

	/// Toggle measurement-time column(s). Rebuilds display headers.
	void set_has_time(bool b);

	int duration_column_count() const { return m_has_duration ? m_target_count : 0; }

	bool highlight_targets() const { return m_highlight_targets; }

	void set_highlight_targets(bool b) { m_highlight_targets = b; }

	// ── Layout toggle (wide/long) ────────────────────────────────────────

	Layout layout() const { return m_layout; }

	// Fixed-step series can only be displayed in long layout: the number of points varies across matches.
	// A concordance that holds only the average over the points has nothing to show on one row per point: it is wide.
	void set_layout(Layout l);

	// True if this concordance has per-point measurement data (n-point or fixed-step), i.e. a long layout exists.
	bool has_measurement_data() const { return !m_measurement_points.empty() || is_step_series(); }

	// True if the layout can be toggled between wide and long (n-point data only: fixed-step data is long-only, and the
	// average alone wide-only).
	bool can_toggle_layout() const { return !m_measurement_points.empty() && m_has_series && !is_step_series(); }

	// True if the current display is the long layout over per-point data (one row per measurement point).
	bool is_long_layout() const { return m_layout == Layout::Long && has_measurement_data(); }

	// ── Fixed-step series ────────────────────────────────────────────────
	// Measurements are taken every `step` seconds across each match, so the number of points varies from one match
	// to the next. Each match's measurement vector is laid out as
	//     [point 0 fields] ... [point n-1 fields] [per-match trailing columns] [time of point 0 (s)]
	// and the number of points n is derived from the vector's size. Point k is at time t0 + k * step.

	bool is_step_series() const { return m_measurement_step > 0; }

	double measurement_step() const { return m_measurement_step; }

	/// Switch this concordance to fixed-step series (step in seconds). Forces the long layout.
	void set_measurement_step(double step);

	/// Number of matches (independent of the layout; row_count() counts display rows).
	intptr_t match_count() const { return m_matches.size(); }

	/// Number of measurement points of the match at 0-based index `mi` that are in the concordance, i.e. its number of
	/// rows in long layout. A selection of rows can keep only some of the points that were measured.
	intptr_t point_count(intptr_t mi) const;

	/// True if the matches do not all have the same number of rows in long layout: fixed-step series, or a selection of
	/// rows that kept only some points of a match.
	bool has_uneven_matches() const { return !m_row_offsets.empty(); }

	/// Recompute the row index of the long layout. Must be called whenever matches are added/removed or the metadata
	/// that determines the measurement vector's layout changes. There is no index when all matches have the same points.
	void rebuild_row_index();

	/// Set measurement points and average flag (called by FormantQuery::execute()).
	void set_measurement_info(Array<double> points, bool has_average);

	void set_has_series(bool b) { m_has_series = b; }

	const Array<double> &measurement_points() const { return m_measurement_points; }

	// ── Column aliases ───────────────────────────────────────────────────
	// Users can rename any column header. The system remembers the default header
	// name internally and uses it for identification.

	// ── Units ──────────────────────────────────────────────────────────
	// Measurement columns get their unit from the query (F1 → Hz, Duration (ms) → ms...): see default_unit(). The user
	// can replace it; the replacement is kept by default header, like aliases, so that it survives renaming and
	// display changes. Added and imported columns carry their own unit.

	String get_unit(intptr_t j) const override;

	void set_unit(intptr_t j, const String &unit) override;

	ColumnOrigin get_origin(intptr_t j) const override;

	void set_origin(intptr_t j, const ColumnOrigin &origin) override;

	/// Unit that column j (0-based) has unless the user changed it: from the query for measurement columns.
	String default_unit(intptr_t j) const;

	/// Set a display alias for the column whose default header is `default_header`.
	void set_header_alias(const String &default_header, const String &alias);

	/// Remove the alias for the given default header, reverting to the default name.
	void clear_header_alias(const String &default_header);

	/// Get the alias map (for serialization / UI).
	const std::map<String, String> &header_aliases() const { return m_header_aliases; }

	const std::map<String, String> &unit_overrides() const { return m_unit_overrides; }

	// ── Other ────────────────────────────────────────────────────────────

	String label() const override;

	String browser_label() const override;

	void set_label(String value, bool mutate);

	void modify();

	/// Remove the match at 0-based index `mi` (a match index, not a row of the long
	/// layout) along with its parallel context-cache entry and aux-column cells.
	/// Returns a RemovedRow that captures every part needed by restore_match() to
	/// put the match back exactly as it was.
	RemovedRow remove_match(intptr_t mi);

	/// Reinsert a match previously captured by remove_match() at 0-based match index
	/// `mi`, restoring the match, the context cache entry (if any), and the cells
	/// of the match in each auxiliary column.
	void restore_match(intptr_t mi, RemovedRow data);

	/// Set operations. In long layout they work on rows: a point of a match is in the intersection if it is in both
	/// concordances. Otherwise they work on matches. In a union, a match that is in both has the points of either.
	Handle<Concordance> unite(const Concordance &other, const String &label) const;

	Handle<Concordance> intersect(const Concordance &other, const String &label) const;

	Handle<Concordance> complement(const Concordance &other, const String &label) const;

	/// Create a subset containing only the specified rows (0-based indices of the current layout). In long layout, a
	/// match of which only some rows are listed keeps only these measurement points (see QueryMatch::points).
	/// The result is a new in-memory Concordance added to the project.
	Handle<Concordance> subset(const std::vector<int> &rows_0based, const String &label) const;

	/// True if `name` is the name of a column of this concordance: its displayed name (alias) or its default name.
	/// Measurement columns of the other layout (wide/long) are included, since toggling the layout must not create
	/// duplicates either. Column `except_col` (0-based, -1 for none) is ignored, for renaming that column.
	bool has_column_named(const String &name, intptr_t except_col = -1) const override;

	/// Append a new numeric auxiliary column with the given header and values.
	/// The values vector must have exactly row_count() elements: one per match, or one per measurement point in long
	/// layout. Throws if the header is already used.
	void add_numeric_column(const String &header, const std::vector<double> &values);

	/// Append a new text auxiliary column with the given header and values.
	/// The values vector must have exactly row_count() elements.
	void add_text_column(const String &header, const std::vector<String> &values);

	/// Append auxiliary columns, all or none. Each column must hold one value per match (match_count(), whatever the
	/// layout) or, if it is marked `per_point`, one per row of the long layout. Throws, leaving the concordance
	/// unchanged, if a header is already used or a column has the wrong number of values.
	void append_aux_columns(Array<AuxColumn> columns);

	/// Apply a coding protocol to the text of column `source_col` (0-based), appending one new
	/// text aux column per protocol field. Cells are read via get_cell() so any text column is
	/// accepted (targets, aux columns, file info, context, metadata); measurement (numeric)
	/// columns are rejected. When `translate` is true (default), raw captures are replaced by
	/// the protocol's human-readable labels; when false, raw captures are kept. The source
	/// column is not modified or hidden — column visibility is a view-layer concern.
	/// Rows that fail to match the protocol yield empty cells across all new columns and are
	/// reported via the returned ProtocolApplyResult's `failed_rows` list.
	ProtocolApplyResult apply_protocol(intptr_t source_col, const Protocol &protocol, bool translate = true);

	/// Check that this concordance has the same columns (count and names) as `other`.
	/// Throws an error with a descriptive message if the columns are incompatible.
	void check_columns_compatible(const Concordance &other) const;

	/// Check that this concordance has the same matches as `other`.
	bool matches_equal(const Concordance &other) const;

	/// Check that the rows of both concordances correspond: row i is the same match in both and, when both are in long
	/// layout, the same measurement point.
	bool rows_equal(const Concordance &other) const;

	/// Horizontal merge: add columns from `other` to a copy of this concordance.
	/// `columns_to_add` is a list of (display_header, B_column_index) pairs; types are auto-detected.
	Handle<Concordance> merge(const DataTable &other, const String &label,
	                          const Array<std::pair<String, intptr_t>> &columns_to_add) const;

	intptr_t aux_stored_count() const { return m_aux_columns.size(); }
	intptr_t aux_display_column_count() const;

	/// Returns the number of display columns produced by aux column c (0-based).
	int aux_col_display_width(intptr_t c) const;

	/// Given a 0-based display column index, return the 0-based stored aux column index
	/// if it falls in the aux region, or -1 if it does not.
	intptr_t resolve_aux_column(intptr_t display_col) const;

	/// Name of the stored aux column at 0-based index c (a column can be shown as several, one per point).
	const String &aux_header(intptr_t c) const { return m_aux_columns[c].header; }

	/// True if display column `col` is an aux column whose values differ between the points of a match.
	bool is_point_aux(intptr_t col) const;

	/// Remove the stored aux column at 0-based index c.
	void remove_aux_column(intptr_t c);

	/// Extract an aux column, removing it from the concordance and returning it for undo storage.
	AuxColumn extract_aux_column(intptr_t c);

	/// Restore a previously extracted aux column at position c (0-based).
	void restore_aux_column(intptr_t c, AuxColumn col);

	/// True if any aux column of the given measurement type exists.
	bool has_aux_pitch() const;
	bool has_aux_formant() const;

	// ── Aux toggle flags ────────────────────────────────────────────────
	bool aux_pitch_semitones() const { return m_aux_pitch_st; }
	bool aux_pitch_erb() const { return m_aux_pitch_erb; }
	bool aux_formant_erb() const { return m_aux_formant_erb; }
	bool aux_formant_bark() const { return m_aux_formant_bark; }

	void set_aux_pitch_semitones(bool b);
	void set_aux_pitch_erb(bool b);
	void set_aux_formant_erb(bool b);
	void set_aux_formant_bark(bool b);

	// ── Measurement column introspection (for merge) ────────────────────
	/// True if col is a stored (non-derived) measurement column.
	bool is_stored_measurement(intptr_t col) const;

	/// Returns the type tag for a stored measurement column.
	AuxColumnType get_measurement_type(intptr_t col) const;

	/// Returns the raw stored double for a measurement column, NaN otherwise.
	double get_raw_measurement_value(intptr_t row, intptr_t col) const;

	bool update_match(intptr_t i, intptr_t target);

	void update_context(intptr_t i);

	std::pair<String, String> get_context(intptr_t i) const;

	/// Compute the default (non-aliased) header for column j (0-based).
	String get_default_header(intptr_t j) const;

	/// Returns a unique concordance number (1, 2, 3...) for default naming.
	static int next_id();

protected:

	/// Copy all measurement/display metadata from this concordance to `target`.
	void copy_metadata_to(Concordance &target) const;

	void preload();

	void load() override;

	void write() override;

	void parse_options_from_xml(xml_node root);

	void parse_matches_from_xml(xml_node root);

	void find_labels_context();

	String get_left_context(intptr_t i) const;

	String get_right_context(intptr_t i) const;

	void find_kwic_context();

	void find_event_context();

	std::pair<String, String> get_kwic_context(const QueryMatch &match, const String &sep) const;

	std::pair<String, String> get_labels_context(const QueryMatch &match) const;

	std::pair<String, String> get_event_context(const QueryMatch &match) const;

	int match_region_size() const;

	int context_column_count() const;

	// Number of extra columns in the current layout.
	intptr_t effective_extra_count() const;

public:
	// In long mode, map display row i (0-based) to match index and point index.
	intptr_t match_for_row(intptr_t i) const;  // 0-based match index

	/// In long layout, rows are the points of each match's trajectory: a
	/// match is a series (see DataTable::row_series).
	intptr_t row_series(intptr_t i) const override { return is_long_layout() ? match_for_row(i) : -1; }
	intptr_t point_for_row(intptr_t i) const;  // 0-based point index

	/// First display row (0-based) of match `mi` in long layout (== mi in wide layout).
	intptr_t first_row_for_match(intptr_t mi) const;

protected:
	/// Number of per-match trailing values stored after the point groups (auto params, Max freq, pitch range).
	int stored_tail_count() const;

	/// Number of measurement points stored for a match, whether or not they are all in the concordance.
	intptr_t stored_point_count(const QueryMatch &match) const;

	/// True if point `pi` (0-based) of match `mi` is in the concordance.
	bool has_point(intptr_t mi, intptr_t pi) const;

	/// Rows of the long layout, whatever the current one: the columns that hold one value per point are indexed by them.
	intptr_t long_row_count() const;

	/// First row of match `mi` in the long layout, whatever the current one.
	intptr_t long_row_offset(intptr_t mi) const;

	/// Row of point `pi` of match `mi` in the long layout, whatever the current one; -1 if this point is not in the
	/// concordance.
	intptr_t long_row(intptr_t mi, intptr_t pi) const;

	/// Points of match `mi` in the concordance (0-based, ascending).
	std::vector<int> kept_points(intptr_t mi) const;

	/// Keep only the given points (0-based, ascending) of a match of this concordance: the fields of the others become
	/// NaN, and the average over the points is computed again from those that are left.
	void restrict_points(QueryMatch &match, std::vector<int> kept) const;

	/// Recompute the average over the points from those of the match that are in the concordance.
	void update_average(QueryMatch &match) const;

	/// True if the match at `mi` was measured at the same points as the match at `mj` of `other`.
	bool same_points(intptr_t mi, const Concordance &other, intptr_t mj) const;

	/// Determine which per-point columns have values that differ within a match (AuxColumn::varies), from stored aux
	/// column `first_col` on. Done when columns are added, loaded or derived and when the layout changes, but not when a
	/// cell is edited, so that the columns of the wide layout do not change under the user.
	void update_point_columns(intptr_t first_col = 0);

	/// Suffix of the column names for measurement point `pi`, e.g. "(10%)" (n-point data).
	String point_suffix(intptr_t pi) const;

	/// Display columns of aux column c for one value: the value itself, and its conversions that are shown.
	int aux_base_width(intptr_t c) const;

	/// True if aux column c is shown as one column per measurement point.
	bool aux_is_split(intptr_t c) const;

	/// Position in aux column c of the value shown at display row `row`, in sub-column `k`; -1 if there is none, because
	/// the measurement point of the sub-column is not in the concordance.
	intptr_t aux_value_index(intptr_t c, intptr_t row, intptr_t k) const;

	/// Check the name of a new column, then append it.
	void append_new_column(AuxColumn col);

	/// Where a match of a derived concordance comes from: its index in this concordance and, in a union, in the other
	/// one (-1 if it is not there). If it is in both, this concordance comes first.
	struct MatchOrigin
	{
		intptr_t here = -1;
		intptr_t there = -1;
	};

	/// Make a concordance from matches derived from this one (and from `other`, in a union): metadata, names, units and
	/// added columns, whose values follow `origins` (one per match). It is added to the project.
	Handle<Concordance> derive(Array<AutoMatch> matches, const std::vector<MatchOrigin> &origins, const String &label,
	                           const Concordance *other = nullptr) const;

	/// Shared by intersect() and complement().
	Handle<Concordance> select_common(const Concordance &other, bool common, const String &label) const;

	/// Time (s) of point `pi` of match `mi`: fixed-step series read t0 from the match; n-point series interpolate
	/// within the reference target.
	double point_time(intptr_t mi, intptr_t pi) const;

	/// Resolve a display column within a measurement group to a double value.
	/// `meas` is the match's measurement vector; `stored_base` is the offset for this group;
	/// `within_group` is the 0-based index within the display group.
	double resolve_group_value(const std::vector<double> &meas, int stored_base, int within_group) const;

	/// Format a measurement value for display based on its column type within a group.
	/// Formants/bandwidths use the global "formant_display/hz_decimals" setting.
	/// ERB/Bark use 2 additional decimal places.
	String format_measurement(double val, int within_group) const;

	/// Return the stored measurement index for an editable column, or -1 if not editable.
	/// `extra_j` is 0-based index within extra columns; `row` is 0-based display row.
	intptr_t stored_index_for_column(intptr_t extra_j, intptr_t row) const;

	/// Detect formant metadata from old-format headers and migrate measurement vectors.
	void normalize_after_load();

	/// Return the display header for the k-th display sub-column (0-based) of aux column c (0-based).
	String aux_display_header(intptr_t c, intptr_t k) const;

	/// Same, leaving out the measurement point of a column shown as one column per point: `k` is in one point's group.
	String aux_value_header(intptr_t c, intptr_t k) const;

	/// Default unit of the k-th display sub-column of aux column c.
	String aux_default_unit(intptr_t c, intptr_t k) const;

	/// Unit of a measurement column from its default header and the query's metadata.
	String measurement_unit(const String &header) const;

	/// A cell read as a number: filled by cell_value() when the cell holds one.
	struct NumericCell
	{
		bool numeric = false;
		double value = std::numeric_limits<double>::quiet_NaN();
	};

	/// Return the display value for the k-th display sub-column (0-based) of aux column c, at display row `row`
	/// (0-based). With `num`, numeric sub-columns fill it with the unformatted value instead (see cell_value()).
	String aux_display_value(intptr_t c, intptr_t row, intptr_t k, NumericCell *num = nullptr) const;

	/// Shared by get_cell() and get_number(). With `num`, a cell that holds a number sets num->numeric and
	/// num->value (unformatted) and returns an empty string; other cells are returned as text.
	String cell_value(intptr_t i, intptr_t j, NumericCell *num) const;

	Array<AutoMatch> m_matches;

	// Left and right context
	Array<std::pair<String,String>> m_context;

	// Extra column headers for acoustic measurements — wide mode
	// (rebuilt dynamically from formant metadata by rebuild_extra_headers())
	Array<String> m_extra_headers;

	// Measurement metadata for wide/long toggle
	Array<double> m_measurement_points;    // percentages (e.g. 25, 50, 75)
	Array<String> m_base_headers;          // un-suffixed names for one point (rebuilt dynamically)

	// ── Formant metadata ─────────────────────────────────────────────────
	// ERB/Bark are computed on the fly. Only F and B values are stored per match.

	int m_nformant = 0;               // number of formants (e.g. 3 for F1, F2, F3)
	bool m_has_bandwidth = false;     // whether bandwidth (B) columns are stored
	bool m_has_erb = false;           // whether ERB display columns are active
	bool m_has_bark = false;          // whether Bark display columns are active
	bool m_has_auto_params = false;   // whether auto LPC params are stored (2 values at end)
	bool m_has_per_match_max_freq = false; // manual + override: single Max freq column at end (display)
	bool m_per_match_max_freq_available = false; // data is stored in meas (set at query exec time)
	bool m_has_per_match_pitch_range = false; // pitch override: Min pitch + Max pitch columns at end (display)
	bool m_per_match_pitch_range_available = false; // data is stored in meas (set at query exec time)
	bool m_has_series = true;         // NPoint: per-point series data present
	bool m_has_average = false;       // NPoint: average group present

	// Cache for property_columns(): valid while m_property_revision == Property::revision() and the matches are unchanged.
	mutable Array<String> m_property_columns;
	mutable uint64_t m_property_revision = 0;
	mutable bool m_property_columns_valid = false;
	double m_measurement_step = 0;    // fixed-step series: step in seconds (0 = not a fixed-step series)
	std::vector<intptr_t> m_row_offsets; // long layout: first row of each match (+ total at the end); empty if all
	                                     // matches have all of m_measurement_points

	// ── Pitch metadata ──────────────────────────────────────────────────
	// Semitones and ERB-rate are computed on the fly. Only F0 in Hz is stored per match.

	bool m_is_pitch = false;          // true if this concordance holds pitch data
	bool m_has_semitones = false;     // whether semitone display columns are active
	double m_semitone_ref = 100;      // Hz (reference for semitone conversion)
	bool m_has_pitch_erb = false;     // whether ERB-rate display columns are active

	// ── Intensity metadata ──────────────────────────────────────────────

	bool m_is_intensity = false;      // true if this concordance holds intensity data

	// ── Spectral moments metadata ────────────────────────────────────────

	bool m_is_spectral_moments = false;   // true if this concordance holds spectral moments data
	bool m_sm_cog = true;                 // COG column enabled
	bool m_sm_spread = true;              // Spread column enabled
	bool m_sm_skewness = true;            // Skewness column enabled
	bool m_sm_kurtosis = true;            // Kurtosis column enabled
	bool m_sm_flatness = false;           // Flatness column enabled (absent from concordances saved before it)
	bool m_sm_flatness_linear = false;    // Flatness as a ratio in [0, 1] rather than in dB

	// ── Voice quality metadata ───────────────────────────────────────────

	bool m_is_voice_quality = false;      // true if this concordance holds voice quality data
	bool m_vq_num_pulses       = false;   // Number of pulses
	bool m_vq_voicing          = false;   // Voicing fraction (%)
	bool m_vq_mean_period      = false;   // Mean period (ms)
	bool m_vq_mean_f0          = false;   // Mean F0 (Hz)
	bool m_vq_jitter_local     = false;   // Jitter local (%)
	bool m_vq_jitter_local_abs = false;   // Jitter local absolute (µs)
	bool m_vq_jitter_rap       = false;   // RAP (%)
	bool m_vq_jitter_ppq5      = false;   // PPQ5 (%)
	bool m_vq_jitter_ddp       = false;   // DDP (%)
	bool m_vq_shimmer_local    = false;   // Shimmer local (%)
	bool m_vq_shimmer_local_db = false;   // Shimmer local (dB)
	bool m_vq_shimmer_apq3     = false;   // APQ3 (%)
	bool m_vq_shimmer_apq5     = false;   // APQ5 (%)
	bool m_vq_shimmer_apq11    = false;   // APQ11 (%)
	bool m_vq_hnr              = false;   // HNR (dB)
	bool m_vq_h1h2             = false;   // H1-H2 (dB)
	bool m_vq_h1h2_corrected   = false;   // H1*-H2* (dB)

	// ── Duration metadata ───────────────────────────────────────────────

	bool m_has_duration = false;       // true if duration column(s) are present
	bool m_duration_in_ms = false;     // true if durations are in milliseconds
	bool m_highlight_targets = true;   // bold red targets in the view

	// ── Measurement time metadata ───────────────────────────────────────

	bool m_has_time = false;           // true if measurement-time column(s) are present

	// ── Column aliases ───────────────────────────────────────────────────

	std::map<String, String> m_header_aliases;


	// Units chosen by the user, by default header (an empty unit removes the default one).

	std::map<String, String> m_unit_overrides;   // default_header → user display name

	// ── Auxiliary columns from horizontal merge ──────────────────────────

	Array<AuxColumn> m_aux_columns;     // typed aux columns

	bool m_aux_pitch_st = false;        // show semitone columns for merged F0
	bool m_aux_pitch_erb = false;       // show ERB-rate columns for merged F0
	bool m_aux_formant_erb = false;     // show ERB columns for merged formants
	bool m_aux_formant_bark = false;    // show Bark columns for merged formants

	String m_label;

	int m_target_count = 0;

	int m_context_length = 0;

	Context m_context_type = Context::None;

	Layout m_layout = Layout::Wide;
};



} // namespace phonometrica

#endif // PHONOMETRICA_CONCORDANCE_HPP
