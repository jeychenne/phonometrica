// Phonometrica — non-modal, Praat-style dialog to edit intensity track settings (minimum/maximum dB, time step).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The dialog stays above its parent window (Qt::Tool) so the user can tweak parameters, click Apply, see the effect,
// and iterate. See formant_settings_dialog.hpp for the design precedent.

#ifndef PHONOMETRICA_INTENSITY_SETTINGS_DIALOG_HPP
#define PHONOMETRICA_INTENSITY_SETTINGS_DIALOG_HPP

#include <QDialog>
#include <QLineEdit>
#include <QPushButton>

namespace phonometrica {

class IntensitySettingsDialog : public QDialog
{
	Q_OBJECT

public:

	explicit IntensitySettingsDialog(QWidget *parent = nullptr);

	// Overridden so Escape and the title-bar close button trigger the
	// snapshot-revert logic (they default to calling reject()).
	void reject() override;

signals:

	// Emitted after a successful Apply (or a revert-on-Cancel that actually
	// changed anything). Owners connect this to their view-refresh slot.
	void settingsApplied();

private slots:

	void onOk();
	void onApply();
	void onCancel();
	void onResetToDefaults();

private:

	void displayCurrentValues();
	void displayDefaultValues();
	bool validateAndCommit();
	void snapshotSettings();
	bool restoreSnapshot();

	QLineEdit *m_min_edit;
	QLineEdit *m_max_edit;
	QLineEdit *m_pitch_edit;
	QLineEdit *m_step_edit;

	QPushButton *m_ok_btn;
	QPushButton *m_apply_btn;

	struct {
		int    min_db;
		int    max_db;
		double min_pitch;   // Hz
		double time_step;   // seconds; 0 = automatic
		bool   applied_any;
	} m_snapshot;
};

} // namespace phonometrica

#endif // PHONOMETRICA_INTENSITY_SETTINGS_DIALOG_HPP
