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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <phon/gui/theme/theme_qss.hpp>

namespace phonometrica {

namespace {

// ${Name} is replaced by the token's colour, ${assets} by the icon directory. Sizes follow README.md in this folder, section 8.
//
// Never put min-width/min-height (or max-*) on a widget selector here: Qt applies them with setMinimumSize() when the
// widget is polished, which overrides setFixedSize() in the code and lets layouts squash fixed-size widgets (this hid
// the IPA panel keys). Size widgets through padding instead. Sub-controls (::tab, ::handle) are not affected.
//
// The template is cut into several literals, which the compiler joins: before version 14.51, MSVC refuses a literal of more
// than about 16,000 bytes (error C2026). Keep each piece below that.
const char *QSS_TEMPLATE = R"qss(

/* ---- Main window and docks ---------------------------------------------------------------------------------- */

QMainWindow {
	background: ${Chrome};
}
QMainWindow::separator {
	background: ${Border};
	width: 1px;
	height: 1px;
}
QMainWindow::separator:hover {
	background: ${AccentLine};
}
QDockWidget {
	titlebar-close-icon: url("${assets}/close.svg");
	titlebar-normal-icon: url("${assets}/float.svg");
}
QDockWidget::title {
	background: ${Chrome};
	color: ${Text2};
	padding: 8px 12px;
	border-bottom: 1px solid ${Border};
	text-align: left;
}
QDockWidget::close-button, QDockWidget::float-button {
	border: none;
	background: transparent;
	border-radius: 4px;
	padding: 2px;
}
QDockWidget::close-button:hover, QDockWidget::float-button:hover {
	background: ${Raised2};
}

/* ---- Menus ---------------------------------------------------------------------------------------------------- */

QMenuBar {
	background: ${Chrome};
	color: ${Text};
	border-bottom: 1px solid ${Border};
	padding: 2px 4px;
}
QMenuBar::item {
	background: transparent;
	padding: 4px 10px;
	border-radius: 5px;
}
QMenuBar::item:selected, QMenuBar::item:pressed {
	background: ${Raised2};
}
QMenu {
	background: ${Raised};
	color: ${Text};
	border: 1px solid ${BorderStrong};
	padding: 4px;
}
QMenu::item {
	padding: 5px 24px 5px 28px;
	border-radius: 5px;
	background: transparent;
}
QMenu::item:selected {
	background: ${Raised2};
	color: ${Text};
}
QMenu::item:disabled {
	color: ${Text3};
}
QMenu::separator {
	height: 1px;
	background: ${Border};
	margin: 4px 6px;
}
QMenu::icon {
	padding-left: 8px;
}
QMenu::indicator {
	width: 14px;
	height: 14px;
	padding-left: 8px;
}
QMenu::indicator:non-exclusive:checked {
	image: url("${assets}/check.svg");
}
QMenu::indicator:exclusive:checked {
	image: url("${assets}/dot.svg");
}

/* ---- Toolbars and tool buttons -------------------------------------------------------------------------------- */

QToolBar {
	background: ${Chrome};
	border: none;
	border-bottom: 1px solid ${Border};
	padding: 4px 8px;
	spacing: 4px;
}
QToolBar::separator {
	background: ${Border};
	width: 1px;
	height: 1px;
	margin: 6px 6px;
}
QToolButton {
	background: transparent;
	color: ${Text};
	border: none;
	border-radius: 6px;
	padding: 5px;
}
QToolButton:hover {
	background: ${Raised};
}
QToolButton:pressed {
	background: ${Raised2};
}
QToolButton:checked {
	background: ${AccentSoft};
}
QToolButton:disabled {
	color: ${Text3};
}
QToolButton[popupMode="1"] {
	padding-right: 14px;
}
QToolButton::menu-button {
	border: none;
	width: 12px;
}
QToolButton#playButton {
	background: ${Accent};
	border-radius: 17px;
	padding: 0;
}
QToolButton#playButton:disabled {
	background: ${Raised2};
}
QToolButton#playButton:hover {
	background: ${AccentHover};
}

/* ---- Push buttons ---------------------------------------------------------------------------------------------- */

