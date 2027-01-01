// Phonometrica — dialog that displays a power spectrum (spectral slice) as a frequency-vs-power line plot.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Similar to Praat's "View spectral slice". The user can hover over the plot to read frequency and power values.
//
// Supports three display modes:
//   - FFT only:      traditional power spectrum (blue curve).
//   - LPC only:      smooth spectral envelope from LPC analysis (red curve).
//   - FFT + LPC:     FFT spectrum with LPC envelope superimposed.

#ifndef PHONOMETRICA_SPECTRUM_VIEW_HPP
#define PHONOMETRICA_SPECTRUM_VIEW_HPP

#include <QDialog>
#include <QLabel>
#include <QPixmap>
#include <QToolBar>
#include <phon/application/spectrum.hpp>
#include <phon/gui/figure_export.hpp>

namespace phonometrica {

/// Display mode for the spectral slice dialog.
enum class SpectrumDisplayMode
{
	FFT,    ///< Show only the FFT power spectrum.
	LPC,    ///< Show only the LPC spectral envelope.
	Both    ///< Show both FFT and LPC superimposed.
};


class SpectrumView : public QDialog
{
	Q_OBJECT

public:

	/// Construct a spectrum view dialog.
	///
	/// @param spectrum   The spectrum document to display.
	/// @param mode       Which curve(s) to draw (FFT, LPC, or both).
	/// @param parent     Parent widget.
	explicit SpectrumView(const Handle<Spectrum> &spectrum,
	                      SpectrumDisplayMode mode = SpectrumDisplayMode::FFT,
	                      QWidget *parent = nullptr);

	QSize sizeHint() const override { return {700, 400}; }

	/// The spectrum as a figure that can be saved (see figure_export.hpp). It must not outlive the view.
	Figure figure();

protected:

	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:

	void rebuildCache();

	/// Render the full plot (background, axes, curve(s) — no crosshair) into
	/// the given painter at the specified logical dimensions.
	void renderPlot(QPainter &p, int w, int h);

	// ── Coordinate mapping ───────────────────────
	double frequencyToX(double hz) const;
	double xToFrequency(double x) const;
	double dBToY(double dB) const;
	double yToDB(double y) const;

	// Margins around the plot area (in logical pixels).
	int marginLeft() const;
	int marginRight() const;
	int marginTop() const;
	int marginBottom() const;

	// Plot area dimensions.
	int plotWidth() const;
	int plotHeight() const;

	Handle<Spectrum> m_spectrum;

	// Which curve(s) to display.
	SpectrumDisplayMode m_mode = SpectrumDisplayMode::FFT;

	// Toolbar with export actions.
	QToolBar *m_toolbar = nullptr;

	// Cached rendering of the spectrum curve.
	QPixmap m_cache;
	bool m_cache_valid = false;

	// Mouse position for readout (in widget coordinates); negative if outside.
	double m_mouse_x = -1;
	double m_mouse_y = -1;

	// Status bar label at the bottom of the dialog.
	QLabel *m_status = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SPECTRUM_VIEW_HPP
