/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QVBoxLayout>
#include <phon/application/plugin.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/validate_layer_dialog.hpp>

namespace phonometrica {

static QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

// The protocol that was used last, by its file: it is selected when the dialog opens.
static const char *LAST_PROTOCOL_KEY = "validate_layer/protocol";

ValidateLayerDialog::ValidateLayerDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer) :
	QDialog(parent), m_annot(std::move(annot))
{
	setWindowTitle(tr("Validate labels"));
	setMinimumSize(520, 420);

	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout;

	// --- Layer ---
	m_layer_combo = new QComboBox(this);
	for (intptr_t i = 0; i < m_annot->layer_count(); i++)
	{
		auto name = toQString(m_annot->layers()[i].label);
		m_layer_combo->addItem(name.isEmpty() ? tr("Layer %1").arg(i + 1) : tr("%1. %2").arg(i + 1).arg(name));
	}
	if (layer >= 0 && layer < m_annot->layer_count())
		m_layer_combo->setCurrentIndex((int) layer);
	form->addRow(tr("Layer:"), m_layer_combo);

	// --- Protocol: those of the project and of the loaded plugins, and any file ---
	m_protocol_combo = new QComboBox(this);
	m_protocol_combo->setPlaceholderText(tr("Choose a coding protocol"));
	m_protocol_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	auto *browse_button = new QPushButton(tr("Browse..."), this);
	browse_button->setToolTip(tr("Use a coding protocol from a file"));
	auto *protocol_row = new QHBoxLayout;
	protocol_row->addWidget(m_protocol_combo, 1);
	protocol_row->addWidget(browse_button);
	form->addRow(tr("Coding protocol:"), protocol_row);
	layout->addLayout(form);

	// Those of the project (that can be read), then those of the plugins.
	if (auto *mw = MainWindow::instance())
	{
		for (auto &entry : mw->availableProtocols())
		{
			if (!entry.protocol) continue;
			auto label = toQString(entry.label);
			if (!entry.plugin.empty()) label = tr("%1 — %2").arg(toQString(entry.plugin), label);
			addProtocol(entry.protocol, label);
		}
	}

	// --- Result ---
	m_summary = new QLabel(this);
	m_summary->setWordWrap(true);
	layout->addWidget(m_summary);

	m_list = new QTreeWidget(this);
	m_list->setRootIsDecorated(false);
	m_list->setUniformRowHeights(true);
	m_list->setAlternatingRowColors(true);
	m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	layout->addWidget(m_list, 1);

	// --- Buttons ---
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_concordance_button = buttons->addButton(tr("Build concordance"), QDialogButtonBox::ActionRole);
	m_concordance_button->setToolTip(tr("Open the labels that do not follow the protocol in a concordance, "
	                                    "from which each of them can be shown in the annotation and fixed"));
	connect(m_concordance_button, &QPushButton::clicked, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	// The protocol that was used last, if it can still be found.
	auto last = DialogSettings().value(LAST_PROTOCOL_KEY).toString();
	if (!last.isEmpty())
	{
		String path(last.toUtf8().constData());
		int index = findProtocol(path);
		if (index < 0 && QFileInfo::exists(last))
		{
			try {
				index = addProtocol(std::make_shared<Protocol>(Project::get()->runtime(), path), QString());
			}
			catch (std::exception &) {
				// No longer a protocol: nothing is selected.
			}
		}
		m_protocol_combo->setCurrentIndex(index);
	}
	else
	{
		m_protocol_combo->setCurrentIndex(-1);
	}

	connect(m_layer_combo, &QComboBox::currentIndexChanged, this, &ValidateLayerDialog::validate);
	connect(m_protocol_combo, &QComboBox::currentIndexChanged, this, &ValidateLayerDialog::validate);
	connect(browse_button, &QPushButton::clicked, this, &ValidateLayerDialog::browse);

	validate();
}

int ValidateLayerDialog::addProtocol(AutoProtocol protocol, const QString &label)
{
	QString text = label;
	if (text.isEmpty())
	{
		// A protocol from a file: its name, and the file to tell it from a plugin's.
		auto file = QFileInfo(toQString(protocol->path())).fileName();
		text = file.isEmpty() ? toQString(protocol->name()) : tr("%1 (%2)").arg(toQString(protocol->name()), file);
	}
	m_protocols.push_back(std::move(protocol));
	m_protocol_combo->addItem(text);

	return m_protocol_combo->count() - 1;
}

int ValidateLayerDialog::findProtocol(const String &path) const
{
	if (path.empty())
		return -1;

	for (size_t i = 0; i < m_protocols.size(); i++)
	{
		if (m_protocols[i]->path() == path)
			return (int) i;
	}
	return -1;
}

void ValidateLayerDialog::selectProtocol(AutoProtocol protocol, const QString &label)
{
	if (!protocol)
		return;

	int index = findProtocol(protocol->path());
	if (index < 0)
		index = addProtocol(std::move(protocol), label);

	if (index == m_protocol_combo->currentIndex())
		validate();
	else
		m_protocol_combo->setCurrentIndex(index);
}

void ValidateLayerDialog::browse()
{
	auto qpath = getOpenFileName(this, tr("Choose a coding protocol"), MainWindow::protocolFileFilter());
	if (qpath.isEmpty())
		return;

	try
	{
		String path(qpath.toUtf8().constData());
		int index = findProtocol(path);
		if (index < 0)
			index = addProtocol(std::make_shared<Protocol>(Project::get()->runtime(), path), QString());
		m_protocol_combo->setCurrentIndex(index);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Protocol error"),
			tr("Could not load protocol:\n%1").arg(QString::fromUtf8(e.what())));
	}
}