QPushButton {
	background: ${Raised};
	color: ${Text};
	border: 1px solid ${Border};
	border-radius: 7px;
	padding: 5px 14px;
}
QPushButton:hover {
	background: ${Raised2};
}
QPushButton:pressed {
	background: ${BorderStrong};
}
QPushButton:checked {
	background: ${AccentSoft};
	border-color: ${AccentLine};
}
QPushButton:disabled {
	color: ${Text3};
	background: ${Chrome};
	border-color: ${Border};
}
QPushButton[primary="true"] {
	background: ${Accent};
	color: ${OnAccent};
	border: 1px solid ${Accent};
	font-weight: 600;
}
QPushButton[primary="true"]:hover {
	background: ${AccentHover};
	border-color: ${AccentHover};
}
QPushButton[primary="true"]:disabled {
	background: ${Raised2};
	color: ${Text3};
	border-color: ${Raised2};
}
QPushButton[iconOnly="true"] {
	padding: 4px;
}
QPushButton[compact="true"] {
	padding: 0;
}
QPushButton[flat="true"] {
	background: transparent;
	border-color: transparent;
}
QPushButton[flat="true"]:hover {
	background: ${Raised};
}

/* ---- Text fields, spin boxes, combo boxes ---------------------------------------------------------------------- */

QLineEdit, QAbstractSpinBox, QComboBox {
	background: ${Lane};
	color: ${Text};
	border: 1px solid ${BorderStrong};
	border-radius: 6px;
	padding: 4px 8px;
	selection-background-color: ${Accent};
	selection-color: ${OnAccent};
}
QLineEdit:focus, QAbstractSpinBox:focus, QComboBox:focus {
	border-color: ${AccentLine};
}
QLineEdit:disabled, QAbstractSpinBox:disabled, QComboBox:disabled {
	color: ${Text3};
	background: ${Chrome};
	border-color: ${Border};
}
QLineEdit[readOnly="true"] {
	background: ${Chrome};
}
QComboBox {
	padding-right: 24px;
}
QComboBox:!editable:hover {
	background: ${Raised};
}
QComboBox::drop-down {
	subcontrol-origin: padding;
	subcontrol-position: center right;
	width: 22px;
	border: none;
}
QComboBox::down-arrow {
	image: url("${assets}/chevron-down.svg");
	width: 12px;
	height: 12px;
}
QComboBox::down-arrow:disabled {
	image: url("${assets}/chevron-down-disabled.svg");
}
QComboBox QAbstractItemView {
	background: ${Raised};
	color: ${Text};
	border: 1px solid ${BorderStrong};
	padding: 4px;
	outline: 0;
	selection-background-color: ${Raised2};
	selection-color: ${Text};
}
QAbstractSpinBox {
	padding-right: 20px;
}
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
	subcontrol-origin: border;
	width: 18px;
	border: none;
	background: transparent;
}
QAbstractSpinBox::up-button {
	subcontrol-position: top right;
	border-top-right-radius: 6px;
}
QAbstractSpinBox::down-button {
	subcontrol-position: bottom right;
	border-bottom-right-radius: 6px;
}
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover {
	background: ${Raised};
}
QAbstractSpinBox::up-arrow {
	image: url("${assets}/chevron-up.svg");
	width: 10px;
	height: 10px;
}
QAbstractSpinBox::down-arrow {
	image: url("${assets}/chevron-down.svg");
	width: 10px;
	height: 10px;
}
QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off {
	image: url("${assets}/chevron-up-disabled.svg");
}
QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off {
	image: url("${assets}/chevron-down-disabled.svg");
}

/* ---- Check boxes and radio buttons ----------------------------------------------------------------------------- */

QCheckBox, QRadioButton {
	spacing: 8px;
}
QCheckBox::indicator, QGroupBox::indicator, QTreeView::indicator, QListView::indicator, QTableView::indicator {
	width: 14px;
	height: 14px;
	border: 1px solid ${BorderStrong};
	border-radius: 4px;
	background: ${Lane};
}
QRadioButton::indicator {
	width: 14px;
	height: 14px;
	border: 1px solid ${BorderStrong};
	border-radius: 8px;
	background: ${Lane};
}
QCheckBox::indicator:hover, QRadioButton::indicator:hover, QGroupBox::indicator:hover {
	border-color: ${AccentLine};
}
QCheckBox::indicator:checked, QGroupBox::indicator:checked, QTreeView::indicator:checked,
QListView::indicator:checked, QTableView::indicator:checked {
	background: ${Accent};
	border-color: ${Accent};
	image: url("${assets}/check-on-accent.svg");
}
QCheckBox::indicator:indeterminate, QTreeView::indicator:indeterminate {
	background: ${Accent};
	border-color: ${Accent};
	image: url("${assets}/dash-on-accent.svg");
}
QRadioButton::indicator:checked {
	background: ${Accent};
	border-color: ${Accent};
	image: url("${assets}/dot-on-accent.svg");
}
QCheckBox::indicator:disabled, QRadioButton::indicator:disabled, QGroupBox::indicator:disabled,
QTreeView::indicator:disabled, QListView::indicator:disabled, QTableView::indicator:disabled {
	background: ${Chrome};
	border-color: ${Border};
}
QCheckBox::indicator:checked:disabled, QGroupBox::indicator:checked:disabled, QTreeView::indicator:checked:disabled,
QListView::indicator:checked:disabled, QTableView::indicator:checked:disabled {
	background: ${Raised2};
	border-color: ${Raised2};
	image: url("${assets}/check-disabled.svg");
}
QRadioButton::indicator:checked:disabled {
	background: ${Raised2};
	border-color: ${Raised2};
	image: url("${assets}/dot-disabled.svg");
}

