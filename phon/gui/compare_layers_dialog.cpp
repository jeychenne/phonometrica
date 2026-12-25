/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>
#include <phon/application/project.hpp>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/compare_layers_dialog.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static const char *LAST_PROTOCOL_KEY = "compare_layers/protocol";

static QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

static QString percent(double proportion)
{
	return QObject::tr("%1%").arg(100 * proportion, 0, 'f', 1);
}

static QString milliseconds(double seconds)
{
	double ms = seconds * 1000;
	if (std::abs(ms) < 0.05) ms = 0; // no "-0.0"
	return QObject::tr("%1 ms").arg(ms, 0, 'f', 1);
}

// Optional fields of a code can be empty.
static QString labelText(const String &label)
{
	return label.empty() ? QObject::tr("(empty)") : toQString(label);
}

bool CompareLayersDialog::canCompare(const Annotation &annot)
{
	intptr_t instants = 0;
	for (intptr_t i = 0; i < annot.layer_count(); i++) {
		if (annot.layer_has_instants(i)) instants++;
	}
	return instants >= 2 || annot.layer_count() - instants >= 2;
}

CompareLayersDialog::CompareLayersDialog(QWidget *parent, Handle<Annotation> annot, intptr_t layer) :
	QDialog(parent), m_annot(std::move(annot))
{
	setWindowTitle(tr("Compare layers"));
	resize(660, 760);

	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout;

	// --- Layers ---
	m_first_combo = new QComboBox(this);
	m_second_combo = new QComboBox(this);
	// A layer that is the only one of its type cannot be compared: it is not offered.
	for (intptr_t i = 0; i < m_annot->layer_count(); i++)
	{
		bool comparable = false;
		for (intptr_t j = 0; j < m_annot->layer_count(); j++) {
			comparable |= (j != i && m_annot->layer_has_instants(i) == m_annot->layer_has_instants(j));
		}
		if (!comparable) continue;
		auto name = toQString(m_annot->layers()[i].label);
		m_first_combo->addItem(name.isEmpty() ? tr("Layer %1").arg(i + 1) : tr("%1. %2").arg(i + 1).arg(name), int(i));
	}
	m_first_combo->setCurrentIndex(std::max(0, m_first_combo->findData(int(layer))));
	form->addRow(tr("First layer:"), m_first_combo);
	form->addRow(tr("Second layer:"), m_second_combo);

	// --- Pairing ---
	m_pairing_combo = new QComboBox(this);
	m_pairing_combo->addItem(tr("Automatic"), int(PairingRule::Automatic));
	m_pairing_combo->addItem(QString(), int(PairingRule::Overlap)); // see updateSecondLayer()
	m_pairing_combo->addItem(tr("By order"), int(PairingRule::Order));
	m_pairing_combo->setToolTip(tr("By order: the first event with the first, the second with the second, etc. This is "
	                               "suited to an alignment whose boundaries were corrected."));
	m_tolerance_box = new QSpinBox(this);
	m_tolerance_box->setRange(0, 1000);
	m_tolerance_box->setValue(50);
	m_tolerance_box->setSuffix(tr(" ms"));
	m_tolerance_label = new QLabel(tr("up to"), this);
	auto *pairing_row = new QHBoxLayout;
	pairing_row->addWidget(m_pairing_combo, 1);
	pairing_row->addWidget(m_tolerance_label);
	pairing_row->addWidget(m_tolerance_box);
	form->addRow(tr("Pairing of events:"), pairing_row);

	// --- Protocol ---
	m_protocol_combo = new QComboBox(this);
	m_protocol_combo->addItem(tr("None"));
	m_protocol_combo->setToolTip(tr("With a coding protocol, the agreement is also calculated for each field of the codes"));
	auto *browse_button = new QPushButton(tr("Browse..."), this);
	browse_button->setAutoDefault(false);
	browse_button->setToolTip(tr("Use a coding protocol from a file"));
	auto *protocol_row = new QHBoxLayout;
	protocol_row->addWidget(m_protocol_combo, 1);
	protocol_row->addWidget(browse_button);
	form->addRow(tr("Coding protocol:"), protocol_row);
	layout->addLayout(form);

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

	m_problem_label = new QLabel(this);
	m_problem_label->setWordWrap(true);
	Theme::setTone(m_problem_label, TextTone::Error);
	layout->addWidget(m_problem_label);

	// --- Results ---
	auto *tabs = new QTabWidget(this);
	m_results = new QTextBrowser(this);
	tabs->addTab(m_results, tr("Agreement"));

	auto *confusion_page = new QWidget(this);
	auto *confusion_layout = new QVBoxLayout(confusion_page);
	m_field_combo = new QComboBox(this);
	m_confusion_label = new QLabel(this);
	m_confusion_label->setWordWrap(true);
	Theme::setTone(m_confusion_label, TextTone::Hint);
	m_confusion_table = new QTableWidget(this);
	m_confusion_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	confusion_layout->addWidget(m_field_combo);
	confusion_layout->addWidget(m_confusion_label);
	confusion_layout->addWidget(m_confusion_table, 1);
	tabs->addTab(confusion_page, tr("Confusions"));
	layout->addWidget(tabs, 1);

	// --- Concordance ---
	auto *group = new QGroupBox(tr("Concordance of the disagreements"), this);
	auto *group_layout = new QVBoxLayout(group);
	m_labels_check = new QCheckBox(tr("Different labels"), group);
	m_labels_check->setChecked(true);
	m_unpaired_check = new QCheckBox(tr("Events found in one layer only"), group);
	m_unpaired_check->setChecked(true);
	m_boundaries_check = new QCheckBox(tr("Boundaries that differ by more than"), group);
	m_threshold_box = new QSpinBox(group);
	m_threshold_box->setRange(0, 1000);
	m_threshold_box->setValue(20);
	m_threshold_box->setSuffix(tr(" ms"));
	auto *boundary_row = new QHBoxLayout;
	boundary_row->addWidget(m_boundaries_check);
	boundary_row->addWidget(m_threshold_box);
	boundary_row->addStretch(1);
	m_count_label = new QLabel(group);
	Theme::setTone(m_count_label, TextTone::Hint);
	group_layout->addWidget(m_labels_check);
	group_layout->addWidget(m_unpaired_check);
	group_layout->addLayout(boundary_row);
	group_layout->addWidget(m_count_label);
	layout->addWidget(group);

	// --- Buttons ---
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_copy_button = buttons->addButton(tr("Copy results"), QDialogButtonBox::ActionRole);
	m_concordance_button = buttons->addButton(tr("Build concordance"), QDialogButtonBox::ActionRole);
	connect(m_copy_button, &QPushButton::clicked, this, [this]() { QApplication::clipboard()->setText(resultsAsText()); });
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
				// No longer a protocol.
			}
		}
		m_protocol_combo->setCurrentIndex(std::max(0, index));
	}

	updateSecondLayer();
	compare();
	// It is meant for other layers if no pair of labels follows it.
	if (protocol() && (!m_valid || m_agreement.invalid_pairs == m_agreement.paired))
	{
		m_protocol_combo->setCurrentIndex(0);
		compare();
	}

	connect(m_first_combo, &QComboBox::currentIndexChanged, this, [this]() { updateSecondLayer(); compare(); });
	connect(m_second_combo, &QComboBox::currentIndexChanged, this, &CompareLayersDialog::compare);
	connect(m_pairing_combo, &QComboBox::currentIndexChanged, this, &CompareLayersDialog::compare);
	connect(m_tolerance_box, &QSpinBox::valueChanged, this, &CompareLayersDialog::compare);
	connect(m_protocol_combo, &QComboBox::currentIndexChanged, this, [this](int index) {
		auto chosen = protocol();
		if (index == 0) DialogSettings().remove(LAST_PROTOCOL_KEY);
		else if (chosen && !chosen->path().empty()) DialogSettings().setValue(LAST_PROTOCOL_KEY, toQString(chosen->path()));
		compare();
	});
	connect(browse_button, &QPushButton::clicked, this, &CompareLayersDialog::browse);
	connect(m_field_combo, &QComboBox::currentIndexChanged, this, &CompareLayersDialog::showConfusions);
	for (auto *box : {m_labels_check, m_unpaired_check, m_boundaries_check})
		connect(box, &QCheckBox::toggled, this, &CompareLayersDialog::updateConcordance);
	connect(m_threshold_box, &QSpinBox::valueChanged, this, &CompareLayersDialog::updateConcordance);
}

