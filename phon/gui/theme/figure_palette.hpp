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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Colours of exported signal figures (waveform, spectrogram, pitch, intensity, annotation tiers). They do    *
 *          not follow the interface theme: a figure looks the same whether it was made in light or dark mode.         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FIGURE_PALETTE_HPP
#define PHONOMETRICA_FIGURE_PALETTE_HPP

#include <QColor>
#include <phon/gui/theme/colormap.hpp>

namespace phonometrica {

struct FigurePalette
{
	QColor background;  // page
	QColor ink;         // frames, ticks, tick labels, axis titles, tier labels
	QColor zero_line;   // waveform zero line
	QColor boundary;    // boundaries projected from annotation tiers onto the signal panels
	QColor wave;
	QColor pitch;
	QColor intensity;
	QColor formant;     // formant dots over the spectrogram
	QColor halo;        // outline that keeps curves and dots visible over the spectrogram
	QColor pulse;       // glottal pulses over the waveform
	QColor message;     // "no pitch" and similar notes in an empty panel
	Colormap spectrogram;
};

// Greyscale (black on white, grey spectrogram) or colour.
const FigurePalette &figurePalette(bool colour);

} // namespace phonometrica

#endif // PHONOMETRICA_FIGURE_PALETTE_HPP