/* ---- Item views ------------------------------------------------------------------------------------------------ */

QTreeView, QListView {
	background: ${Surface};
	alternate-background-color: ${Raised};
	color: ${Text};
	outline: 0;
	selection-background-color: ${Raised2};
	selection-color: ${Text};
	show-decoration-selected: 0;
}
QTreeView::item, QListView::item {
	padding: 4px 4px;
	border-radius: 5px;
}
QTreeView::branch, QTreeView::branch:selected {
	background: transparent;
}
QTreeView::branch:has-children:!has-siblings:closed,
QTreeView::branch:closed:has-children:has-siblings {
	border-image: none;
	image: url("${assets}/branch-closed.svg");
}
QTreeView::branch:open:has-children:!has-siblings,
QTreeView::branch:open:has-children:has-siblings {
	border-image: none;
	image: url("${assets}/branch-open.svg");
}
/* The project tree belongs to the sidebar: same background as the chrome around it. Its item delegate draws the
   selection and hover boxes (an item background here would also cover the indentation). */
QTreeView#projectTree {
	background: ${Chrome};
	border: none;
}
QTreeView#scriptOutline {
	background: transparent;
	border: none;
}
QTreeView#problemsList {
	background: ${Chrome};
	border: none;
}
QListWidget#callStack {
	background: ${Chrome};
	border: none;
	border-right: 1px solid ${Border};
}
QTreeView#projectTree::item:selected, QTreeView#projectTree::item:hover,
QTreeView#scriptOutline::item:selected, QTreeView#scriptOutline::item:hover {
	background: transparent;
}
QTreeView::item:hover, QListView::item:hover {
	background: ${Raised};
}
QTreeView::item:selected, QListView::item:selected {
	background: ${Raised2};
	color: ${Text};
}
QTableView {
	background: ${Surface};
	alternate-background-color: ${Raised};
	color: ${Text};
	gridline-color: ${Border};
	outline: 0;
	selection-background-color: ${AccentSoft};
	selection-color: ${Text};
}
QHeaderView {
	background: ${Chrome};
	border: none;
}
QHeaderView::section {
	background: ${Chrome};
	color: ${Text2};
	border: none;
	border-right: 1px solid ${Border};
	border-bottom: 1px solid ${Border};
	padding: 4px 8px;
	font-weight: 600;
}
QHeaderView::section:checked {
	background: ${AccentSoft};
	color: ${Text};
}
QHeaderView::up-arrow {
	image: url("${assets}/chevron-up.svg");
	width: 10px;
	height: 10px;
}
QHeaderView::down-arrow {
	image: url("${assets}/chevron-down.svg");
	width: 10px;
	height: 10px;
}
QTableCornerButton::section {
	background: ${Chrome};
	border: none;
	border-right: 1px solid ${Border};
	border-bottom: 1px solid ${Border};
}

)qss" R"qss(/* ---- Tabs ------------------------------------------------------------------------------------------------------ */

QTabWidget::pane {
	background: ${Surface};
	border: none;
	border-top: 1px solid ${Border};
	top: -1px;
}
QTabBar::tab {
	background: transparent;
	color: ${Text2};
	border: 1px solid transparent;
	border-bottom: none;
	border-top-left-radius: 7px;
	border-top-right-radius: 7px;
	padding: 6px 12px;
	margin-right: 2px;
	min-height: 18px;
}
QTabBar::tab:selected {
	background: ${Surface};
	color: ${Text};
	border-color: ${Border};
}
QTabBar::tab:hover:!selected {
	background: ${Raised};
	color: ${Text};
}
QTabBar::tab:bottom {
	border: 1px solid transparent;
	border-top: none;
	border-radius: 0;
	border-bottom-left-radius: 7px;
	border-bottom-right-radius: 7px;
}
QTabBar::tab:bottom:selected {
	border-color: ${Border};
}
QTabBar::tab:disabled {
	color: ${Text3};
}
/* PhonStyle gives the button a 28 x 18 box (PM_TabCloseIndicatorWidth/Height), of which the margins take 4 px on the
   left and 6 px on the right (away from the tab's edge, against which Qt places the button), leaving an 18 px square
   for the cross and its hover background. The stylesheet's width and height are not used for this button. */
QTabBar::close-button {
	image: url("${assets}/close.svg");
	subcontrol-position: right;
	border-radius: 4px;
	margin-left: 4px;
	margin-right: 6px;
}
QTabBar::close-button:hover {
	image: url("${assets}/close-hover.svg");
	background: ${Raised2};
}

/* ---- Document tabs (the central viewer) ------------------------------------------------------------------------- */

QTabWidget#viewer::tab-bar {
	left: 8px;
}
QTabWidget#viewer QTabBar::tab {
	min-height: 20px;
	padding: 6px 8px 6px 12px;
	margin-top: 6px;
	margin-right: 2px;
	color: ${Text2};
}
QTabWidget#viewer QTabBar::tab:selected {
	background: ${Surface};
	color: ${Text};
	border-color: ${Border};
	font-weight: 500;
}
/* The views' toolbars sit on the same surface as the selected tab, which then merges into its view. */
QTabWidget#viewer QToolBar {
	background: ${Surface};
}

