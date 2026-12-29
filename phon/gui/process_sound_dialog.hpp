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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the Process sound dialog (convert the format, mix to mono or keep one channel, remove the DC offset and the *
 * hum, filter, resample, change the amplitude of one or several sounds into new files), and processSounds(), which    *
 * shows it, runs the work with a progress dialog and adds the new files to the project. Every entry point (Speech menu, project tree, sound view)    *
 * goes through it; each one opens the dialog with its own section ticked. runInBackground() runs such work for other  *
 * dialogs too (anonymization).                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PROCESS_SOUND_DIALOG_HPP
#define PHONOMETRICA_PROCESS_SOUND_DIALOG_HPP

#include <functional>
#include <vector>
#include <QDialog>
#include <phon/application/annotation_ops.hpp>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTimer;

namespace phonometrica {

class FilterResponsePlot;

class ProcessSoundDialog final : public QDialog
{
	Q_OBJECT

public:

	// What the user asked for: the matching section is ticked when the dialog opens.
	enum class Operation
	{
		Convert,    // change the file format only
		Resample,
		Mono,
		Restore,    // remove the DC offset and the hum
		Filter,
		Amplitude
	};

	// `sounds` may be empty: the dialog then lets the user choose one of the project's sounds.
	ProcessSoundDialog(QWidget *parent, std::vector<Handle<Sound>> sounds, Operation op);

	std::vector<Handle<Sound>> sounds() const;

	SoundProcessing processing() const;

	Sound::Format outputFormat() const;

	// Where the processed version of `sound` is written.
	String outputPath(const Sound &sound) const;

private:

	void buildSoundSection(QWidget *parent, class QVBoxLayout *layout);
	void buildChannelSection(class QVBoxLayout *layout);
	void buildRestorationSection(class QVBoxLayout *layout);
	void buildFilterSection(class QVBoxLayout *layout);
	void buildRateSection(class QVBoxLayout *layout);
	void buildGainSection(class QVBoxLayout *layout);
	void buildOutputSection(class QVBoxLayout *layout);

	void onSoundsChanged();
	void onFilterTypeChanged();
	void onGainModeChanged();
	void onBrowse();

	// Recompute everything that depends on the settings: validation, summary, suggested paths.
	void refresh();

	// Redesign the filter and redraw its response (debounced: a long filter takes a moment).
	void scheduleResponse();
	void updateResponse();

	bool isBatch() const { return m_sounds.size() > 1; }
	Sound *firstSound() const;
	int targetRate(const Sound &sound) const;
	speech::FilterSpec filterSpec() const;
	GainSpec gainSpec() const;
	String suggestedName(const Sound &sound) const;
	void rememberSettings() const;

	std::vector<Handle<Sound>> m_sounds;

	QComboBox *m_sound_combo = nullptr;   // when no sound was given
	QLabel *m_sound_label = nullptr;

	QGroupBox *m_channel_group = nullptr;
	QRadioButton *m_average_radio = nullptr;
	QRadioButton *m_select_radio = nullptr;
	QSpinBox *m_channel_spin = nullptr;

	QCheckBox *m_offset_check = nullptr;
	QCheckBox *m_hum_check = nullptr;
	QComboBox *m_hum_combo = nullptr;
	QDoubleSpinBox *m_hum_max_spin = nullptr;
	QLabel *m_hum_info = nullptr;

	QGroupBox *m_filter_group = nullptr;
	QComboBox *m_filter_type = nullptr;
	QLabel *m_f1_label = nullptr;
	QDoubleSpinBox *m_f1_spin = nullptr;
	QLabel *m_f2_label = nullptr;
	QDoubleSpinBox *m_f2_spin = nullptr;
	QCheckBox *m_auto_transition = nullptr;
	QDoubleSpinBox *m_transition_spin = nullptr;
	QDoubleSpinBox *m_attenuation_spin = nullptr;
	QLabel *m_filter_info = nullptr;
	FilterResponsePlot *m_plot = nullptr;
	QTimer *m_response_timer = nullptr;

	QGroupBox *m_rate_group = nullptr;
	QComboBox *m_rate_combo = nullptr;

	QGroupBox *m_gain_group = nullptr;
	QComboBox *m_gain_mode = nullptr;
	QDoubleSpinBox *m_gain_spin = nullptr;
	QLabel *m_gain_info = nullptr;

	QLabel *m_path_label = nullptr;
	QLineEdit *m_path_edit = nullptr;
	QPushButton *m_browse_button = nullptr;
	QComboBox *m_format_combo = nullptr;
	QLabel *m_names_label = nullptr;

	QLabel *m_summary = nullptr;
	QLabel *m_error = nullptr;
	QPushButton *m_ok_button = nullptr;

	// The last suggested path or folder: replaced when the settings change, unless the user edited it.
	QString m_suggested;
};


// Fill `menu` with the processing commands (Resample, Convert to mono, Remove DC offset and hum, Filter, Change
// amplitude, Convert format), which open the dialog on the sounds `sounds()` returns when triggered (an empty list lets
// the user choose one). `mono_reason`, when not empty, disables Convert to mono and says why. Used by the Speech menu, the
// "…" menu of sound views and the context menu of the project tree, so that the three offer the same commands. The entries
// are bound to their commands in the first one only (`main_menu`): their keys work in the whole window.
void fillProcessMenu(QMenu *menu, QWidget *parent, std::function<std::vector<Handle<Sound>>()> sounds,
                     const QString &mono_reason = QString(), bool main_menu = false);

// Show the Process sound dialog for `sounds` (or for a sound chosen in the dialog if empty), process them in the
// background with a progress dialog, and add the new files to the project (see Project::add_derived_file). If there
// is only one, it is opened in a new view. Reports errors and clipping. Returns the number of sounds processed.
int processSounds(QWidget *parent, std::vector<Handle<Sound>> sounds, ProcessSoundDialog::Operation op);

// Run `work(i, progress)` for i = 0 … count-1 on a thread of its own, while this thread shows a progress dialog
// titled `title` that lets the user cancel (it only appears if the work takes more than a moment). `label(i)` says
// what job i is about. `progress(f)` takes the fraction of job i done and returns false once the user has cancelled:
// the job should then stop, e.g. by throwing ProcessingCancelled, which ends the run. Exceptions other than that one
// must be caught by `work`. Returns false if the user cancelled. The dialog is application-modal: the project cannot
// change in the meantime, but `work` must not touch the GUI.
bool runInBackground(QWidget *parent, const QString &title, size_t count, std::function<QString(size_t)> label,
                     std::function<void(size_t, const std::function<bool(double)> &)> work);

} // namespace phonometrica

#endif // PHONOMETRICA_PROCESS_SOUND_DIALOG_HPP