int CompareLayersDialog::addProtocol(AutoProtocol protocol, const QString &label)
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

int CompareLayersDialog::findProtocol(const String &path) const
{
	for (size_t i = 0; i < m_protocols.size() && !path.empty(); i++) {
		if (m_protocols[i]->path() == path) return int(i) + 1;
	}
	return -1;
}

AutoProtocol CompareLayersDialog::protocol() const
{
	int index = m_protocol_combo->currentIndex() - 1;
	return (index >= 0 && index < (int) m_protocols.size()) ? m_protocols[(size_t) index] : nullptr;
}

void CompareLayersDialog::selectProtocol(AutoProtocol protocol, const QString &label)
{
	int index = 0;
	if (protocol)
	{
		index = findProtocol(protocol->path());
		if (index < 0) index = addProtocol(std::move(protocol), label);
	}
	m_protocol_combo->setCurrentIndex(index);
}

void CompareLayersDialog::browse()
{
	auto qpath = getOpenFileName(this, tr("Choose a coding protocol"), MainWindow::protocolFileFilter());
	if (qpath.isEmpty())
		return;

	try
	{
		selectProtocol(std::make_shared<Protocol>(Project::get()->runtime(), String(qpath.toUtf8().constData())));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Protocol error"),
			tr("Could not load protocol:\n%1").arg(QString::fromUtf8(e.what())));
	}
}