/* The analysis view's result tabs: pills, like the Utilities panel's (after the viewer's rules, which would otherwise
   win). */
QTabWidget#resultTabs::tab-bar {
	left: 10px;
}
QTabWidget#resultTabs > QTabBar::tab {
	background: transparent;
	color: ${Text2};
	border: none;
	border-radius: 6px;
	padding: 4px 12px;
	margin: 8px 2px 8px 0;
	min-height: 18px;
	font-weight: 500;
}
QTabWidget#resultTabs > QTabBar::tab:selected {
	background: ${Raised2};
	color: ${Text};
}
QTabWidget#resultTabs > QTabBar::tab:hover:!selected {
	background: ${Raised};
	color: ${Text};
}
QTabWidget#resultTabs::pane {
	border: none;
	border-top: 1px solid ${Border};
	top: 0;
}

/* A tool button drawn like a push button, beside one (e.g. the "⋯" menu next to Compare). */
QToolButton[framed="true"] {
	background: ${Raised};
	border: 1px solid ${Border};
	border-radius: 7px;
	padding: 5px 7px;
}
QToolButton[framed="true"]:hover {
	background: ${Raised2};
}
QToolButton[framed="true"]::menu-indicator {
	image: none;
	width: 0;
}

/* The analysis view's model builder: a strip on the chrome colour above the results. */
QWidget#modelBuilder {
	background: ${Chrome};
	border-bottom: 1px solid ${Border};
}

/* ---- Dock title bars and the Utilities panel tabs --------------------------------------------------------------- */

QWidget#dockTitleBar {
	background: ${Chrome};
	border-bottom: 1px solid ${Border};
}
QLabel#dockTitle {
	color: ${Text2};
}
QTabBar#toolsTabBar::tab {
	background: transparent;
	color: ${Text2};
	border: none;
	border-radius: 6px;
	padding: 4px 10px;
	margin: 0 2px;
	min-height: 18px;
	font-weight: 500;
}
QTabBar#toolsTabBar::tab:selected {
	background: ${Raised2};
	color: ${Text};
}
QTabBar#toolsTabBar::tab:hover:!selected {
	background: ${Raised};
	color: ${Text};
}

/* Console and Output: logs on the panel's own background, as in the rest of the docks. */
QPlainTextEdit#console, QPlainTextEdit#outputText {
	background: ${Chrome};
	color: ${Text};
	border: none;
	padding: 10px 10px 4px 10px;
	selection-background-color: ${AccentSoft};
	selection-color: ${Text};
}

