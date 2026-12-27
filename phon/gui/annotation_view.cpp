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
 * Created: 25/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <QMenu>
#include <QToolButton>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/plugin_commands.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>
#include <phon/gui/align_dialog.hpp>
#include <phon/gui/phonetize_dialog.hpp>
#include <phon/gui/tag_dialog.hpp>
#include <phon/gui/compare_layers_dialog.hpp>
#include <phon/gui/validate_layer_dialog.hpp>
#include <phon/application/protocol_apply.hpp>
#include <phon/gui/tagging_worker.hpp>
#include <phon/gui/alignment_worker.hpp>
#include <QApplication>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileInfo>
#include <phon/gui/file_dialog.hpp>
#include <QVBoxLayout>
#include <optional>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/signal_figure.hpp>
#include <phon/gui/annotation_commands.hpp>
#include <phon/gui/new_layer_dialog.hpp>
#include <phon/gui/merge_layers_dialog.hpp>
#include <phon/application/annotation_ops.hpp>
#include <phon/gui/fill_layer_dialog.hpp>
#include <phon/gui/layer_visibility_dialog.hpp>
#include <phon/gui/bookmark_editor.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/regex.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/segmented_control.hpp>

namespace phonometrica {

// The time an annotation spans: the end of its last event (for an annotation without a sound, whose time axis it sets).
static double annotationDuration(const Handle<Annotation> &annot)
{
	annot->open();
	double end = 0;
	for (auto &layer : annot->layers())
	{
		if (!layer.events.empty())
			end = std::max(end, layer.events.last().end);
	}
	// An empty annotation still gets a time axis.
	return end > 0 ? end : 10.0;
}

AnnotationView::AnnotationView(const Handle<Annotation> &annot, QWidget *parent) :
	SoundView(annot->sound(), annot->has_sound() ? 0.0 : annotationDuration(annot), Deferred, parent), m_annot(annot)
{
	m_annot->open();
	// Initialize layer visibility: all layers visible by default.
	m_layer_visibility.assign(m_annot->size(), true);
	// Now that the AnnotationView vtable is fully constructed, the virtual
	// hooks addAnnotationLayers() and addAnnotationToolbar() will resolve
	// to our overrides.
	initialize();
}

QString AnnotationView::label() const
{
	auto lbl = m_annot->label();
	auto qlbl = tabLabel(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	if (m_annot->content_modified())
		qlbl += QStringLiteral(" *");
	return qlbl;
}

String AnnotationView::path() const
{
	return m_annot->path();
}

bool AnnotationView::isModified() const
{
	return m_annot->content_modified();
}

bool AnnotationView::save()
{
	if (!m_annot->content_modified())
		return true;

	// An annotation created in memory (e.g. by "Find silences" or "Transcribe audio") has no
	// path yet: ask for one, and add the annotation to the project once it is saved.
	const bool firstSave = !m_annot->has_path();

	if (firstSave)
	{
		// Suggest the name and folder of the sound the annotation is bound to.
		QString suggested, directory;
		if (m_annot->has_sound())
		{
			auto &sound_path = m_annot->sound()->path();
			QFileInfo sound_info(QString::fromUtf8(sound_path.data(), int(sound_path.size())));
			suggested = sound_info.completeBaseName();
			if (!suggested.isEmpty())
				suggested.append(".phon-annot");
			if (sound_info.absoluteDir().exists())
				directory = sound_info.absolutePath();
		}

		auto path = getSaveFileName(this, tr("Save annotation..."),
			tr("Annotation (*.phon-annot)"), suggested, directory);
		if (path.isEmpty())
			return false;
		if (!path.endsWith(".phon-annot"))
			path.append(".phon-annot");
		m_annot->set_path(path, true);
	}

	try
	{
		m_annot->save();
	}
	catch (std::exception &e)
	{
		if (firstSave)
			m_annot->set_path(String(), false);
		return reportSaveError(e);
	}

	if (firstSave)
	{
		auto *project = Project::get();
		const auto &path = m_annot->path();

		// If the user saved over a file that is already in the project, keep the existing
		// entry rather than registering a second document for the same path.
		if (project->files().find(path) == project->files().end())
		{
			project->corpus()->append(handle_cast<Element>(m_annot), true);
			project->register_file(path, handle_cast<Document>(m_annot));
			project->modify();
			emit addedToProject();
		}
	}

	emit titleChanged(label());
	return true;
}

void AnnotationView::discardChanges()
{
	if (m_annot->has_path())
		m_annot->reload();
	else
		m_annot->discard_changes();
}

void AnnotationView::escape()
{
	// If the search bar is visible, close it first.
	if (m_searchbar && m_searchbar->isVisible())
	{
		m_searchbar->hide();
		return;
	}

	// If an inline event editor is open, cancel it.
	for (auto *layer : m_layers)
	{
		if (layer->isEditing())
		{
			layer->cancelEdit();
			return;
		}
	}

	SoundView::escape();
}


// ─────────────────────────────────────────────────
//  SoundView hooks
// ─────────────────────────────────────────────────

void AnnotationView::addEditTools(QToolBar *toolbar)
{
	auto *gap = new QWidget(toolbar);
	gap->setFixedWidth(10);
	toolbar->addWidget(gap);

	// The anchor modes are kept as checkable actions (the rest of the view and the layers react to them); the
	// segmented control is their visible face. Select = neither mode.
	m_add_anchor_action = new QAction(Theme::icon(":/icons/anchor.svg"), tr("Add anchors"), this);
	bindCommand(m_add_anchor_action, "annotation.add_anchors");
	m_add_anchor_action->setCheckable(true);
	connect(m_add_anchor_action, &QAction::toggled, this, &AnnotationView::onToggleAddAnchor);

	m_remove_anchor_action = new QAction(Theme::icon(":/icons/eraser.svg"), tr("Remove anchors"), this);
	bindCommand(m_remove_anchor_action, "annotation.remove_anchors");
	m_remove_anchor_action->setCheckable(true);
	connect(m_remove_anchor_action, &QAction::toggled, this, &AnnotationView::onToggleRemoveAnchor);

	m_edit_tool = new SegmentedControl(toolbar);
	m_edit_tool->addSegment(Theme::icon(":/icons/mouse-pointer.svg"), tr("Select"),
	                        tr("Select and edit events"));
	m_edit_tool->addSegment(Theme::icon(":/icons/anchor.svg"), tr("Anchor"),
	                        tr("Click in a layer to add an anchor"));
	m_edit_tool->addSegment(Theme::icon(":/icons/eraser.svg"), tr("Erase"),
	                        tr("Click on an anchor to remove it"));
	toolbar->addWidget(m_edit_tool);

	connect(m_edit_tool, &SegmentedControl::currentIndexChanged, this, [this](int index) {
		m_add_anchor_action->setChecked(index == 1);
		m_remove_anchor_action->setChecked(index == 2);
	});

	// Modes can also change from elsewhere (e.g. one mode switching the other off): keep the control in sync.
	auto sync = [this]() {
		int index = m_add_anchor_action->isChecked() ? 1 : (m_remove_anchor_action->isChecked() ? 2 : 0);
		m_edit_tool->setCurrentIndex(index);
	};
	connect(m_add_anchor_action, &QAction::toggled, this, sync);
	connect(m_remove_anchor_action, &QAction::toggled, this, sync);

	// Anchor sharing toggle (checked = unshared, shown as a broken link).
	m_link_action = addCommand(toolbar, "annotation.share_anchors", Theme::icon(":/icons/unlink.svg"));
	m_link_action->setCheckable(true);
	m_link_action->setChecked(true);
	connect(m_link_action, &QAction::toggled, this, &AnnotationView::onToggleAnchorSharing);
}

void AnnotationView::addLeadingActions(QToolBar *toolbar)
{
	// Save comes first in every view's toolbar (annotation, dataset, concordance, script). Its arrow opens a menu
	// with "Save as...".
	auto *save_action = toolbar->addAction(Theme::icon(":/icons/save.svg"), tr("Save annotation"));
	connect(save_action, &QAction::triggered, this, &AnnotationView::onSaveAnnotation);
	auto *save_menu = new QMenu(this);
	save_menu->addAction(tr("Save annotation"), this, &AnnotationView::onSaveAnnotation);
	connect(addCommand(save_menu, "annotation.save_as"), &QAction::triggered, this, &AnnotationView::onSaveAnnotationAs);
	save_action->setMenu(save_menu);
	if (auto *button = qobject_cast<QToolButton *>(toolbar->widgetForAction(save_action)))
		button->setPopupMode(QToolButton::MenuButtonPopup);

	auto *gap = new QWidget(toolbar);
	gap->setFixedWidth(8);
	toolbar->addWidget(gap);
}

void AnnotationView::addAnnotationToolbar(QToolBar *toolbar)
{
	auto *gap = new QWidget(toolbar);
	gap->setFixedWidth(8);
	toolbar->addWidget(gap);


	// Layer management menu.
	auto *layer_menu = new QMenu(this);
	connect(addCommand(layer_menu, "layer.add"), &QAction::triggered, this, &AnnotationView::onCreateLayer);
	connect(addCommand(layer_menu, "layer.remove"), &QAction::triggered, this, &AnnotationView::onRemoveLayer);
	layer_menu->addSeparator();
	connect(addCommand(layer_menu, "layer.duplicate"), &QAction::triggered, this, &AnnotationView::onDuplicateLayer);
	connect(addCommand(layer_menu, "layer.rename"), &QAction::triggered, this, &AnnotationView::onRenameLayer);
	connect(addCommand(layer_menu, "layer.clear"), &QAction::triggered, this, &AnnotationView::onClearLayer);
	layer_menu->addSeparator();
	connect(addCommand(layer_menu, "layer.merge"), &QAction::triggered, this, [this]() {
		mergeLayersWithPrompt(focusedLayerIndex());
	});
	connect(addCommand(layer_menu, "layer.extract"), &QAction::triggered, this, [this]() {
		extractLayersWithPrompt(focusedLayerIndex());
	});
	layer_menu->addSeparator();
	connect(addCommand(layer_menu, "layer.fill_from_text"), &QAction::triggered, this, &AnnotationView::onFillLayer);
	// In the order of the workflow: alignment can copy the tags onto the aligned words.
	connect(addCommand(layer_menu, "layer.tag"), &QAction::triggered, this, &AnnotationView::onTagLayer);
	connect(addCommand(layer_menu, "layer.phonetize"), &QAction::triggered, this, &AnnotationView::onPhonetizeLayer);
	connect(addCommand(layer_menu, "layer.align"), &QAction::triggered, this, &AnnotationView::onAlignLayer);
	layer_menu->addSeparator();
	connect(addCommand(layer_menu, "layer.validate"), &QAction::triggered, this, &AnnotationView::onValidateLayer);
	connect(addCommand(layer_menu, "layer.compare"), &QAction::triggered, this, [this]() {
		compareLayers(std::max<intptr_t>(0, focusedLayerIndex()));
	});

	auto *layer_action = new QAction(Theme::icon(":/icons/layers.svg"), tr("Manage layers"), this);
	layer_action->setMenu(layer_menu);
	toolbar->addAction(layer_action);
	if (auto *lb = qobject_cast<QToolButton *>(toolbar->widgetForAction(layer_action)))
		lb->setPopupMode(QToolButton::InstantPopup);

	// Bookmark the current event selection. Uses the same icon as the concordance view bookmark button for consistency.
	m_bookmark_action = addCommand(toolbar, "annotation.bookmark", Theme::icon(":/icons/book-marked.svg"));
	CommandRegistry::setToolTip(m_bookmark_action, tr("Bookmark the selected event"), "annotation.bookmark");
	connect(m_bookmark_action, &QAction::triggered, this, &AnnotationView::onCreateBookmark);

	// The commands that plugins put here, if any.
	auto *plugin_menu = new QMenu(this);
	auto &plugin_commands = PluginCommands::instance();
	plugin_commands.attach(plugin_menu, "annotation.toolbar");
	ToolbarKit::addMenuButton(toolbar, QStringLiteral(":/icons/file-terminal.svg"), tr("Plugins"),
	                          tr("Commands of the plugins for annotations"), plugin_menu);
	auto *plugin_button = toolbar->actions().last();
	auto update_button = [plugin_button]() {
		plugin_button->setVisible(PluginCommands::instance().isUsed("annotation.toolbar"));
	};
	connect(&plugin_commands, &PluginCommands::changed, plugin_button, update_button);
	update_button();
}

void AnnotationView::addAnnotationLayers(QLayout *layout)
{
	auto *vbox = qobject_cast<QVBoxLayout *>(layout);
	if (!vbox)
		return;

	// Store a reference to the layout so we can insert/remove layers dynamically.
	m_layer_layout = vbox;

	// The gutter shows a menu button next to each layer's name.
	connect(yAxis(), &YAxisWidget::layerMenuRequested, this, &AnnotationView::showLayerMenu);

	intptr_t count = m_annot->size();
	for (intptr_t i = 0; i < count; i++)
	{
		auto *widget = createLayerWidget(i);
		vbox->addWidget(widget);
	}

	// Find/replace bar (hidden by default).
	m_searchbar = new SearchBar(this);
	populateSearchBarLayers();
	vbox->addWidget(m_searchbar);
	connect(m_searchbar, &SearchBar::findRequested, this, &AnnotationView::onAnnotFind);
	connect(m_searchbar, &SearchBar::replaceRequested, this, &AnnotationView::onAnnotReplace);
	connect(m_searchbar, &SearchBar::replaceAllRequested, this, &AnnotationView::onAnnotReplaceAll);

	// The entries of the menu Edit only show the keys: each view must provide its own.
	connect(addCommandKey("edit.find"), &QAction::triggered, this, &AnnotationView::find);
	connect(addCommandKey("edit.replace"), &QAction::triggered, this, &AnnotationView::replace);
}

void AnnotationView::addDisplayMenuEntries(QMenu *menu)
{
	menu->addSeparator();
	connect(addCommand(menu, "layer.select_visible"), &QAction::triggered, this, &AnnotationView::onShowHideLayers);
}

void AnnotationView::fillFigureSpec(SignalFigureSpec &spec) const
{
	SoundView::fillFigureSpec(spec);

	// The layers in the view's order, those it shows ticked, all of them projecting their anchors.
	for (size_t i = 0; i < m_layers.size(); i++)
	{
		FigureLayer layer;
		layer.index = intptr_t(i);
		layer.visible = (i < m_layer_visibility.size()) ? bool(m_layer_visibility[i]) : true;
		layer.project = true;
		spec.layers.push_back(layer);
	}
}

void AnnotationView::onAnchorRequested(double time)
{
	if (time <= 0 || time >= timeModel()->duration())
		return;

	// Find the focused layer; if none, use the first visible one.
	int layer = focusedLayerIndex();
	if (layer < 0)
	{
		for (auto *w : m_layers)
		{
			if (w->isVisible())
			{
				layer = (int)w->layerIndex();
				break;
			}
		}
	}

	if (layer >= 0)
	{
		for (auto *w : m_layers)
		{
			if ((int)w->layerIndex() == layer)
			{
				w->createAnchor(time, false);
				break;
			}
		}
	}
}


// ─────────────────────────────────────────────────
//  Layer widget creation and signal wiring
// ─────────────────────────────────────────────────

LayerWidget *AnnotationView::createLayerWidget(intptr_t layer_index)
{
	auto *layer = new LayerWidget(timeModel(), m_annot, layer_index, this);

	// Insert into m_layers at the correct position to keep them ordered by layer index.
	auto it = m_layers.begin();
	while (it != m_layers.end() && (*it)->layerIndex() < layer_index)
		++it;
	m_layers.insert(it, layer);

	connect(layer, &LayerWidget::gotFocus, this, &AnnotationView::onLayerGotFocus);
	connect(layer, &LayerWidget::focusEvent, this, &AnnotationView::onFocusEvent);
	connect(layer, &LayerWidget::eventSelected, this, &AnnotationView::onEventSelected);
	connect(layer, &LayerWidget::modified, this, &AnnotationView::onLayerModified);
	connect(layer, &LayerWidget::anchorMoving, this, &AnnotationView::onAnchorMoving);
	connect(layer, &LayerWidget::anchorHasMoved, this, &AnnotationView::onAnchorHasMoved);
	connect(layer, &LayerWidget::anchorAdded, this, &AnnotationView::onAnchorAdded);
	connect(layer, &LayerWidget::anchorRemoved, this, &AnnotationView::onAnchorRemoved);
	connect(layer, &LayerWidget::anchorMoved, this, &AnnotationView::onAnchorMoved);
	connect(layer, &LayerWidget::anchorSelected, this, &AnnotationView::onAnchorSelected);
	connect(layer, &LayerWidget::editingSharedAnchor, this, &AnnotationView::onEditingSharedAnchor);
	connect(layer, &LayerWidget::temporaryAnchor, this, &AnnotationView::onTemporaryAnchor);

	// Undo recording signals.
	connect(layer, &LayerWidget::anchorCreationDone, this, &AnnotationView::onAnchorCreationDone);
	connect(layer, &LayerWidget::anchorRemovalDone, this, &AnnotationView::onAnchorRemovalDone);
	connect(layer, &LayerWidget::anchorMoveDone, this, &AnnotationView::onAnchorMoveDone);
	connect(layer, &LayerWidget::eventTextEdited, this, &AnnotationView::onEventTextEdited);

	// Show the layer number in the Y-axis.
	yAxis()->addLayer(layer);

	return layer;
}


// ─────────────────────────────────────────────────
//  Focus management
// ─────────────────────────────────────────────────

void AnnotationView::onLayerGotFocus(intptr_t layer_index)
{
	for (auto *layer : m_layers)
	{
		if (layer->layerIndex() != layer_index)
			layer->setFocused(false);
	}
	emit eventSelectionChanged();
}

void AnnotationView::onFocusEvent(intptr_t target_layer, double time, bool forward)
{
	// Find the next visible layer in the given direction.
	intptr_t idx = target_layer;
	intptr_t limit = forward ? m_annot->size() - 1 : 0;
	int step = forward ? 1 : -1;

	while (idx >= 0 && idx < m_annot->size())
	{
		// Find the widget for this layer.
		for (auto *w : m_layers)
		{
			if (w->layerIndex() == idx && w->isVisible())
			{
				// Unfocus all other layers.
				for (auto *other : m_layers)
				{
					if (other != w)
						other->setFocused(false);
				}
				w->setEventFocus(time);
				return;
			}
		}
		if (idx == limit)
			break;
		idx += step;
	}
}


// ─────────────────────────────────────────────────
//  Layer management — public methods (used by commands)
// ─────────────────────────────────────────────────

bool AnnotationView::addLayer(intptr_t index, const String &name, bool has_instants)
{
	try
	{
		m_annot->create_layer(index, name, has_instants);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Cannot add layer"), e.what());
		return false;
	}

	auto *widget = createLayerWidget(index);
	int insert_pos = layerLayoutOffset() + (int)index;
	m_layer_layout->insertWidget(insert_pos, widget);

	// Grow the visibility vector to accommodate the new layer.
	if (index >= (intptr_t)m_layer_visibility.size())
		m_layer_visibility.resize(index + 1, true);
	else
		m_layer_visibility.insert(m_layer_visibility.begin() + index, true);

	renumberLayerWidgets();
	widget->show();
	onLayerModified();
	return true;
}

bool AnnotationView::duplicateLayer(intptr_t index, intptr_t new_index)
{
	try
	{
		m_annot->duplicate_layer(index, new_index);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Cannot duplicate layer"), e.what());
		return false;
	}

	auto *widget = createLayerWidget(new_index);
	m_layer_layout->insertWidget(layerLayoutOffset() + (int)new_index, widget);
	if (new_index >= (intptr_t)m_layer_visibility.size())
		m_layer_visibility.resize(new_index + 1, true);
	else
		m_layer_visibility.insert(m_layer_visibility.begin() + new_index, true);

	renumberLayerWidgets();
	widget->show();
	onLayerModified();
	return true;
}

void AnnotationView::renumberLayerWidgets()
{
	for (size_t i = 0; i < m_layers.size(); i++)
		m_layers[i]->setLayerIndex(intptr_t(i));
	// The search cursor refers to a layer by index: start the next search afresh.
	m_search_layer = -1;
	m_search_event = -1;
	yAxis()->update();
	if (m_searchbar)
		populateSearchBarLayers();
}

void AnnotationView::appendLayer(const Layer &layer)
{
	insertLayer(m_annot->layer_count(), layer);
}

void AnnotationView::insertLayer(intptr_t index, const Layer &layer)
{
	index = std::clamp<intptr_t>(index, 0, m_annot->layer_count());
	m_annot->insert_layer(index, layer);

	auto *widget = createLayerWidget(index);
	m_layer_layout->insertWidget(layerLayoutOffset() + (int)index, widget);
	if (index >= (intptr_t)m_layer_visibility.size())
		m_layer_visibility.resize(index + 1, true);
	else
		m_layer_visibility.insert(m_layer_visibility.begin() + index, true);
	renumberLayerWidgets();
	widget->show();
	onLayerModified();
}

bool AnnotationView::moveLayer(intptr_t from, intptr_t to)
{
	const intptr_t count = m_annot->layer_count();
	if (from < 0 || from >= count || to < 0 || to >= count)
		return false;
	if (from == to)
		return true;
	auto *widget = findLayerWidget(from);
	if (!widget)
		return false;

	const int offset = layerLayoutOffset();
	m_annot->move_layer(from, to);

	// The widget follows its layer: in the list, in the layout and in the visibility flags.
	m_layers.erase(std::find(m_layers.begin(), m_layers.end(), widget));
	m_layers.insert(m_layers.begin() + to, widget);
	m_layer_layout->removeWidget(widget);
	m_layer_layout->insertWidget(offset + (int)to, widget);

	m_layer_visibility.resize(count, true);
	const bool visible = m_layer_visibility[from];
	m_layer_visibility.erase(m_layer_visibility.begin() + from);
	m_layer_visibility.insert(m_layer_visibility.begin() + to, visible);

	renumberLayerWidgets();
	onLayerModified();
	return true;
}

intptr_t AnnotationView::layerMoveTarget(intptr_t index, int step) const
{
	if (index < 0 || index >= m_annot->layer_count() || step == 0)
		return -1;
	step = (step < 0) ? -1 : 1;
	for (intptr_t i = index + step; i >= 0 && i < m_annot->layer_count(); i += step)
	{
		if (isLayerVisible(i))
			return i;
	}
	return -1;
}

void AnnotationView::moveLayerBy(intptr_t index, int step)
{
	const intptr_t target = layerMoveTarget(index, step);
	if (target < 0)
		return;
	if (!submit(std::make_unique<MoveLayerCommand>(this, index, target)))
		QMessageBox::warning(this, tr("Error"), tr("Could not move layer"));
}

void AnnotationView::moveLayerWithPrompt(intptr_t index)
{
	const int count = (int)m_annot->layer_count();
	if (index < 0 || index >= count || count < 2)
		return;

	// Positions are the layer numbers, as shown in the status bar and used by "Duplicate".
	bool ok;
	int position = QInputDialog::getInt(this, tr("Move layer..."), tr("Position (1 to %1):").arg(count),
		(int)index + 1, 1, count, 1, &ok);

	if (ok && position - 1 != index)
	{
		if (!submit(std::make_unique<MoveLayerCommand>(this, index, intptr_t(position - 1))))
			QMessageBox::warning(this, tr("Error"), tr("Could not move layer"));
	}
}

void AnnotationView::appendLayers(std::vector<Layer> layers)
{
	if (!layers.empty())
		submit(std::make_unique<AppendLayersCommand>(this, std::move(layers)));
}

intptr_t AnnotationView::adoptNewLayers()
{
	const intptr_t shown = intptr_t(m_layers.size());
	const intptr_t count = m_annot->layer_count();
	if (count <= shown)
		return 0;

	// Take the new layers out of the annotation and append them again through the undo stack, which creates their
	// widgets: the view then shows them, and undo removes them.
	std::vector<Layer> layers;
	for (intptr_t i = shown; i < count; i++)
		layers.push_back(m_annot->layers()[i]);
	for (intptr_t i = count - 1; i >= shown; i--)
		m_annot->remove_layer(i);
	appendLayers(std::move(layers));
	return count - shown;
}

void AnnotationView::onPhonetizeLayer()
{
	const QString title = tr("Phonetize transcription");
	intptr_t layer_index = focusedLayerIndex();
	if (layer_index < 0 || m_annot->layer_has_instants(layer_index))
	{
		layer_index = -1;
		for (intptr_t i = 0; i < m_annot->layer_count() && layer_index < 0; i++)
			if (!m_annot->layer_has_instants(i)) layer_index = i;
	}

	PhonetizeDialog dlg(this, m_annot, layer_index);
	if (dlg.exec() != QDialog::Accepted)
		return;

	Phonetizer::Result result;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		Phonetizer phonetizer;
		result = phonetizer.convert(m_annot->layers()[dlg.sourceLayer()], dlg.options());
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(this, title, QString::fromUtf8(e.what()));
		return;
	}
	QApplication::restoreOverrideCursor();

	std::vector<Layer> layers = { result.layer };
	appendLayers(std::move(layers));
	if (!result.unknown.empty())
		QMessageBox::warning(this, title, phonetizeSummary(result.converted, result.unknown));
}

void AnnotationView::onTagLayer()
{
	const QString title = tr("Tag parts of speech");
	intptr_t layer_index = focusedLayerIndex();
	if (layer_index < 0 || m_annot->layer_has_instants(layer_index))
	{
		layer_index = -1;
		for (intptr_t i = 0; i < m_annot->layer_count() && layer_index < 0; i++)
			if (!m_annot->layer_has_instants(i)) layer_index = i;
	}

	TagDialog dlg(this, m_annot, layer_index);
	if (dlg.exec() != QDialog::Accepted)
		return;

	std::vector<TaggingJob> jobs(1);
	jobs[0].source = m_annot->layers()[dlg.sourceLayer()];
	jobs[0].label = QString::fromUtf8(m_annot->label().data(), int(m_annot->label().size()));
	Tagger tagger;
	if (!runTagging(this, title, tagger, dlg.options(), jobs))
		return;

	// The new layers are added in one undoable step.
	auto &job = jobs[0];
	if (job.done)
		appendLayers(std::move(job.result.layers));
	else
		QMessageBox::critical(this, title, job.error);
}

void AnnotationView::onValidateLayer()
{
	// The focused layer if there is one: the dialog lets the user pick another.
	validateLayer(std::max<intptr_t>(0, focusedLayerIndex()));
}

void AnnotationView::validateLayer(intptr_t index)
{
	const QString title = tr("Validate labels");
	if (m_annot->layer_count() == 0)
	{
		QMessageBox::information(this, title, tr("This annotation has no layer."));
		return;
	}

	ValidateLayerDialog dlg(this, m_annot, index);
	if (dlg.exec() != QDialog::Accepted)
		return;

	// The user asked for a concordance of the labels that do not follow the protocol: a text query on this layer of
	// this annotation, with the pattern that matches those labels as a whole. It is an ordinary query, which can be
	// run again later (Edit last query) to see what is left to fix.
	auto protocol = dlg.protocol();
	intptr_t layer = dlg.layer();
	if (!protocol || layer < 0)
		return;

	auto layer_name = m_annot->layers()[layer].label;
	auto name = layer_name.empty() ? tr("Invalid labels in layer %1").arg(layer + 1)
	                               : tr("Invalid labels in %1").arg(QString::fromUtf8(layer_name.data(), (int) layer_name.size()));

	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		auto query = Handle<Query>::make(nullptr, String());
		query->set_label(String(name.toUtf8().constData()), false);

		Array<Handle<Annotation>> selection;
		selection.append(m_annot);
		query->set_selection(std::move(selection));
		query->set_context(Query::Context::Labels);
		query->set_reference_constraint(1);

		Constraint constraint;
		constraint.op = Constraint::Operator::Matches;
		constraint.case_sensitive = protocol->case_sensitive();
		constraint.layer_index = int(layer + 1); // the user-facing number of the layer
		constraint.target = protocol_mismatch_pattern(*protocol);
		query->add_constraint(std::move(constraint), false);

		auto concordance = query->execute();
		QApplication::restoreOverrideCursor();
		emit concordanceBuilt(query, concordance);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(this, title, QString::fromUtf8(e.what()));
	}
}

