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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: read and write ELAN annotation files (.eaf, EAF 2.x and 3.0).                                              *
 *                                                                                                                     *
 * Reading: every tier becomes an interval layer named after the tier, its annotations becoming intervals and the gaps *
 * between them empty intervals, from 0 to the end of the document. ELAN annotations that have no time of their own    *
 * are given the times ELAN shows for them: unaligned time slots (time subdivisions) are spread evenly between the     *
 * aligned slots around them, symbolic associations take the times of their parent annotation, and symbolic           *
 * subdivisions share their parent's time equally. Tier hierarchy, linguistic types, participants, controlled          *
 * vocabularies and other ELAN-specific information are not kept. Tiers written by write_eaf() for instant layers     *
 * (linguistic type "phonometrica-instants") are read back as instant layers.                                          *
 *                                                                                                                     *
 * Writing: every layer becomes an independent tier. Empty intervals (gaps) are left out, since ELAN tiers do not need *
 * to cover the whole file. ELAN has no point tiers: instants become short annotations (up to 40 ms, never past the   *
 * next instant) of the linguistic type "phonometrica-instants". Times are rounded to the millisecond, the unit of     *
 * EAF files.                                                                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
