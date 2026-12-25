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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: time-aligned annotation.                                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ANNOTATION_HPP
#define PHONOMETRICA_ANNOTATION_HPP

#include <phon/application/sound.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/front_matter_document.hpp>
#include <phon/error.hpp>

namespace phonometrica {

class Runtime;
class Object;

// A native annotation keeps its metadata in its own file. The metadata of a TextGrid is in the project, and also in the
// file if the user asks for it (see set_metadata_in_file): a tier named "metadata" contains the same YAML as the front
// matter of a note, plus the path of the sound relative to the folder of the TextGrid (key `sound_file`). This tier is
// never a layer of the annotation.
class Annotation final : public FrontMatterDocument
{
public:

	String class_name() const override { return "Annotation"; }

	enum Type {
		Undefined,
		Native,
		TextGrid,
		WaveSurfer
	};

	// Constructor used to create a new annotation from a sound file.
	Annotation() :
		Annotation(nullptr, String())
	{ m_type = Native; }

	explicit Annotation(Directory *parent, String path = String());

	void set_path(String path, bool mutate) override;

	bool has_sound() const;

	const Handle<Sound> &sound() const;

	void set_sound(const Handle<Sound> &value, bool mutate = true);

	const Array<Event> &get_layer_events(intptr_t i) const;

	bool is_textgrid() const { return m_type == TextGrid; }

	bool is_native() const { return m_type == Native; }

	static void initialize(Runtime &rt);

	const Array<Layer> &layers() const { return m_layers; }

	intptr_t size() const { return m_layers.size(); }

	bool modified() const override;

	void set_event_text(intptr_t layer, intptr_t event, const String &new_text);

	String left_context(intptr_t layer, intptr_t event, intptr_t offset, intptr_t length, const String &separator = String()) const;

	String right_context(intptr_t layer, intptr_t event, intptr_t offset, intptr_t length, const String &separator = String()) const;

	void write_as_native(const String &path = String());

	// Write a TextGrid, with its metadata tier if this annotation is a TextGrid that has one.
	void write_as_textgrid(const String &path = String());

	// The same, with or without a metadata tier. If the TextGrid is the file of this annotation, it will be saved the
	// same way from now on.
	void write_as_textgrid(const String &path, bool with_metadata);

	// Whether a TextGrid contains its metadata (or will, once saved): because it was chosen for this file, or, if it
	// has any, for all TextGrids in the preferences. False for other annotations.
	bool metadata_in_file() const;

	// The preference: the TextGrids of a project contain their metadata (category and name of the setting).
	static constexpr const char *METADATA_SETTING[2] = { "textgrids", "store_metadata" };

	// Choose whether this TextGrid contains its metadata. The file is modified the next time the annotation is saved.
	void set_metadata_in_file(bool value);

	// Called when the project is saved: if the TextGrid must contain its metadata and does not yet, it is modified. A
	// project is not marked as modified for this reason as soon as it is opened.
	void require_metadata_tier();

	// For an annotation that is not saved yet: if it is saved as a TextGrid, the file will contain the metadata.
	void keep_metadata_in_textgrid() { m_metadata_in_file = true; }

	// The number (from 1) in the file, for Praat, of the tier that layer `layer` (from 1) was read from. It differs
	// from the number of the layer if tiers were added after the metadata tier in Praat.
	intptr_t praat_tier(intptr_t layer) const;

	// Crash recovery: write the layers to `path` in the native format, leaving the annotation as it is (still
	// modified, with its own path and format).
	void write_recovery_copy(const String &path) override;

	// Crash recovery: replace the layers with those of a native annotation file written by write_recovery_copy().
	// The annotation is then modified, so that the user can review the restored layers and save them.
	void restore_layers(const String &path);

	void restore_content(const String &path) override { restore_layers(path); }

	const Event &get_event(intptr_t layer, intptr_t event) const;

	intptr_t layer_count() const;

	// Create a new layer at `index`, pre-populated with a full-duration interval when
	// `has_instants` is false and the annotation has a bound sound. This seeded interval
	// is the historical contract of this method: manual-annotation workflows (the "New
	// annotation" and "Add layer" GUI actions) start from that single interval and split
	// it with anchors. The script function `create_layer` uses `create_empty_layer`. Callers that will
	// populate the layer from data — transcription, silence detection, batch imports —
	// should use `create_empty_layer` instead; otherwise the seeded placeholder remains
	// underneath the real events and causes cache-order-based matching (e.g. clicks in
	// the annotation view) to resolve to the placeholder rather than the event on top.
	void create_layer(intptr_t index, const String &name, bool has_instants);

	// Create a new layer at `index` with no events. Use this when the layer will be
	// populated from data. For instant layers this is equivalent to `create_layer`;
	// the distinction matters only for interval layers.
	void create_empty_layer(intptr_t index, const String &name, bool has_instants);