void AnnotationView::compareLayers(intptr_t index)
{
	const QString title = tr("Compare layers");
	if (!CompareLayersDialog::canCompare(*m_annot))
	{
		QMessageBox::information(this, title, tr("This annotation does not have two layers of the same type (intervals "
		                                         "or instants)."));
		return;
	}

	CompareLayersDialog dlg(this, m_annot, index);
	if (dlg.exec() != QDialog::Accepted)
		return;

	try
	{
		auto concordance = create_disagreement_concordance(m_annot, dlg.firstLayer(), dlg.secondLayer(), dlg.agreement(),
		                                                   dlg.disagreementOptions());
		// The rows were chosen here: there is no query to run again.
		emit concordanceBuilt(Handle<Query>(), concordance);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, title, QString::fromUtf8(e.what()));
	}
}

void AnnotationView::onAlignLayer()
{
	showAlignDialog(focusedLayerIndex());
}

void AnnotationView::showAlignDialog(intptr_t layer_index)
{
	if (!m_annot->has_sound())
	{
		QMessageBox::warning(this, tr("Align transcription"), tr("This annotation is not bound to a sound file."));
		return;
	}
	if (layer_index < 0 || m_annot->layer_has_instants(layer_index))
	{
		// Preselect the first interval layer.
		layer_index = -1;
		for (intptr_t i = 0; i < m_annot->layer_count() && layer_index < 0; i++)
			if (!m_annot->layer_has_instants(i)) layer_index = i;
	}

	AlignDialog dlg(this, m_annot, layer_index);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto opts = dlg.options();
	std::vector<AlignmentJob> jobs(1);
	jobs[0].sound = m_annot->sound();
	jobs[0].source = m_annot->layers()[dlg.sourceLayer()];
	jobs[0].label = QString::fromUtf8(m_annot->label().data(), int(m_annot->label().size()));
	if (auto name = dlg.wordLabelsLayer(); !name.isEmpty())
	{
		auto label = String(name.toUtf8().constData());
		for (intptr_t i = 0; i < m_annot->layer_count() && !jobs[0].has_word_labels; i++)
			if (!m_annot->layer_has_instants(i) && m_annot->get_layer_label(i) == label)
			{
				jobs[0].word_labels = m_annot->layers()[i];
				jobs[0].has_word_labels = true;
			}
	}

	QStringList missing_tags;
	jobs[0].tags = findTagLayers(*m_annot, opts.tag_layers, &missing_tags);

	ForcedAligner aligner;
	if (!runForcedAlignment(this, aligner, opts, jobs))
		return;

	auto &job = jobs[0];
	if (job.done && job.result.aligned > 0)
		appendLayers(job.result.layers(opts.mark_low_confidence));

	auto summary = alignmentSummary(jobs);
	if (!missing_tags.isEmpty())
		summary += tr("\n\nNo layer to tag the words with: %1").arg(missing_tags.join(", "));
	if (job.done && job.result.problems.empty())
		QMessageBox::information(this, tr("Align transcription"), summary);
	else
		QMessageBox::warning(this, tr("Align transcription"), summary);
}