/* Inspector: value cards, the large glyph of a short label, the label field and section headers. */
QWidget#inspectorCard {
	background: ${Raised};
	border-radius: 7px;
}
QLabel#inspectorGlyph {
	background: ${AccentSoft};
	border: 1px solid ${AccentLine};
	border-radius: 10px;
	color: ${AccentInk};
}
QPlainTextEdit#inspectorLabel, QPlainTextEdit#inspectorText {
	background: ${Lane};
	color: ${Text};
	border: 1px solid ${BorderStrong};
	border-radius: 6px;
	padding: 2px 4px;
	selection-background-color: ${Accent};
	selection-color: ${OnAccent};
}
QPlainTextEdit#inspectorLabel:focus, QPlainTextEdit#inspectorText:focus {
	border-color: ${AccentLine};
}
/* Query editors: sections as cards on the dialog's background, columns without frames, a rule above the buttons. */
QWidget#queryCard, QWidget#settingsCard {
	background: ${Surface};
	border: 1px solid ${Border};
	border-radius: 10px;
}
/* Their check lists (and those of dialogs, #checkList) draw their own border, with padding: at fractional scale factors
   (e.g. 1.7) the list's viewport can otherwise cover lines of the frame that the style draws. */
QListWidget#queryList, QListWidget#checkList {
	border: 1px solid ${BorderStrong};
	border-radius: 6px;
	padding: 2px;
}
QScrollArea#queryColumn, QWidget#queryColumnContent {
	background: transparent;
}
QWidget#queryFooter {
	border-top: 1px solid ${Border};
}
/* Filter bar of the data tables: on the panel colour, a line under it. */
QWidget#filterBar {
	background: ${Chrome};
	border-bottom: 1px solid ${Border};
}
/* An annotation without a sound: the strip in place of the overview, which says so and offers to bind one. A note
   whose Markdown the editor cannot keep: the strip above the page, which says so and offers to edit it anyway. */
QWidget#noSoundBar, QWidget#noteReadOnlyBar {
	background: ${Chrome};
	border-bottom: 1px solid ${Border};
}

/* Research notes: the page, on the view's surface (also the side margins around the column of text). */
QTextEdit#noteEditor {
	background: ${Surface};
	color: ${Text};
	border: none;
}
/* Status strip under the script editor: the caret's position on the left, how the last run ended on the right. */
QWidget#scriptStatus {
	background: ${Chrome};
	border-top: 1px solid ${Border};
}
/* Data tables (dataset and concordance views): lines between rows only, row numbers in the secondary colour. */
QTableView#dataTable::item {
	border: none;
	border-bottom: 1px solid ${Border};
	padding: 0 6px;
}
QTableView#dataTable::item:selected {
	background: ${AccentSoft};
	color: ${Text};
}
QTableView#dataTable QHeaderView::section:vertical {
	background: ${Chrome};
	color: ${Text3};
	font-weight: normal;
	border: none;
	border-right: 1px solid ${Border};
	border-bottom: 1px solid ${Border};
	padding: 0 8px;
}
QTableView#dataTable QTableCornerButton::section {
	background: ${Chrome};
	border: none;
	border-right: 1px solid ${Border};
	border-bottom: 1px solid ${Border};
}
/* Analysis view, left panel: the columns and the model cards on the panel's own background. */
QListWidget#analysisList {
	background: transparent;
}
/* Analysis view, model builder: headings that open a panel (Priors, AR(1) residuals), with a chevron. */
QToolButton[disclosure="true"] {
	color: ${Text2};
	background: transparent;
	border: none;
	padding: 4px 6px 4px 2px;
}
QToolButton[disclosure="true"]:hover, QToolButton[disclosure="true"]:checked {
	color: ${Text};
	background: transparent;
}
/* Analysis view: a tab's choices, as a strip under its toolbar (Post-hoc, Diagnostics), and the residual tests under
   the diagnostic plot. */
QWidget#resultControls {
	background: ${Chrome};
	border: none;
	border-bottom: 1px solid ${Border};
}
QWidget#resultControlsContent {
	background: ${Chrome};
}
QWidget#diagnosticTests {
	border-top: 1px solid ${Border};
}
/* Preferences: pages listed on the left, settings in cards, a rule above the buttons. */
QListWidget#prefsNav {
	background: ${Chrome};
	border: none;
	border-right: 1px solid ${Border};
	padding: 12px 8px;
}
QListWidget#prefsNav::item {
	padding: 0 8px;
	border-radius: 6px;
	color: ${Text2};
}
QListWidget#prefsNav::item:hover {
	background: ${Raised};
	color: ${Text};
}
QListWidget#prefsNav::item:selected {
	background: ${Raised2};
	color: ${Text};
}
QScrollArea#prefsPage, QWidget#prefsPageContent {
	background: transparent;
}
QWidget#prefsFooter {
	border-top: 1px solid ${Border};
}
/* Properties in the inspector's File tab: a list on a raised card, without grid or header. */
QTableWidget#inspectorTable {
	background: ${Raised};
	border: none;
	border-radius: 7px;
	padding: 2px 0;
	selection-background-color: ${AccentSoft};
	selection-color: ${Text};
}
QTableWidget#inspectorTable::item {
	padding: 0 8px;
	border: none;
}
QToolButton[sectionHeader="true"] {
	color: ${Text2};
	background: transparent;
	border: none;
	border-bottom: 1px solid ${Border};
	border-radius: 0;
	padding: 8px 6px;
	text-align: left;
}
QToolButton[sectionHeader="true"]:checked {
	background: transparent;
}
QToolButton[sectionHeader="true"]:hover {
	color: ${Text};
}

