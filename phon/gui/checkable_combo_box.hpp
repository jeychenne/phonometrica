// Phonometrica — a QComboBox that presents checkable items for multi-selection.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The popup stays open when items are clicked. The display text shows either the checked item names or a count summary.

#ifndef PHONOMETRICA_CHECKABLE_COMBO_BOX_HPP
#define PHONOMETRICA_CHECKABLE_COMBO_BOX_HPP

#include <QComboBox>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QStringList>

namespace phonometrica {

class CheckableComboBox final : public QComboBox
{
	Q_OBJECT

public:

	explicit CheckableComboBox(QWidget *parent = nullptr);

	// Set the list of items (replaces all existing items).
	void setItems(const QStringList &items);

	// All the items, checked or not. The rows of the model also contain "Select all" and "Clear selection".
	QStringList allItems() const;

	// Get/set checked items.
	QStringList checkedItems() const;
	void setCheckedItems(const QStringList &items);

	// The text shown when nothing is checked. By default "(all)", for lists where no choice means no restriction.
	void setEmptyText(const QString &text);

	// Check or uncheck all items.
	void checkAll(bool checked);

signals:

	// Emitted whenever the set of checked items changes.
	void checkedItemsChanged(const QStringList &items);

protected:

	// Keep popup open on item click.
	void hidePopup() override;
	void paintEvent(QPaintEvent *event) override;
	bool eventFilter(QObject *obj, QEvent *event) override;

private:

	void onItemChanged(QStandardItem *item);
	void updateDisplayText();

	QStandardItemModel *m_model = nullptr;
	QString m_display_text;
	QString m_empty_text = tr("(all)");
	bool m_toggling = false;  // suppress hidePopup during checkbox toggle
	bool m_batch = false;     // suppress per-item signals during bulk updates
};

} // namespace phonometrica

#endif // PHONOMETRICA_CHECKABLE_COMBO_BOX_HPP
