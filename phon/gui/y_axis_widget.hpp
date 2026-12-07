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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Widget to display labels to the left of waveforms, spectrograms, pitch, intensity, and annotation         *
 *          layers in sound and annotation views.                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_Y_AXIS_WIDGET_HPP
#define PHONOMETRICA_Y_AXIS_WIDGET_HPP

#include <vector>
#include <QIcon>
#include <QPointer>
#include <QWidget>
#include <phon/gui/time_model.hpp>

namespace phonometrica {

class WaveformWidget;
class SpectrogramWidget;
class PitchWidget;
class IntensityWidget;
class LayerWidget;

class YAxisWidget final : public QWidget
{
	Q_OBJECT

public:

	YAxisWidget(TimeModel *model, QWidget *parent = nullptr);

	void addWaveform(WaveformWidget *wf);
	void addSpectrogram(SpectrogramWidget *sg);
	void addPitch(PitchWidget *pw);
	void addIntensity(IntensityWidget *iw);
	void addLayer(LayerWidget *lw);

	// Forget a layer widget that is about to be deleted.
	void removeLayer(LayerWidget *lw);

	// The ruler next to which the gutter shows the duration of the visible window.
	void setTimeAxis(QWidget *axis) { m_time_axis = axis; }

	// The menu button on the right of a layer's name, in the gutter's coordinates (empty if the layer is not shown).
	QRect layerMenuButtonRect(const LayerWidget *lw) const;

signals:

	// The user asked for the menu of a layer: a click on its menu button (the menu then opens under the button) or
	// a right click on its row.
	void layerMenuRequested(phonometrica::LayerWidget *layer, const QPoint &global_pos);

protected:

	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	bool event(QEvent *event) override;

private:

	// The part of the gutter next to a lane (lanes are siblings of the gutter).
	QRect laneRect(const QWidget *lane) const;

	// The visible layer whose row / whose menu button contains the point, if any.
	LayerWidget *layerAt(const QPoint &pos) const;
	LayerWidget *menuButtonAt(const QPoint &pos) const;

	void setHotLayer(LayerWidget *lw);

	TimeModel *m_model;
	std::vector<WaveformWidget *> m_waveforms;
	std::vector<SpectrogramWidget *> m_spectrograms;
	std::vector<PitchWidget *> m_pitches;
	std::vector<IntensityWidget *> m_intensities;
	// Guarded: a layer widget may be deleted (layer removed, undo) while the axis still lists it.
	std::vector<QPointer<LayerWidget>> m_layers;
	QWidget *m_time_axis = nullptr;

	QIcon m_menu_icon;
	// The layer whose menu button is under the mouse, or whose menu is open.
	QPointer<LayerWidget> m_hot_layer;
	bool m_menu_open = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_Y_AXIS_WIDGET_HPP