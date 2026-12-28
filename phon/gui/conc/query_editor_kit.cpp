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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScreen>
#include <QScrollBar>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>
#include <phon/gui/conc/query_editor_kit.hpp>
#include <phon/gui/conc/constraint_list_widget.hpp>
#include <phon/gui/conc/property_widget.hpp>
#include <phon/application/property.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/ipa_panel.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

QuerySection::QuerySection(const QString &title, QWidget *parent) :
		QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(6);

	auto *heading = new QLabel(title, this);
	Theme::makeSectionLabel(heading);
	heading->setContentsMargins(2, 0, 0, 0);
	layout->addWidget(heading);

	m_body = new QWidget(this);
	m_body->setObjectName(QStringLiteral("queryCard"));
	m_body->setAttribute(Qt::WA_StyledBackground, true);
	layout->addWidget(m_body);
}

QueryScriptSection::QueryScriptSection(QWidget *parent) :
		QuerySection(QObject::tr("Script"), parent)
{
	auto *layout = new QVBoxLayout(body());
	layout->setSpacing(query_kit::CARD_SPACING);

	auto *row = new QHBoxLayout;
	m_combo = new QComboBox(body());
	m_combo->setObjectName(QStringLiteral("scriptCombo"));
	m_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_combo->setMinimumContentsLength(20);
	m_combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_combo->setToolTip(QObject::tr("Script of the project run after the search: it can add columns to the concordance with "
	                                "add_columns()"));
	m_combo->addItem(QObject::tr("None"), QString());

	auto scripts = Project::get()->get_scripts();
	QMap<QString, int> names;
	for (auto &script : scripts)
		names[QFileInfo(QString::fromUtf8(script->path().data(), (int) script->path().size())).fileName()]++;
	for (auto &script : scripts)
	{
		auto file = QString::fromUtf8(script->path().data(), (int) script->path().size());
		QFileInfo info(file);
		// Scripts with the same name are told apart by their folder.
		auto label = info.fileName();
		if (names[label] > 1)
			label = QStringLiteral("%1 (%2)").arg(label, info.dir().dirName());
		m_combo->addItem(label, file);
		m_combo->setItemData(m_combo->count() - 1, QDir::toNativeSeparators(file), Qt::ToolTipRole);
	}

	auto *browse_button = new QPushButton(QObject::tr("Browse..."), body());
	browse_button->setToolTip(QObject::tr("Choose a script that is not in the project"));
	browse_button->setAutoDefault(false);
	row->addWidget(m_combo, 1);
	row->addWidget(browse_button);
	layout->addLayout(row);

	auto *hint = query_kit::fieldLabel(QObject::tr("Runs after the search, with the results in <code>concordance</code>."),
	                                   body());
	hint->setWordWrap(true);
	hint->setTextFormat(Qt::RichText);
	layout->addWidget(hint);

	QObject::connect(browse_button, &QPushButton::clicked, this, [this]() { browse(); });
}

void QueryScriptSection::browse()
{
	QString start = path();
	if (start.isEmpty()) {
		auto dir = Project::get()->directory();
		start = QString::fromUtf8(dir.data(), (int) dir.size());
	}
	auto file = QFileDialog::getOpenFileName(this, QObject::tr("Select a script"), start,
	                                         QObject::tr("Scripts (*.phon);;All files (*)"));
	if (!file.isEmpty()) {
		select(file);
	}
}

QString QueryScriptSection::path() const
{
	return m_combo->currentData().toString();
}

void QueryScriptSection::select(const QString &path)
{
	auto normalized = [](const QString &p) {
		return p.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(p));
	};
	for (int i = 0; i < m_combo->count(); i++)
	{
		if (normalized(m_combo->itemData(i).toString()) == normalized(path))
		{
			m_combo->setCurrentIndex(i);
			return;
		}
	}
	// A file outside the project, which may not exist any more: validate() then says so.
	m_combo->addItem(QObject::tr("%1 (not in the project)").arg(QFileInfo(path).fileName()), path);
	m_combo->setItemData(m_combo->count() - 1, QDir::toNativeSeparators(path), Qt::ToolTipRole);
	m_combo->setCurrentIndex(m_combo->count() - 1);
}

void QueryScriptSection::load(const Query &query)
{
	auto &p = query.script_path();
	select(QString::fromUtf8(p.data(), (int) p.size()));
}