intptr_t ValidateLayerDialog::layer() const
{
	return m_layer_combo->currentIndex();
}

AutoProtocol ValidateLayerDialog::protocol() const
{
	int index = m_protocol_combo->currentIndex();
	return (index >= 0 && index < (int) m_protocols.size()) ? m_protocols[(size_t) index] : nullptr;
}

void ValidateLayerDialog::validate()
{
	m_validation = ProtocolValidation();
	m_list->clear();
	m_concordance_button->setEnabled(false);

	intptr_t layer_index = layer();
	auto protocol = this->protocol();
	if (layer_index < 0 || !protocol)
	{
		m_list->setHeaderHidden(true);
		m_summary->setText(layer_index < 0 ? tr("This annotation has no layer.")
		                                   : tr("Choose a coding protocol to check the labels of the layer against."));
		Theme::setTone(m_summary, TextTone::Hint);
		return;
	}

	if (!protocol->path().empty())
		DialogSettings().setValue(LAST_PROTOCOL_KEY, toQString(protocol->path()));

	try
	{
		m_validation = validate_layer(m_annot->get_layer_events(layer_index), *protocol);
	}
	catch (std::exception &e)
	{
		m_list->setHeaderHidden(true);
		m_summary->setText(tr("This protocol cannot be used: %1").arg(QString::fromUtf8(e.what())));
		Theme::setTone(m_summary, TextTone::Error);
		return;
	}

	const intptr_t count = m_validation.mismatches.size();
	if (m_validation.checked == 0)
	{
		m_summary->setText(tr("This layer has no label to check: all its events are empty."));
		Theme::setTone(m_summary, TextTone::Hint);
	}
	else if (count == 0)
	{
		m_summary->setText(m_validation.checked == 1 ? tr("The only label of this layer follows the protocol.")
		                                             : tr("All %1 labels of this layer follow the protocol.")
		                                                   .arg(m_validation.checked));
		Theme::setTone(m_summary, TextTone::Success);
	}
	else
	{
		auto text = (count == 1 ? tr("One label out of %1 does not follow the protocol.")
		                        : tr("%2 of %1 labels do not follow the protocol.").arg(count))
		            .arg(m_validation.checked);
		if (count > MAX_LISTED)
			text += QLatin1Char(' ') + tr("The first %1 are listed.").arg(MAX_LISTED);
		m_summary->setText(text);
		Theme::setTone(m_summary, TextTone::Warning);
	}

	// The labels that do not follow the protocol, with their times.
	const bool instants = m_annot->layer_has_instants(layer_index);
	m_list->setHeaderHidden(count == 0);
	m_list->setHeaderLabels(instants ? QStringList{tr("Time (s)"), tr("Label")}
	                                 : QStringList{tr("Start (s)"), tr("End (s)"), tr("Label")});
	m_list->setColumnCount(instants ? 2 : 3);

	QList<QTreeWidgetItem *> items;
	for (intptr_t i = 0; i < count && i < MAX_LISTED; i++)
	{
		const auto &mismatch = m_validation.mismatches[i];
		QStringList cells{QString::number(mismatch.start, 'f', 3)};
		if (!instants)
			cells << QString::number(mismatch.end, 'f', 3);
		cells << toQString(mismatch.text);

		auto *item = new QTreeWidgetItem(cells);
		for (int c = 0; c < cells.size() - 1; c++)
			item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
		items << item;
	}
	m_list->addTopLevelItems(items);
	for (int c = 0; c < m_list->columnCount() - 1; c++)
		m_list->resizeColumnToContents(c);

	m_concordance_button->setEnabled(count > 0);
}

} // namespace phonometrica