	void remove_layer(intptr_t index);

	void clear_layer(intptr_t index);

	void discard_changes() override;

	std::span<const Event> get_slice(intptr_t layer_index, double start_time, double end_time) const;

	void duplicate_layer(intptr_t index, intptr_t new_index);

	// Append a fully-constructed layer to the end of the annotation. Used by
	// annotation_ops when building a new annotation from layers copied or
	// transformed from existing sources. Marks the annotation as modified.
	void append_layer(Layer layer);

	// Insert a fully-constructed layer at `index` (at the end if the index is past it), e.g. to put back a
	// layer that was removed. Marks the annotation as modified.
	void insert_layer(intptr_t index, Layer layer);

	// Move the layer at `from` so that it ends up at `to` (0-based); the layers in between shift by one. Marks
	// the annotation as modified.
	void move_layer(intptr_t from, intptr_t to);

	bool layer_has_instants(intptr_t index) const;

	String get_layer_label(intptr_t index) const;

	void set_layer_label(intptr_t index, String value);

	const Event *find_enclosing_event(double start_time, double end_time, intptr_t layer) const;

	bool content_modified() const override;

	const Event *find_event_starting_at(intptr_t layer_index, double time) const;

	const Event *find_event_ending_at(intptr_t layer_index, double time) const;

	const Event *find_previous_event(intptr_t layer_index, double time) const;

	const Event *find_next_event(intptr_t layer_index, double time) const;

	intptr_t get_event_index(intptr_t layer_index, double time) const;

	intptr_t get_event_at_time(intptr_t layer_index, double time) const;

	void add_interval(intptr_t index, double start, double end, const String &text);

	void add_instant(intptr_t index, double time, const String &text);

	void remove_interval(intptr_t index, double start, double end);

	void remove_events(intptr_t index);

	// Anchor operations (delegate to Layer).
	void add_anchor(intptr_t layer_index, double time);
	bool remove_anchor(intptr_t layer_index, double time);

	// Move the anchor at `from` to `to` on a layer. On an interval layer, the boundary moves for both intervals that
	// share it (or for the one interval it belongs to, next to a gap); on an instant layer, the instant moves. Throws
	// if there is no anchor at `from`, or if `to` would reach or pass a neighbouring anchor or go below 0: the order of
	// the events never changes.
	void move_anchor(intptr_t layer_index, double from, double to);

	// Duration of the annotation: its sound's if it has one, otherwise the end of its last event (0 if it is empty).
	double duration();

	// Non-const layer access for direct mutation (anchor move).
	Layer &mutable_layer(intptr_t index) { return m_layers[index]; }

	bool graph_modified() const { return m_modified; }

	void set_graph_modified(bool value) { m_modified = value; }

	bool needs_metadata_node() const override;

	void merge_project_metadata(xml_node meta_node) override;

protected:

	void read_from_native();

	void preload();

	void preload_textgrid();

	// Take the metadata of a TextGrid's metadata tier.
	void read_metadata_tier(const String &text);

	// The text of the metadata tier of a TextGrid written to `path`.
	String metadata_tier_text(const String &path) const;

	void read_stored_sound(xml_node meta_node);

	void bind_stored_sound(const String &path);

	void load() override;

	void write() override;

	void metadata_to_xml(xml_node meta_node) override;

	void metadata_from_xml(xml_node meta_node) override;

private:

	Annotation::Type guess_type();

	Handle<Sound> m_sound;

	Array<Layer> m_layers;

	// Time range of the TextGrid the layers were read from (NaN otherwise), written back when the annotation is saved
	// as a TextGrid. It can be wider than the events (e.g. a TextGrid with only instant layers).
	double m_textgrid_xmin = std::nan("");
	double m_textgrid_xmax = std::nan("");

	Type m_type = Undefined;

	bool has_metadata() const;

	// TextGrids: whether the user wants the metadata in this file; whether the file has a metadata tier now, and its
	// position (-1 if there is none); whether the tier could not be added when the project was saved.
	bool m_metadata_in_file = false;
	bool m_has_metadata_tier = false;
	intptr_t m_metadata_tier = -1;
	bool m_metadata_tier_failed = false;

	// The sound that the metadata tier refers to, as it is in the file, and its full path.
	String m_sound_entry;
	String m_sound_entry_path;

	// The path of the bound sound as metadata stored it (see merge_project_metadata).
	String m_stored_sound;

	bool m_modified = false;
};


//----------------------------------------------------------------------------------------------------------------------

struct AnnotationLessComparator
{
	bool operator()(const Handle<Annotation> &lhs, const Handle<Annotation> &rhs) const
	{
		return lhs->path() < rhs->path();
	}
};



} // namespace phonometrica

#endif // PHONOMETRICA_ANNOTATION_HPP
