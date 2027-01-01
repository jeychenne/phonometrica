// Phonometrica — dialog for the "Concatenate sounds..." action.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Lets the user reorder the selected sounds and pick an output path/format. Sample-rate and channel-count compatibility
// is checked upfront: any mismatch is reported in red at the top of the dialog and OK is blocked until the user
// resolves it (by resampling outside Phonometrica).

#ifndef PHONOMETRICA_CONCATENATE_SOUNDS_DIALOG_HPP
#define PHONOMETRICA_CONCATENATE_SOUNDS_DIALOG_HPP

#include <QDialog>
#include <QList>
#include <QListWidget>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QGroupBox>
#include <phon/application/sound.hpp>

namespace phonometrica {

class ConcatenateSoundsDialog final : public QDialog
{
	Q_OBJECT

public:

	// `candidates` are the sounds selected in the file manager (2 or more).
	ConcatenateSoundsDialog(QWidget *parent, const QList<Sound *> &candidates);

	// User-ordered list.
	QList<Sound *> orderedSources() const;

	// Output path and format.
	String outputPath() const;
	Sound::Format outputFormat() const;

private slots:

	void onBrowse();
	void onFormatChanged(int index);

private:

	void refreshOkEnabled();
	void rebuildSuggestedPath();

	QList<Sound *> m_candidates;
	bool m_compatible = false;

	QLabel      *m_warning_label;
	QListWidget *m_order_list;

	QLineEdit   *m_path_edit;
	QPushButton *m_browse_button;
	QComboBox   *m_format_combo;
	QPushButton *m_ok_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONCATENATE_SOUNDS_DIALOG_HPP