intptr_t CompareLayersDialog::firstLayer() const
{
	return m_first_combo->currentData().toInt();
}

intptr_t CompareLayersDialog::secondLayer() const
{
	return m_second_combo->currentData().toInt();
}

DisagreementOptions CompareLayersDialog::disagreementOptions() const
{
	DisagreementOptions options;
	options.labels = m_labels_check->isChecked();
	options.unpaired = m_unpaired_check->isChecked();
	options.boundaries = m_boundaries_check->isChecked();
	options.boundary_threshold = m_threshold_box->value() / 1000.0;
	return options;
}

void CompareLayersDialog::updateSecondLayer()
{
	QSignalBlocker blocker(m_second_combo);
	const intptr_t first = firstLayer();
	const bool instants = m_annot->layer_has_instants(first);
	const QVariant previous = m_second_combo->currentData();

	m_second_combo->clear();
	int next = -1; // the first layer of this type after the first layer
	for (int k = 0; k < m_first_combo->count(); k++)
	{
		int i = m_first_combo->itemData(k).toInt();
		if (i == first || m_annot->layer_has_instants(i) != instants) continue;
		if (i > first && next < 0) next = m_second_combo->count();
		m_second_combo->addItem(m_first_combo->itemText(k), i);
	}
	int index = previous.isValid() ? m_second_combo->findData(previous) : -1;
	m_second_combo->setCurrentIndex(index >= 0 ? index : std::max(0, next));

	m_pairing_combo->setItemText(1, instants ? tr("By distance") : tr("By overlap"));
	m_tolerance_label->setVisible(instants);
	m_tolerance_box->setVisible(instants);
}

void CompareLayersDialog::compare()
{
	auto chosen = protocol();
	AgreementOptions options;
	options.pairing = PairingRule(m_pairing_combo->currentData().toInt());
	options.instant_tolerance = m_tolerance_box->value() / 1000.0;
	options.protocol = chosen.get();

	QString problem;
	m_agreement = LayerAgreement();
	m_valid = false;
	try
	{
		LayerPair pair { &m_annot->layers()[firstLayer()], &m_annot->layers()[secondLayer()], m_annot->label() };
		m_agreement = compare_layers(std::span<const LayerPair>(&pair, 1), options);
		m_valid = true;
	}
	catch (std::exception &e)
	{
		problem = QString::fromUtf8(e.what());
	}
	m_problem_label->setText(problem);
	m_problem_label->setVisible(!problem.isEmpty());
	m_results->setHtml(m_valid ? resultsAsHtml() : QString());
	m_copy_button->setEnabled(m_valid);

	{
		QSignalBlocker blocker(m_field_combo);
		auto previous = m_field_combo->currentText();
		m_field_combo->clear();
		m_field_combo->addItem(tr("Whole label"));
		for (auto &field : m_agreement.fields) m_field_combo->addItem(toQString(field.name));
		m_field_combo->setCurrentIndex(std::max(0, m_field_combo->findText(previous)));
		m_field_combo->setVisible(!m_agreement.fields.empty());
	}
	showConfusions();
	updateConcordance();
}

// The lines of a table of results: the first one is its header.
typedef QList<QStringList> Rows;

