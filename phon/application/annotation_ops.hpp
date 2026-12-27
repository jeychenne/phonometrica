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
 * Created: 12/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: structural transformations on annotations and sounds. Each function produces a *new* document under a      *
 * given output path, writes it to disk, and returns a freshly-allocated Handle<>. None of these functions touch the   *
 * Project: the caller (a GUI dialog or a scripting binding) decides whether and how to add the result to the project. *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ANNOTATION_OPS_HPP
#define PHONOMETRICA_ANNOTATION_OPS_HPP

#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
#include <phon/application/annotation.hpp>
#include <phon/application/sound.hpp>
#include <phon/analysis/fir_filter.hpp>

namespace phonometrica {

// Default tolerance (in seconds) for considering two annotation durations
// "the same" in merge_annotations. One millisecond is one frame at 1 kHz — well
// below the time resolution of any practical phonetic workflow.
constexpr double DEFAULT_DURATION_TOLERANCE = 1e-3;


//----------------------------------------------------------------------------------------------------------------------
//  Annotation operations
//----------------------------------------------------------------------------------------------------------------------


// Duplicate `src` under `out_path`. The output format follows the source.
// Properties, description, and sound binding are preserved.
Handle<Annotation>
duplicate_annotation(Annotation &src, const String &out_path);


// Extract the layers at the given 0-based indices, in input order, into a new
// annotation. Indices must be distinct, within range, and the span must be
// non-empty. The sound binding is preserved (duration unchanged). Properties
// and description are inherited from the source.
//
// `output_format` chooses the on-disk serialization format. Pass
// Annotation::Type::Native or Annotation::Type::TextGrid; Undefined defers
// to the source's format.
Handle<Annotation>
extract_layers(Annotation &src,
               std::span<const intptr_t> layer_indices,
               const String &out_path,
               Annotation::Type output_format = Annotation::Type::Undefined);


// How merge_layers treats labelled events that overlap in time.
enum class LayerMergeMode
{
	// Keep every boundary of both layers: overlapping intervals are cut where either of them starts or ends, and
	// each piece gets the labels of the intervals that cover it.
	SplitOverlaps,