void AnnotationView::removeLayer(intptr_t index)
{
	m_annot->remove_layer(index);

	// Find and remove the widget.
	for (auto it = m_layers.begin(); it != m_layers.end(); ++it)
	{
		if ((*it)->layerIndex() == index)
		{
			yAxis()->removeLayer(*it);
			m_layer_layout->removeWidget(*it);
			delete *it;
			m_layers.erase(it);
			break;
		}
	}

	// Shrink the visibility vector.
	if (index < (intptr_t)m_layer_visibility.size())
		m_layer_visibility.erase(m_layer_visibility.begin() + index);

	renumberLayerWidgets();
	onLayerModified();
}


// ─────────────────────────────────────────────────
//  Layer management — slot handlers
// ─────────────────────────────────────────────────

void AnnotationView::onCreateLayer()
{
	NewLayerDialog dlg(this, m_annot->size());

	if (dlg.exec() == QDialog::Accepted)
	{
		String name = dlg.layerName();
		intptr_t index = dlg.layerIndex() - 1;
		bool has_instants = dlg.hasInstants();

		auto cmd = std::make_unique<AddLayerCommand>(this, index, name, has_instants);
		if (!submit(std::move(cmd)))
			QMessageBox::warning(this, tr("Error"), tr("Could not create layer"));
	}
}