static QStringList labelRow(const QString &name, const LabelAgreement &a)
{
	if (a.kappa.n == 0) return { name, QStringLiteral("0"), QStringLiteral("–"), QStringLiteral("–"), QStringLiteral("–") };
	return { name, QString::number(a.kappa.n), percent(a.kappa.agreement),
	         a.has_kappa() ? QString::number(a.kappa.kappa, 'f', 3) : QObject::tr("undefined"),
	         a.has_interval() ? QObject::tr("[%1, %2]").arg(a.kappa_low(), 0, 'f', 3).arg(a.kappa_high(), 0, 'f', 3)
	                          : QStringLiteral("–") };
}

static QStringList boundaryRow(const QString &name, const BoundaryAgreement &b)
{
	return { name, milliseconds(b.median), milliseconds(b.median_absolute), percent(b.within[0]), percent(b.within[1]),
	         percent(b.within[2]) };
}

struct ResultBlock
{
	QString title;
	Rows rows;
	QStringList remarks;
};

static QList<ResultBlock> resultBlocks(const LayerAgreement &a, const QString &layer1, const QString &layer2)
{
	QList<ResultBlock> blocks;

	// --- Events ---
	ResultBlock events;
	events.title = QObject::tr("Events");
	if (a.count1 + a.count2 == 0)
	{
		events.remarks << QObject::tr("Neither layer has a label: there is nothing to compare.");
		blocks << events;
		return blocks;
	}
	events.rows << QStringList{ QObject::tr("Layer"), QObject::tr("Labelled events"), QObject::tr("Paired"), QObject::tr("In this layer only") }
	            << QStringList{ layer1, QString::number(a.count1), QString::number(a.paired), QString::number(a.count1 - a.paired) }
	            << QStringList{ layer2, QString::number(a.count2), QString::number(a.paired), QString::number(a.count2 - a.paired) };
	events.remarks << QObject::tr("Agreement on the events: %1").arg(percent(a.event_agreement));
	events.remarks << (a.pairing == PairingRule::Order ? QObject::tr("Events paired by order.")
	                   : a.instants ? QObject::tr("Events paired by distance.") : QObject::tr("Events paired by overlap."));
	blocks << events;
	if (a.paired == 0) return blocks;

	// --- Labels ---
	ResultBlock labels;
	labels.title = QObject::tr("Labels of the paired events");
	labels.rows << QStringList{ QString(), QObject::tr("Pairs"), QObject::tr("Agreement"), QObject::tr("Cohen's kappa"), QObject::tr("95% CI") }
	            << labelRow(QObject::tr("Whole label"), a.labels);
	for (auto &field : a.fields) labels.rows << labelRow(toQString(field.name), field);
	if (!a.labels.has_kappa())
		labels.remarks << QObject::tr("Kappa is undefined because both layers only contain one label, the same one.");
	if (a.invalid_pairs > 0)
	{
		labels.remarks << QObject::tr("Pairs left out of the fields, because a label does not follow the protocol: %1. See "
		                              "Validate labels.").arg(a.invalid_pairs);
	}
	blocks << labels;

	// --- Boundaries ---
	ResultBlock boundaries;
	boundaries.title = a.instants ? QObject::tr("Times of the paired events") : QObject::tr("Boundaries of the paired events");
	if (a.start.identical && (a.instants || a.end.identical))
	{
		boundaries.remarks << (a.instants ? QObject::tr("The times are identical.") : QObject::tr("The boundaries are identical."));
	}
	else
	{
		boundaries.rows << QStringList{ QString(), QObject::tr("Median difference"), QObject::tr("Median absolute difference"),
		                                QObject::tr("≤ 10 ms"), QObject::tr("≤ 20 ms"), QObject::tr("≤ 50 ms") }
		                << boundaryRow(a.instants ? QObject::tr("Time") : QObject::tr("Start"), a.start);
		if (!a.instants) boundaries.rows << boundaryRow(QObject::tr("End"), a.end);
		boundaries.remarks << QObject::tr("Differences: second layer minus first layer.");
	}
	blocks << boundaries;

	return blocks;
}

