// Phonometrica — widget representing one field in a coding protocol: a heading, an "All values" check box and one check
// box per value.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The widget assembles a regex pattern from checked values.

#ifndef PHONOMETRICA_FIELD_WIDGET_HPP
#define PHONOMETRICA_FIELD_WIDGET_HPP

#include <QWidget>
#include <QCheckBox>
#include <phon/application/protocol.hpp>

namespace phonometrica {

class FieldWidget : public QWidget
{
	Q_OBJECT

public:

	explicit FieldWidget(const SearchField &field, QWidget *parent = nullptr);

	// Returns the regex pattern for this field based on checkbox state.
	// If all or none are checked, returns the field's match_all pattern.
	// Otherwise, joins checked values' match patterns with "|" in a group.
	QString pattern() const;

	// Returns the layer name pattern assembled from checked values (for layer_field support).
	QString layerNamePattern() const;

	// Which values are checked, in the order of the field's values: what the user chose, to show it again later.
	QList<bool> checkedValues() const;

	// Check the values as `checked` says (a list from checkedValues()). If it does not have one entry per value (the
	// protocol has changed), nothing is checked.
	void setCheckedValues(const QList<bool> &checked);

private slots:

	void onToggleAll(bool checked);

private:

	bool allChecked() const;
	bool noneChecked() const;

	struct ValueEntry {
		QCheckBox *checkbox;
		QString match;       // regex pattern for this value
		QString layer_name;  // layer name for layer_field values
	};

	QCheckBox *m_all_box = nullptr;
	QString m_match_all;        // field-level match-all pattern
	QString m_layer_pattern;    // field-level layer pattern (for layer_field)
	QList<ValueEntry> m_values;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FIELD_WIDGET_HPP