void AnnotationView::onRemoveLayer()
{
	int index = focusedLayerIndex();
	if (index < 0)
	{
		QMessageBox::warning(this, tr("Cannot remove layer"), tr("No selected layer!"));
		return;
	}

	removeLayerWithUndo(index);
}

void AnnotationView::removeLayerWithUndo(intptr_t index)
{
	if (index < 0 || index >= m_annot->layer_count())
		return;

	auto cmd = std::make_unique<RemoveLayerCommand>(this, index);
	if (!submit(std::move(cmd)))
		QMessageBox::warning(this, tr("Error"), tr("Could not remove layer"));
}

void AnnotationView::onDuplicateLayer()
{
	int index = focusedLayerIndex();
	if (index < 0)
	{
		QMessageBox::warning(this, tr("Cannot duplicate layer"), tr("No selected layer!"));
		return;
	}

	duplicateLayerWithPrompt(index);
}

void AnnotationView::duplicateLayerWithPrompt(intptr_t index)
{
	if (index < 0 || index >= m_annot->layer_count())
		return;

	bool ok;
	int new_size = (int)m_annot->size() + 1;
	int new_pos = QInputDialog::getInt(this, tr("Duplicate layer..."), tr("Position:"),
		new_size, 1, new_size, 1, &ok);

	if (ok)
	{
		auto cmd = std::make_unique<DuplicateLayerCommand>(this, index, intptr_t(new_pos - 1));
		if (!submit(std::move(cmd)))
			QMessageBox::warning(this, tr("Error"), tr("Could not duplicate layer"));
	}
}

void AnnotationView::mergeLayersWithPrompt(intptr_t index)
{
	const QString title = tr("Merge layers");
	if (m_annot->layer_count() < 2)
	{
		QMessageBox::warning(this, title, tr("The annotation needs at least two layers."));
		return;
	}

	MergeLayersDialog dlg(this, *m_annot, index);
	if (dlg.exec() != QDialog::Accepted)
		return;

	Layer merged;
	try
	{
		merged = merge_layers(m_annot->layers()[dlg.firstLayer()], m_annot->layers()[dlg.secondLayer()],
		                      dlg.layerName(), dlg.mode(), dlg.separator());
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, title, QString::fromUtf8(e.what()));
		return;
	}
	appendLayers({ std::move(merged) });
}

void AnnotationView::extractLayersWithPrompt(intptr_t index)
{
	if (!m_annot->has_path())
	{
		QMessageBox::warning(this, tr("Extract layers"),
			tr("Save the annotation first: the new annotation is written next to it."));
		return;
	}
	emit extractLayersRequested(m_annot.get(), index);
}

void AnnotationView::onRenameLayer()
{
	int index = focusedLayerIndex();
	if (index < 0)
	{
		QMessageBox::warning(this, tr("Cannot rename layer"), tr("No selected layer!"));
		return;
	}

	renameLayer(index);
}

void AnnotationView::renameLayer(intptr_t index)
{
	if (index < 0 || index >= m_annot->layer_count())
		return;

	bool ok;
	auto current = m_annot->get_layer_label(index);
	QString name = QInputDialog::getText(this, tr("Rename layer..."), tr("New name:"),
		QLineEdit::Normal, current, &ok);

	if (ok && name != QString(current))
	{
		auto cmd = std::make_unique<RenameLayerCommand>(this, index,
			current, String(name.toUtf8().constData()));
		submit(std::move(cmd));
	}
}

void AnnotationView::showLayerMenu(LayerWidget *layer, const QPoint &global_pos)
{
	if (!layer)
		return;

	// The commands look the layer up again when they run: the menu has its own event loop.
	QPointer<LayerWidget> target(layer);
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("layerMenu"));
	menu.addAction(tr("Rename..."), this, [this, target] {
		if (target) renameLayer(target->layerIndex());
	});
	menu.addAction(tr("Duplicate..."), this, [this, target] {
		if (target) duplicateLayerWithPrompt(target->layerIndex());
	});
	menu.addAction(tr("Clear labels"), this, [this, target] {
		if (target) clearLayerLabels(target->layerIndex());
	});
	menu.addAction(tr("Validate labels..."), this, [this, target] {
		if (target) validateLayer(target->layerIndex());
	});
	auto *compare = menu.addAction(tr("Compare with another layer..."), this, [this, target] {
		if (target) compareLayers(target->layerIndex());
	});
	compare->setEnabled(m_annot->layer_count() > 1);
	menu.addSeparator();
	auto *merge = menu.addAction(tr("Merge with another layer..."), this, [this, target] {
		if (target) mergeLayersWithPrompt(target->layerIndex());
	});
	merge->setEnabled(m_annot->layer_count() > 1);
	menu.addAction(tr("Extract to a new annotation..."), this, [this, target] {
		if (target) extractLayersWithPrompt(target->layerIndex());
	});
	menu.addSeparator();

	auto *move_up = menu.addAction(tr("Move up"), this, [this, target] {
		if (target) moveLayerBy(target->layerIndex(), -1);
	});
	move_up->setEnabled(layerMoveTarget(layer->layerIndex(), -1) >= 0);
	auto *move_down = menu.addAction(tr("Move down"), this, [this, target] {
		if (target) moveLayerBy(target->layerIndex(), +1);
	});
	move_down->setEnabled(layerMoveTarget(layer->layerIndex(), +1) >= 0);
	auto *move_to = menu.addAction(tr("Move to position..."), this, [this, target] {
		if (target) moveLayerWithPrompt(target->layerIndex());
	});
	move_to->setEnabled(m_annot->layer_count() > 1);
	menu.addSeparator();

	int visible_count = 0;
	for (intptr_t i = 0; i < m_annot->layer_count(); i++)
		visible_count += isLayerVisible(i) ? 1 : 0;
	menu.addAction(tr("Hide"), this, [this, target] {
		if (target) setLayerVisible(target->layerIndex(), false);
	});
	auto *show_only = menu.addAction(tr("Show only this layer"), this, [this, target] {
		if (target) showOnlyLayer(target->layerIndex());
	});
	show_only->setEnabled(visible_count > 1);
	// Offered only when there is something to bring back.
	if (visible_count < m_annot->layer_count())
		menu.addAction(tr("Show all layers"), this, &AnnotationView::showAllLayers);
	menu.addSeparator();
	menu.addAction(tr("Remove"), this, [this, target] {
		if (target) removeLayerWithUndo(target->layerIndex());
	});
	// For a script, the layer of a command is the one that has the focus.
	auto &plugin_commands = PluginCommands::instance();
	if (plugin_commands.isUsed("annotation.layer") && !layer->isFocused())
	{
		layer->setFocused(true);
		onLayerGotFocus(layer->layerIndex());
	}
	plugin_commands.attach(&menu, "annotation.layer");
	menu.exec(global_pos);
}