QString CompareLayersDialog::resultsAsHtml() const
{
	QString html;
	for (auto &block : resultBlocks(m_agreement, m_first_combo->currentText(), m_second_combo->currentText()))
	{
		html += QStringLiteral("<h4 style='margin-top:10px; margin-bottom:2px'>%1</h4>").arg(block.title.toHtmlEscaped());
		if (!block.rows.isEmpty())
		{
			html += QStringLiteral("<table cellpadding='3' cellspacing='0'>");
			for (int r = 0; r < block.rows.size(); r++)
			{
				html += QStringLiteral("<tr>");
				for (int c = 0; c < block.rows[r].size(); c++)
				{
					html += QStringLiteral("<%1 align='%2'>%3</%1>").arg(r == 0 ? QStringLiteral("th") : QStringLiteral("td"),
						c == 0 ? QStringLiteral("left") : QStringLiteral("right"), block.rows[r][c].toHtmlEscaped());
				}
				html += QStringLiteral("</tr>");
			}
			html += QStringLiteral("</table>");
		}
		QStringList remarks;
		for (auto &remark : block.remarks) remarks << remark.toHtmlEscaped();
		html += QStringLiteral("<p style='margin-top:4px; margin-bottom:0px'>%1</p>").arg(remarks.join(QStringLiteral("<br>")));
	}
	return html;
}

QString CompareLayersDialog::resultsAsText() const
{
	QStringList lines;
	for (auto &block : resultBlocks(m_agreement, m_first_combo->currentText(), m_second_combo->currentText()))
	{
		if (!lines.isEmpty()) lines << QString();
		lines << block.title;
		for (auto &row : block.rows) lines << row.join(QLatin1Char('\t'));
		lines << block.remarks;
	}
	return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

void CompareLayersDialog::showConfusions()
{
	int field = m_field_combo->currentIndex();
	const LabelAgreement &a = (field > 0 && field <= (int) m_agreement.fields.size()) ? m_agreement.fields[size_t(field - 1)]
	                                                                                : m_agreement.labels;
	const auto count = a.categories.size();
	auto number = [](intptr_t n) {
		auto *item = new QTableWidgetItem(QString::number(n));
		item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
		return item;
	};

	m_confusion_table->clear();
	m_confusion_table->setRowCount(0);
	m_confusion_table->setColumnCount(0);
	if (count == 0)
	{
		m_confusion_label->setText(tr("There is no pair of labels."));
	}
	else if (count <= MAX_TABLE_SIZE)
	{
		m_confusion_label->setText(tr("Rows: first layer. Columns: second layer."));
		QStringList names;
		for (auto &category : a.categories) names << labelText(category);
		m_confusion_table->setRowCount(int(count));
		m_confusion_table->setColumnCount(int(count));
		m_confusion_table->setHorizontalHeaderLabels(names);
		m_confusion_table->setVerticalHeaderLabels(names);
		m_confusion_table->verticalHeader()->show();
		for (auto &[cell, n] : a.table)
		{
			auto *item = number(n);
			if (cell.first == cell.second)
			{
				auto font = item->font();
				font.setBold(true);
				item->setFont(font);
			}
			m_confusion_table->setItem(int(cell.first), int(cell.second), item);
		}
	}
	else
	{
		auto confusions = a.confusions();
		auto rows = std::min((int) confusions.size(), MAX_LISTED);
		m_confusion_label->setText(tr("There are too many labels for a table (%1). Labels that differ, the most frequent "
		                              "pairs first:").arg(count));
		m_confusion_table->setRowCount(rows);
		m_confusion_table->setColumnCount(3);
		m_confusion_table->setHorizontalHeaderLabels({ tr("First layer"), tr("Second layer"), tr("Events") });
		m_confusion_table->verticalHeader()->hide();
		for (int r = 0; r < rows; r++)
		{
			auto &[cell, n] = confusions[size_t(r)];
			m_confusion_table->setItem(r, 0, new QTableWidgetItem(labelText(a.categories[cell.first])));
			m_confusion_table->setItem(r, 1, new QTableWidgetItem(labelText(a.categories[cell.second])));
			m_confusion_table->setItem(r, 2, number(n));
		}
	}
	m_confusion_table->resizeColumnsToContents();
}

void CompareLayersDialog::updateConcordance()
{
	const auto options = disagreementOptions();
	intptr_t count = 0;
	for (auto &event : m_agreement.events) {
		if (is_disagreement(event, m_agreement, options)) count++;
	}
	m_threshold_box->setEnabled(m_boundaries_check->isChecked());

	const bool has_file = !m_annot->path().empty();
	m_count_label->setText(has_file ? tr("Number of rows: %1").arg(count)
	                                : tr("Save the annotation first: a concordance refers to its file."));
	m_concordance_button->setEnabled(m_valid && has_file && count > 0);
}

} // namespace phonometrica
