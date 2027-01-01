// Phonometrica — dialog to select which annotation layers are visible.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Presents a checkbox per layer with its name and type (interval/instant).

#ifndef PHONOMETRICA_LAYER_VISIBILITY_DIALOG_HPP
#define PHONOMETRICA_LAYER_VISIBILITY_DIALOG_HPP

#include <vector>
#include <QDialog>
#include <QCheckBox>
#include <phon/application/annotation.hpp>

namespace phonometrica {

class LayerVisibilityDialog : public QDialog
{
	Q_OBJECT

public:

	LayerVisibilityDialog(QWidget *parent, const Handle<Annotation> &annot,
	                      const std::vector<bool> &current_visibility);

	// Returns one bool per layer, indexed by 0-based layer index.
	std::vector<bool> visibility() const;

private:

	std::vector<QCheckBox *> m_checks; // index i = layer i
};

} // namespace phonometrica

#endif // PHONOMETRICA_LAYER_VISIBILITY_DIALOG_HPP