bool AnnotationView::isLayerVisible(intptr_t index) const
{
	return index < 0 || index >= (intptr_t)m_layer_visibility.size() || m_layer_visibility[index];
}

void AnnotationView::setLayerVisible(intptr_t index, bool visible)
{
	if (index < 0 || index >= m_annot->layer_count() || isLayerVisible(index) == visible)
		return;

	if (index >= (intptr_t)m_layer_visibility.size())
		m_layer_visibility.resize(index + 1, true);
	m_layer_visibility[index] = visible;
	applyLayerVisibility();

	if (!visible)
	{
		// The layer is still in the annotation: say where to find it.
		auto label = m_annot->get_layer_label(index);
		QString name = label.empty() ? tr("Layer %1").arg(index + 1) : QString(label);
		setAnnotationStatus(tr("\"%1\" is hidden: Display > Select visible layers shows it again").arg(name));
	}
}

void AnnotationView::showOnlyLayer(intptr_t index)
{
	if (index < 0 || index >= m_annot->layer_count())
		return;

	bool changed = false;
	m_layer_visibility.resize(m_annot->layer_count(), true);
	for (intptr_t i = 0; i < m_annot->layer_count(); i++)
	{
		bool visible = (i == index);
		changed = changed || (m_layer_visibility[i] != visible);
		m_layer_visibility[i] = visible;
	}
	if (!changed)
		return;

	applyLayerVisibility();
	setAnnotationStatus(tr("The other layers are hidden: \"Show all layers\" in the layer's menu shows them again"));
}

void AnnotationView::showAllLayers()
{
	m_layer_visibility.assign(m_annot->layer_count(), true);
	applyLayerVisibility();
	clearAnnotationStatus();
}

void AnnotationView::onFillLayer()
{
	int index = focusedLayerIndex();
	if (index < 0)
	{
		// With a single interval layer there is no ambiguity.
		if (m_annot->layer_count() == 1)
			index = 0;
		else
		{
			QMessageBox::warning(this, tr("Fill intervals from text"),
				tr("Click on the layer you want to fill first."));
			return;
		}
	}

	showFillLayerDialog(index);
}

void AnnotationView::showFillLayerDialog(intptr_t layer_index, const QString &text_file)
{
	const auto &layer = m_annot->mutable_layer(layer_index);
	if (layer.has_instants)
	{
		QMessageBox::warning(this, tr("Fill intervals from text"),
			tr("Layer \"%1\" contains instants, not intervals.")
				.arg(QString::fromUtf8(layer.label.data(), int(layer.label.size()))));
		return;
	}

	FillLayerDialog dlg(this, layer, text_file, [this, layer_index](double start, double end) {
		openSelection(layer_index, start, end);
	});

	if (dlg.exec() == QDialog::Accepted)
		fillLayer(layer_index, dlg.eventIndices(), dlg.texts());
}

void AnnotationView::fillLayer(intptr_t layer_index, const Array<intptr_t> &event_indices, const Array<String> &texts)
{
	if (event_indices.empty())
		return;

	const auto &layer = m_annot->mutable_layer(layer_index);
	Array<String> old_texts;
	for (auto i : event_indices)
		old_texts.append(layer.events[i].text);

	submit(std::make_unique<FillLayerCommand>(this, layer_index, event_indices, std::move(old_texts), texts));
}

void AnnotationView::doSetEventTexts(intptr_t layer_index, const Array<intptr_t> &event_indices, const Array<String> &texts)
{
	for (intptr_t k = 0; k < event_indices.size() && k < texts.size(); k++)
		m_annot->set_event_text(layer_index, event_indices[k], texts[k]);

	refreshLayer(layer_index);
	onLayerModified();
}

void AnnotationView::onClearLayer()
{
	int index = focusedLayerIndex();
	if (index < 0)
	{
		QMessageBox::warning(this, tr("Cannot clear layer"), tr("No selected layer!"));
		return;
	}

	clearLayerLabels(index);
}

void AnnotationView::clearLayerLabels(intptr_t index)
{
	if (index < 0 || index >= m_annot->layer_count())
		return;

	// Clearing goes through the same undoable command as filling, with empty labels.
	const auto &events = m_annot->layers()[index].events;
	Array<intptr_t> event_indices;
	Array<String> texts;
	for (intptr_t i = 0; i < events.size(); i++)
	{
		if (!events[i].text.empty())
		{
			event_indices.append(i);
			texts.append(String());
		}
	}
	fillLayer(index, event_indices, texts);
}

void AnnotationView::onShowHideLayers()
{
	LayerVisibilityDialog dlg(this, m_annot, m_layer_visibility);

	if (dlg.exec() == QDialog::Accepted)
	{
		m_layer_visibility = dlg.visibility();
		applyLayerVisibility();
	}
}

void AnnotationView::applyLayerVisibility()
{
	for (auto *w : m_layers)
	{
		intptr_t idx = w->layerIndex();
		bool visible = (idx < (intptr_t)m_layer_visibility.size()) ? m_layer_visibility[idx] : true;
		// A hidden layer cannot stay the selected one: commands on "the selected layer" would act on it unseen.
		if (!visible && w->isFocused())
			w->setFocused(false);
		w->setVisible(visible);
	}
	// The gutter lists the visible layers.
	yAxis()->update();
}

int AnnotationView::focusedLayerIndex() const
{
	for (auto *layer : m_layers)
	{
		if (layer->isFocused())
			return (int)layer->layerIndex();
	}
	return -1;
}

int AnnotationView::layerLayoutOffset() const
{
	// Find the index of the first LayerWidget in the shared plot layout.
	if (!m_layer_layout)
		return 0;
	for (int i = 0; i < m_layer_layout->count(); i++)
	{
		auto *item = m_layer_layout->itemAt(i);
		if (item && item->widget() && qobject_cast<LayerWidget *>(item->widget()))
			return i;
	}
	// No layer found yet — return the end of the layout.
	return m_layer_layout->count();
}


// ─────────────────────────────────────────────────
//  Anchor mode toggles
// ─────────────────────────────────────────────────

void AnnotationView::onToggleAddAnchor(bool checked)
{
	if (checked)
	{
		m_remove_anchor_action->setChecked(false);
	}
	else
	{
		clearGhostAnchors();
	}

	for (auto *layer : m_layers)
		layer->setAddingAnchor(checked);
}

void AnnotationView::onToggleRemoveAnchor(bool checked)
{
	if (checked)
	{
		m_add_anchor_action->setChecked(false);
		clearGhostAnchors();
	}

	for (auto *layer : m_layers)
		layer->setRemovingAnchor(checked);
}

void AnnotationView::onToggleAnchorSharing(bool checked)
{
	// checked == true means "unshared" (broken link icon).
	if (checked)
		m_link_action->setIcon(Theme::icon(":/icons/unlink.svg"));
	else
		m_link_action->setIcon(Theme::icon(":/icons/link.svg"));

	for (auto *layer : m_layers)
		layer->setAnchorSharing(!checked);
}


// ─────────────────────────────────────────────────
//  Anchor sharing
// ─────────────────────────────────────────────────

void AnnotationView::onAnchorAdded(intptr_t layer_index, double time)
{
	// Nothing left from an earlier change (each one is recorded right after it is propagated).
	m_shared_changes.clear();

	bool instants = false;
	for (auto *w : m_layers)
	{
		if (w->layerIndex() == layer_index)
		{
			instants = w->hasInstants();
			break;
		}
	}

	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index && w->isVisible() && w->hasInstants() == instants)
		{
			bool existed = hasAnchorAt(w->layerIndex(), time);
			w->createAnchor(time, true);
			if (!existed && hasAnchorAt(w->layerIndex(), time))
				m_shared_changes.push_back(std::make_unique<AddAnchorCommand>(this, w->layerIndex(), time));
		}
	}
}

