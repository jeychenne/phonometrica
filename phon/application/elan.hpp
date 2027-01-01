// Phonometrica — read and write ELAN annotation files (.eaf, EAF 2.x and 3.0).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Reading: every tier becomes an interval layer named after the tier, its annotations becoming intervals and the gaps
// between them empty intervals, from 0 to the end of the document. ELAN annotations that have no time of their own
// are given the times ELAN shows for them: unaligned time slots (time subdivisions) are spread evenly between the
// aligned slots around them, symbolic associations take the times of their parent annotation, and symbolic
// subdivisions share their parent's time equally. Tier hierarchy, linguistic types, participants, controlled
// vocabularies and other ELAN-specific information are not kept. Tiers written by write_eaf() for instant layers
// (linguistic type "phonometrica-instants") are read back as instant layers.
//
// Writing: every layer becomes an independent tier. Empty intervals (gaps) are left out, since ELAN tiers do not need
// to cover the whole file. ELAN has no point tiers: instants become short annotations (up to 40 ms, never past the
// next instant) of the linguistic type "phonometrica-instants". Times are rounded to the millisecond, the unit of
// EAF files.

#ifndef PHONOMETRICA_ELAN_HPP
#define PHONOMETRICA_ELAN_HPP

#include <phon/application/annotation_data.hpp>

namespace phonometrica {

struct ElanDocument
{
	Array<Layer> layers;

	// The first audio file named by the document's media descriptors that exists (looked up from its relative path,
	// its absolute path, then by name next to the .eaf file), or an empty string.
	String media;

	// Seconds added to the times of the document, so that the layers match the sound: the offset of the sound file
	// (TIME_ORIGIN) if the media files were synchronized in ELAN, 0 otherwise.
	double offset = 0;

	// Annotations that had no time of their own and were placed from their parent or their neighbours.
	intptr_t placed = 0;

	// Annotations that could not be placed (no time could be inferred) or overlapped the previous one entirely.
	intptr_t skipped = 0;
};

// Linguistic type of the tiers that hold instants (see above).
inline constexpr const char *ELAN_INSTANT_TYPE = "phonometrica-instants";

// `sound` (optional) is the sound file to use instead of the one that the document names.
ElanDocument read_eaf(const String &path, const String &sound = String());

// Write `layers` to an EAF file. `media` (optional) is the sound file the annotation is bound to.
void write_eaf(const String &path, const Array<Layer> &layers, const String &media = String());

} // namespace phonometrica

#endif // PHONOMETRICA_ELAN_HPP