/* Command palette (Ctrl+K) and the button that opens it in the menu bar. */
QFrame#commandPalette {
	background: ${Raised};
	border: 1px solid ${BorderStrong};
	border-radius: 10px;
}
QLineEdit#paletteInput {
	background: ${Lane};
	border: 1px solid ${Border};
	border-radius: 7px;
	padding: 6px 8px;
	font-size: 14px;
}
QLineEdit#paletteInput:focus {
	border-color: ${AccentLine};
}
QListWidget#paletteList {
	background: transparent;
	border: none;
}
QPushButton#paletteButton {
	background: ${Raised};
	border: 1px solid ${Border};
	border-radius: 7px;
	padding: 0;
}
QPushButton#paletteButton:hover {
	background: ${Raised2};
}
QLabel#kbd {
	background: ${Raised2};
	color: ${Text2};
	border-radius: 4px;
	padding: 1px 5px;
}

/* Filter field above the project tree. */
QLineEdit#treeFilter {
	background: ${Raised};
	border-color: ${Border};
}

)qss" R"qss(/* ---- Scroll bars and sliders ----------------------------------------------------------------------------------- */

QScrollBar:vertical {
	background: transparent;
	width: 10px;
	margin: 0;
}
QScrollBar:horizontal {
	background: transparent;
	height: 10px;
	margin: 0;
}
QScrollBar::handle:vertical {
	background: ${Raised2};
	min-height: 28px;
	border-radius: 3px;
	margin: 2px;
}
QScrollBar::handle:horizontal {
	background: ${Raised2};
	min-width: 28px;
	border-radius: 3px;
	margin: 2px;
}
QScrollBar::handle:hover {
	background: ${BorderStrong};
}
QScrollBar::add-line, QScrollBar::sub-line {
	width: 0;
	height: 0;
	border: none;
	background: none;
}
QScrollBar::add-page, QScrollBar::sub-page {
	background: none;
}
QAbstractScrollArea::corner {
	background: transparent;
}
QSlider::groove:horizontal {
	height: 4px;
	background: ${Raised2};
	border-radius: 2px;
}
QSlider::sub-page:horizontal {
	background: ${Accent};
	border-radius: 2px;
}
QSlider::handle:horizontal {
	background: ${Text};
	width: 14px;
	height: 14px;
	margin: -5px 0;
	border-radius: 7px;
}
QSlider::groove:vertical {
	width: 4px;
	background: ${Raised2};
	border-radius: 2px;
}
QSlider::add-page:vertical {
	background: ${Accent};
	border-radius: 2px;
}
QSlider::handle:vertical {
	background: ${Text};
	width: 14px;
	height: 14px;
	margin: 0 -5px;
	border-radius: 7px;
}
QSlider::handle:disabled {
	background: ${Text3};
}

/* ---- Group boxes, progress bars, status bar, tooltips ---------------------------------------------------------- */

/* Group boxes: drawn by PhonStyle as a heading above a card (no rule here, or the stylesheet would draw them). */
QProgressBar {
	background: ${Raised};
	color: ${Text};
	border: none;
	border-radius: 4px;
	text-align: center;
}
QProgressBar::chunk {
	background: ${Accent};
	border-radius: 4px;
}
QStatusBar {
	background: ${Chrome};
	color: ${Text2};
	border-top: 1px solid ${Border};
}
QStatusBar::item {
	border: none;
}
QToolTip {
	background: ${Raised2};
	color: ${Text};
	border: 1px solid ${BorderStrong};
	padding: 4px 8px;
}
/* The script editor's call tip (function signatures) and its list of names look like tooltips. */
QLabel#callTip {
	background: ${Raised2};
	color: ${Text};
	border: 1px solid ${BorderStrong};
	padding: 4px 8px;
}
QFrame#completionPopup, QFrame#renameField {
	background: ${Raised2};
	border: 1px solid ${BorderStrong};
}
QFrame#completionPopup QListView {
	background: transparent;
	border: none;
	outline: none;
}
QLabel#completionDescription {
	color: ${Text2};
	border-top: 1px solid ${Border};
	padding: 5px 6px 2px 6px;
}
QLabel#scriptHelpTitle {
	font-weight: 600;
}
QTextBrowser#scriptHelpCard {
	background: transparent;
	border: none;
	color: ${Text};
}