void QueryScriptSection::store(Query &query) const
{
	auto p = path();
	if (p.isEmpty()) {
		query.set_script_path(String());
	}
	else {
		auto bytes = QFileInfo(p).absoluteFilePath().toUtf8();
		query.set_script_path(String(bytes.constData(), bytes.size()));
	}
}

bool QueryScriptSection::validate(QWidget *parent) const
{
	auto p = path();
	if (p.isEmpty() || QFileInfo(p).isFile()) {
		return true;
	}
	QMessageBox::warning(parent, QObject::tr("Invalid query"), QObject::tr("The script cannot be found:\n%1").arg(p));
	return false;
}

namespace query_kit {

QVBoxLayout *setupDialog(QDialog *dialog, QLineEdit *name_edit, const QString &help_page)
{
	auto *main_layout = new QVBoxLayout(dialog);
	main_layout->setContentsMargins(16, 14, 16, 14);
	main_layout->setSpacing(14);

	auto *header = new QHBoxLayout;
	header->setSpacing(10);
	auto *label = fieldLabel(QObject::tr("Query name"), dialog);
	header->addWidget(label);
	header->addWidget(name_edit, 1);

	auto *help_btn = new QToolButton(dialog);
	help_btn->setIcon(Theme::icon(QStringLiteral(":/icons/circle-help.svg")));
	help_btn->setToolTip(QObject::tr("Help"));
	help_btn->setAutoRaise(true);
	QObject::connect(help_btn, &QToolButton::clicked, dialog, [dialog, help_page]() {
		HelpBrowser::showPage(help_page, dialog);
	});
	header->addWidget(help_btn);
	main_layout->addLayout(header);

	return main_layout;
}

static QScrollArea *makeColumn(const QList<QWidget *> &sections)
{
	auto *scroll = new QScrollArea;
	scroll->setObjectName(QStringLiteral("queryColumn"));
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);

	auto *content = new QWidget;
	content->setObjectName(QStringLiteral("queryColumnContent"));
	auto *layout = new QVBoxLayout(content);
	// Room on the right for the vertical scroll bar, so that it does not cover the cards.
	layout->setContentsMargins(0, 0, 10, 0);
	layout->setSpacing(16);
	for (auto *section : sections)
		layout->addWidget(section);
	layout->addStretch();
	scroll->setWidget(content);
	// The column can be made narrower than its sections with the splitter: it then scrolls horizontally too.
	scroll->setMinimumWidth(MIN_COLUMN_WIDTH);
	return scroll;
}

// The width a column needs to show its sections without scrolling horizontally.
static int columnWidth(QScrollArea *column)
{
	return column->widget()->minimumSizeHint().width() + column->verticalScrollBar()->sizeHint().width();
}

QWidget *makeColumns(const QList<QWidget *> &left, const QList<QWidget *> &right)
{
	auto *splitter = new QSplitter(Qt::Horizontal);
	splitter->setObjectName(QStringLiteral("queryColumns"));
	splitter->setChildrenCollapsible(false);
	splitter->setHandleWidth(12);
	auto *left_column = makeColumn(left);
	auto *right_column = makeColumn(right);
	splitter->addWidget(left_column);
	splitter->addWidget(right_column);
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 2);
	// The width each column needs to show its sections in full, used to size the dialog when it opens.
	splitter->setProperty("leftWidth", columnWidth(left_column));
	splitter->setProperty("rightWidth", columnWidth(right_column));
	return splitter;
}

void addIpaKeyboard(QDialog *dialog, QVBoxLayout *layout, ConstraintListWidget *constraints)
{
	auto *panel = new IpaPanel(dialog);
	panel->hide();
	layout->addWidget(panel);

	QObject::connect(constraints, &ConstraintListWidget::ipaKeyboardToggled, dialog, [=](bool on) {
		// The dialog grows by the height of the keyboard, as far as the screen allows, and shrinks back afterwards.
		const int height = panel->sizeHint().height() + layout->spacing();
		const bool resizable = !dialog->isMaximized() && !dialog->isFullScreen();
		int added = 0;
		panel->setVisible(on);
		layout->activate();
		if (resizable && on)
		{
			const QRect screen = dialog->screen()->availableGeometry();
			const int frame = dialog->frameGeometry().height() - dialog->height();
			const int grown = std::max(dialog->height(), std::min(dialog->height() + height, screen.height() - frame));
			added = grown - dialog->height();
			dialog->resize(dialog->width(), grown);
			// Move up if the buttons at the bottom would be off the screen.
			const int below = dialog->y() + grown + frame - (screen.y() + screen.height());
			if (below > 0) dialog->move(dialog->x(), std::max(screen.y(), dialog->y() - below));
		}
		else if (resizable)
		{
			dialog->resize(dialog->width(), dialog->height() - panel->property("addedHeight").toInt());
		}
		panel->setProperty("addedHeight", added);

		// The symbols go to the field that has the focus: make sure that it is one of the constraints'.
		auto *focus = QApplication::focusWidget();
		if (on && !(qobject_cast<QLineEdit *>(focus) && constraints->isAncestorOf(focus)))
			constraints->focusFirst();
	});
}

