/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Dialog that checks the labels of a layer against a coding protocol, the way a controlled vocabulary is     *
 * checked: every label that is not empty must follow the protocol (validate_layer, protocol_apply.hpp). The user      *
 * picks the layer and the protocol (one of a loaded plugin, or a file); the labels that do not follow the protocol    *
 * are listed, and the dialog is accepted when the user asks for a concordance of them.                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_VALIDATE_LAYER_DIALOG_HPP
#define PHONOMETRICA_VALIDATE_LAYER_DIALOG_HPP

#include <vector>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <phon/application/annotation.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/protocol_apply.hpp>

namespace phonometrica {

class ValidateLayerDialog final : public QDialog
{
	Q_OBJECT

public:

	// `layer` (0-based) is the layer that is checked at first.
	ValidateLayerDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer);

	// Offer `protocol` in the list (unless it is there already, by its file) and check the layer against it. The
	// protocols of the loaded plugins are offered from the start.
	void selectProtocol(AutoProtocol protocol, const QString &label = QString());

	// The layer that was checked (0-based).
	intptr_t layer() const;

	// The protocol the layer was checked against: null if none was chosen.
	AutoProtocol protocol() const;

	// The result of the check for the current layer and protocol (nothing if no protocol was chosen, or if its
	// pattern is not valid).
	const ProtocolValidation &validation() const { return m_validation; }

	// At most this many labels are listed: the concordance has them all.
	static constexpr intptr_t MAX_LISTED = 1000;

private:

	// Add a protocol to the list. Returns its index.
	int addProtocol(AutoProtocol protocol, const QString &label);

	// The index of the protocol read from `path` in the list, or -1.
	int findProtocol(const String &path) const;

	void browse();

	// Check the current layer against the current protocol and show the result.
	void validate();

	Handle<Annotation> m_annot;
	std::vector<AutoProtocol> m_protocols; // same order as m_protocol_combo
	ProtocolValidation m_validation;

	QComboBox *m_layer_combo;
	QComboBox *m_protocol_combo;
	QLabel *m_summary;
	QTreeWidget *m_list;
	QPushButton *m_concordance_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_VALIDATE_LAYER_DIALOG_HPP