/* ---- Variants selected by dynamic properties ------------------------------------------------------------------- */

/* Text tones, set with Theme::setTone(). */
*[tone="hint"] {
	color: ${Text3};
}
*[tone="success"] {
	color: ${Ok};
}
*[tone="warning"] {
	color: ${Warning};
}
*[tone="error"] {
	color: ${Error};
}
*[tone="emphasis"] {
	color: ${Emphasis};
}
*[italic="true"] {
	font-style: italic;
}
QLabel[sectionLabel="true"] {
	color: ${Text2};
	font-weight: 600;
}

/* Header strip above each view in a split panel (ViewHeader). */
QWidget#viewHeader {
	background: ${Chrome};
	border-bottom: 1px solid ${Border};
}
/* Fixed-size buttons: the usual padding would shrink their icons. */
QWidget#viewHeader QToolButton {
	padding: 0;
}
QLabel#viewHeaderLabel {
	color: ${Text2};
	font-size: 11px;
	font-weight: 600;
}

/* Gutter cell to the left of the overview bar at the top of sound and annotation views. */
QLabel#overviewGutter {
	background: ${Chrome};
	color: ${Text3};
	border-right: 1px solid ${Border};
	border-bottom: 1px solid ${Border};
	padding-left: 8px;
}

/* 1 px separator between two signal views (SoundView::createSeparator). */
QFrame#laneSeparator {
	background: ${Border};
	border: none;
}

/* One-line information strip under a plot (e.g. spectrum view). */
QLabel#infoStrip {
	background: ${Raised};
	color: ${Text2};
	font-size: 11px;
	padding: 3px 8px;
}

/* In-place label editor over an annotation event. */
QTextEdit#inlineLabelEditor {
	background: ${Lane};
	color: ${Text};
	border: 2px solid ${AccentLine};
	border-radius: 6px;
	padding: 4px;
}

/* Start page: rows of actions and recent projects, in cards; the actions' icons on an accent tile. */
QPushButton[startRow="true"] {
	text-align: left;
	padding: 0;
	border: none;
	border-radius: 8px;
	background: transparent;
}
QPushButton[startRow="true"]:hover {
	background: ${Raised};
}
QPushButton[startRow="true"]:pressed {
	background: ${Raised2};
}
QScrollArea#startScroll, QWidget#startPage {
	background: transparent;
}
QLabel#startIcon {
	background: ${AccentSoft};
	border: 1px solid ${AccentLine};
	border-radius: 8px;
}

/* IPA panel: symbol keys and the shaded cells of impossible articulations. */
QPushButton[ipaKey="true"] {
	background: ${Raised};
	color: ${Text};
	border: 1px solid ${Border};
	border-radius: 4px;
	padding: 0;
}
QPushButton[ipaKey="true"]:hover {
	background: ${Accent};
	color: ${OnAccent};
	border-color: ${Accent};
}
QWidget[ipaShade="true"] {
	background: ${Raised2};
	border-radius: 4px;
}

/* Segmented control (theme/segmented_control.cpp): a track holding mutually exclusive segments. */
QWidget#segmented {
	background: ${Raised};
	border: 1px solid ${Border};
	border-radius: 8px;
}
QToolButton[segment="true"] {
	background: transparent;
	color: ${Text2};
	border: none;
	border-radius: 6px;
	padding: 3px 9px;
	font-weight: 500;
}
QToolButton[segment="true"]:hover:!checked {
	background: ${Border};
	color: ${Text};
}
QToolButton[segment="true"]:checked {
	background: ${Raised2};
	color: ${Text};
}
/* A segment that does not apply (e.g. the inspector's Selection tab for a dataset): clearly greyed out. */
QToolButton[segment="true"]:disabled {
	background: transparent;
	color: ${TextDisabled};
}

/* Playback speed in the transport group: the speed in figures, no arrow; tinted when playback is not at normal speed. */
QToolButton#speedButton {
	color: ${Text2};
	border-radius: 7px;
	padding: 0 7px;
}
QToolButton#speedButton::menu-indicator {
	image: none;
	width: 0;
}
QToolButton#speedButton[active="true"] {
	background: ${AccentSoft};
	color: ${AccentInk};
}
QToolButton#speedButton[active="true"]:hover {
	background: ${Raised2};
}

