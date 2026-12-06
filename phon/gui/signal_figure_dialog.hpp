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
 * Purpose: Non-modal dialog to make a publication figure from a sound or annotation view: choice of the time range,   *
 *          signal panels and annotation layers, size and style, with a live preview, export to PDF, SVG, PNG or TIFF  *
 *          and copy to the clipboard.                                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_FIGURE_DIALOG_HPP
#define PHONOMETRICA_SIGNAL_FIGURE_DIALOG_HPP

#include <QDialog>
#include <QPointer>
#include <phon/gui/signal_figure.hpp>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

class BackgroundTask;
class TimeModel;

// Paints the figure, scaled to fit, on a neutral background.
class SignalFigurePreview final : public QWidget
{
	Q_OBJECT

public:

	explicit SignalFigurePreview(QWidget *parent = nullptr);

	void setFigure(const SignalFigureSpec *spec, const SignalFigureData *data);

	// Zoom factor of the last paint (1 = the figure's size on a 96 dpi screen).
	double zoom() const { return m_zoom; }

	QSize sizeHint() const override { return QSize(640, 420); }

protected:

	void paintEvent(QPaintEvent *event) override;

private:

	const SignalFigureSpec *m_spec = nullptr;
	const SignalFigureData *m_data = nullptr;
	double m_zoom = 1;
};


class SignalFigureDialog final : public QDialog
{
	Q_OBJECT

public:

	// `spec` gives the content (from the view); the style comes from the settings. `annot` may be null.
	SignalFigureDialog(const SignalFigureSpec &spec, const Handle<Sound> &sound, const Handle<Annotation> &annot,
	                   TimeModel *model, const QString &base_name, QWidget *parent = nullptr);

	~SignalFigureDialog() override;

	// The analysis settings have changed: recompute.
	void analysisSettingsChanged();

protected:

	void changeEvent(QEvent *event) override;

private:

	enum class RangeMode { Window, Selection, File, Custom };

	QWidget *createSettingsPanel();
	void populatePanels();
	void populateLayers();

	// Read the controls into m_spec and update what depends on it.
	void onSpecChanged();
	void updateRangeFromModel();
	void showPanelOptions();
	void storePanelOptions();
	void onUnitChanged();
	void onPresetChanged(int index);

	void requestData();
	void refreshLayers();
	void updateButtons();

	void onSave();
	void onCopy();

	double toCm(double value) const;
	double fromCm(double cm) const;

	Handle<Sound> m_sound;
	Handle<Annotation> m_annot;
	QPointer<TimeModel> m_model;
	QString m_base_name;

	SignalFigureSpec m_spec;
	SignalFigureData m_data;
	SignalFigureSpec m_data_spec;      // the spec m_data.panels was computed for
	SignalFigureSpec m_requested_spec; // the spec of the last computation requested
	bool m_has_request = false;
	bool m_data_pending = true;
	FigureAnalysisSettings m_settings;
	BackgroundTask *m_task = nullptr;
	quint64 m_generation = 0;
	QTimer *m_debounce = nullptr;
	bool m_updating = false;         // controls are being filled: ignore their signals

	// Range
	QComboBox *m_range_combo = nullptr;
	QDoubleSpinBox *m_from_spin = nullptr;
	QDoubleSpinBox *m_to_spin = nullptr;
	QCheckBox *m_relative_check = nullptr;
	QComboBox *m_time_labels_combo = nullptr;

	// Panels and layers
	QTreeWidget *m_panel_tree = nullptr;
	QWidget *m_panel_options = nullptr;
	QDoubleSpinBox *m_weight_spin = nullptr;
	class QFormLayout *m_options_form = nullptr;
	QCheckBox *m_auto_range_check = nullptr;
	QCheckBox *m_pulses_check = nullptr;
	QCheckBox *m_formants_check = nullptr;
	QCheckBox *m_overlay_check = nullptr;
	QComboBox *m_scale_combo = nullptr;
	QCheckBox *m_dots_check = nullptr;
	QDoubleSpinBox *m_ymin_spin = nullptr;
	QDoubleSpinBox *m_ymax_spin = nullptr;
	QComboBox *m_y_labels_combo = nullptr;
	QTreeWidget *m_layer_tree = nullptr;

	// Size and style
	QComboBox *m_preset_combo = nullptr;
	QDoubleSpinBox *m_width_spin = nullptr;
	QDoubleSpinBox *m_height_spin = nullptr;
	QComboBox *m_unit_combo = nullptr;
	QFontComboBox *m_font_combo = nullptr;
	QDoubleSpinBox *m_font_size_spin = nullptr;
	QSpinBox *m_dpi_spin = nullptr;
	QCheckBox *m_colour_check = nullptr;
	QLineEdit *m_title_edit = nullptr;
	QDoubleSpinBox *m_layer_height_spin = nullptr;
	QCheckBox *m_layer_names_check = nullptr;
	QCheckBox *m_project_check = nullptr;
	QComboBox *m_anchor_style_combo = nullptr;
	QDoubleSpinBox *m_anchor_width_spin = nullptr;
	QCheckBox *m_continuous_check = nullptr;

	SignalFigurePreview *m_preview = nullptr;
	QLabel *m_status = nullptr;
	QPushButton *m_save_button = nullptr;
	QPushButton *m_copy_button = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_FIGURE_DIALOG_HPP
