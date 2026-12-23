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
 * Purpose: View for annotation files. Extends SoundView with annotation layers, layer management, and anchor          *
 *          operations. Each annotation layer is displayed as a LayerWidget below the sound plots.                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ANNOTATION_VIEW_HPP
#define PHONOMETRICA_ANNOTATION_VIEW_HPP

#include <vector>
#include <QAction>
#include <QToolButton>
#include <phon/gui/sound_view.hpp>
#include <phon/gui/layer_widget.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/conc/query.hpp>

namespace phonometrica {

class SegmentedControl;

class AnnotationView final : public SoundView
{
	Q_OBJECT

public:

	AnnotationView(const Handle<Annotation> &annot, QWidget *parent = nullptr);

	QString label() const override;
	String path() const override;
	QString helpAnchor() const override { return QStringLiteral("annotation"); }

	bool isModified() const override;
	bool save() override;

	// Save the annotation, with its unsaved changes, under another name (as a native annotation or a TextGrid,
	// depending on the extension), without changing the original file. Offers to add the new file to the project,
	// then emits savedAs() with the new annotation. The receiver shows it instead of this view and takes the original
	// annotation back to its last saved state (MainWindow::replaceAnnotationView()).
	// Returns false if the user cancelled or the file could not be written.
	bool saveAs();
	void discardChanges() override;
	void escape() override;

	// Find/replace support.
	void find() override;
	void replace() override;
	bool supportsFind() const override { return true; }

	Handle<Annotation> annotation() const { return m_annot; }

	// Open the view focused on a specific event.
	void openSelection(intptr_t layer, double from, double to);

	// The event selected in the focused layer (used by the inspector).
	struct SelectedEvent
	{
		intptr_t layer = -1;     // 0-based
		intptr_t index = -1;     // 0-based index in the layer
		intptr_t count = 0;      // number of events in the layer
		double start = 0;
		double end = 0;
		bool instant = false;
		QString text;
		QString layer_name;
	};

	// Fill `event` and return true when an event of the focused layer is selected (its span is the selection).
	bool selectedEvent(SelectedEvent &event) const;

	// 0-based index of the layer that has the focus, or -1.
	int focusedLayerIndex() const;

	// Change the text of the selected event, as an undoable edit.
	void setSelectedEventText(const QString &text);

signals:

	// Emitted when the selected event changes or its text is edited.
	void eventSelectionChanged();

	// Emitted when the view has run a query of its own (the labels of a layer that do not follow a coding protocol,
	// see validateLayer): the receiver should show the concordance.
	void concordanceBuilt(const Handle<Query> &query, const Handle<Concordance> &concordance);

	// Emitted by saveAs() once the new annotation is written. The receiver should show `copy` in place of this view
	// (asynchronously: this view is still running saveAs()).
	void savedAs(const Handle<Annotation> &copy);

	// The user asked to write some layers of the annotation to a new annotation file (with `layer`, 0-based,
	// preselected, or all of them if it is -1). The receiver asks where, and adds the new file to the project.
	void extractLayersRequested(Annotation *annot, intptr_t layer);

public:

	// Fill events of a layer with texts (0-based indices), as one undoable step.
	void fillLayer(intptr_t layer_index, const Array<intptr_t> &event_indices, const Array<String> &texts);

	// Open the "Fill intervals from text" dialog for the given layer (0-based), optionally
	// with a text file already selected.
	void showFillLayerDialog(intptr_t layer_index, const QString &text_file = QString());

	// Public layer management methods used by undo/redo commands.
	// These do the actual widget creation/destruction and annotation mutation.
	bool addLayer(intptr_t index, const String &name, bool has_instants);
	void removeLayer(intptr_t index);

	// Copy layer `index` to `new_index` (0-based; used by DuplicateLayerCommand).
	bool duplicateLayer(intptr_t index, intptr_t new_index);

	// Append a fully built layer at the end of the annotation (used by AppendLayersCommand).
	void appendLayer(const Layer &layer);

	// Insert a fully built layer at `index` (0-based; used by RemoveLayerCommand to put a layer back).
	void insertLayer(intptr_t index, const Layer &layer);

	// Move layer `from` to position `to` (0-based; used by MoveLayerCommand). The layer keeps its widget, and so
	// its focus, its selection and its visibility.
	bool moveLayer(intptr_t from, intptr_t to);