/* Toolbar buttons with a label and a menu (Views, Measure). */
QToolButton[labelled="true"] {
	background: ${Raised};
	border: 1px solid ${Border};
	border-radius: 7px;
	padding: 4px 18px 4px 8px;
	font-weight: 500;
}
QToolButton[labelled="true"]:hover {
	background: ${Raised2};
}
QToolButton[labelled="true"]::menu-indicator {
	image: url("${assets}/chevron-down.svg");
	subcontrol-origin: padding;
	subcontrol-position: center right;
	right: 5px;
	width: 10px;
	height: 10px;
}

/* Panel toggles in the menu bar: usually on, so their checked state stays neutral. */
QToolButton[panelToggle="true"] {
	padding: 4px;
}
QToolButton[panelToggle="true"]:checked {
	background: transparent;
}
QToolButton[panelToggle="true"]:hover {
	background: ${Raised};
}

/* Text toggles (e.g. Filter): a labelled button, accent when on. */
QToolButton[textToggle="true"] {
	background: ${Raised};
	border: 1px solid ${Border};
	border-radius: 7px;
	padding: 4px 10px 4px 8px;
	font-weight: 500;
}
QToolButton[textToggle="true"]:hover {
	background: ${Raised2};
}
QToolButton[textToggle="true"]:checked {
	background: ${AccentSoft};
	border-color: ${AccentLine};
	color: ${AccentInk};
}

/* The toolbar's main command (e.g. Analyze). */
QToolButton[primary="true"] {
	background: ${Accent};
	color: ${OnAccent};
	border: none;
	border-radius: 7px;
	padding: 5px 12px 5px 10px;
	font-weight: 600;
}
QToolButton[primary="true"]:hover {
	background: ${AccentHover};
}
QToolButton[primary="true"]:disabled {
	background: ${Raised2};
	color: ${Text3};
}
/* With a menu, opened by an arrow at its right edge (e.g. Run). */
QToolButton[primary="true"][popupMode="1"] {
	padding-right: 27px;
}
QToolButton[primary="true"]::menu-button {
	border: none;
	border-top-right-radius: 7px;
	border-bottom-right-radius: 7px;
	width: 21px;
}
QToolButton[primary="true"]::menu-button:hover {
	background: ${AccentHover};
}
QToolButton[primary="true"]::menu-arrow {
	image: url("${assets}/chevron-down-on-accent.svg");
	width: 11px;
	height: 11px;
}

/* Counts in toolbars ("148 of 412 rows"). */
QLabel#countChip {
	background: ${Raised};
	color: ${Text2};
	border: 1px solid ${Border};
	border-radius: 12px;
	padding: 2px 10px;
}

/* Small round Play button (concordance view). No margin: it would shrink the painted box below twice the radius,
   and Qt then ignores the radius and paints a square. */
QToolButton#playButtonSmall {
	background: ${Accent};
	border-radius: 15px;
	padding: 0;
}
QToolButton#playButtonSmall:hover {
	background: ${AccentHover};
}

/* Tool buttons that open a menu without showing the small arrow. */
QToolButton[noMenuIndicator="true"]::menu-indicator {
	image: none;
	width: 0;
}

)qss";

} // namespace

QString generateStyleSheet(const ThemeTokens &tokens, const QString &asset_dir)
{
	QString qss = QString::fromUtf8(QSS_TEMPLATE);

	for (int i = 0; i < THEME_ROLE_COUNT; i++)
	{
		auto role = static_cast<ThemeRole>(i);
		QString placeholder = QStringLiteral("${%1}").arg(QLatin1String(themeRoleName(role)));
		qss.replace(placeholder, cssColor(tokens[role]));
	}

	// Derived colours.
	const QColor &accent = tokens[ThemeRole::Accent];
	QColor accent_hover = tokens.dark ? accent.lighter(110) : accent.darker(108);
	qss.replace(QStringLiteral("${AccentHover}"), cssColor(accent_hover));
	QColor text_disabled = tokens[ThemeRole::Text3];
	text_disabled.setAlphaF(0.45f);
	qss.replace(QStringLiteral("${TextDisabled}"), cssColor(text_disabled));
	qss.replace(QStringLiteral("${assets}"), asset_dir);

	Q_ASSERT(!qss.contains(QStringLiteral("${")));

	return qss;
}

} // namespace phonometrica