QWidget *makeFooter(QPushButton *&save, QPushButton *&save_as, QPushButton *&cancel, QPushButton *&search)
{
	auto *footer = new QWidget;
	footer->setObjectName(QStringLiteral("queryFooter"));
	footer->setAttribute(Qt::WA_StyledBackground, true);
	auto *layout = new QHBoxLayout(footer);
	layout->setContentsMargins(0, 12, 0, 0);
	layout->setSpacing(8);

	save = new QPushButton(QObject::tr("Save"), footer);
	save_as = new QPushButton(QObject::tr("Save as..."), footer);
	cancel = new QPushButton(QObject::tr("Cancel"), footer);
	search = new QPushButton(QObject::tr("Search"), footer);
	search->setProperty("primary", true);
	search->setDefault(true);

	layout->addWidget(save);
	layout->addWidget(save_as);
	layout->addStretch();
	layout->addWidget(cancel);
	layout->addWidget(search);
	return footer;
}

void saveQueryAs(QWidget *parent, QLineEdit *name_edit, const QString &title, Handle<Query> query,
                 const std::function<void(const Handle<Query> &)> &set_query, const std::function<void()> &parse)
{
	auto to_string = [](const QString &s) { return String(s.toUtf8().constData()); };

	// Suggest the name of the query, or the default name ("Query 3") that parse() uses if there is none.
	const auto old_name = name_edit->text();
	auto name = old_name.trimmed();
	if (name.isEmpty()) name = name_edit->placeholderText();

	auto file = getSaveFileName(parent, title, QObject::tr("Phonometrica query (*.phon-query)"),
	                            defaultSaveName(to_string(name), QStringLiteral(".phon-query")));
	if (file.isEmpty()) return;

	auto *project = Project::get();
	const String path = filesystem::nativize(to_string(file));
	const bool has_file = query->has_path();
	const bool same_file = has_file && filesystem::nativize(query->path()) == path;

	// Two documents of the project cannot share a file.
	if (!same_file && project->files().contains(path))
	{
		QMessageBox::warning(parent, title,
			QObject::tr("\"%1\" is already in the project. Choose another name, so that it is not overwritten.").arg(file));
		return;
	}

	// The project's folder that contains the query, if it is in the project.
	Directory *folder = nullptr;
	for (auto &q : project->get_queries())
		if (q.get() == query.get()) folder = q->parent();

	const bool make_copy = has_file && !same_file;
	auto target = query;

	try
	{
		if (make_copy)
		{
			target = query->copy();
			target->set_description(query->description());
			for (auto &property : query->properties())
				target->add_property(property);
			if (to_string(name) == query->label())
				name_edit->setText(QFileInfo(file).completeBaseName());
			set_query(target);
		}
		parse();
		if (!same_file) target->set_path(path, true);
		target->save();
	}
	catch (std::exception &e)
	{
		if (make_copy)
		{
			set_query(query);
			name_edit->setText(old_name);
		}
		else if (!has_file)
		{
			query->set_path(String(), false);
		}
		QMessageBox::warning(parent, QObject::tr("Save error"), QString::fromUtf8(e.what()));
		return;
	}

	// Show the query in the file manager. A query that a script created may be in the project without a file.
	if (!same_file)
	{
		if (make_copy && folder)
			folder->append(target, true);
		else if (!folder)
			project->add_query(target);
		project->register_file(path, target);
	}
	Project::updated();
}