void AnnotationView::onAnchorRemoved(intptr_t layer_index, double time)
{
	// Nothing left from an earlier change (each one is recorded right after it is propagated).
	m_shared_changes.clear();

	bool instants = false;
	for (auto *w : m_layers)
	{
		if (w->layerIndex() == layer_index)
		{
			instants = w->hasInstants();
			break;
		}
	}

	for (auto *w : m_layers)
	{
		// Only an anchor at exactly the same time is shared (removeAnchor() would otherwise take the nearest one).
		if (w->layerIndex() == layer_index || !w->isVisible() || w->hasInstants() != instants ||
		    !hasAnchorAt(w->layerIndex(), time))
			continue;

		// Keep the texts of the event(s) that the removal merges or deletes, for undo.
		String left_text, right_text;
		auto &layer = m_annot->layers()[w->layerIndex()];
		for (intptr_t i = 0; i < layer.count(); i++)
		{
			if (instants ? layer.events[i].start == time : layer.events[i].end == time)
			{
				left_text = layer.events[i].text;
				if (!instants && i < layer.count() - 1)
					right_text = layer.events[i + 1].text;
				break;
			}
		}

		if (w->removeAnchor(time, true))
			m_shared_changes.push_back(std::make_unique<RemoveAnchorCommand>(this, w->layerIndex(), time, instants,
			                                                                 std::move(left_text), std::move(right_text)));
	}
}

void AnnotationView::onAnchorMoved(intptr_t layer_index, double from, double to)
{
	// Nothing left from an earlier change (each one is recorded right after it is propagated).
	m_shared_changes.clear();

	bool instants = false;
	for (auto *w : m_layers)
	{
		if (w->layerIndex() == layer_index)
		{
			instants = w->hasInstants();
			break;
		}
	}

	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index && w->isVisible() && w->hasInstants() == instants &&
		    w->moveAnchor(from, to))
			m_shared_changes.push_back(std::make_unique<MoveAnchorCommand>(this, w->layerIndex(), from, to));
	}
}

void AnnotationView::onAnchorMoving(intptr_t layer_index, double time)
{
	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index)
			w->followMovingAnchor(time);
	}
}

void AnnotationView::onAnchorHasMoved(intptr_t layer_index)
{
	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index)
			w->clearMovingAnchor();
	}
}

void AnnotationView::onAnchorSelected(intptr_t layer_index, double time)
{
	if (time < 0)
	{
		clearGhostAnchors();
		return;
	}

	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index)
			w->setGhostAnchorTime(time);
	}

	// Show a visual reference on all sound plots by setting a point selection.
	timeModel()->setSelection(time, time);
}

void AnnotationView::onEditingSharedAnchor(intptr_t layer_index, double time)
{
	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index)
		{
			if (time >= 0)
				w->hideAnchor(time);
			else
				w->hideAnchor(-1);
		}
	}
}

void AnnotationView::onTemporaryAnchor(intptr_t layer_index, double time)
{
	// Find the source layer's type.
	bool source_instants = false;
	for (auto *w : m_layers)
	{
		if (w->layerIndex() == layer_index)
		{
			source_instants = w->hasInstants();
			break;
		}
	}

	for (auto *w : m_layers)
	{
		if (w->layerIndex() != layer_index && w->hasInstants() == source_instants)
			w->setEditAnchorTime(time);
	}

	// Show a tracking cursor on all sound widgets so the user can see
	// exactly where the anchor would land relative to the waveform/spectrogram.
	if (time >= 0)
		timeModel()->setCursor(time);
	else
		timeModel()->clearCursor();
}

void AnnotationView::clearGhostAnchors()
{
	for (auto *w : m_layers)
	{
		w->clearGhostAnchor();
		w->update();
	}

	// Clear the visual reference on sound plots.
	timeModel()->clearSelection();
}


// ─────────────────────────────────────────────────
//  Event selection
// ─────────────────────────────────────────────────

void AnnotationView::onEventSelected(double start, double end)
{
	timeModel()->setSelection(start, end);
	emit eventSelectionChanged();

	// Show layer/event info in the status bar.
	for (auto *w : m_layers)
	{
		if (w->isFocused())
		{
			double mid = (start + end) / 2;
			intptr_t ev_idx = m_annot->get_event_at_time(w->layerIndex(), mid);
			if (ev_idx >= 0)
				setAnnotationStatus(tr("Layer %1 / Event %2").arg(w->layerIndex() + 1).arg(ev_idx + 1));
			break;
		}
	}
}

bool AnnotationView::selectedEvent(SelectedEvent &event) const
{
	auto *model = const_cast<AnnotationView *>(this)->timeModel();
	if (!model->hasSelection())
		return false;

	intptr_t layer = -1;
	for (auto *w : m_layers)
	{
		if (w && w->isFocused())
		{
			layer = w->layerIndex();
			break;
		}
	}
	if (layer < 0)
		return false;

	double t1 = model->selectionStart();
	double t2 = model->selectionEnd();
	intptr_t index = m_annot->get_event_at_time(layer, (t1 + t2) / 2);
	if (index < 0)
		return false;

	// Only an event whose span is the selection counts as selected (not any event under an arbitrary span).
	auto &ev = m_annot->get_event(layer, index);
	constexpr double eps = 1e-9;
	if (std::abs(ev.start - t1) > eps || std::abs(ev.end - t2) > eps)
		return false;

	auto label = m_annot->get_layer_label(layer);
	event.layer = layer;
	event.index = index;
	event.count = m_annot->layers()[layer].count();
	event.start = ev.start;
	event.end = ev.end;
	event.instant = ev.is_instant();
	event.text = QString::fromUtf8(ev.text.data(), static_cast<qsizetype>(ev.text.size()));
	event.layer_name = QString::fromUtf8(label.data(), static_cast<qsizetype>(label.size()));
	return true;
}

void AnnotationView::setSelectedEventText(const QString &text)
{
	SelectedEvent event;
	if (!selectedEvent(event) || event.text == text)
		return;

	auto old_text = m_annot->get_event(event.layer, event.index).text;
	submit(std::make_unique<EditEventTextCommand>(this, event.layer, event.index, std::move(old_text),
	                                              String(text.toUtf8().constData())));
}

void AnnotationView::openSelection(intptr_t layer, double from, double to)
{
	auto *model = timeModel();
	double dur = model->duration();
	double match_dur = to - from;
	double mid = from + match_dur / 2;

	// Ensure the window is at least 1 second (or the whole file if shorter).
	static constexpr double MIN_WINDOW = 1.0;
	double win = std::max(match_dur * 1.5, MIN_WINDOW);
	if (win > dur) win = dur;

	double win_start = mid - win / 2;
	double win_end = mid + win / 2;

	// Clamp to file boundaries.
	if (win_start < 0) {
		win_end -= win_start; // shift right
		win_start = 0;
	}
	if (win_end > dur) {
		win_start -= (win_end - dur); // shift left
		win_end = dur;
	}
	if (win_start < 0) win_start = 0;

	model->setViewport(win_start, win_end);
	model->setSelection(from, to);
	onFocusEvent(layer, mid, false);
}


// ─────────────────────────────────────────────────
//  Save
// ─────────────────────────────────────────────────

void AnnotationView::onSaveAnnotation()
{
	save();
}

void AnnotationView::onSaveAnnotationAs()
{
	saveAs();
}

bool AnnotationView::saveAs()
{
	// An annotation that was never saved has no original to protect: "Save as" is its first save.
	if (!m_annot->has_path())
		return save();

	const QString title = tr("Save annotation as");
	auto &orig_path = m_annot->path();
	QFileInfo orig(QString::fromUtf8(orig_path.data(), int(orig_path.size())));
	const bool textgrid = m_annot->is_textgrid();
	const QString native_filter = tr("Phonometrica annotation (*.phon-annot)");
	const QString textgrid_filter = tr("Praat TextGrid (*.TextGrid)");
	const QString filters = textgrid ? textgrid_filter + ";;" + native_filter : native_filter + ";;" + textgrid_filter;
	const QString suggested = orig.completeBaseName() + tr("-copy") + (textgrid ? ".TextGrid" : ".phon-annot");

	auto path = getSaveFileName(this, title, filters, suggested, orig.absolutePath());
	if (path.isEmpty())
		return false;
	if (!path.endsWith(".phon-annot", Qt::CaseInsensitive) && !path.endsWith(".TextGrid", Qt::CaseInsensitive))
		path.append(textgrid ? ".TextGrid" : ".phon-annot");

	const String new_path(path.toUtf8().constData());
	if (QFileInfo(path).absoluteFilePath() == orig.absoluteFilePath())
		return save();

	auto *project = Project::get();
	if (project->files().find(new_path) != project->files().end())
	{
		QMessageBox::warning(this, title,
			tr("\"%1\" is already in the project. Choose another name, so that it is not overwritten.").arg(path));
		return false;
	}

	// A new annotation with the current content (unsaved changes included), the same sound and the same metadata.
	auto copy = Handle<Annotation>::make();
	try
	{
		copy->open();   // nothing to read yet: marks the in-memory annotation as loaded
		for (const auto &layer : m_annot->layers())
			copy->append_layer(layer);
		if (m_annot->has_sound())
			copy->set_sound(m_annot->sound());
		copy->set_description(m_annot->description());
		for (const auto &prop : m_annot->properties())
			copy->add_property(prop);
		if (m_annot->metadata_in_file())
			copy->keep_metadata_in_textgrid();
		copy->set_path(new_path, true);
		copy->save();
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, title, tr("Could not save \"%1\":\n%2").arg(path, QString::fromUtf8(e.what())));
		return false;
	}

	auto answer = QMessageBox::question(this, title,
		tr("Add \"%1\" to the project?").arg(QFileInfo(path).fileName()),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
	if (answer == QMessageBox::Yes)
	{
		project->corpus()->append(handle_cast<Element>(copy), true);
		project->register_file(new_path, handle_cast<Document>(copy));
		project->modify();
		emit addedToProject();
	}

	// The changes now live in the new file. The receiver replaces this view and only then takes the original back to
	// its last saved state: reverting it while this view is still shown would leave its layer widgets pointing at
	// layers that no longer exist.
	emit savedAs(copy);
	return true;
}