	// Fuse intervals that overlap into a single interval spanning them all, labelled with their labels in time order.
	FuseOverlaps
};


// Merge two layers of the same kind into a new layer called `label`; the sources are not modified.
//
// Interval layers: only labelled intervals count. Where only one layer has a labelled interval, the result has that
// interval; where both do, overlaps are handled according to `mode`, and labels are joined with `separator` (two
// identical labels on the same stretch are kept once). The time not covered by any labelled interval is filled with
// empty intervals, from the earliest to the latest boundary of either layer, so that two layers covering the whole
// sound give a layer covering the whole sound.
//
// Instant layers: the result has the instants of both layers; instants at the same time are fused into one instant,
// whose labels are joined with `separator`. `mode` does not apply.
//
// Throws if one layer has intervals and the other instants.
Layer
merge_layers(const Layer &first, const Layer &second, const String &label,
             LayerMergeMode mode = LayerMergeMode::SplitOverlaps, const String &separator = String(" "));


// Merge `base`'s layers with the layers of every annotation in `others`. All
// inputs must have the same duration within `tolerance`. Duration is defined
// as the bound sound's duration when the annotation has a sound binding, and
// as the max event end time across all layers otherwise.
//
// Layers from `others` are appended to a deep copy of `base`'s layers in the
// order they appear in the span. Label collisions are disambiguated by
// appending " (2)", " (3)", … to the duplicate.
//
// Sound binding is inherited from `base`. Properties: every property of every
// input is copied into the result; on category collision, the first input
// wins (`base` overrides all the others, and `others[j]` overrides `others[k]`
// for j < k). Description is taken from `base`.
Handle<Annotation>
merge_annotations(Annotation &base,
                  std::span<const Handle<Annotation>> others,
                  const String &out_path,
                  Annotation::Type output_format = Annotation::Type::Undefined,
                  double duration_tolerance = DEFAULT_DURATION_TOLERANCE);


// Same as above, keeping only some layers of each annotation. `layers` has one entry per input, `base` first and then
// `others` in order: the 0-based indices of the layers to keep from that input, in the order they are wanted. An entry
// may be empty (the annotation contributes no layer, though its properties are still merged), but at least one layer
// must be kept overall. The duration check applies to every input.
Handle<Annotation>
merge_annotations(Annotation &base,
                  std::span<const Handle<Annotation>> others,
                  std::span<const std::vector<intptr_t>> layers,
                  const String &out_path,
                  Annotation::Type output_format = Annotation::Type::Undefined,
                  double duration_tolerance = DEFAULT_DURATION_TOLERANCE);


// Extract the time slice [t_start, t_end] from `src` into a new annotation.
// Times must satisfy 0 <= t_start < t_end. The returned annotation's events
// are shifted by -t_start so that the slice starts at zero.
//
// Events fully outside the slice are dropped. Events fully inside are kept
// verbatim (only shifted). Events partially overlapping the boundaries are
// clipped to fit when `clip_partial` is true and dropped otherwise. Instants
// are never "partial" — they are kept iff strictly inside [t_start, t_end];
// the `clip_partial` flag does not affect them.
//
// The sound binding is NOT inherited: the bound sound no longer matches the
// new duration. Callers that also want to extract the matching sound slice
// should call `extract_sound_slice` separately and bind the result.
Handle<Annotation>
extract_annotation_slice(Annotation &src,
                         double t_start, double t_end,
                         bool clip_partial,
                         const String &out_path,
                         Annotation::Type output_format = Annotation::Type::Undefined);


// Concatenate the annotations in `sources` end-to-end. All sources must have
// the same number of layers, and the layer at each index must have the same
// kind (interval vs. instant) across all sources. Layer labels are taken from
// the first source; subsequent label mismatches at the same index are not an
// error — the first wins silently. The empty `sources` span is rejected.
//
// `durations` gives each source's effective duration. Pass an empty span to
// infer durations from the bound sound of each source: every source must then
// be bound, otherwise the call throws. When provided explicitly, `durations`
// must have the same size as `sources`.
//
// Events from source `i` are shifted by the cumulative duration offset
// D_0 + D_1 + … + D_{i-1}. Adjacent intervals at boundaries (last interval of
// source `i`, first interval of source `i+1`) are NOT merged into one — they
// remain distinct events. Their text labels may differ, and merging would
// lose information.
//
// Sound binding is NOT inherited (the result spans multiple sounds). Callers
// that want a bound result should call `concatenate_sounds` and bind manually.
// Properties: every property of every input is copied into the result; on
// category collision, the earlier source wins. Description from `sources[0]`.
Handle<Annotation>
concatenate_annotations(std::span<const Handle<Annotation>> sources,
                        std::span<const double> durations,
                        const String &out_path,
                        Annotation::Type output_format = Annotation::Type::Undefined);


//----------------------------------------------------------------------------------------------------------------------
//  Sound operations
//----------------------------------------------------------------------------------------------------------------------


// The peak and the clipped samples of a sound that was written (defined below, with process_sound()).
struct SoundProcessingReport;

// Extract samples in [t_start, t_end] from `src` into a new sound file at
// `out_path`. Times must satisfy 0 <= t_start < t_end <= duration. Sample
// rate and channel count are preserved; the format follows `format`. The
// data is streamed frame-by-frame through libsndfile — the source's full
// sample buffer is not loaded into memory.
Handle<Sound>
extract_sound_slice(Sound &src,
                    double t_start, double t_end,
                    const String &out_path,
                    Sound::Format format,
                    SoundProcessingReport *report = nullptr);


// Concatenate `sources` end-to-end into a new sound file. Strict mode:
// all sources must share the same sample rate and channel count. Output keeps
// the common rate and channel count, with the chosen format. Data is streamed
// through libsndfile.
//
// Resampling-on-concat is a planned follow-up; for now, a sample-rate or
// channel-count mismatch is a hard error pointing to the first offending file.
Handle<Sound>
concatenate_sounds(std::span<const Handle<Sound>> sources,
                   const String &out_path,
                   Sound::Format format,
                   SoundProcessingReport *report = nullptr);


// Convert `src` to a new sound file at `out_path`, in the chosen `format`,
// optionally resampling to `target_sample_rate` (<= 0 or the source's rate:
// no resampling). Channel count is preserved. Same as process_sound() with
// only a sample rate.
Handle<Sound>
convert_sound(Sound &src,
              const String &out_path,
              Sound::Format format,
              int target_sample_rate = 0,
              SoundProcessingReport *report = nullptr);


// A change of level, the last step of process_sound().
struct GainSpec
{
	enum class Mode
	{
		None,
		Decibels,   // multiply the signal by 10^(value/20)
		Peak,       // scale it so that its peak absolute value is `value` (linear, 1 = full scale)
		Intensity   // scale it so that its intensity is `value` dB, as Praat reckons it: the mean of the squared
		            // samples (over all the channels) relative to (2·10⁻⁵)², i.e. the samples taken to be in pascals
	};