	// Commands on a given layer (0-based), as offered by the menu next to its name. Renaming asks for the new
	// name and duplicating for the position of the copy; renaming, duplicating, clearing (which empties the
	// labels and keeps the events) and removing can be undone.
	void renameLayer(intptr_t index);

	// Check the labels of a layer (0-based) against a coding protocol, in a dialog where the user picks the protocol,
	// and build a concordance of the labels that do not follow it if the user asks for one (concordanceBuilt).
	void validateLayer(intptr_t index);

	// Show the agreement between two layers, the first of which is the one at `index` (0-based) at first, and build a
	// concordance of their disagreements if the user asks for one (concordanceBuilt, without a query).
	void compareLayers(intptr_t index);
	void duplicateLayerWithPrompt(intptr_t index);

	// Merge a layer (0-based, or -1) with another layer chosen in a dialog: the merged layer is added after the last
	// layer, as one undoable step.
	void mergeLayersWithPrompt(intptr_t index);

	// Write some layers to a new annotation file (see extractLayersRequested); the annotation must have been saved.
	void extractLayersWithPrompt(intptr_t index);
	void clearLayerLabels(intptr_t index);
	void removeLayerWithUndo(intptr_t index);

	// Move a layer above the previous layer on screen, or below the next one (`step` is -1 or +1), as one
	// undoable step. Hidden layers are skipped over, so that the move is always visible. layerMoveTarget()
	// gives the position the layer would get, or -1 if there is no layer shown on that side.
	void moveLayerBy(intptr_t index, int step);
	intptr_t layerMoveTarget(intptr_t index, int step) const;

	// Ask for the position to move a layer to, among all the layers of the annotation (hidden ones included), and
	// move it there as one undoable step.
	void moveLayerWithPrompt(intptr_t index);

	// Visibility of the layers. A hidden layer stays in the annotation: it comes back with "Show all layers" in
	// a layer's menu or with Display > Select visible layers.
	void setLayerVisible(intptr_t index, bool visible);
	bool isLayerVisible(intptr_t index) const;
	void showOnlyLayer(intptr_t index);
	void showAllLayers();

	// Open the menu of a layer at the given position on screen.
	void showLayerMenu(LayerWidget *layer, const QPoint &global_pos);

	// Append layers as one undoable step.
	void appendLayers(std::vector<Layer> layers);

	// Show the layers that a script appended to the annotation behind the view's back (with create_layer,
	// duplicate_layer, tag_layer...), as one undoable step. Called by the main window after every script run.
	// Returns the number of layers adopted. Only layers added after the last layer shown are picked up.
	intptr_t adoptNewLayers();

	// Open the forced-alignment dialog for the given layer (0-based, or -1 for the focused one).
	void showAlignDialog(intptr_t layer_index = -1);

	// ── Undo/redo helper methods ─────────────────────
	// Called by annotation commands during undo/redo.
	// Each method mutates the annotation model and refreshes the affected layer widget.

	void doAddAnchor(intptr_t layer_index, double time);
	void doRemoveAnchor(intptr_t layer_index, double time);
	void doMoveAnchor(intptr_t layer_index, double from, double to);
	void doSetEventText(intptr_t layer_index, intptr_t event_index, const String &text);
	void doSetEventText(intptr_t layer_index, double time, const String &text);
	void doRestoreTextsAroundAnchor(intptr_t layer_index, double time,
	                                const String &left_text, const String &right_text);
	void doSetLayerLabel(intptr_t layer_index, const String &name);
	void doSetEventTexts(intptr_t layer_index, const Array<intptr_t> &event_indices, const Array<String> &texts);

protected:

	// SoundView hooks.
	void addAnnotationLayers(QLayout *layout) override;
	void addAnnotationToolbar(QToolBar *toolbar) override;

	void addEditTools(QToolBar *toolbar) override;

	void addLeadingActions(QToolBar *toolbar) override;
	void addDisplayMenuEntries(QMenu *menu) override;
	void onAnchorRequested(double time) override;
	void fillFigureSpec(SignalFigureSpec &spec) const override;
	Handle<Annotation> figureAnnotation() const override { return m_annot; }
	intptr_t currentLayerIndex() const override { return focusedLayerIndex(); }

private slots:

	// Focus management.
	void onLayerGotFocus(intptr_t layer_index);
	void onFocusEvent(intptr_t target_layer, double time, bool forward);