void AnnotationView::onLayerModified()
{
	emit modificationChanged(true);
	emit titleChanged(label());
}


// ─────────────────────────────────────────────────
//  Find / Replace
// ─────────────────────────────────────────────────

void AnnotationView::populateSearchBarLayers()
{
	QStringList names;
	intptr_t count = m_annot->size();
	for (intptr_t i = 0; i < count; i++)
	{
		auto lbl = m_annot->get_layer_label(i);
		QString display = QString::number(i + 1);
		if (!lbl.empty())
			display += QStringLiteral(": ") + QString::fromUtf8(lbl.data(), (int)lbl.size());
		names.append(display);
	}
	m_searchbar->setLayerChoices(names);
}

void AnnotationView::seedSearchCursor()
{
	m_search_layer = -1;
	m_search_event = -1;

	// If an event is currently selected on the focused layer, start
	// searching from that position so the next Find advances past it.
	int layer = focusedLayerIndex();
	if (layer < 0) return;

	auto *model = timeModel();
	if (!model->hasSelection()) return;

	double mid = (model->selectionStart() + model->selectionEnd()) / 2;
	intptr_t ev = m_annot->get_event_at_time(layer, mid);
	if (ev >= 0)
	{
		m_search_layer = layer;
		m_search_event = ev;
	}
}

void AnnotationView::find()
{
	m_searchbar->setSearch();
	seedSearchCursor();
}

void AnnotationView::replace()
{
	m_searchbar->setSearchAndReplace();
	seedSearchCursor();
}

void AnnotationView::onAnnotFind()
{
	auto needle_q = m_searchbar->searchText();
	if (needle_q.isEmpty()) return;

	String needle(needle_q.toUtf8().constData());
	bool use_regex = m_searchbar->usesRegex();
	bool case_sensitive = m_searchbar->isCaseSensitive();
	int target_layer = m_searchbar->selectedLayer(); // 0 = all

	// Build the regex if requested.
	std::optional<Regex> re;
	if (use_regex)
	{
		try {
			int flags = case_sensitive ? Regex::None : Regex::Caseless;
			re.emplace(needle, flags);
		}
		catch (std::exception &e) {
			QMessageBox::warning(this, tr("Find"),
				tr("Invalid regular expression: %1").arg(e.what()));
			return;
		}
	}

	intptr_t nlayers = m_annot->size();

	// Build the list of layers to search. selectedLayer() returns 0 for
	// "(All layers)" or the 1-based position in the combo box.
	intptr_t first_layer = (target_layer > 0) ? target_layer - 1 : 0;
	intptr_t last_layer = (target_layer > 0) ? target_layer - 1 : nlayers - 1;

	// Starting position for continuation. On the first call (or after reset)
	// m_search_layer == -1, so we start from the beginning.
	intptr_t start_l = (m_search_layer >= 0) ? m_search_layer : first_layer;
	intptr_t start_e = m_search_event; // -1 means "start from event 0"

	// We wrap around once: go from (start_l, start_e) to (start_l, start_e - 1).
	bool wrapped = false;
	intptr_t l = start_l;

	while (true)
	{
		if (l >= first_layer && l <= last_layer)
		{
			auto &layer = m_annot->layers()[l];
			intptr_t nevents = layer.count();
			intptr_t e_begin = (l == start_l && !wrapped) ? (start_e + 1) : 0;

			for (intptr_t e = e_begin; e < nevents; e++)
			{
				// If we've wrapped and returned to the start position, stop.
				if (wrapped && l == start_l && e > start_e)
					goto not_found;

				auto &ev = layer.events[e];

				bool match;
				if (use_regex)
					match = re->match(ev.text).has_match();
				else
					match = case_sensitive ? ev.text.contains(needle) : ev.text.icontains(needle);

				if (match)
				{
					// Update search cursor for next invocation.
					m_search_layer = l;
					m_search_event = e;

					// Scroll to the event if it's outside the viewport.
					auto *model = timeModel();
					double ws = model->windowStart();
					double we = model->windowEnd();
					if (ev.start < ws || ev.end > we || ev.start > we || ev.end < ws)
					{
						openSelection(l, ev.start, ev.end);
					}
					else
					{
						model->setSelection(ev.start, ev.end);
						onFocusEvent(l, ev.center(), false);
					}
					return;
				}
			}
		}

		// Advance to the next layer.
		l++;
		if (l > last_layer)
		{
			if (wrapped)
				goto not_found;
			wrapped = true;
			l = first_layer;
		}
		if (wrapped && l > start_l)
			goto not_found;
	}

not_found:
	QMessageBox::information(this, tr("Find"), tr("Text not found."));
	m_search_layer = -1;
	m_search_event = -1;
}

void AnnotationView::onAnnotReplace()
{
	auto needle_q = m_searchbar->searchText();
	auto replacement_q = m_searchbar->replacementText();
	if (needle_q.isEmpty()) return;

	String needle(needle_q.toUtf8().constData());
	String replacement(replacement_q.toUtf8().constData());
	bool use_regex = m_searchbar->usesRegex();
	bool case_sensitive = m_searchbar->isCaseSensitive();

	// If we have a current match, replace it first.
	if (m_search_layer >= 0 && m_search_event >= 0)
	{
		auto &layer = m_annot->layers()[m_search_layer];
		if (m_search_event < layer.count())
		{
			auto &ev = layer.events[m_search_event];
			String new_text(ev.text);

			if (use_regex)
			{
				// The first match, with $1...$9, ${n}, $0 and $$ in the replacement, as the script replace() reads it.
				try {
					int flags = case_sensitive ? Regex::None : Regex::Caseless;
					Regex re(needle, flags);
					new_text = re.substitute(new_text, replacement, 1);
				}
				catch (std::exception &e) {
					QMessageBox::warning(this, tr("Replace"), QString::fromUtf8(e.what()));
					return;
				}
			}
			else
			{
				if (case_sensitive)
				{
					new_text.replace(needle, replacement, 1);
				}
				else
				{
					String::const_iterator match_end;
					auto it = new_text.ifind(needle, new_text.begin(), &match_end);
					if (it != new_text.end())
						new_text.replace(it, match_end, replacement);
				}
			}

			// Through the undo stack, like a label typed in the editor.
			if (new_text != ev.text)
			{
				String old_text(ev.text);
				submit(std::make_unique<EditEventTextCommand>(this, m_search_layer, m_search_event,
					std::move(old_text), std::move(new_text)));
			}
		}
	}

	// Advance to the next match.
	onAnnotFind();
}

void AnnotationView::onAnnotReplaceAll()
{
	auto needle_q = m_searchbar->searchText();
	auto replacement_q = m_searchbar->replacementText();
	if (needle_q.isEmpty()) return;

	String needle(needle_q.toUtf8().constData());
	String replacement(replacement_q.toUtf8().constData());
	bool use_regex = m_searchbar->usesRegex();
	bool case_sensitive = m_searchbar->isCaseSensitive();
	int target_layer = m_searchbar->selectedLayer();

	std::optional<Regex> re;
	if (use_regex)
	{
		try {
			int flags = case_sensitive ? Regex::None : Regex::Caseless;
			re.emplace(needle, flags);
		}
		catch (std::exception &e) {
			QMessageBox::warning(this, tr("Replace"),
				tr("Invalid regular expression: %1").arg(e.what()));
			return;
		}
	}

	intptr_t nlayers = m_annot->size();
	intptr_t first_layer = (target_layer > 0) ? target_layer - 1 : 0;
	intptr_t last_layer = (target_layer > 0) ? target_layer - 1 : nlayers - 1;

	// Compute every new label first and apply them afterwards, so that a replacement that fails (a group the pattern
	// does not have) changes nothing.
	struct Change { intptr_t layer, event; String text; };
	std::vector<Change> changes;

	for (intptr_t l = first_layer; l <= last_layer; l++)
	{
		auto &layer = m_annot->layers()[l];
		intptr_t nevents = layer.count();

		for (intptr_t e = 0; e < nevents; e++)
		{
			auto &ev = layer.events[e];
			String new_text(ev.text);

			if (use_regex)
			{
				// Every match, in one pass: the text a replacement inserts is not searched again (looping "while it
				// matches, replace the first match" never ended when the replacement matched too, as a -> ba).
				try {
					new_text = re->substitute(new_text, replacement);
				}
				catch (std::exception &e) {
					QMessageBox::warning(this, tr("Replace"), QString::fromUtf8(e.what()));
					return;
				}
			}
			else if (case_sensitive)
				new_text.replace(needle, replacement); // ntimes = -1 → all
			else
			{
				// Case-insensitive plain text: use ifind + positional replace.
				String::const_iterator match_end;
				auto it = new_text.ifind(needle, new_text.begin(), &match_end);
				while (it != new_text.end())
				{
					new_text.replace(it, match_end, replacement);
					// Restart search after the replacement.
					auto offset = std::distance(new_text.cbegin(), it) + replacement.size();
					auto restart = new_text.begin();
					std::advance(restart, offset);
					it = new_text.ifind(needle, restart, &match_end);
				}
			}

			if (new_text != ev.text)
				changes.push_back({ l, e, std::move(new_text) });
		}
	}

	int count = int(changes.size());

	if (count == 0)
	{
		QMessageBox::information(this, tr("Replace"), tr("Text not found."));
	}
	else
	{
		// One command per layer (the changes are sorted by layer), undone and redone together as a single step.
		std::vector<AutoCommand> commands;
		size_t i = 0;
		while (i < changes.size())
		{
			intptr_t l = changes[i].layer;
			const auto &layer = m_annot->layers()[l];
			Array<intptr_t> event_indices;
			Array<String> old_texts, new_texts;

			for (; i < changes.size() && changes[i].layer == l; i++)
			{
				event_indices.append(changes[i].event);
				old_texts.append(layer.events[changes[i].event].text);
				new_texts.append(std::move(changes[i].text));
			}
			commands.push_back(std::make_unique<FillLayerCommand>(this, l, std::move(event_indices),
				std::move(old_texts), std::move(new_texts), "Replace text"));
		}

		if (commands.size() == 1)
			submit(std::move(commands.front()));
		else
			submit(std::make_unique<CompositeCommand>(std::move(commands)));

		QMessageBox::information(this, tr("Replace"),
			tr("%1 replacement(s) made.").arg(count));
	}

	m_search_layer = -1;
	m_search_event = -1;
}