	Mode mode = Mode::None;
	double value = 0;

	bool active() const { return mode != Mode::None; }

	// Whether the factor depends on the signal (Peak, Intensity), which then has to be measured first.
	bool needs_measurement() const { return mode == Mode::Peak || mode == Mode::Intensity; }

	// The factor that brings a signal with this peak and mean square to the target. 1 if the signal is silent.
	double factor(double peak, double mean_square) const;
};

// Intensity in dB of a signal with this mean square, as Praat reckons it (see GainSpec::Mode::Intensity).
double intensity_db(double mean_square);


// What process_sound() does to a sound, in this order: mix or pick the
// channels, remove the DC offset, remove the hum, filter, change the sample
// rate, change the level.
struct SoundProcessing
{
	enum class Channels
	{
		Keep,       // keep every channel
		Average,    // mono: the mean of all the channels
		Select      // mono: one channel (`channel`)
	};

	Channels channels = Channels::Keep;

	// Channel kept by Channels::Select, from 1.
	int channel = 1;

	// Subtract from each channel its mean over the whole sound. This takes another pass over the data.
	bool remove_dc_offset = false;

	// Remove the hum of the electric network and its harmonics. Runs at the same rate as the filters.
	std::optional<speech::HumSpec> hum;

	// Filters applied one after the other. They run at the lower of the two
	// sample rates (before resampling up, after resampling down), so their
	// frequencies must lie below the Nyquist frequency of both.
	std::vector<speech::FilterSpec> filters;

	// New sample rate (Hz); 0 keeps the source's.
	int sample_rate = 0;

	// Change of level, applied last. Scaling the peak or the intensity measures the processed signal first, which
	// takes a second pass over the data.
	GainSpec gain;

	// Called now and then with the fraction of the work done (0 to 1). If it
	// returns false, the work stops, the output file is removed and
	// process_sound throws ProcessingCancelled.
	std::function<bool(double)> progress;

	// Whether this changes anything apart from the file format.
	bool changes_signal(int source_rate) const;
};


// What process_sound() found while writing.
struct SoundProcessingReport
{
	// Peak absolute value of the output (1 = full scale).
	double peak = 0;

	// Samples beyond full scale, clipped to it. Always 0 for floating-point
	// output, which can hold values beyond full scale.
	intptr_t clipped_samples = 0;
};


struct ProcessingCancelled : std::runtime_error
{
	ProcessingCancelled() : std::runtime_error("Processing canceled") { }
};


// Process `src` (see SoundProcessing) into a new sound file at `out_path`, in
// the chosen format. The bit depth of the source is kept when the format
// allows it.
//
// Filters are linear-phase FIR filters whose delay is compensated, and the
// resampler (r8brain) compensates its own: the output covers exactly the same
// time span as the source, so annotations of the source stay aligned with it.
// Samples beyond full scale are clipped when the output is integer PCM (the
// report counts them). Data is streamed: the source is not loaded in memory.
// On failure or cancellation the output file is removed.
Handle<Sound>
process_sound(Sound &src,
              const String &out_path,
              Sound::Format format,
              const SoundProcessing &processing,
              SoundProcessingReport *report = nullptr);


// Write samples (full scale: -1 to 1) to a new sound file: one row per frame and one column per channel, or a
// one-dimensional array for a mono sound. `bit_depth` is 16, 24 or 32 (floating point, WAV only); 0 stands for 16 and is
// the only value for the compressed formats (OGG, MP3). A 16-bit or 24-bit sound that was read and written with its own
// depth keeps its exact samples. Samples beyond full scale are clipped, unless the file is in floating point. Throws if a
// sample is not finite.
Handle<Sound>
write_samples(const Array<double> &samples,
              int sample_rate,
              const String &out_path,
              Sound::Format format,
              int bit_depth = 0,
              SoundProcessingReport *report = nullptr);


// Short description of the processing for a file name, e.g.
// "16k_mono_bp80-8000"; empty if nothing changes.
String processing_suffix(const SoundProcessing &processing, int source_rate);


//----------------------------------------------------------------------------------------------------------------------
//  Anonymization
//----------------------------------------------------------------------------------------------------------------------


// A stretch of time, in seconds.
struct TimeSpan
{
	double start = 0;
	double end = 0;
};


// How anonymize_sound() replaces the signal inside the spans.
struct AnonymizationSpec
{
	enum class Method
	{
		Silence,    // zero
		Tone,       // a sine wave ("beep")
		Formula,    // a formula of t (time in seconds from the start of the sound) and x (the original sample)
		LowPass     // the signal low-pass filtered: pitch, rhythm and loudness remain, the words do not
	};

