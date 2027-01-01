// Phonometrica — colours of exported signal figures (waveform, spectrogram, pitch, intensity, annotation layers).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// They do not follow the interface theme: a figure looks the same whether it was made in light or dark mode.

#ifndef PHONOMETRICA_FIGURE_PALETTE_HPP
#define PHONOMETRICA_FIGURE_PALETTE_HPP

#include <QColor>
#include <phon/gui/theme/colormap.hpp>

namespace phonometrica {

struct FigurePalette
{
	QColor background;  // page
	QColor ink;         // frames, ticks, tick labels, axis titles, layer labels
	QColor zero_line;   // waveform zero line
	QColor anchor;    // anchors projected from annotation layers onto the signal panels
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