// ─────────────────────────────────────────────────
//  Undo/redo helper methods
// ─────────────────────────────────────────────────

LayerWidget *AnnotationView::findLayerWidget(intptr_t layer_index) const
{
	for (auto *w : m_layers)
	{
		if (w->layerIndex() == layer_index)
			return w;
	}
	return nullptr;
}

void AnnotationView::refreshLayer(intptr_t layer_index)
{
	if (auto *w = findLayerWidget(layer_index))
		w->invalidateCache();
}

void AnnotationView::doAddAnchor(intptr_t layer_index, double time)
{
	m_annot->add_anchor(layer_index, time);
	refreshLayer(layer_index);
	onLayerModified();
}

void AnnotationView::doRemoveAnchor(intptr_t layer_index, double time)
{
	m_annot->remove_anchor(layer_index, time);
	refreshLayer(layer_index);
	onLayerModified();
}

void AnnotationView::doMoveAnchor(intptr_t layer_index, double from, double to)
{
	// Redo and undo of an anchor move, through the annotation (which keeps the events in order).
	try
	{
		m_annot->move_anchor(layer_index, from, to);
	}
	catch (std::exception &)
	{
		return; // the layer changed in a way that the command did not record: leave it as it is
	}
	refreshLayer(layer_index);
	onLayerModified();
}

void AnnotationView::doSetEventText(intptr_t layer_index, intptr_t event_index, const String &text)
{
	m_annot->set_event_text(layer_index, event_index, text);
	refreshLayer(layer_index);
	onLayerModified();
	emit eventSelectionChanged();
}

void AnnotationView::doSetEventText(intptr_t layer_index, double time, const String &text)
{
	// Find the event at the given time and set its text.
	auto &layer = m_annot->mutable_layer(layer_index);
	for (intptr_t i = 0; i < layer.count(); i++)
	{
		if (layer.events[i].start == time)
		{
			layer.events[i].text = text;
			break;
		}
	}
	m_annot->set_graph_modified(true);
	refreshLayer(layer_index);
	onLayerModified();
}

void AnnotationView::doRestoreTextsAroundAnchor(intptr_t layer_index, double time,
                                                 const String &left_text, const String &right_text)
{
	// After add_anchor split an interval at `time`, restore the original texts
	// to both halves.
	auto &layer = m_annot->mutable_layer(layer_index);
	for (intptr_t i = 0; i < layer.count(); i++)
	{
		if (layer.events[i].end == time)
		{
			layer.events[i].text = left_text;
			if (i < layer.count() - 1 && layer.events[i + 1].start == time)
				layer.events[i + 1].text = right_text;
			break;
		}
	}
	m_annot->set_graph_modified(true);
	refreshLayer(layer_index);
}

void AnnotationView::doSetLayerLabel(intptr_t layer_index, const String &name)
{
	m_annot->set_layer_label(layer_index, name);
	onLayerModified();
}


// ─────────────────────────────────────────────────
//  Undo recording slots
// ─────────────────────────────────────────────────

void AnnotationView::onAnchorCreationDone(intptr_t layer_index, double time)
{
	recordWithSharedChanges(std::make_unique<AddAnchorCommand>(this, layer_index, time));
}

void AnnotationView::onAnchorRemovalDone(intptr_t layer_index, double time,
                                          bool is_instant, String left_text, String right_text)
{
	recordWithSharedChanges(std::make_unique<RemoveAnchorCommand>(this, layer_index, time,
		is_instant, std::move(left_text), std::move(right_text)));
}

void AnnotationView::onAnchorMoveDone(intptr_t layer_index, double from, double to)
{
	recordWithSharedChanges(std::make_unique<MoveAnchorCommand>(this, layer_index, from, to));
}

void AnnotationView::recordWithSharedChanges(AutoCommand cmd)
{
	if (m_shared_changes.empty())
	{
		record(std::move(cmd));
		return;
	}

	// The layer's own change first, then the other layers' (undone in reverse order).
	std::vector<AutoCommand> commands;
	commands.push_back(std::move(cmd));
	for (auto &change : m_shared_changes)
		commands.push_back(std::move(change));
	m_shared_changes.clear();
	record(std::make_unique<CompositeCommand>(std::move(commands)));
}

bool AnnotationView::hasAnchorAt(intptr_t layer_index, double time) const
{
	auto &layer = m_annot->layers()[layer_index];
	for (intptr_t i = 0; i < layer.count(); i++)
	{
		if (layer.events[i].start == time || layer.events[i].end == time)
			return true;
	}
	return false;
}

void AnnotationView::onEventTextEdited(intptr_t layer_index, intptr_t event_index,
                                        String old_text, String new_text)
{
	auto cmd = std::make_unique<EditEventTextCommand>(this, layer_index, event_index,
		std::move(old_text), std::move(new_text));
	record(std::move(cmd));
}

// ─────────────────────────────────────────────────
//  Bookmark creation
// ─────────────────────────────────────────────────

void AnnotationView::onCreateBookmark()
{
	// The "selected event" is conveyed through the SoundView's time selection,
	// which is updated by LayerWidget::eventSelected (see onEventSelected).
	// A valid selection is an interval with end > start.
	auto *model = timeModel();
	double t1 = model->selectionStart();
	double t2 = model->selectionEnd();
	if (!(t2 > t1))
	{
		QMessageBox::information(this, tr("Bookmark"),
			tr("Select an event on an annotation layer first."));
		return;
	}

	// Locate the focused layer — the bookmark is anchored to it. This mirrors
	// the pattern used in onEventSelected: walk m_layers and pick the one
	// whose isFocused() returns true.
	intptr_t focus_layer = -1;
	for (auto *w : m_layers)
	{
		if (w && w->isFocused())
		{
			focus_layer = w->layerIndex();
			break;
		}
	}
	if (focus_layer < 0)
	{
		QMessageBox::information(this, tr("Bookmark"),
			tr("Click on an annotation layer to give it focus, then try again."));
		return;
	}

	// Fetch the event that contains the selection midpoint. Its text becomes
	// both the bookmark's target (for tooltip formatting) and the default title
	// that the user sees in the dialog — so bookmarks from the annotation view
	// behave analogously to bookmarks from the concordance view, where the
	// match value seeds the title.
	double mid = (t1 + t2) / 2;
	intptr_t ev_idx = m_annot->get_event_at_time(focus_layer, mid);
	String event_text;
	if (ev_idx >= 0)
	{
		event_text = m_annot->get_event(focus_layer, ev_idx).text;
	}

	QString default_title = QString::fromUtf8(event_text.data(), (int) event_text.size()).trimmed();
	if (default_title.isEmpty())
	{
		// Fall back to a generic label when the selected event has no text
		// (an empty interval, which is legitimate and common in early annotation work).
		default_title = tr("Bookmark");
	}

	// Build a context preview for the dialog header. No KWIC context here
	// (there is no query) — we show file, layer, and time span instead, which
	// is the information actually relevant for an annotation-view bookmark.
	String base = filesystem::base_name(m_annot->path());
	QString file_name = QString::fromUtf8(base.data(), (int) base.size());
	QString preview = tr("File: %1  •  Layer %2  •  %3 s – %4 s")
		.arg(file_name)
		.arg(focus_layer + 1)
		.arg(t1, 0, 'f', 3)
		.arg(t2, 0, 'f', 3);

	BookmarkEditor dlg(default_title, QString(), preview, this);
	if (dlg.exec() != QDialog::Accepted)
		return;

	QByteArray t_utf8 = dlg.title().toUtf8();
	QByteArray n_utf8 = dlg.notes().toUtf8();
	String title(t_utf8.constData(), t_utf8.size());
	String notes(n_utf8.constData(), n_utf8.size());

	// Construct the TimeStamp directly: QueryMatch::to_bookmark is only available
	// when there is a concordance match, which is not the case here. The
	// context pair is empty; TimeStamp::tooltip() handles that cleanly.
	auto bm = Handle<TimeStamp>::make(nullptr, title, m_annot, (size_t) focus_layer,
		t1, t2, event_text, std::make_pair(String(), String()));
	bm->set_notes(notes);

	Project::get()->add_bookmark(std::move(bm));
	Project::updated();
}

} // namespace phonometrica