	Method method = Method::Silence;

	// Tone: frequency (Hz) and amplitude (dB relative to full scale, the sine's peak).
	double tone_frequency = 1000;
	double tone_level = -20;

	// Formula: an expression of t and x (see FormulaEngine), e.g. "0.1 * sin(2*pi*440*t)".
	String formula;

	// LowPass: cutoff frequency (Hz). The transition band and attenuation are the defaults of speech::FilterSpec.
	double cutoff = 400;

	// Duration (s) of the raised-cosine ramps between the original signal and the replacement. They lie outside the
	// spans, so that the whole of each span is replaced; 0 switches abruptly (and may click).
	double ramp = 0.005;
};

// Name of a method, as used in scripts ("silence", "tone", "formula", "low-pass"), and the reverse (throws on an
// unknown name).
const char *anonymization_method_name(AnonymizationSpec::Method method);
AnonymizationSpec::Method parse_anonymization_method(const String &name);

// Check a specification for a sound at this sample rate: throws a phonometrica::error for the user otherwise.
void validate_anonymization(const AnonymizationSpec &spec, int sample_rate);

// Sort the spans, drop empty ones, clip them to [0, duration] (if duration > 0) and merge those that overlap or are
// closer than `gap` seconds.
std::vector<TimeSpan> normalize_spans(std::span<const TimeSpan> spans, double duration = 0, double gap = 0);


// Write a copy of `src` in which the signal inside `spans` is replaced as `spec` says, in every channel. The
// sample rate, channels and (when the format allows it) bit depth are kept, and so is the signal outside the spans
// and their ramps. Streams the data; `progress` and `report` work as in process_sound(). On failure or cancellation
// the output file is removed.
Handle<Sound>
anonymize_sound(Sound &src,
                std::span<const TimeSpan> spans,
                const AnonymizationSpec &spec,
                const String &out_path,
                Sound::Format format,
                const std::function<bool(double)> &progress = {},
                SoundProcessingReport *report = nullptr);


// How labels are chosen for anonymize_labels() and find_labelled_spans().
enum class LabelMatch
{
	NonEmpty,   // any label that is not empty (or only white space)
	Equals,
	Contains,
	Regex       // PCRE2 pattern, searched for anywhere in the label
};

// The intervals of layer `layer_index` (0-based) whose label matches, as spans. Throws if the layer does not exist,
// is an instant layer, or (with LabelMatch::Regex) if the pattern is not valid.
std::vector<TimeSpan>
find_labelled_spans(const Annotation &annot, intptr_t layer_index, LabelMatch match, const String &pattern);

// What happens to the labels of the events that fall in the anonymized spans, in anonymize_annotation().
enum class LabelMasking
{
	Keep,          // keep them
	Inside,        // replace the labels of the events that lie entirely inside a span
	Overlapping    // replace the labels of the events that overlap a span, even partly
};

// Write a copy of `src` at `out_path` in which the labels of the events within `spans` (see LabelMasking) are
// replaced by `replacement`, except in layer `keep_layer` (0-based; -1 for none), which usually holds the marks that
// gave the spans. The copy is not bound to a sound: the caller binds it to the anonymized one. Returns the number of
// labels replaced in `masked` if it is not null.
Handle<Annotation>
anonymize_annotation(Annotation &src,
                     std::span<const TimeSpan> spans,
                     LabelMasking masking,
                     const String &replacement,
                     intptr_t keep_layer,
                     const String &out_path,
                     Annotation::Type output_format = Annotation::Type::Undefined,
                     intptr_t *masked = nullptr);


//----------------------------------------------------------------------------------------------------------------------
//  Helpers
//----------------------------------------------------------------------------------------------------------------------


// Pick a non-colliding sibling path. Tries `desired_path` first, then
// `name (2).ext`, `name (3).ext`, … checking both the filesystem and the
// current Project's set of registered paths. Returns the first available path.
String unique_path(const String &desired_path);


// Compute an annotation's effective duration. Uses the bound sound's
// duration if the annotation has one; otherwise returns the maximum event
// end time across all layers, or zero for an empty annotation.
double effective_duration(const Annotation &annot);


// Infer the sound output format from a path's extension. Recognized
// extensions: .wav, .aiff/.aif, .flac, .ogg. Throws on any other extension.
Sound::Format sound_format_from_path(const String &path);


} // namespace phonometrica

#endif // PHONOMETRICA_ANNOTATION_OPS_HPP