	// Layer management actions.
	void onCreateLayer();
	void onRemoveLayer();
	void onDuplicateLayer();
	void onRenameLayer();
	void onClearLayer();
	void onFillLayer();
	void onAlignLayer();
	void onPhonetizeLayer();
	void onTagLayer();
	void onValidateLayer();
	void onShowHideLayers();

	// Anchor mode toggles.
	void onToggleAddAnchor(bool checked);
	void onToggleRemoveAnchor(bool checked);
	void onToggleAnchorSharing(bool checked);

	// Anchor sharing signals from layers.
	void onAnchorAdded(intptr_t layer_index, double time);
	void onAnchorRemoved(intptr_t layer_index, double time);
	void onAnchorMoved(intptr_t layer_index, double from, double to);
	void onAnchorMoving(intptr_t layer_index, double time);
	void onAnchorHasMoved(intptr_t layer_index);
	void onAnchorSelected(intptr_t layer_index, double time);
	void onEditingSharedAnchor(intptr_t layer_index, double time);
	void onTemporaryAnchor(intptr_t layer_index, double time);

	// Event selection from layer.
	void onEventSelected(double start, double end);

	// Save action.
	void onSaveAnnotation();
	void onSaveAnnotationAs();

	// Modification tracking.
	void onLayerModified();

	// Find/replace actions.
	void onAnnotFind();
	void onAnnotReplace();
	void onAnnotReplaceAll();

	// Bookmark creation from the current event selection (toolbar + Ctrl+B).
	// Opens the BookmarkEditor dialog and, on accept, adds a TimeStamp bookmark
	// for the focused layer and current time selection to the project.
	void onCreateBookmark();

	// ── Undo recording slots ─────────────────────────
	// Connected to LayerWidget signals; create and record undo commands.

	void onAnchorCreationDone(intptr_t layer_index, double time);
	void onAnchorRemovalDone(intptr_t layer_index, double time,
	                         bool is_instant, String left_text, String right_text);
	void onAnchorMoveDone(intptr_t layer_index, double from, double to);
	void onEventTextEdited(intptr_t layer_index, intptr_t event_index,
	                       String old_text, String new_text);

private:

	int layerLayoutOffset() const;

	// Give each layer widget the index of its position (after a layer was inserted or removed), which also clears
	// its cache of events: inserting or removing a layer can move the layers in memory.
	void renumberLayerWidgets();
	LayerWidget *createLayerWidget(intptr_t layer_index);
	LayerWidget *findLayerWidget(intptr_t layer_index) const;
	void refreshLayer(intptr_t layer_index);
	void clearGhostAnchors();
	void applyLayerVisibility();
	void populateSearchBarLayers();
	void seedSearchCursor();

	// True if the layer has an anchor (an event boundary or an instant) exactly at `time`.
	bool hasAnchorAt(intptr_t layer_index, double time) const;

	// Record `cmd` for undo, together with the changes that anchor sharing just made on other layers (one step).
	void recordWithSharedChanges(AutoCommand cmd);

	Handle<Annotation> m_annot;

	// Layer widgets in display order (0-based indexing matches annotation layers).
	std::vector<LayerWidget *> m_layers;

	// Layer visibility, indexed by 0-based layer index. True = visible.
	std::vector<bool> m_layer_visibility;

	// Layout that contains the layer widgets (stored so we can insert/remove dynamically).
	QVBoxLayout *m_layer_layout = nullptr;

	// Toolbar actions.
	QAction *m_link_action = nullptr;
	QAction *m_add_anchor_action = nullptr;
	QAction *m_remove_anchor_action = nullptr;
	QAction *m_bookmark_action = nullptr;

	// Select / Anchor / Erase: drives m_add_anchor_action and m_remove_anchor_action.
	SegmentedControl *m_edit_tool = nullptr;

	// Find/replace bar.
	SearchBar *m_searchbar = nullptr;

	// Search cursor: layer and event index for "find next" continuation.
	// Both are 0-based. -1 means "start from the beginning".
	intptr_t m_search_layer = -1;
	intptr_t m_search_event = -1;

	// Undo commands for the changes that anchor sharing propagated to other layers (onAnchorAdded, onAnchorRemoved,
	// onAnchorMoved). The layer that made the change records its own command right after, and the two are grouped.
	std::vector<AutoCommand> m_shared_changes;
};

} // namespace phonometrica

#endif // PHONOMETRICA_ANNOTATION_VIEW_HPP
