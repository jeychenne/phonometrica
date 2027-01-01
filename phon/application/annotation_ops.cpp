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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <numeric>
#include <vector>
#include <sndfile.hh>
#include <phon/application/annotation_ops.hpp>
#include <phon/application/constants.hpp>
#include <phon/application/project.hpp>
#include <phon/application/resampler.hpp>
#include <phon/statistics/formula_engine.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/error.hpp>
#include <phon/regex.hpp>

namespace phonometrica {

namespace {

// Streaming I/O buffer (frames). Large enough to amortize the per-call cost of
// libsndfile read/write but small enough to keep stack/heap pressure low.
constexpr int IO_BUFFER_FRAMES = 4096;


// Pick a libsndfile subtype for the chosen output format. PCM_16 is a sensible
// default for the lossless containers (WAV, AIFF, FLAC). OGG must use VORBIS.
// MP3 (when the build's libsndfile supports it) uses LAYER_III, the only
// MPEG audio subtype anyone actually means when they say "mp3".
// Callers that need a different bit depth can extend Sound::Format in the
// future; that change does not belong in this file.
int default_subtype_for(Sound::Format format)
{
	switch (format)
	{
		case Sound::Format::WAV:
		case Sound::Format::AIFF:
		case Sound::Format::FLAC:
			return SF_FORMAT_PCM_16;
		case Sound::Format::OGG:
			return SF_FORMAT_VORBIS;
#ifdef SF_FORMAT_MPEG
		case Sound::Format::MP3:
			return SF_FORMAT_MPEG_LAYER_III;
#endif
	}
	return SF_FORMAT_PCM_16;
}


// Pick a subtype for a conversion that knows the source's existing subtype.
// For the lossless containers we try to preserve depth where the target
// allows it (so PCM_24 stays PCM_24, FLOAT stays FLOAT on WAV, etc.), falling
// back to PCM_16. Lossy containers (OGG/MP3) ignore the source subtype since
// they only accept their own family.
int pick_subtype_for_convert(Sound::Format format, int src_subtype)
{
	switch (format)
	{
		case Sound::Format::WAV:
			if (src_subtype == SF_FORMAT_PCM_24 || src_subtype == SF_FORMAT_PCM_32 ||
			    src_subtype == SF_FORMAT_FLOAT  || src_subtype == SF_FORMAT_DOUBLE) {
				return src_subtype;
			}
			return SF_FORMAT_PCM_16;

		case Sound::Format::AIFF:
			// AIFF (specifically AIFC) supports float, but the legacy AIFF
			// containers many tools expect are PCM-only. Preserve depth up to
			// 32-bit PCM; float upstream becomes PCM_16 for safety.
			if (src_subtype == SF_FORMAT_PCM_24 || src_subtype == SF_FORMAT_PCM_32) {
				return src_subtype;
			}
			return SF_FORMAT_PCM_16;

		case Sound::Format::FLAC:
			// FLAC: 8/16/24-bit PCM only. No float, no 32-bit. Promote to the
			// nearest valid choice.
			if (src_subtype == SF_FORMAT_PCM_24) return SF_FORMAT_PCM_24;
			if (src_subtype == SF_FORMAT_PCM_S8) return SF_FORMAT_PCM_S8;
			return SF_FORMAT_PCM_16;

		case Sound::Format::OGG:
			return SF_FORMAT_VORBIS;

#ifdef SF_FORMAT_MPEG
		case Sound::Format::MP3:
			return SF_FORMAT_MPEG_LAYER_III;
#endif
	}
	return SF_FORMAT_PCM_16;
}


bool format_is_mpeg(Sound::Format format)
{
#ifdef SF_FORMAT_MPEG
	return format == Sound::Format::MP3;
#else
	(void) format;
	return false;
#endif
}


// Open a SndfileHandle for reading from a path, with the appropriate wide-path
// dance on Windows. Returns a closed/invalid handle on failure; the caller is
// expected to check via the bool conversion.
SndfileHandle open_reader(const String &path)
{
#if PHON_WINDOWS
	auto wpath = path.to_wide();
	return SndfileHandle(wpath.data());
#else
	return SndfileHandle(path.data());
#endif
}


// Open a SndfileHandle for writing. Samples beyond full scale are clipped: by default, libsndfile wraps them around when
// it converts them to integers, which turns a slight overshoot into a loud click.
SndfileHandle open_writer(const String &path, int format, int channels, int sample_rate)
{
#if PHON_WINDOWS
	auto wpath = path.to_wide();
	SndfileHandle writer(wpath.data(), SFM_WRITE, format, channels, sample_rate);
#else
	SndfileHandle writer(path.data(), SFM_WRITE, format, channels, sample_rate);
#endif
	if (writer) writer.command(SFC_SET_CLIPPING, nullptr, SF_TRUE);
	return writer;
}


// Add the samples written to a file whose samples are integers (or compressed) to a report.
void scan_samples(SoundProcessingReport &report, const float *samples, size_t count)
{
	for (size_t i = 0; i < count; i++)
	{
		double a = std::abs(double(samples[i]));
		if (a > report.peak) report.peak = a;
		if (a > 1.0) report.clipped_samples++;
	}
}


// Resolve the requested output format against a fallback (the source's format,
// or the base/first input's). Undefined means "follow the fallback".
Annotation::Type resolve_format(Annotation::Type requested, Annotation::Type fallback)
{
	if (requested == Annotation::Type::Undefined)
		return fallback;
	return requested;
}


// Write `annot` to disk in the given format, then set its path so that its
// in-memory type matches what's on disk.
//
// The type of an annotation is deduced from its extension when it is read back
// (and when it is added to a project), so the extension decides: a path ending
// in .phon-annot is written in the native format and one ending in .TextGrid as
// a TextGrid, whatever `format` says. A TextGrid written under a .phon-annot name
// could not be opened again. Any other path gets the extension of `format`.
void write_in_format(Annotation &annot, const String &out_path, Annotation::Type format)
{
	String path = out_path;
	auto ext = filesystem::ext(path, true);
	if (ext == PHON_EXT_ANNOTATION) {
		format = Annotation::Type::Native;
	}
	else if (ext == ".textgrid") {
		format = Annotation::Type::TextGrid;
	}
	else if (format == Annotation::Type::Native) {
		path.append(PHON_EXT_ANNOTATION);
	}
	else if (format == Annotation::Type::TextGrid) {
		path.append(".TextGrid");
	}

	switch (format)
	{
		case Annotation::Type::Native:
			annot.write_as_native(path);
			break;
		case Annotation::Type::TextGrid:
			annot.write_as_textgrid(path);
			break;
		default:
			throw error("Cannot write annotation: unsupported output format");
	}
	annot.set_path(path, false);
}


// Disambiguate a layer label against the labels already present in `existing`.
// Returns the input unchanged if it doesn't collide; otherwise appends
// " (2)", " (3)", … until a free name is found.
String disambiguate_label(const Array<Layer> &existing, const String &label)
{
	auto label_used = [&](const String &candidate) {
		for (auto &L : existing) {
			if (L.label == candidate) return true;
		}
		return false;
	};

	if (!label_used(label))
		return label;

	for (int n = 2; ; ++n)
	{
		auto candidate = String::format("%s (%d)", label.data(), n);
		if (!label_used(candidate))
			return candidate;
	}
}


// Validate that `indices` is a non-empty, in-range, duplicate-free set of
// 0-based layer indices into an annotation with `layer_count` layers.
void validate_layer_indices(std::span<const intptr_t> indices, intptr_t layer_count)
{
	if (indices.empty())
		throw error("[Argument error] No layer indices given for extraction");

	for (intptr_t idx : indices)
	{
		if (idx < 0 || idx >= layer_count) {
			throw error("[Index error] Layer index % out of range (annotation has % layer(s))",
			            idx, layer_count);
		}
	}

	// Duplicate check (small N, linear scan is fine).
	for (size_t i = 0; i < indices.size(); ++i) {
		for (size_t j = i + 1; j < indices.size(); ++j) {
			if (indices[i] == indices[j])
				throw error("[Argument error] Duplicate layer index % in extraction list", indices[i]);
		}
	}
}


// Clip an interval [s, e] to [t1, t2]. Returns true if any overlap exists.
bool clip_interval(double &s, double &e, double t1, double t2)
{
	if (e <= t1 || s >= t2) return false;
	s = std::max(s, t1);
	e = std::min(e, t2);
	return s < e;
}


// Slice events from `src_events` into `dst_events`, applying the
// [t_start, t_end] policy described in the header of extract_annotation_slice.
// Times in the destination are shifted by -t_start so the slice starts at zero.
void slice_events(const Array<Event> &src_events, Array<Event> &dst_events,
                  double t_start, double t_end, bool has_instants, bool clip_partial)
{
	for (auto &ev : src_events)
	{
		if (has_instants)
		{
			// Instants: kept iff inside [t_start, t_end] (closed on both ends).
			if (ev.start >= t_start && ev.start <= t_end) {
				double t = ev.start - t_start;
				dst_events.append(Event { t, t, ev.text });
			}
			continue;
		}

		// Intervals: fully outside?
		if (ev.end <= t_start || ev.start >= t_end)
			continue;

		bool fully_inside = (ev.start >= t_start && ev.end <= t_end);
		if (fully_inside) {
			dst_events.append(Event { ev.start - t_start, ev.end - t_start, ev.text });
			continue;
		}

		// Partial overlap.
		if (!clip_partial) continue;

		double s = ev.start, e = ev.end;
		if (!clip_interval(s, e, t_start, t_end))
			continue;
		dst_events.append(Event { s - t_start, e - t_start, ev.text });
	}
}


// Copy properties from `src` into `dst`. Existing properties in `dst` whose
// category matches one in `src` are replaced (Document::add_property already
// does "remove-by-category-then-insert").
void overlay_properties(Annotation &dst, const Annotation &src)
{
	for (auto &p : src.properties()) {
		dst.add_property(p, false);
	}
	// If the output is a TextGrid, it contains its metadata when a source does.
	if (src.metadata_in_file()) {
		dst.keep_metadata_in_textgrid();
	}
}


} // anonymous namespace


//======================================================================================================================
//  Helpers (exported)
//======================================================================================================================


double effective_duration(const Annotation &annot)
{
	if (annot.has_sound()) {
		return annot.sound()->duration();
	}
	double max_end = 0.0;
	for (auto &layer : annot.layers())
	{
		if (!layer.events.empty()) {
			// Events are sorted by start time, and intervals in a Phonometrica
			// layer never overlap, so the last event has the maximum end time.
			max_end = std::max(max_end, layer.events.last().end);
		}
	}
	return max_end;
}


String unique_path(const String &desired_path)
{
	auto project = Project::get();

	auto path_taken = [&](const String &p) {
		if (filesystem::exists(p)) return true;
		if (project) {
			auto &files = project->files();
			if (files.find(p) != files.end()) return true;
		}
		return false;
	};

	if (!path_taken(desired_path))
		return desired_path;

	auto pair = filesystem::split_ext(desired_path);
	auto &stem = pair.first;
	auto &ext  = pair.second;  // includes leading dot (or empty)

	for (int n = 2; ; ++n)
	{
		auto candidate = String::format("%s (%d)%s", stem.data(), n, ext.data());
		if (!path_taken(candidate))
			return candidate;
	}
}


Sound::Format sound_format_from_path(const String &path)
{
	auto ext = filesystem::ext(path, true);  // lowercased, with leading dot
	if (ext == ".wav")  return Sound::Format::WAV;
	if (ext == ".aiff" || ext == ".aif") return Sound::Format::AIFF;
	if (ext == ".flac") return Sound::Format::FLAC;
	if (ext == ".ogg")  return Sound::Format::OGG;
#ifdef SF_FORMAT_MPEG
	if (ext == ".mp3")  return Sound::Format::MP3;
#endif
	throw error("[Argument error] Cannot infer sound format from path extension: %", path);
}


//======================================================================================================================
//  Annotation operations
//======================================================================================================================


Handle<Annotation> duplicate_annotation(Annotation &src, const String &out_path)
{
	src.open();

	auto result = Handle<Annotation>::make();

	// Layers.
	for (auto &layer : src.layers()) {
		result->append_layer(layer.duplicate(layer.label));
	}

	// Properties & description.
	overlay_properties(*result, src);
	if (!src.description().empty()) {
		result->set_description(src.description(), false);
	}

	// Sound binding (duration unchanged, binding stays consistent).
	if (src.has_sound()) {
		result->set_sound(src.sound(), false);
	}

	// Choose format: follow source.
	Annotation::Type out_format = src.is_textgrid() ? Annotation::Type::TextGrid
	                                                : Annotation::Type::Native;
	write_in_format(*result, out_path, out_format);

	return result;
}


Handle<Annotation>
extract_layers(Annotation &src,
               std::span<const intptr_t> layer_indices,
               const String &out_path,
               Annotation::Type output_format)
{
	src.open();
	validate_layer_indices(layer_indices, src.layer_count());

	auto result = Handle<Annotation>::make();

	for (intptr_t idx : layer_indices) {
		const auto &layer = src.layers()[idx];
		result->append_layer(layer.duplicate(layer.label));
	}

	overlay_properties(*result, src);
	if (!src.description().empty()) {
		result->set_description(src.description(), false);
	}
	if (src.has_sound()) {
		result->set_sound(src.sound(), false);
	}

	auto fallback = src.is_textgrid() ? Annotation::Type::TextGrid : Annotation::Type::Native;
	write_in_format(*result, out_path, resolve_format(output_format, fallback));

	return result;
}


namespace {

// Boundaries closer than this (in seconds) are the same boundary: two layers aligned by hand or by different tools
// rarely agree to the last bit, and a sliver of a microsecond would be invisible in the editor.
constexpr double LAYER_MERGE_EPSILON = 1e-6;

// The labels of two events covering the same stretch: one of them if the other is empty or they are the same.
String join_two_labels(const String &a, const String &b, const String &separator)
{
	if (a.empty() || a == b) return b;
	if (b.empty()) return a;
	String result(a);
	result.append(separator);
	result.append(b);
	return result;
}

bool same_event(const Event &a, const Event &b)
{
	return std::abs(a.start - b.start) <= LAYER_MERGE_EPSILON && std::abs(a.end - b.end) <= LAYER_MERGE_EPSILON &&
	       a.text == b.text;
}

// Labelled intervals of `layer`, in time order.
std::vector<Event> labelled_intervals(const Layer &layer)
{
	std::vector<Event> result;
	for (const auto &ev : layer.events)
		if (!ev.text.empty()) result.push_back(ev);
	std::stable_sort(result.begin(), result.end(), [](const Event &x, const Event &y) { return x.start < y.start; });
	return result;
}

// Cut the labelled intervals of both layers at every boundary, labelling each piece with the labels covering it.
std::vector<Event> split_overlaps(const std::vector<Event> &a, const std::vector<Event> &b, const String &separator)
{
	std::vector<double> bounds;
	for (auto *events : { &a, &b })
		for (const auto &ev : *events)
		{
			bounds.push_back(ev.start);
			bounds.push_back(ev.end);
		}
	std::sort(bounds.begin(), bounds.end());
	std::vector<double> unique_bounds;
	for (double t : bounds)
		if (unique_bounds.empty() || t - unique_bounds.back() > LAYER_MERGE_EPSILON) unique_bounds.push_back(t);

	// Both lists are in time order and the pieces too, so one cursor per layer finds the interval covering a piece.
	auto covering = [](const std::vector<Event> &events, size_t &cursor, double time) -> const String * {
		while (cursor < events.size() && events[cursor].end <= time) cursor++;
		if (cursor < events.size() && events[cursor].start <= time) return &events[cursor].text;
		return nullptr;
	};

	std::vector<Event> result;
	size_t ia = 0, ib = 0;
	for (size_t k = 0; k + 1 < unique_bounds.size(); k++)
	{
		double start = unique_bounds[k], end = unique_bounds[k + 1];
		double mid = (start + end) / 2;
		auto *la = covering(a, ia, mid);
		auto *lb = covering(b, ib, mid);
		if (!la && !lb) continue; // a gap in both layers
		String text = (la && lb) ? join_two_labels(*la, *lb, separator) : String(la ? *la : *lb);
		result.push_back(Event{ start, end, std::move(text) });
	}

	return result;
}

// Fuse the labelled intervals of both layers that overlap into intervals spanning them.
std::vector<Event> fuse_overlaps(const std::vector<Event> &a, const std::vector<Event> &b, const String &separator)
{
	std::vector<Event> all(a);
	all.insert(all.end(), b.begin(), b.end());
	// The first layer comes first when two intervals start together.
	std::stable_sort(all.begin(), all.end(), [](const Event &x, const Event &y) { return x.start < y.start; });

	std::vector<Event> result;
	std::vector<Event> group; // the intervals fused into result.back(), to drop exact duplicates
	for (const auto &ev : all)
	{
		if (!result.empty() && ev.start < result.back().end - LAYER_MERGE_EPSILON)
		{
			auto &last = result.back();
			if (std::none_of(group.begin(), group.end(), [&ev](const Event &g) { return same_event(g, ev); }))
			{
				last.text.append(separator);
				last.text.append(ev.text);
				group.push_back(ev);
			}
			last.end = std::max(last.end, ev.end);
		}
		else
		{
			result.push_back(ev);
			group = { ev };
		}
	}

	return result;
}

} // namespace


Layer
merge_layers(const Layer &first, const Layer &second, const String &label, LayerMergeMode mode,
             const String &separator)
{
	if (first.has_instants != second.has_instants) {
		throw error("[Argument error] Cannot merge an interval layer with an instant layer");
	}

	Layer result(label, first.has_instants);

	if (first.has_instants)
	{
		std::vector<Event> all;
		for (auto *layer : { &first, &second })
			for (const auto &ev : layer->events) all.push_back(ev);
		std::stable_sort(all.begin(), all.end(), [](const Event &x, const Event &y) { return x.start < y.start; });

		for (const auto &ev : all)
		{
			if (!result.events.empty() && ev.start - result.events.back().start <= LAYER_MERGE_EPSILON)
			{
				auto &last = result.events.back();
				last.text = join_two_labels(last.text, ev.text, separator);
			}
			else
			{
				result.events.append(ev);
			}
		}

		return result;
	}

	// The extent of the result: from the earliest to the latest boundary of either layer, empty intervals included.
	double t0 = std::numeric_limits<double>::infinity(), t1 = -t0;
	for (auto *layer : { &first, &second })
		for (const auto &ev : layer->events)
		{
			t0 = std::min(t0, ev.start);
			t1 = std::max(t1, ev.end);
		}
	if (t0 >= t1) {
		return result;
	}

	auto a = labelled_intervals(first);
	auto b = labelled_intervals(second);
	auto merged = (mode == LayerMergeMode::FuseOverlaps) ? fuse_overlaps(a, b, separator)
	                                                     : split_overlaps(a, b, separator);

	// Fill the gaps with empty intervals so that the layer has no holes.
	double cursor = t0;
	for (auto &ev : merged)
	{
		if (ev.start - cursor > LAYER_MERGE_EPSILON)
			result.events.append(Event{ cursor, ev.start, String() });
		else
			ev.start = cursor; // snap a boundary that is within the tolerance
		result.events.append(ev);
		cursor = ev.end;
	}
	if (t1 - cursor > LAYER_MERGE_EPSILON)
		result.events.append(Event{ cursor, t1, String() });
	else if (!result.events.empty())
		result.events.back().end = std::max(result.events.back().end, t1);

	return result;
}


Handle<Annotation>
merge_annotations(Annotation &base,
                  std::span<const Handle<Annotation>> others,
                  const String &out_path,
                  Annotation::Type output_format,
                  double duration_tolerance)
{
	return merge_annotations(base, others, std::span<const std::vector<intptr_t>>(), out_path, output_format,
	                         duration_tolerance);
}


Handle<Annotation>
merge_annotations(Annotation &base,
                  std::span<const Handle<Annotation>> others,
                  std::span<const std::vector<intptr_t>> layers,
                  const String &out_path,
                  Annotation::Type output_format,
                  double duration_tolerance)
{
	base.open();
	for (auto &h : others) h->open();

	// Duration check.
	double base_dur = effective_duration(base);
	for (size_t i = 0; i < others.size(); ++i)
	{
		double d = effective_duration(*others[i]);
		if (std::abs(d - base_dur) > duration_tolerance) {
			throw error("[Merge error] Duration mismatch: base annotation has duration % s, "
			            "annotation #% has duration % s (tolerance: % s)",
			            base_dur, intptr_t(i + 1), d, duration_tolerance);
		}
	}

	// The inputs in order (base first), and the layers to keep from each: all of them when no selection is given.
	std::vector<Annotation *> inputs{ &base };
	for (auto &h : others) inputs.push_back(h.get());
	std::vector<std::vector<intptr_t>> kept(inputs.size());
	if (layers.empty())
	{
		for (size_t k = 0; k < inputs.size(); k++)
			for (intptr_t i = 0; i < inputs[k]->layer_count(); i++) kept[k].push_back(i);
	}
	else
	{
		if (layers.size() != inputs.size()) {
			throw error("[Argument error] % layer selection(s) given for % annotation(s)",
			            intptr_t(layers.size()), intptr_t(inputs.size()));
		}
		size_t total = 0;
		for (size_t k = 0; k < inputs.size(); k++)
		{
			kept[k] = layers[k];
			if (!kept[k].empty()) validate_layer_indices(kept[k], inputs[k]->layer_count());
			total += kept[k].size();
		}
		if (total == 0) {
			throw error("[Argument error] No layer selected for the merged annotation");
		}
	}

	auto result = Handle<Annotation>::make();

	// Layers: base first, then each "other". The labels of the others' layers are made unique.
	for (size_t k = 0; k < inputs.size(); k++)
	{
		for (intptr_t i : kept[k])
		{
			auto &layer = inputs[k]->layers()[i];
			auto label = (k == 0) ? layer.label : disambiguate_label(result->layers(), layer.label);
			result->append_layer(layer.duplicate(label));
		}
	}

	// Properties: those of every input, the first one winning when two inputs have a property of the same category
	// (base first, then the others in order). Overlaying wins by category, so the inputs are applied in reverse order.
	for (auto it = others.rbegin(); it != others.rend(); ++it) {
		overlay_properties(*result, **it);
	}
	overlay_properties(*result, base);

	// Description from base.
	if (!base.description().empty()) {
		result->set_description(base.description(), false);
	}

	// Sound binding from base.
	if (base.has_sound()) {
		result->set_sound(base.sound(), false);
	}

	auto fallback = base.is_textgrid() ? Annotation::Type::TextGrid : Annotation::Type::Native;
	write_in_format(*result, out_path, resolve_format(output_format, fallback));

	return result;
}


Handle<Annotation>
extract_annotation_slice(Annotation &src,
                         double t_start, double t_end,
                         bool clip_partial,
                         const String &out_path,
                         Annotation::Type output_format)
{
	if (!(t_start >= 0 && t_start < t_end)) {
		throw error("[Argument error] Invalid slice [% s, % s]: require 0 <= t_start < t_end",
		            t_start, t_end);
	}
	src.open();

	auto result = Handle<Annotation>::make();

	for (auto &src_layer : src.layers())
	{
		Layer dst(src_layer.label, src_layer.has_instants);
		dst.events.reserve(src_layer.events.size());
		slice_events(src_layer.events, dst.events, t_start, t_end,
		             src_layer.has_instants, clip_partial);
		result->append_layer(std::move(dst));
	}

	overlay_properties(*result, src);
	if (!src.description().empty()) {
		result->set_description(src.description(), false);
	}
	// Sound binding deliberately NOT inherited: the bound sound no longer
	// matches the new duration. Callers wanting a bound slice should extract
	// the matching sound slice separately and call set_sound() on the result.

	auto fallback = src.is_textgrid() ? Annotation::Type::TextGrid : Annotation::Type::Native;
	write_in_format(*result, out_path, resolve_format(output_format, fallback));

	return result;
}


Handle<Annotation>
concatenate_annotations(std::span<const Handle<Annotation>> sources,
                        std::span<const double> durations,
                        const String &out_path,
                        Annotation::Type output_format)
{
	if (sources.empty())
		throw error("[Argument error] concatenate: empty source list");

	for (auto &h : sources) h->open();

	// Resolve durations.
	std::vector<double> dur(sources.size());
	if (durations.empty())
	{
		for (size_t i = 0; i < sources.size(); ++i)
		{
			if (!sources[i]->has_sound()) {
				throw error("[Concatenation error] Source #% has no bound sound: pass an explicit "
				            "duration for each unbound annotation", intptr_t(i + 1));
			}
			dur[i] = sources[i]->sound()->duration();
		}
	}
	else
	{
		if (durations.size() != sources.size()) {
			throw error("[Argument error] concatenate: % durations given for % sources",
			            intptr_t(durations.size()), intptr_t(sources.size()));
		}
		for (size_t i = 0; i < sources.size(); ++i)
		{
			if (!(durations[i] > 0)) {
				throw error("[Argument error] Non-positive duration % s for source #%",
				            durations[i], intptr_t(i + 1));
			}
			dur[i] = durations[i];
		}
	}

	// Shape check: same layer count, matching kind at each index.
	const auto &first = *sources[0];
	intptr_t nlayers = first.layer_count();
	for (size_t i = 1; i < sources.size(); ++i)
	{
		auto &s = *sources[i];
		if (s.layer_count() != nlayers) {
			throw error("[Concatenation error] Layer count mismatch: source #1 has % layers, "
			            "source #% has % layers", nlayers, intptr_t(i + 1), s.layer_count());
		}
		for (intptr_t k = 0; k < nlayers; ++k) {
			if (s.layer_has_instants(k) != first.layer_has_instants(k)) {
				throw error("[Concatenation error] Layer % kind mismatch between source #1 "
				            "and source #%: one is an instant layer, the other is an interval layer",
				            k + 1, intptr_t(i + 1));
			}
		}
	}

	auto result = Handle<Annotation>::make();

	// Build each output layer by concatenating events with cumulative offsets.
	for (intptr_t k = 0; k < nlayers; ++k)
	{
		const auto &model = first.layers()[k];
		Layer out_layer(model.label, model.has_instants);

		// Reserve a reasonable lower bound on capacity.
		intptr_t total_events = 0;
		for (auto &h : sources) total_events += h->layers()[k].events.size();
		out_layer.events.reserve(total_events);

		double offset = 0.0;
		for (size_t i = 0; i < sources.size(); ++i)
		{
			const auto &in_layer = sources[i]->layers()[k];
			for (auto &ev : in_layer.events) {
				out_layer.events.append(Event { ev.start + offset, ev.end + offset, ev.text });
			}
			offset += dur[i];
		}

		result->append_layer(std::move(out_layer));
	}

	// Properties: those of every source, the first one winning on category collision (as in merge_annotations).
	// Overlaying wins by category, so the sources are applied in reverse order.
	for (size_t i = sources.size(); i-- > 1; ) {
		overlay_properties(*result, *sources[i]);
	}
	overlay_properties(*result, first);

	if (!first.description().empty()) {
		result->set_description(first.description(), false);
	}
	// No sound binding (the concatenation spans multiple sounds).

	auto fallback = first.is_textgrid() ? Annotation::Type::TextGrid : Annotation::Type::Native;
	write_in_format(*result, out_path, resolve_format(output_format, fallback));

	return result;
}


//======================================================================================================================
//  Sound operations
//======================================================================================================================


Handle<Sound>
extract_sound_slice(Sound &src,
                    double t_start, double t_end,
                    const String &out_path,
                    Sound::Format format,
                    SoundProcessingReport *report)
{
	if (!(t_start >= 0 && t_start < t_end && t_end <= src.duration() + 1e-9)) {
		throw error("[Argument error] Invalid sound slice [% s, % s]: require "
		            "0 <= t_start < t_end <= duration (% s)",
		            t_start, t_end, src.duration());
	}

	auto reader = open_reader(src.path());
	if (!reader) {
		throw error("[I/O error] Cannot open sound file for reading: %", src.path());
	}

	int channels    = reader.channels();
	int sample_rate = reader.samplerate();
	int out_format  = static_cast<int>(format) | default_subtype_for(format);

	auto writer = open_writer(out_path, out_format, channels, sample_rate);
	if (!writer) {
		throw error("[I/O error] Cannot open sound file for writing: %", out_path);
	}

	// Frames [start_frame, end_frame), counted from 0 as in libsndfile, and
	// not from 1 as in Sound::time_to_frame(). Clamp to the file's frame count.
	intptr_t start_frame = (intptr_t) std::round(t_start * sample_rate);
	intptr_t end_frame   = (intptr_t) std::round(t_end * sample_rate);
	intptr_t total = (intptr_t) reader.frames();
	if (start_frame < 0)     start_frame = 0;
	if (end_frame   > total) end_frame   = total;
	if (start_frame >= end_frame) {
		throw error("[Argument error] Empty slice after frame rounding");
	}

	if (reader.seek(start_frame, SEEK_SET) < 0) {
		throw error("[I/O error] Failed to seek to frame % in %", start_frame, src.path());
	}

	std::vector<float> buf(IO_BUFFER_FRAMES * channels);
	intptr_t frames_left = end_frame - start_frame;

	while (frames_left > 0)
	{
		auto to_read = std::min<intptr_t>(IO_BUFFER_FRAMES, frames_left);
		auto got = reader.readf(buf.data(), to_read);
		if (got <= 0) break;
		writer.writef(buf.data(), got);
		if (report) scan_samples(*report, buf.data(), size_t(got * channels));
		frames_left -= got;
	}

	// Flush the writer by destroying its handle (RAII closes the file).
	writer = SndfileHandle();

	return Handle<Sound>::make(nullptr, out_path);
}


Handle<Sound>
concatenate_sounds(std::span<const Handle<Sound>> sources,
                   const String &out_path,
                   Sound::Format format,
                   SoundProcessingReport *report)
{
	if (sources.empty())
		throw error("[Argument error] concatenate: empty source list");

	int channels    = sources[0]->nchannel();
	int sample_rate = sources[0]->sample_rate();

	for (size_t i = 1; i < sources.size(); ++i)
	{
		if (sources[i]->nchannel() != channels) {
			throw error("[Concatenation error] Channel count mismatch: source #1 has %, "
			            "source #% has %", channels, intptr_t(i + 1), sources[i]->nchannel());
		}
		if (sources[i]->sample_rate() != sample_rate) {
			throw error("[Concatenation error] Sample-rate mismatch: source #1 is % Hz, "
			            "source #% is % Hz. Resampling on concatenation is not yet supported; "
			            "resample the inputs to a common rate first.",
			            sample_rate, intptr_t(i + 1), sources[i]->sample_rate());
		}
	}

	int out_format = static_cast<int>(format) | default_subtype_for(format);
	auto writer = open_writer(out_path, out_format, channels, sample_rate);
	if (!writer) {
		throw error("[I/O error] Cannot open sound file for writing: %", out_path);
	}

	std::vector<float> buf(IO_BUFFER_FRAMES * channels);

	for (size_t i = 0; i < sources.size(); ++i)
	{
		auto reader = open_reader(sources[i]->path());
		if (!reader) {
			throw error("[I/O error] Cannot open sound file for reading: %", sources[i]->path());
		}
		reader.seek(0, SEEK_SET);

		intptr_t frames_left = (intptr_t) reader.frames();
		while (frames_left > 0)
		{
			auto to_read = std::min<intptr_t>(IO_BUFFER_FRAMES, frames_left);
			auto got = reader.readf(buf.data(), to_read);
			if (got <= 0) break;
			writer.writef(buf.data(), got);
			if (report) scan_samples(*report, buf.data(), size_t(got * channels));
			frames_left -= got;
		}
	}

	writer = SndfileHandle();  // flush via RAII

	return Handle<Sound>::make(nullptr, out_path);
}

Handle<Sound>
convert_sound(Sound &src,
              const String &out_path,
              Sound::Format format,
              int target_sample_rate,
              SoundProcessingReport *report)
{
	SoundProcessing processing;
	processing.sample_rate = target_sample_rate;
	return process_sound(src, out_path, format, processing, report);
}


bool SoundProcessing::changes_signal(int source_rate) const
{
	return channels != Channels::Keep || remove_dc_offset || hum || !filters.empty() || (sample_rate > 0 && sample_rate != source_rate) ||
	       gain.active();
}


double intensity_db(double mean_square)
{
	return 10 * std::log10(mean_square / 4e-10);
}


double GainSpec::factor(double peak, double mean_square) const
{
	switch (mode)
	{
		case Mode::None:
			return 1;
		case Mode::Decibels:
			return std::pow(10.0, value / 20);
		case Mode::Peak:
			return peak > 0 ? value / peak : 1.0;
		case Mode::Intensity:
			return mean_square > 0 ? std::sqrt(4e-10 * std::pow(10.0, value / 10) / mean_square) : 1.0;
	}
	return 1;
}


namespace {

// One output channel: filters before resampling (when upsampling), the resampler, filters after it (when
// downsampling). Each stage keeps its own state, so the channels are independent.
class ChannelChain
{
public:

	ChannelChain(const std::vector<double> &kernel, bool filter_first, int src_rate, int out_rate)
	{
		if (!kernel.empty())
		{
			(filter_first ? m_pre : m_post) = std::make_unique<speech::FirConvolver>(kernel);
		}
		if (src_rate != out_rate)
		{
			m_ratio = double(out_rate) / double(src_rate);
			m_resampler = std::make_unique<Resampler>(double(src_rate), double(out_rate), IO_BUFFER_FRAMES);
			m_zeros.assign(IO_BUFFER_FRAMES, 0.0);
		}
	}

	// Process `in` (consumed), and append the output to `out`. With `last`, flush every stage.
	void process(std::vector<double> &in, std::vector<double> &out, bool last)
	{
		std::vector<double> *x = &in;

		if (m_pre)
		{
			m_tmp1.clear();
			m_pre->push(x->data(), intptr_t(x->size()), m_tmp1);
			if (last) m_pre->finish(m_tmp1);
			x = &m_tmp1;
		}

		if (m_resampler)
		{
			m_tmp2.clear();
			resample(*x, m_tmp2, last);
			x = &m_tmp2;
		}

		if (m_post)
		{
			m_tmp3.clear();
			m_post->push(x->data(), intptr_t(x->size()), m_tmp3);
			if (last) m_post->finish(m_tmp3);
			x = &m_tmp3;
		}

		out.insert(out.end(), x->begin(), x->end());
	}

private:

	void resample(std::vector<double> &in, std::vector<double> &out, bool last)
	{
		// r8brain takes at most IO_BUFFER_FRAMES samples per call.
		for (size_t i = 0; i < in.size(); i += IO_BUFFER_FRAMES)
		{
			auto n = std::min<size_t>(IO_BUFFER_FRAMES, in.size() - i);
			feed(in.data() + i, int(n), out);
			m_in_count += intptr_t(n);
		}

		if (last)
		{
			// The resampler's output lags behind its input: feed it silence until it has produced the whole signal,
			// then drop the excess (the same convention as the standalone resample()).
			auto expected = intptr_t(std::ceil(double(m_in_count) * m_ratio));
			while (m_out_count < expected)
				feed(m_zeros.data(), IO_BUFFER_FRAMES, out);
			auto excess = std::min<intptr_t>(m_out_count - expected, intptr_t(out.size()));
			out.resize(out.size() - size_t(excess));
			m_out_count -= excess;
		}
	}

	void feed(double *in, int n, std::vector<double> &out)
	{
		double *result = nullptr;
		int count = m_resampler->process(in, n, result);
		out.insert(out.end(), result, result + count);
		m_out_count += count;
	}

	std::unique_ptr<speech::FirConvolver> m_pre, m_post;
	std::unique_ptr<Resampler> m_resampler;
	double m_ratio = 1;
	intptr_t m_in_count = 0, m_out_count = 0;
	std::vector<double> m_tmp1, m_tmp2, m_tmp3, m_zeros;
};

void validate_gain(const GainSpec &gain)
{
	if (!std::isfinite(gain.value)) {
		throw error("[Argument error] Invalid level: %", gain.value);
	}
	switch (gain.mode)
	{
		case GainSpec::Mode::Decibels:
			if (std::abs(gain.value) > 200)
				throw error("[Argument error] The change of level must be between -200 and 200 dB, got %", gain.value);
			break;
		case GainSpec::Mode::Peak:
			if (!(gain.value > 0) || gain.value > 100)
				throw error("[Argument error] The peak must be positive (1 = full scale), got %", gain.value);
			break;
		case GainSpec::Mode::Intensity:
			if (gain.value < -50 || gain.value > 200)
				throw error("[Argument error] The intensity must be between -50 and 200 dB, got %", gain.value);
			break;
		default:
			break;
	}
}

String rate_tag(int rate)
{
	if (rate % 1000 == 0)
		return String::format("%dk", rate / 1000);
	if (rate % 10 == 0)
		return String::format("%gk", double(rate) / 1000);
	return String::format("%d", rate);
}

} // namespace


Handle<Sound>
process_sound(Sound &src,
              const String &out_path,
              Sound::Format format,
              const SoundProcessing &processing,
              SoundProcessingReport *report)
{
	if (src.has_path() && out_path == src.path()) {
		throw error("[Argument error] Cannot write the processed sound over its source: %", out_path);
	}

	auto reader = open_reader(src.path());
	if (!reader) {
		throw error("[I/O error] Cannot open sound file for reading: %", src.path());
	}

	int channels    = reader.channels();
	int src_rate    = reader.samplerate();
	int src_subtype = reader.format() & SF_FORMAT_SUBMASK;
	int out_rate    = (processing.sample_rate > 0) ? processing.sample_rate : src_rate;

	if (channels <= 0) {
		throw error("[I/O error] Source file reports invalid channel count (%)",
		            intptr_t(channels));
	}
	if (out_rate <= 0) {
		throw error("[Argument error] Invalid output sample rate: %",
		            intptr_t(out_rate));
	}

	using Channels = SoundProcessing::Channels;
	if (processing.channels == Channels::Select &&
	    (processing.channel < 1 || processing.channel > channels)) {
		throw error("[Argument error] Channel % does not exist: the sound has % channel(s)",
		            intptr_t(processing.channel), intptr_t(channels));
	}
	const int out_channels = (processing.channels == Channels::Keep) ? channels : 1;

	validate_gain(processing.gain);

	// Filters run at the lower of the two rates, so they are designed (and their frequencies checked) for it.
	const bool filter_first = (out_rate >= src_rate);
	const int filter_rate = filter_first ? src_rate : out_rate;
	std::vector<double> kernel = speech::design_filters(
		std::span<const speech::FilterSpec>(processing.filters.data(), processing.filters.size()), double(filter_rate));
	if (processing.hum)
		kernel = speech::convolve_kernels(kernel, speech::design_hum_filter(*processing.hum, double(filter_rate)));

	int subtype    = pick_subtype_for_convert(format, src_subtype);
	int out_format = static_cast<int>(format) | subtype;
	const bool float_output = (subtype == SF_FORMAT_FLOAT || subtype == SF_FORMAT_DOUBLE);

	// Verify libsndfile can actually write this combination. This catches
	// cases where the build's libsndfile knows about a major format (so the
	// enum value exists) but the linked library lacks the encoder, or where
	// the chosen subtype is invalid for the major format.
	SF_INFO check_info {};
	check_info.format     = out_format;
	check_info.channels   = out_channels;
	check_info.samplerate = out_rate;
	if (!sf_format_check(&check_info)) {
		throw error("[I/O error] libsndfile cannot write this format/subtype/channels/"
		            "sample-rate combination for \"%\" (channels=%, rate=%). The format may "
		            "not be enabled in this libsndfile build.",
		            out_path, intptr_t(out_channels), intptr_t(out_rate));
	}

	if (reader.seek(0, SEEK_SET) < 0) {
		throw error("[I/O error] Failed to seek to start of source file: %", src.path());
	}

	auto writer = open_writer(out_path, out_format, out_channels, out_rate);
	if (!writer) {
		throw error("[I/O error] Cannot open sound file for writing: %. Reason: %",
		            out_path, String(writer.strError()));
	}

	SoundProcessingReport stats;
	const intptr_t total_in_frames = (intptr_t) reader.frames();

	auto scan = [&](const double *y, size_t n) {
		for (size_t i = 0; i < n; i++)
		{
			double a = std::abs(y[i]);
			if (a > stats.peak) stats.peak = a;
			if (a > 1.0 && !float_output) stats.clipped_samples++;
		}
	};

	// Mix or pick the channels of `frames` frames read from the source.
	auto pick_channels = [&](const double *in, intptr_t frames, std::vector<std::vector<double>> &chan) {
		for (auto &x : chan)
			x.resize((size_t) frames);

		for (intptr_t f = 0; f < frames; ++f)
		{
			const double *frame = in + f * channels;
			switch (processing.channels)
			{
				case Channels::Keep:
					for (int c = 0; c < channels; ++c)
						chan[(size_t) c][(size_t) f] = frame[c];
					break;
				case Channels::Average:
				{
					double sum = 0;
					for (int c = 0; c < channels; ++c) sum += frame[c];
					chan[0][(size_t) f] = sum / channels;
					break;
				}
				case Channels::Select:
					chan[0][(size_t) f] = frame[processing.channel - 1];
					break;
			}
		}
	};

	// Mean of each output channel before the filters, subtracted from it (zeros if the offset is kept).
	std::vector<double> offsets((size_t) out_channels, 0.0);

	// Run the source through the pipeline (channels, offset, filters, resampler), handing the interleaved output to `sink`.
	// Progress goes from `p0` to `p0 + dp`.
	auto run_pipeline = [&](const std::function<void(double *, size_t)> &sink, double p0, double dp) {
		if (reader.seek(0, SEEK_SET) < 0) {
			throw error("[I/O error] Failed to seek to start of source file: %", src.path());
		}

		std::vector<double> in_interleaved((size_t) IO_BUFFER_FRAMES * channels);
		std::vector<double> out_interleaved;
		std::vector<std::unique_ptr<ChannelChain>> chains;
		for (int c = 0; c < out_channels; ++c)
			chains.push_back(std::make_unique<ChannelChain>(kernel, filter_first, src_rate, out_rate));

		std::vector<std::vector<double>> chan_in((size_t) out_channels), chan_out((size_t) out_channels);
		intptr_t done = 0;
		bool last = false;

		while (!last)
		{
			auto got = reader.readf(in_interleaved.data(), IO_BUFFER_FRAMES);
			if (got < 0) got = 0;
			done += got;
			last = (got == 0 || done >= total_in_frames);

			pick_channels(in_interleaved.data(), got, chan_in);
			if (processing.remove_dc_offset)
			{
				for (size_t c = 0; c < chan_in.size(); c++)
					for (auto &v : chan_in[c]) v -= offsets[c];
			}

			size_t out_frames = SIZE_MAX;
			for (int c = 0; c < out_channels; ++c)
			{
				chan_out[(size_t) c].clear();
				chains[(size_t) c]->process(chan_in[(size_t) c], chan_out[(size_t) c], last);
				out_frames = std::min(out_frames, chan_out[(size_t) c].size());
			}

			// Every channel goes through identical stages with the same number of samples, so they produce the same
			// number of samples.
			if (out_frames > 0)
			{
				out_interleaved.resize(out_frames * (size_t) out_channels);
				for (int c = 0; c < out_channels; ++c)
				{
					const double *y = chan_out[(size_t) c].data();
					for (size_t f = 0; f < out_frames; ++f)
						out_interleaved[f * (size_t) out_channels + (size_t) c] = y[f];
				}
				sink(out_interleaved.data(), out_frames);
			}

			double fraction = total_in_frames > 0 ? std::min(1.0, double(done) / double(total_in_frames)) : 1.0;
			if (processing.progress && !processing.progress(p0 + dp * fraction))
				throw ProcessingCancelled();
		}
	};

	try
	{
		if (!processing.changes_signal(src_rate))
		{
			// Format conversion only: stream the frames straight through libsndfile, which converts the sample format
			// on its own (e.g. PCM_16 source -> PCM_24 sink).
			std::vector<double> in_interleaved((size_t) IO_BUFFER_FRAMES * channels);
			intptr_t done = 0;
			while (done < total_in_frames)
			{
				auto got = reader.readf(in_interleaved.data(), IO_BUFFER_FRAMES);
				if (got <= 0) break;
				scan(in_interleaved.data(), size_t(got * channels));
				writer.writef(in_interleaved.data(), got);
				done += got;
				if (processing.progress && !processing.progress(double(done) / double(total_in_frames)))
					throw ProcessingCancelled();
			}
		}
		else
		{
			// Scaling the peak or the intensity needs the processed signal's: a first pass measures it.
			double factor = 1;
			double p0 = 0;
			if (processing.remove_dc_offset)
			{
				// Reading is much faster than what follows.
				p0 = 0.1;
				std::vector<double> in_interleaved((size_t) IO_BUFFER_FRAMES * channels);
				std::vector<std::vector<double>> chan((size_t) out_channels);
				intptr_t done = 0;
				while (done < total_in_frames)
				{
					auto got = reader.readf(in_interleaved.data(), IO_BUFFER_FRAMES);
					if (got <= 0) break;
					done += got;
					pick_channels(in_interleaved.data(), got, chan);
					for (size_t c = 0; c < chan.size(); c++)
						offsets[c] = std::accumulate(chan[c].begin(), chan[c].end(), offsets[c]);
					if (processing.progress && !processing.progress(p0 * double(done) / double(total_in_frames)))
						throw ProcessingCancelled();
				}
				for (auto &v : offsets) v = done > 0 ? v / double(done) : 0.0;
			}
			if (processing.gain.needs_measurement())
			{
				double peak = 0, sum2 = 0;
				intptr_t count = 0;
				run_pipeline([&](double *y, size_t frames) {
					size_t n = frames * (size_t) out_channels;
					for (size_t i = 0; i < n; i++)
					{
						peak = std::max(peak, std::abs(y[i]));
						sum2 += y[i] * y[i];
					}
					count += intptr_t(n);
				}, p0, (1 - p0) / 2);
				factor = processing.gain.factor(peak, count > 0 ? sum2 / double(count) : 0.0);
				p0 += (1 - p0) / 2;
			}
			else if (processing.gain.active())
			{
				factor = processing.gain.factor(0, 0);
			}

			run_pipeline([&](double *y, size_t frames) {
				size_t n = frames * (size_t) out_channels;
				if (factor != 1)
				{
					for (size_t i = 0; i < n; i++) y[i] *= factor;
				}
				scan(y, n);
				writer.writef(y, (sf_count_t) frames);
			}, p0, 1 - p0);
		}
	}
	catch (...)
	{
		writer = SndfileHandle();
		filesystem::remove_file(out_path);
		throw;
	}

	writer = SndfileHandle();  // flush via RAII

	if (report) *report = stats;

	return Handle<Sound>::make(nullptr, out_path);
}


Handle<Sound>
write_samples(const Array<double> &samples,
              int sample_rate,
              const String &out_path,
              Sound::Format format,
              int bit_depth,
              SoundProcessingReport *report)
{
	const bool matrix = (samples.ndim() == 2);
	const intptr_t frames = matrix ? samples.nrow() : samples.size();
	const intptr_t channels = matrix ? samples.ncol() : 1;
	if (frames < 1 || channels < 1) {
		throw error("[Argument error] There are no samples to write");
	}
	if (channels > 1 && channels > frames) {
		throw error("[Argument error] The array has % row(s) and % columns: a sound has one row per frame and one column per "
		            "channel (see transpose)", frames, channels);
	}
	if (sample_rate <= 0) {
		throw error("[Argument error] Invalid sample rate: %", intptr_t(sample_rate));
	}

	const bool compressed = (default_subtype_for(format) == SF_FORMAT_VORBIS || format_is_mpeg(format));
	if (compressed && bit_depth != 0) {
		throw error("[Argument error] The bit depth does not apply to a compressed format: %", out_path);
	}
	if (bit_depth != 0 && bit_depth != 16 && bit_depth != 24 && bit_depth != 32) {
		throw error("[Argument error] The bit depth must be 16, 24 or 32, got %", intptr_t(bit_depth));
	}
	if (bit_depth == 32 && format != Sound::Format::WAV) {
		throw error("[Argument error] Only WAV files can have a bit depth of 32");
	}
	const int depth = (bit_depth == 0) ? 16 : bit_depth;
	const bool integer_output = !compressed && depth != 32;
	int subtype = default_subtype_for(format);
	if (!compressed)
	{
		subtype = (depth == 16) ? SF_FORMAT_PCM_16 : (depth == 24) ? SF_FORMAT_PCM_24 : SF_FORMAT_FLOAT;
	}

	SoundProcessingReport stats;
	for (intptr_t c = 0; c < channels; c++)
	{
		for (intptr_t f = 0; f < frames; f++)
		{
			double x = samples[c * frames + f];   // column-major
			if (!std::isfinite(x)) {
				throw error("[Argument error] Sample % of channel % is not a finite number", f + 1, c + 1);
			}
			double a = std::abs(x);
			if (a > stats.peak) stats.peak = a;
			if (a > 1.0 && (integer_output || compressed)) stats.clipped_samples++;
		}
	}

	int out_format = static_cast<int>(format) | subtype;
	SF_INFO info {};
	info.format = out_format;
	info.channels = int(channels);
	info.samplerate = sample_rate;
	if (channels > 1024 || !sf_format_check(&info)) {
		throw error("[I/O error] This format cannot store % channel(s) at % Hz: \"%\"", channels, intptr_t(sample_rate),
		            out_path);
	}
	auto writer = open_writer(out_path, out_format, int(channels), sample_rate);
	if (!writer) {
		throw error("[I/O error] Cannot open sound file for writing: %. Reason: %", out_path, String(writer.strError()));
	}

	// Integer samples are scaled here by the factor with which libsndfile reads them (2^15 or 2^23), so that a sound can be
	// read and written back unchanged; libsndfile keeps the high bits of a 32-bit integer.
	const double scale = std::ldexp(1.0, depth - 1);
	const int shift = 32 - depth;
	std::vector<double> buffer;
	std::vector<int> integers;
	bool ok = true;

	for (intptr_t first = 0; ok && first < frames; first += IO_BUFFER_FRAMES)
	{
		const intptr_t n = std::min<intptr_t>(IO_BUFFER_FRAMES, frames - first);
		buffer.resize(size_t(n * channels));
		for (intptr_t f = 0; f < n; f++)
		{
			for (intptr_t c = 0; c < channels; c++)
				buffer[size_t(f * channels + c)] = samples[c * frames + first + f];
		}
		if (integer_output)
		{
			integers.resize(buffer.size());
			for (size_t i = 0; i < buffer.size(); i++)
			{
				double y = std::clamp(std::round(buffer[i] * scale), -scale, scale - 1);
				integers[i] = int(int64_t(y) * (int64_t(1) << shift));
			}
			ok = writer.writef(integers.data(), n) == n;
		}
		else
		{
			ok = writer.writef(buffer.data(), n) == n;
		}
	}
	String reason = ok ? String() : String(writer.strError());
	writer = SndfileHandle();  // flush via RAII
	if (!ok)
	{
		filesystem::remove_file(out_path);
		throw error("[I/O error] Cannot write sound file: %. Reason: %", out_path, reason);
	}
	if (report) *report = stats;

	return Handle<Sound>::make(nullptr, out_path);
}


String processing_suffix(const SoundProcessing &processing, int source_rate)
{
	String suffix;
	auto add = [&](const String &part) {
		if (!suffix.empty()) suffix.append("_");
		suffix.append(part);
	};

	if (processing.sample_rate > 0 && processing.sample_rate != source_rate)
		add(rate_tag(processing.sample_rate));

	switch (processing.channels)
	{
		case SoundProcessing::Channels::Keep:
			break;
		case SoundProcessing::Channels::Average:
			add("mono");
			break;
		case SoundProcessing::Channels::Select:
			add(String::format("ch%d", processing.channel));
			break;
	}

	if (processing.remove_dc_offset)
		add("nodc");
	if (processing.hum)
		add(String::format("nohum%g", processing.hum->frequency));

	for (auto &f : processing.filters)
	{
		switch (f.type)
		{
			case speech::FilterType::LowPass:
				add(String::format("lp%g", f.f1));
				break;
			case speech::FilterType::HighPass:
				add(String::format("hp%g", f.f1));
				break;
			case speech::FilterType::BandPass:
				add(String::format("bp%g-%g", f.f1, f.f2));
				break;
			case speech::FilterType::BandStop:
				add(String::format("bs%g-%g", f.f1, f.f2));
				break;
		}
	}

	switch (processing.gain.mode)
	{
		case GainSpec::Mode::None:
			break;
		case GainSpec::Mode::Decibels:
			add(String::format("%+gdB", processing.gain.value));
			break;
		case GainSpec::Mode::Peak:
			// In dB, as the GUI shows it: "peak-1dB".
			add(String::format("peak%gdB", std::round(200 * std::log10(processing.gain.value)) / 10));
			break;
		case GainSpec::Mode::Intensity:
			add(String::format("int%gdB", processing.gain.value));
			break;
	}

	return suffix;
}


//======================================================================================================================
//  Anonymization
//======================================================================================================================


const char *anonymization_method_name(AnonymizationSpec::Method method)
{
	switch (method)
	{
		case AnonymizationSpec::Method::Silence: return "silence";
		case AnonymizationSpec::Method::Tone:    return "tone";
		case AnonymizationSpec::Method::Formula: return "formula";
		case AnonymizationSpec::Method::LowPass: return "low-pass";
	}
	return "silence";
}


AnonymizationSpec::Method parse_anonymization_method(const String &name)
{
	String key = name;
	key.trim();
	if (key == "silence") return AnonymizationSpec::Method::Silence;
	if (key == "tone" || key == "beep") return AnonymizationSpec::Method::Tone;
	if (key == "formula") return AnonymizationSpec::Method::Formula;
	if (key == "low-pass" || key == "lowpass" || key == "low_pass") return AnonymizationSpec::Method::LowPass;
	throw error("[Argument error] Unknown anonymization method \"%\": expected \"silence\", \"tone\", \"formula\" "
	            "or \"low-pass\"", name);
}


namespace {

speech::FilterSpec anonymization_filter(const AnonymizationSpec &spec)
{
	speech::FilterSpec filter;
	filter.type = speech::FilterType::LowPass;
	filter.f1 = spec.cutoff;
	return filter;
}

const std::vector<std::string> &formula_variables()
{
	static const std::vector<std::string> vars { "t", "x" };
	return vars;
}

} // namespace


void validate_anonymization(const AnonymizationSpec &spec, int sample_rate)
{
	if (!(spec.ramp >= 0) || spec.ramp > 1) {
		throw error("[Argument error] The ramp must be between 0 and 1 second, got %", spec.ramp);
	}
	switch (spec.method)
	{
		case AnonymizationSpec::Method::Silence:
			break;
		case AnonymizationSpec::Method::Tone:
			if (!(spec.tone_frequency > 0) || spec.tone_frequency >= sample_rate / 2.0) {
				throw error("[Argument error] The frequency of the tone must be between 0 and % Hz (the Nyquist "
				            "frequency), got %", sample_rate / 2.0, spec.tone_frequency);
			}
			if (!std::isfinite(spec.tone_level) || spec.tone_level > 0) {
				throw error("[Argument error] The level of the tone must be at most 0 dB (full scale), got %",
				            spec.tone_level);
			}
			break;
		case AnonymizationSpec::Method::Formula:
		{
			auto msg = FormulaEngine::validate(std::string(spec.formula.data(), size_t(spec.formula.size())),
			                                   formula_variables());
			if (!msg.empty()) {
				throw error("[Argument error] Invalid formula: %", String(msg.data(), intptr_t(msg.size())));
			}
			break;
		}
		case AnonymizationSpec::Method::LowPass:
			speech::validate_filter(anonymization_filter(spec), sample_rate);
			break;
	}
}


std::vector<TimeSpan> normalize_spans(std::span<const TimeSpan> spans, double duration, double gap)
{
	std::vector<TimeSpan> list;
	for (auto span : spans)
	{
		if (!std::isfinite(span.start) || !std::isfinite(span.end)) continue;
		if (span.start > span.end) std::swap(span.start, span.end);
		span.start = std::max(span.start, 0.0);
		if (duration > 0) span.end = std::min(span.end, duration);
		if (span.end <= span.start) continue;
		list.push_back(span);
	}
	std::sort(list.begin(), list.end(), [](auto &a, auto &b) { return a.start < b.start; });

	std::vector<TimeSpan> merged;
	for (auto &span : list)
	{
		if (!merged.empty() && span.start <= merged.back().end + gap)
			merged.back().end = std::max(merged.back().end, span.end);
		else
			merged.push_back(span);
	}
	return merged;
}


Handle<Sound>
anonymize_sound(Sound &src,
                std::span<const TimeSpan> spans,
                const AnonymizationSpec &spec,
                const String &out_path,
                Sound::Format format,
                const std::function<bool(double)> &progress,
                SoundProcessingReport *report)
{
	using Method = AnonymizationSpec::Method;

	if (src.has_path() && out_path == src.path()) {
		throw error("[Argument error] Cannot write the anonymized sound over its source: %", out_path);
	}

	auto reader = open_reader(src.path());
	if (!reader) {
		throw error("[I/O error] Cannot open sound file for reading: %", src.path());
	}

	const int channels = reader.channels();
	const int rate = reader.samplerate();
	const intptr_t total_frames = (intptr_t) reader.frames();
	if (channels <= 0 || rate <= 0) {
		throw error("[I/O error] Invalid sound file: %", src.path());
	}

	validate_anonymization(spec, rate);

	// Spans whose ramps would overlap are merged: the signal between them is replaced too (at most 2 ramps long).
	const double ramp = spec.ramp;
	const auto list = normalize_spans(spans, double(total_frames) / rate, 2 * ramp);

	int subtype = pick_subtype_for_convert(format, reader.format() & SF_FORMAT_SUBMASK);
	int out_format = static_cast<int>(format) | subtype;
	const bool float_output = (subtype == SF_FORMAT_FLOAT || subtype == SF_FORMAT_DOUBLE);

	SF_INFO check_info {};
	check_info.format = out_format;
	check_info.channels = channels;
	check_info.samplerate = rate;
	if (!sf_format_check(&check_info)) {
		throw error("[I/O error] libsndfile cannot write this format for \"%\" (channels=%, rate=%)",
		            out_path, intptr_t(channels), intptr_t(rate));
	}

	FormulaEngine formula;
	if (spec.method == Method::Formula) {
		formula.parse(std::string(spec.formula.data(), size_t(spec.formula.size())), formula_variables());
	}
	const double tone_amplitude = std::pow(10.0, spec.tone_level / 20);
	const double two_pi_f = 2 * std::numbers::pi * spec.tone_frequency;

	// Low-pass: each channel goes through a (delay-compensated) filter, and the original samples wait for their
	// filtered counterpart.
	std::vector<std::unique_ptr<speech::FirConvolver>> filters;
	if (spec.method == Method::LowPass)
	{
		auto kernel = speech::design_filter(anonymization_filter(spec), rate);
		for (int c = 0; c < channels; c++)
			filters.push_back(std::make_unique<speech::FirConvolver>(kernel));
	}

	// Weight of the replacement at time t: 1 inside a span, raised-cosine ramps outside it, 0 elsewhere. `k` follows
	// the spans as time goes forward.
	size_t k = 0;
	auto weight = [&](double t) -> double {
		while (k < list.size() && t > list[k].end + ramp) k++;
		if (k == list.size()) return 0;
		auto &span = list[k];
		if (t >= span.start && t <= span.end) return 1;
		if (ramp > 0)
		{
			if (t < span.start && t > span.start - ramp)
				return 0.5 - 0.5 * std::cos(std::numbers::pi * (t - (span.start - ramp)) / ramp);
			if (t > span.end && t < span.end + ramp)
				return 0.5 + 0.5 * std::cos(std::numbers::pi * (t - span.end) / ramp);
		}
		return 0;
	};

	auto writer = open_writer(out_path, out_format, channels, rate);
	if (!writer) {
		throw error("[I/O error] Cannot open sound file for writing: %. Reason: %", out_path, String(writer.strError()));
	}

	SoundProcessingReport stats;

	try
	{
		std::vector<double> in((size_t) IO_BUFFER_FRAMES * channels), out;
		std::vector<std::vector<double>> pending((size_t) channels), filtered((size_t) channels);
		intptr_t read = 0, written = 0;
		bool last = false;

		while (!last)
		{
			auto got = reader.readf(in.data(), IO_BUFFER_FRAMES);
			if (got < 0) got = 0;
			read += got;
			last = (got == 0 || read >= total_frames);

			// Original samples per channel (waiting for the filter, if any), and their replacements.
			for (int c = 0; c < channels; c++)
			{
				auto &x = pending[(size_t) c];
				size_t from = x.size();
				x.resize(from + size_t(got));
				for (intptr_t f = 0; f < got; f++)
					x[from + size_t(f)] = in[size_t(f * channels + c)];

				if (!filters.empty())
				{
					filters[(size_t) c]->push(x.data() + from, intptr_t(got), filtered[(size_t) c]);
					if (last) filters[(size_t) c]->finish(filtered[(size_t) c]);
				}
			}

			// Frames ready: all those read, or with a filter those it has delivered (the same for every channel).
			size_t ready = filters.empty() ? pending[0].size() : filtered[0].size();
			if (ready > 0)
			{
				out.resize(ready * (size_t) channels);
				for (size_t f = 0; f < ready; f++)
				{
					const double t = double(written + intptr_t(f)) / rate;
					const double w = list.empty() ? 0.0 : weight(t);
					for (int c = 0; c < channels; c++)
					{
						double x = pending[(size_t) c][f];
						double y = x;
						if (w > 0)
						{
							double r = 0;
							switch (spec.method)
							{
								case Method::Silence:
									break;
								case Method::Tone:
									r = tone_amplitude * std::sin(two_pi_f * t);
									break;
								case Method::Formula:
								{
									double vars[2] = { t, x };
									r = formula.evaluate(std::span<const double>(vars, 2));
									if (!std::isfinite(r)) r = 0;
									break;
								}
								case Method::LowPass:
									r = filtered[(size_t) c][f];
									break;
							}
							y = x + w * (r - x);
						}
						out[f * (size_t) channels + (size_t) c] = y;
					}
				}

				for (size_t i = 0; i < out.size(); i++)
				{
					double a = std::abs(out[i]);
					if (a > stats.peak) stats.peak = a;
					if (a > 1.0 && !float_output) stats.clipped_samples++;
				}
				writer.writef(out.data(), (sf_count_t) ready);
				written += intptr_t(ready);

				for (int c = 0; c < channels; c++)
				{
					auto &x = pending[(size_t) c];
					x.erase(x.begin(), x.begin() + std::ptrdiff_t(ready));
					if (!filters.empty())
					{
						auto &y = filtered[(size_t) c];
						y.erase(y.begin(), y.begin() + std::ptrdiff_t(ready));
					}
				}
			}

			if (progress && !progress(total_frames > 0 ? std::min(1.0, double(read) / double(total_frames)) : 1.0))
				throw ProcessingCancelled();
		}
	}
	catch (...)
	{
		writer = SndfileHandle();
		filesystem::remove_file(out_path);
		throw;
	}

	writer = SndfileHandle();
	if (report) *report = stats;

	return Handle<Sound>::make(nullptr, out_path);
}


std::vector<TimeSpan>
find_labelled_spans(const Annotation &annot, intptr_t layer_index, LabelMatch match, const String &pattern)
{
	if (layer_index < 0 || layer_index >= annot.layer_count()) {
		throw error("[Argument error] Layer % does not exist: the annotation has % layer(s)",
		            layer_index + 1, annot.layer_count());
	}
	if (annot.layer_has_instants(layer_index)) {
		throw error("[Argument error] Layer % (\"%\") has instants, not intervals", layer_index + 1,
		            annot.get_layer_label(layer_index));
	}

	std::unique_ptr<Regex> re;
	if (match == LabelMatch::Regex)
	{
		try {
			re = std::make_unique<Regex>(pattern);
		}
		catch (std::exception &e) {
			throw error("[Argument error] Invalid regular expression \"%\": %", pattern, String(e.what()));
		}
	}

	String needle = pattern;
	needle.trim();

	std::vector<TimeSpan> spans;
	for (auto &ev : annot.layers()[layer_index].events)
	{
		String text = ev.text;
		text.trim();
		bool ok = false;
		switch (match)
		{
			case LabelMatch::NonEmpty: ok = !text.empty(); break;
			case LabelMatch::Equals:   ok = (text == needle); break;
			case LabelMatch::Contains: ok = !needle.empty() && text.contains(needle); break;
			case LabelMatch::Regex:    ok = re->match(ev.text).has_match(); break;
		}
		if (ok && ev.end > ev.start)
			spans.push_back({ ev.start, ev.end });
	}
	return spans;
}


Handle<Annotation>
anonymize_annotation(Annotation &src,
                     std::span<const TimeSpan> spans,
                     LabelMasking masking,
                     const String &replacement,
                     intptr_t keep_layer,
                     const String &out_path,
                     Annotation::Type output_format,
                     intptr_t *masked)
{
	src.open();

	auto list = normalize_spans(spans);
	// Boundaries that coincide up to rounding (e.g. a mark copied from another layer) count as the same.
	const double eps = 1e-6;

	auto hit = [&](const Event &ev) {
		for (auto &span : list)
		{
			if (span.start > ev.end + eps) break;
			if (ev.is_instant())
			{
				if (ev.start >= span.start - eps && ev.start <= span.end + eps) return true;
			}
			else if (masking == LabelMasking::Inside)
			{
				if (ev.start >= span.start - eps && ev.end <= span.end + eps) return true;
			}
			else if (ev.start < span.end - eps && ev.end > span.start + eps)
			{
				return true;
			}
		}
		return false;
	};

	auto result = Handle<Annotation>::make();
	intptr_t count = 0;
	intptr_t index = 0;
	for (auto &layer : src.layers())
	{
		Layer copy = layer.duplicate(layer.label);
		if (masking != LabelMasking::Keep && index != keep_layer)
		{
			for (auto &ev : copy.events)
			{
				String text = ev.text;
				text.trim();
				if (!text.empty() && hit(ev))
				{
					ev.text = replacement;
					count++;
				}
			}
		}
		result->append_layer(std::move(copy));
		index++;
	}

	overlay_properties(*result, src);
	if (!src.description().empty()) {
		result->set_description(src.description(), false);
	}

	auto fallback = src.is_textgrid() ? Annotation::Type::TextGrid : Annotation::Type::Native;
	write_in_format(*result, out_path, resolve_format(output_format, fallback));

	if (masked) *masked = count;
	return result;
}


} // namespace phonometrica