void fitDialog(QDialog *dialog)
{
	// Wide enough for both columns to show their sections in full (the width they need, not the one they would like:
	// their search fields stretch to any width), each column getting at least that width.
	int width = 1000;
	auto *splitter = dialog->findChild<QSplitter *>(QStringLiteral("queryColumns"));
	int left = 0, right = 0;
	if (splitter)
	{
		left = splitter->property("leftWidth").toInt();
		right = splitter->property("rightWidth").toInt();
		auto margins = dialog->layout()->contentsMargins();
		width = std::max(width, left + right + splitter->handleWidth() + margins.left() + margins.right());
	}
	dialog->resize(width, std::max(dialog->minimumSizeHint().height(), 700));
	if (splitter && left > 0 && right > 0)
	{
		// Give the right column what it needs, the left one the rest.
		int total = width - dialog->layout()->contentsMargins().left() - dialog->layout()->contentsMargins().right()
		            - splitter->handleWidth();
		splitter->setSizes({std::max(left, total - right), right});
	}
}

QWidget *makePropertiesSection(Array<PropertyWidget *> &properties, QObject *context, std::function<void()> modified)
{
	auto *section = new QuerySection(QObject::tr("File properties"));
	auto *layout = new QVBoxLayout(section->body());
	layout->setSpacing(12);

	auto categories = Project::get()->get_annotation_categories();
	if (categories.empty())
	{
		auto *label = new QLabel(QObject::tr("The annotations of the current project don't have any properties."), section->body());
		label->setWordWrap(true);
		Theme::setTone(label, TextTone::Hint, true);
		layout->addWidget(label);
		return section;
	}

	for (auto &category : categories)
	{
		const std::type_info *type;
		if (Property::is_boolean(category))
			type = &typeid(bool);
		else if (Property::is_numeric(category))
			type = &typeid(double);
		else
			type = &typeid(String);

		auto *pw = new PropertyWidget(category, *type, section->body());
		properties.append(pw);
		layout->addWidget(pw);
		QObject::connect(pw, &PropertyWidget::modified, context, modified);
	}
	return section;
}

void loadFilters(const Query &query, QComboBox *desc_op, QLineEdit *desc_edit, const Array<PropertyWidget *> &properties,
                 QListWidget *files)
{
	// Metaconstraints
	for (auto &mc : query.metaconstraints())
	{
		if (auto *desc = dynamic_cast<DescMetaConstraint*>(mc.get()))
		{
			desc_op->setCurrentIndex(static_cast<int>(desc->op));
			desc_edit->setText(QString::fromUtf8(desc->value.data(), (int) desc->value.size()));
		}
		else if (auto *text_mc = dynamic_cast<TextMetaConstraint*>(mc.get()))
		{
			for (auto *pw : properties)
			{
				if (pw->category() == text_mc->category && pw->type() == typeid(String)) {
					pw->loadTextValues(text_mc->values);
					break;
				}
			}
		}
		else if (auto *num_mc = dynamic_cast<NumericMetaConstraint*>(mc.get()))
		{
			for (auto *pw : properties)
			{
				if (pw->category() == num_mc->category && pw->type() == typeid(double)) {
					pw->loadNumericValue(num_mc->op, num_mc->value);
					break;
				}
			}
		}
		else if (auto *bool_mc = dynamic_cast<BooleanMetaConstraint*>(mc.get()))
		{
			for (auto *pw : properties)
			{
				if (pw->category() == bool_mc->category && pw->type() == typeid(bool)) {
					pw->loadBoolean(bool_mc->value);
					break;
				}
			}
		}
	}

	// File selection
	for (auto &file : query.selection())
	{
		for (int i = 0; i < files->count(); i++)
		{
			auto item_path = files->item(i)->data(Qt::UserRole).toString();
			if (String(item_path.toUtf8().constData()) == file->path())
			{
				files->item(i)->setCheckState(Qt::Checked);
				break;
			}
		}
	}
}

void selectDefaultContext(QRadioButton *none, QRadioButton *labels, QRadioButton *event, QRadioButton *kwic)
{
	String context;
	try {
		context = Settings::get_string("concordance", "default_context");
	}
	catch (std::exception &) {}

	if (context == "none") none->setChecked(true);
	else if (context == "labels") labels->setChecked(true);
	else if (context == "event") event->setChecked(true);
	else kwic->setChecked(true);
}

QLabel *fieldLabel(const QString &text, QWidget *parent)
{
	auto *label = new QLabel(text, parent);
	Theme::setTone(label, TextTone::Hint);
	return label;
}

QString defaultPointsText()
{
	QStringList parts;
	for (double p : Query::default_measurement_points()) parts << QString::number(p);
	return parts.join(QLatin1Char(' '));
}

QString defaultStepText()
{
	return QString::number(Query::default_measurement_step * 1000.0);
}

} // namespace query_kit

} // namespace phonometrica
