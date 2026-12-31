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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The widgets of the analysis view (AnalysisView::setupUi()): model builder, lists of columns and models,    *
 * tabs, and their connections. See analysis_view.hpp.                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <algorithm>
#include <functional>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/analysis_view_internal.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/flow_layout.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/report_view.hpp>
#include <phon/gui/theme/segmented_control.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>
#include <phon/application/settings.hpp>

namespace phonometrica {

// Copy a report as it would be saved (in light colours), at the resolution of the screen.
static void copyReportImage(const ReportView *report)
{
	auto figure = report->figure();
	if (figure.isEmpty()) return;
	figure.dpi = int(std::lround(96 * report->devicePixelRatioF()));
	QApplication::clipboard()->setImage(figureImage(figure));
}

// =====================================================================
// Delegate that draws a small check mark on the right side of list items.
// =====================================================================

// A column: its type ("#" numeric, "Aa" categorical), its name, a detail (number of levels) and a check mark when it
// is in the formula.
class ColumnCheckDelegate : public QStyledItemDelegate
{
public:

	explicit ColumnCheckDelegate(const QIcon &icon, QObject *parent = nullptr)
		: QStyledItemDelegate(parent), m_icon(icon) { }

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QSize size = QStyledItemDelegate::sizeHint(option, index);
		size.setHeight(std::max(size.height(), 28));
		return size;
	}

	void paint(QPainter *painter, const QStyleOptionViewItem &option,
	           const QModelIndex &index) const override
	{
		// Selection and hover backgrounds from the style, without the text.
		QStyleOptionViewItem opt(option);
		initStyleOption(&opt, index);
		const QString name = opt.text;
		opt.text.clear();
		const QWidget *widget = opt.widget;
		(widget ? widget->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

		painter->save();
		painter->setRenderHint(QPainter::Antialiasing);
		const QRect rect = option.rect;
		int x = rect.left() + 6;

		// Type glyph.
		if (index.data(ColumnDetailRole).isValid())
		{
			// The same badge as in the headers of the dataset and concordance views.
			const bool numeric = index.data(ColumnNumericRole).toBool();
			paintTypeBadge(painter, QRectF(x, rect.center().y() - 8.5, 24, 17), numeric);
			x += 32;
		}

		// Check mark at the right when the column is in the formula, then the detail before it.
		int right = rect.right() - 6;
		if (index.data(ColumnInFormulaRole).toBool())
		{
			const int size = 14;
			m_icon.paint(painter, QRect(right - size, rect.top() + (rect.height() - size) / 2, size, size));
			right -= size + 8;
		}
		QString detail = index.data(ColumnDetailRole).toString();
		QFont small = option.font;
		small.setPixelSize(11);
		QFontMetrics sfm(small);
		int detail_w = detail.isEmpty() ? 0 : sfm.horizontalAdvance(detail);
		QFontMetrics fm(option.font);
		int name_w = fm.horizontalAdvance(name);
		if (detail_w > 0 && x + name_w + 12 + detail_w <= right)
		{
			painter->setFont(small);
			painter->setPen(Theme::color(ThemeRole::Text3));
			painter->drawText(QRect(right - detail_w, rect.top(), detail_w, rect.height()), Qt::AlignVCenter | Qt::AlignRight, detail);
			right -= detail_w + 12;
		}
		// Columns used in the formula stand out: their name in semibold (and the check mark above).
		QFont name_font = option.font;
		if (index.data(ColumnInFormulaRole).toBool())
			name_font.setWeight(QFont::DemiBold);
		QFontMetrics nfm(name_font);
		painter->setFont(name_font);
		painter->setPen(Theme::color(ThemeRole::Text));
		painter->drawText(QRect(x, rect.top(), right - x, rect.height()), Qt::AlignVCenter | Qt::AlignLeft,
		                  nfm.elidedText(name, Qt::ElideRight, right - x));
		painter->restore();
	}

private:

	QIcon m_icon;
};

class ModelCardDelegate : public QStyledItemDelegate
{
public:

	ModelCardDelegate(std::function<ModelCardInfo(int)> info, QObject *parent) :
		QStyledItemDelegate(parent), m_info(std::move(info)) { }

	QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
	{
		return {120, 74};  // the card takes the list's width; its texts are elided
	}

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		ModelCardInfo info = m_info(index.row());
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing);
		const bool selected = option.state & QStyle::State_Selected;
		const bool hover = option.state & QStyle::State_MouseOver;
		QRectF card = QRectF(option.rect).adjusted(4.5, 3.5, -4.5, -3.5);
		painter->setPen(QPen(Theme::color(selected ? ThemeRole::BorderStrong : ThemeRole::Border), 1));
		if (selected || hover)
			painter->setBrush(Theme::color(selected ? ThemeRole::Raised2 : ThemeRole::Raised));
		else
			painter->setBrush(Qt::NoBrush);
		painter->drawRoundedRect(card, 8, 8);

		const int x = int(card.left()) + 10, w = int(card.width()) - 20;
		int y = int(card.top()) + 8;
		QFont bold = option.font;
		bold.setWeight(QFont::DemiBold);
		QFontMetrics bfm(bold);
		painter->setFont(bold);
		painter->setPen(Theme::color(ThemeRole::Text));
		QString name = bfm.elidedText(info.name, Qt::ElideRight, w);
		painter->drawText(QRect(x, y, w, bfm.height()), Qt::AlignLeft | Qt::AlignVCenter, name);
		if (!info.added.isEmpty())
		{
			int ax = x + bfm.horizontalAdvance(name) + 8;
			QFont mono = SignalPainter::monoFont(11);
			QFontMetrics mfm(mono);
			painter->setFont(mono);
			painter->setPen(Theme::color(ThemeRole::AccentInk));
			painter->drawText(QRect(ax, y, x + w - ax, bfm.height()), Qt::AlignLeft | Qt::AlignVCenter,
			                  mfm.elidedText(info.added, Qt::ElideRight, x + w - ax));
		}
		y += bfm.height() + 3;
		QFont mono = SignalPainter::monoFont(11);
		QFontMetrics mfm(mono);
		painter->setFont(mono);
		painter->setPen(Theme::color(ThemeRole::Text2));
		painter->drawText(QRect(x, y, w, mfm.height()), Qt::AlignLeft | Qt::AlignVCenter, mfm.elidedText(info.formula, Qt::ElideRight, w));
		y += mfm.height() + 3;
		QFont small = option.font;
		small.setPixelSize(11);
		QFontMetrics sfm(small);
		painter->setFont(small);
		painter->setPen(Theme::color(ThemeRole::Text3));
		painter->drawText(QRect(x, y, w, sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, sfm.elidedText(info.meta, Qt::ElideRight, w));
		painter->restore();
	}

private:

	std::function<ModelCardInfo(int)> m_info;
};

// =====================================================================
// UI setup
// =====================================================================

void AnalysisView::setupUi()
{
	auto *main_layout = new QVBoxLayout(this);
	main_layout->setContentsMargins(0, 0, 0, 0);
	main_layout->setSpacing(0);

	// ── Model builder ───────────────────────────────────────────────
	// A strip on the chrome colour above the results (QWidget#modelBuilder): the formula and the fitting choices, each
	// with a small caption above it, then the priors and AR(1) panels when they apply.

	// The view's toolbar (like every view's) holds what concerns the whole analysis: save it, export it to R, help.
	// What concerns a result is next to it (Copy and Save as in the Summary and Comparison tabs), and what concerns a
	// model is in the "⋯" menu of the Models list.
	auto *view_toolbar = new QToolBar;
	ToolbarKit::setupViewToolbar(view_toolbar);
	auto *save_action = view_toolbar->addAction(Theme::icon(QStringLiteral(":/icons/save.svg")), tr("Save analysis"));
	CommandRegistry::setToolTip(save_action, tr("Save analysis"), "view.save");
	connect(save_action, &QAction::triggered, this, [this]() { save(); });
	ToolbarKit::addGap(view_toolbar);
	m_export_r_action = new QAction(Theme::icon(QStringLiteral(":/icons/external-link.svg")), tr("Export to R…"), this);
	bindCommand(m_export_r_action, "analysis.export_to_r");
	m_export_r_action->setEnabled(false);
	ToolbarKit::addTextToggle(view_toolbar, m_export_r_action);
	ToolbarKit::addSpacer(view_toolbar);
	auto *help_action = view_toolbar->addAction(Theme::icon(QStringLiteral(":/icons/circle-help.svg")), tr("Help"));
	help_action->setToolTip(tr("Open documentation for the Analysis view"));
	connect(help_action, &QAction::triggered, this, [this]() {
		// The plots of the data have a page of their own.
		if (m_right_tabs->currentWidget() == m_eda_tab)
			HelpBrowser::showPage(QStringLiteral("statistics/explore"), this);
		else
			HelpBrowser::showPage(QStringLiteral("statistics/index"), this);
	});
	main_layout->addWidget(view_toolbar);

	m_add_to_data_action = new QAction(Theme::icon(QStringLiteral(":/icons/import-columns.svg")), tr("Add to data…"), this);
	bindCommand(m_add_to_data_action, "analysis.add_to_data");
	m_add_to_data_action->setToolTip(tr("Append fitted values, residuals, or scaled residuals from the selected model "
	                                    "as new columns on the source data"));
	m_add_to_data_action->setEnabled(false);

	// Copy ▾ and Save as ▾ for a result: the summary of the selected model, or the comparison.
	auto add_output_menus = [this](QToolBar *bar, bool summary) {
		auto report = [this, summary]() { return summary ? m_summary_report : m_comparison_report; };
		auto text = [this, summary]() { return summary ? m_summary->toPlainText() : m_comparison_text->toPlainText(); };

		auto *copy_menu = new QMenu(this);
		auto *copy_text = copy_menu->addAction(Theme::icon(QStringLiteral(":/icons/file-text.svg")), tr("As text"));
		auto *copy_image = copy_menu->addAction(Theme::icon(QStringLiteral(":/icons/layers.svg")), tr("As image"));
		connect(copy_text, &QAction::triggered, this, [text]() {
			QString t = text();
			if (!t.isEmpty()) QApplication::clipboard()->setText(t);
		});
		connect(copy_image, &QAction::triggered, this, [this, report]() {
			copyReportImage(report());
		});
		ToolbarKit::addMenuButton(bar, QStringLiteral(":/icons/clipboard-copy.svg"), tr("Copy"),
		                          summary ? tr("Copy the summary of the selected model") : tr("Copy the comparison"), copy_menu);

		auto *save_menu = new QMenu(this);
		auto *save_text = save_menu->addAction(Theme::icon(QStringLiteral(":/icons/file-text.svg")), tr("As text…"));
		QAction *save_latex = summary ? save_menu->addAction(Theme::icon(QStringLiteral(":/icons/tex.svg")), tr("As LaTeX table…")) : nullptr;
		save_menu->addSeparator();
		addSaveFigureActions(save_menu, this, summary ? tr("Save summary") : tr("Save comparison"),
		                     summary ? QStringLiteral("summary") : QStringLiteral("comparison"),
		                     [report]() { return report()->figure(); });
		if (summary)
		{
			connect(save_text, &QAction::triggered, this, &AnalysisView::onSaveSummaryText);
			connect(save_latex, &QAction::triggered, this, &AnalysisView::onSaveSummaryLatex);
		}
		else
		{
			connect(save_text, &QAction::triggered, this, [this, text]() {
				QString t = text();
				if (t.isEmpty()) return;
				QString path = getSaveFileName(this, tr("Save comparison"), tr("Text file (*.txt)"));
				if (path.isEmpty()) return;
				saveTextFile(this, tr("Save comparison"), path, t.toUtf8());
			});
		}
		ToolbarKit::addMenuButton(bar, QStringLiteral(":/icons/save.svg"), tr("Save as"),
		                          summary ? tr("Save the summary of the selected model to a file") : tr("Save the comparison to a file"),
		                          save_menu);

		for (auto *menu : {copy_menu, save_menu})
		{
			connect(menu, &QMenu::aboutToShow, this, [menu, text]() {
				bool available = !text().isEmpty();
				for (auto *action : menu->actions()) action->setEnabled(available);
			});
		}
	};

	auto *builder = new QWidget;
	builder->setObjectName(QStringLiteral("modelBuilder"));
	builder->setAttribute(Qt::WA_StyledBackground, true);
	auto *builder_layout = new QVBoxLayout(builder);
	builder_layout->setContentsMargins(16, 12, 16, 12);
	builder_layout->setSpacing(8);
	main_layout->addWidget(builder);

	auto *top_bar = new QHBoxLayout;
	top_bar->setSpacing(12);

	// A field with its caption above it.
	auto captioned = [](const QString &caption, QWidget *field) {
		auto *box = new QWidget;
		auto *layout = new QVBoxLayout(box);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(5);
		auto *label = new QLabel(caption);
		Theme::makeSectionLabel(label);
		label->setBuddy(field);
		layout->addWidget(label);
		layout->addWidget(field);
		return box;
	};

	m_formula_edit = new QLineEdit;
	m_formula_edit->setObjectName(QStringLiteral("fitFormula"));   // object names: for tools/test_long_fit_notice.cpp
	m_formula_edit->setPlaceholderText(tr("e.g. F1 ~ vowel + context"));
	m_formula_edit->setClearButtonEnabled(true);
	m_formula_edit->setFont(SignalPainter::monoFont(13));
	top_bar->addWidget(captioned(tr("Formula"), m_formula_edit), 1);

	m_family_combo = new QComboBox;
	m_family_combo->setObjectName(QStringLiteral("fitFamily"));
	m_family_combo->addItem(tr("Continuous"), QStringLiteral("gaussian"));
	m_family_combo->addItem(tr("Continuous (robust)"), QStringLiteral("student"));
	m_family_combo->addItem(tr("Binary"), QStringLiteral("binomial"));
	m_family_combo->addItem(tr("Count"), QStringLiteral("poisson"));
	m_family_combo->addItem(tr("Overdispersed count"), QStringLiteral("negbin"));
	m_family_combo->addItem(tr("Proportion"), QStringLiteral("beta"));
	m_family_combo->setItemData(0, tr("Gaussian family, identity link — for continuous measurements (F1, duration, VOT…)"), Qt::ToolTipRole);
	m_family_combo->setItemData(1, tr("Student t family, identity link — robust regression for continuous measurements that downweights extreme values"), Qt::ToolTipRole);
	m_family_combo->setItemData(2, tr("Binomial family, logit link — for binary outcomes (present/absent, correct/incorrect)"), Qt::ToolTipRole);
	m_family_combo->setItemData(3, tr("Poisson family, log link — for count data (number of occurrences)"), Qt::ToolTipRole);
	m_family_combo->setItemData(4, tr("Negative binomial family, log link — for count data with extra variability"), Qt::ToolTipRole);
	m_family_combo->setItemData(5, tr("Beta family, logit link — for proportions strictly between 0 and 1"), Qt::ToolTipRole);
	m_family_combo->setCurrentIndex(0);
	top_bar->addWidget(captioned(tr("Outcome"), m_family_combo));

	m_estimation_combo = new QComboBox;
	m_estimation_combo->setObjectName(QStringLiteral("fitEstimation"));
	m_estimation_combo->addItem(tr("Frequentist"), QStringLiteral("frequentist"));
	m_estimation_combo->addItem(tr("Bayesian"), QStringLiteral("bayesian"));
	m_estimation_combo->setItemData(0, tr("Maximum likelihood estimation with Wald-based p-values"), Qt::ToolTipRole);
	m_estimation_combo->setItemData(1, tr("Approximate Bayesian inference with weakly\n"
	                                      "informative default priors. Reports posterior\n"
	                                      "means, credible intervals, and probability\n"
	                                      "of direction (pd)."), Qt::ToolTipRole);

	// Default to the estimation method from global settings.
	int est_idx = 0; // frequentist
	try {
		auto s = Settings::get_string("statistics", "estimation");
		if (s == "bayesian") est_idx = 1;
	} catch (...) {}
	m_estimation_combo->setCurrentIndex(est_idx);

	// Shown as a segmented control; the (hidden) combo box keeps the state the rest of the view reads and sets.
	auto *estimation = new SegmentedControl;
	estimation->addSegment(QIcon(), tr("Frequentist"), m_estimation_combo->itemData(0, Qt::ToolTipRole).toString());
	estimation->addSegment(QIcon(), tr("Bayesian"), m_estimation_combo->itemData(1, Qt::ToolTipRole).toString());
	estimation->setCurrentIndex(est_idx);
	connect(estimation, &SegmentedControl::currentIndexChanged, m_estimation_combo, &QComboBox::setCurrentIndex);
	connect(m_estimation_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), estimation,
	        [estimation](int index) { estimation->setCurrentIndex(index); });
	m_estimation_combo->setVisible(false);
	auto *estimation_box = captioned(tr("Estimation"), estimation);
	estimation_box->layout()->addWidget(m_estimation_combo);
	top_bar->addWidget(estimation_box);

	m_fit_button = new QPushButton(Theme::icon(QStringLiteral(":/icons/play-filled.svg"), ThemeRole::OnAccent), tr("Fit"));
	m_fit_button->setObjectName(QStringLiteral("fitButton"));
	m_fit_button->setDefault(true);
	m_fit_button->setToolTip(tr("Fit the model of the formula"));
	top_bar->addWidget(m_fit_button, 0, Qt::AlignBottom);

	// ── Fitting options popup ────────────────────────────────────
	m_options_button = new QToolButton;
	m_options_button->setIcon(Theme::icon(QStringLiteral(":/icons/settings.svg")));
	m_options_button->setFixedSize(30, 30);
	m_options_button->setIconSize(QSize(16, 16));
	m_options_button->setToolTip(tr("Fitting options"));
	m_options_button->setAutoRaise(true);
	m_options_button->setPopupMode(QToolButton::InstantPopup);

	auto *options_menu = new QMenu(m_options_button);
	auto *options_action = new QWidgetAction(options_menu);
	auto *options_widget = new QWidget;
	auto *options_outer = new QVBoxLayout(options_widget);
	options_outer->setContentsMargins(14, 12, 14, 14);
	options_outer->setSpacing(10);
	auto *options_title = new QLabel(tr("Fitting options"));
	Theme::makeSectionLabel(options_title);
	options_outer->addWidget(options_title);
	auto *options_form = new QFormLayout;
	options_form->setContentsMargins(0, 0, 0, 0);
	options_form->setHorizontalSpacing(14);
	options_form->setVerticalSpacing(8);
	options_form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	options_outer->addLayout(options_form);
	// Labels of the options, in the secondary text colour.
	auto optionLabel = [](const QString &text) {
		auto *label = new QLabel(text);
		Theme::setTone(label, TextTone::Hint);
		return label;
	};

	m_default_est_combo = new QComboBox;
	m_default_est_combo->addItem(tr("Frequentist"), QStringLiteral("frequentist"));
	m_default_est_combo->addItem(tr("Bayesian"), QStringLiteral("bayesian"));
	{
		int idx = 0;
		try {
			auto s = Settings::get_string("statistics", "estimation");
			if (s == "bayesian") idx = 1;
		} catch (...) {}
		m_default_est_combo->setCurrentIndex(idx);
	}
	m_default_est_combo->setToolTip(tr("Estimation selected when an analysis is opened (also in the Preferences)"));
	options_form->addRow(optionLabel(tr("Default estimation")), m_default_est_combo);

	m_max_iter_spin = new QSpinBox;
	m_max_iter_spin->setRange(10, 10000);
	{
		int val = 200;
		try { val = Settings::get_int("statistics", "max_iterations"); } catch (...) {}
		m_max_iter_spin->setValue(val);
	}
	m_max_iter_spin->setToolTip(tr("Maximum number of optimizer iterations for iterative models\n"
	                                "(GLMs, mixed models, GAMs). Has no effect on OLS."));
	options_form->addRow(optionLabel(tr("Maximum iterations")), m_max_iter_spin);

	// ── Estimation method (ML / REML) for Gaussian LMMs ─────────
	//
	// REML is an opt-in alternative to ML for Gaussian linear mixed
	// models. It applies only when the family is Gaussian AND the
	// formula contains at least one random-effects term. The row is
	// kept in the layout at all times but disabled when N/A, so the
	// dialog doesn't jitter as the user changes family/formula.
	//
	// Visible item labels are spelled out in full ("Maximum
	// likelihood", "Restricted maximum likelihood") rather than using
	// ML/REML abbreviations, which were judged cryptic for users
	// unfamiliar with the literature.
	//
	// Default (audit A3a-F4, A4-F4): restricted maximum likelihood for
	// Gaussian LMMs, as lme4 and lmerTest; REML for GAMs too (GCV/UBRE,
	// mgcv's default, on request; for a GAM the first item is GCV). The default
	// is set whenever the row starts to apply to another kind of model (see
	// updateMethodVisibility); a choice made by the user stands until then.
	// It is not persisted across sessions: refits of existing models read
	// the method from the model itself (Analysis::refit), not from this
	// combo.
	m_method_combo = new QComboBox;
	m_method_combo->addItem(tr("Maximum likelihood"), QStringLiteral("ML"));
	m_method_combo->addItem(tr("Restricted maximum likelihood"), QStringLiteral("REML"));
	// The tooltips and the default selection are set by updateMethodVisibility.
	m_method_label = optionLabel(tr("Method"));
	m_method_label->setToolTip(tr("Estimation method of Gaussian linear mixed models, and smoothing parameter "
	                              "selection of GAMs"));
	options_form->addRow(m_method_label, m_method_combo);

	// No currentIndexChanged connect: the choice is read directly from
	// the combo at fit time (see onFit) and is not persisted.

	// ── Quadrature of the likelihood (non-Gaussian mixed models) ────
	//
	// The likelihood of a frequentist binomial, Poisson or negative binomial
	// mixed model by adaptive Gauss–Hermite quadrature with this number of
	// nodes (the "quadrature" option of fit(), lme4's nAGQ) instead of the
	// Laplace approximation, which is the rule with one node. For models with
	// one random term that has a single effect per group: the engine refuses
	// the others, with the reason. Not persisted, as the method: a refit
	// reads the number of nodes from the model itself.
	m_quadrature_spin = new QSpinBox;
	m_quadrature_spin->setObjectName(QStringLiteral("fitQuadrature"));   // for tools/test_model_comparison.cpp
	m_quadrature_spin->setRange(1, 101);
	m_quadrature_spin->setValue(1);
	m_quadrature_spin->setSpecialValueText(tr("None (Laplace)"));
	m_quadrature_label = optionLabel(tr("Quadrature nodes"));
	options_form->addRow(m_quadrature_label, m_quadrature_spin);

	options_action->setDefaultWidget(options_widget);
	options_menu->addAction(options_action);
	m_options_button->setMenu(options_menu);

	connect(m_default_est_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
		String val = (idx == 1) ? "bayesian" : "frequentist";
		Settings::set_value("statistics", "estimation", std::move(val));
		m_estimation_combo->setCurrentIndex(idx);
	});

	connect(m_max_iter_spin, QOverload<int>::of(&QSpinBox::valueChanged), this, [](int val) {
		Settings::set_value("statistics", "max_iterations", intptr_t(val));
	});

	top_bar->addWidget(m_options_button, 0, Qt::AlignBottom);


	builder_layout->addLayout(top_bar);

	// ── Bayesian prior panel (collapsible, hidden by default) ───

	auto *prior_header = new QHBoxLayout;
	prior_header->setSpacing(4);

	// A heading that opens and closes the panel below it, with a chevron (as the sections of the inspector).
	auto makeDisclosure = [](const QString &text) {
		auto *button = new QToolButton;
		button->setProperty("disclosure", true);
		button->setCheckable(true);
		button->setChecked(false);
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		button->setIcon(Theme::icon(QStringLiteral(":/icons/chevron-right.svg")));
		button->setIconSize(QSize(12, 12));
		button->setText(text);
		button->setFont(SignalPainter::labelFont());
		button->setCursor(Qt::PointingHandCursor);
		QObject::connect(button, &QToolButton::toggled, button, [button](bool open) {
			button->setIcon(Theme::icon(open ? QStringLiteral(":/icons/chevron-down.svg")
			                                 : QStringLiteral(":/icons/chevron-right.svg")));
		});
		return button;
	};
	m_prior_toggle = makeDisclosure(tr("Priors"));
	m_prior_toggle->setToolTip(tr("Show or hide prior customization"));
	prior_header->addWidget(m_prior_toggle);

	m_prior_defaults_label = new QLabel;
	Theme::setTone(m_prior_defaults_label, TextTone::Hint, true);
	prior_header->addWidget(m_prior_defaults_label, 1);

	auto *prior_header_widget = new QWidget;
	prior_header_widget->setLayout(prior_header);
	prior_header_widget->setVisible(false);
	builder_layout->addWidget(prior_header_widget);

	m_prior_panel = new QWidget;
	m_prior_panel->setObjectName(QStringLiteral("settingsCard"));
	m_prior_panel->setAttribute(Qt::WA_StyledBackground, true);
	m_prior_panel->setVisible(false);
	auto *prior_grid = new QGridLayout(m_prior_panel);
	prior_grid->setContentsMargins(14, 10, 14, 10);
	prior_grid->setHorizontalSpacing(10);
	prior_grid->setVerticalSpacing(8);
	// Row names and the names of the parameters, in the secondary text colour.
	auto hint = [](const QString &text, bool right = false) {
		auto *label = new QLabel(text);
		Theme::setTone(label, TextTone::Hint);
		if (right) label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		return label;
	};

	// ── Row 0: Slopes (the intercept keeps its automatic prior) ──
	int row = 0;
	auto *fixed_label = hint(tr("Slopes"));
	prior_grid->addWidget(fixed_label, row, 0);

	m_prior_fixed_auto = new QCheckBox(tr("Auto"));
	m_prior_fixed_auto->setChecked(true);
	m_prior_fixed_auto->setToolTip(tr("When checked, the priors of the slopes are scaled from the data at fit time:\n"
	                                   "N(0, s / sd(x)) for a numeric predictor x, N(0, s) for the levels of a factor,\n"
	                                   "with s = 2.5 \u00d7 sd(y), or max(2.5, 2.5 \u00d7 sd(y)) on the logit or log scale.\n"
	                                   "When unchecked, every slope gets the prior on the right, as given.\n"
	                                   "The intercept always gets N(mean of y, s) at the mean of the predictors."));
	prior_grid->addWidget(m_prior_fixed_auto, row, 1);

	auto *fixed_detail = new QWidget;
	auto *fixed_hl = new QHBoxLayout(fixed_detail);
	fixed_hl->setContentsMargins(0, 0, 0, 0);
	fixed_hl->setSpacing(6);
	fixed_hl->addWidget(new QLabel(tr("Normal")));
	fixed_hl->addSpacing(4);
	fixed_hl->addWidget(hint(tr("mean")));
	m_prior_fixed_mean = new QDoubleSpinBox;
	m_prior_fixed_mean->setRange(-1e6, 1e6);
	m_prior_fixed_mean->setValue(0.0);
	m_prior_fixed_mean->setDecimals(2);
	m_prior_fixed_mean->setToolTip(tr("Prior mean of every slope"));
	fixed_hl->addWidget(m_prior_fixed_mean);
	fixed_hl->addSpacing(4);
	fixed_hl->addWidget(hint(tr("SD")));
	m_prior_fixed_sd = new QDoubleSpinBox;
	m_prior_fixed_sd->setRange(0.01, 1e6);
	m_prior_fixed_sd->setValue(10.0);
	m_prior_fixed_sd->setDecimals(2);
	m_prior_fixed_sd->setToolTip(tr("Prior standard deviation of every slope, in the units of the coefficients"));
	fixed_hl->addWidget(m_prior_fixed_sd);
	fixed_hl->addStretch();
	fixed_detail->setEnabled(false); // auto is on by default
	prior_grid->addWidget(fixed_detail, row, 2);

	// ── Row 1: Variance components ──
	row = 1;
	auto *var_label = hint(tr("Variance components"));
	prior_grid->addWidget(var_label, row, 0);

	m_prior_variance_auto = new QCheckBox(tr("Auto"));
	m_prior_variance_auto->setChecked(true);
	m_prior_variance_auto->setToolTip(tr("When checked, the scale parameter is set from the data at fit time:\n"
	                                      "PC(u = s, \u03b1 = 0.05) for random intercepts and smooths, PC(u = s / sd(x), \u03b1 = 0.05)\n"
	                                      "for a random slope of a numeric predictor x (s as for the slopes).\n"
	                                      "For the smooths of a binomial GAM: PC(u = 2.5, \u03b1 = 0.05)."));
	prior_grid->addWidget(m_prior_variance_auto, row, 1);

	auto *var_detail = new QWidget;
	auto *var_hl = new QHBoxLayout(var_detail);
	var_hl->setContentsMargins(0, 0, 0, 0);
	var_hl->setSpacing(6);
	m_prior_variance_type = new QComboBox;
	m_prior_variance_type->addItem(tr("PC"), QStringLiteral("pc"));
	m_prior_variance_type->addItem(tr("Half-Cauchy"), QStringLiteral("halfcauchy"));
	m_prior_variance_type->addItem(tr("Half-Normal"), QStringLiteral("halfnormal"));
	m_prior_variance_type->setToolTip(tr("Prior family for random-effect standard deviations"));
	var_hl->addWidget(m_prior_variance_type);
	var_hl->addSpacing(4);
	var_hl->addWidget(hint(tr("scale")));
	m_prior_variance_scale = new QDoubleSpinBox;
	m_prior_variance_scale->setRange(0.01, 1e6);
	m_prior_variance_scale->setValue(1.0);
	m_prior_variance_scale->setDecimals(2);
	m_prior_variance_scale->setToolTip(tr("Scale parameter (u for PC prior, scale for Half-Cauchy/Half-Normal)"));
	var_hl->addWidget(m_prior_variance_scale);
	m_prior_variance_alpha_label = hint(tr("\u03b1"));
	var_hl->addWidget(m_prior_variance_alpha_label);
	m_prior_variance_alpha = new QDoubleSpinBox;
	m_prior_variance_alpha->setRange(0.001, 0.5);
	m_prior_variance_alpha->setValue(0.05);
	m_prior_variance_alpha->setDecimals(3);
	m_prior_variance_alpha->setSingleStep(0.01);
	m_prior_variance_alpha->setToolTip(tr("Tail probability \u03b1 for the PC prior: P(\u03c3 > u) = \u03b1.\n"
	                                      "Smaller \u03b1 tightens the prior toward \u03c3 = 0; larger \u03b1 makes it more diffuse.\n"
	                                      "Convention (Simpson et al. 2017, INLA): \u03b1 = 0.05."));
	var_hl->addWidget(m_prior_variance_alpha);
	var_hl->addStretch();
	var_detail->setEnabled(false); // auto is on by default
	prior_grid->addWidget(var_detail, row, 2);

	// ── Row 2: Residual SD (Gaussian only) ──
	row = 2;
	auto *res_label = hint(tr("Residual SD"));
	prior_grid->addWidget(res_label, row, 0);

	m_prior_residual_auto = new QCheckBox(tr("Auto"));
	m_prior_residual_auto->setChecked(true);
	m_prior_residual_auto->setToolTip(tr("When checked, the scale parameter is set from the data at fit time:\n"
	                                      "PC(u = 2.5 \u00d7 sd(y), \u03b1 = 0.05). It is also the prior of the scale of a Student t."));
	prior_grid->addWidget(m_prior_residual_auto, row, 1);

	auto *res_detail = new QWidget;
	auto *res_hl = new QHBoxLayout(res_detail);
	res_hl->setContentsMargins(0, 0, 0, 0);
	res_hl->setSpacing(6);
	m_prior_residual_type = new QComboBox;
	m_prior_residual_type->addItem(tr("PC"), QStringLiteral("pc"));
	m_prior_residual_type->addItem(tr("Half-Cauchy"), QStringLiteral("halfcauchy"));
	m_prior_residual_type->addItem(tr("Half-Normal"), QStringLiteral("halfnormal"));
	m_prior_residual_type->setToolTip(tr("Prior family for the residual standard deviation"));
	res_hl->addWidget(m_prior_residual_type);
	res_hl->addSpacing(4);
	res_hl->addWidget(hint(tr("scale")));
	m_prior_residual_scale = new QDoubleSpinBox;
	m_prior_residual_scale->setRange(0.01, 1e6);
	m_prior_residual_scale->setValue(1.0);
	m_prior_residual_scale->setDecimals(2);
	m_prior_residual_scale->setToolTip(tr("Scale parameter for the residual SD prior"));
	res_hl->addWidget(m_prior_residual_scale);
	m_prior_residual_alpha_label = hint(tr("\u03b1"));
	res_hl->addWidget(m_prior_residual_alpha_label);
	m_prior_residual_alpha = new QDoubleSpinBox;
	m_prior_residual_alpha->setRange(0.001, 0.5);
	m_prior_residual_alpha->setValue(0.05);
	m_prior_residual_alpha->setDecimals(3);
	m_prior_residual_alpha->setSingleStep(0.01);
	m_prior_residual_alpha->setToolTip(tr("Tail probability \u03b1 for the PC prior: P(\u03c3 > u) = \u03b1.\n"
	                                      "Smaller \u03b1 tightens the prior toward \u03c3 = 0; larger \u03b1 makes it more diffuse.\n"
	                                      "Convention (Simpson et al. 2017, INLA): \u03b1 = 0.05."));
	res_hl->addWidget(m_prior_residual_alpha);
	res_hl->addStretch();
	res_detail->setEnabled(false); // auto is on by default
	prior_grid->addWidget(res_detail, row, 2);

	// Track all residual row widgets for visibility toggling.
	m_prior_residual_widgets = { res_label, m_prior_residual_auto, res_detail };

	// ── Row 3: Reset button ──
	row = 3;
	m_prior_reset_button = new QPushButton(tr("Reset to defaults"));
	m_prior_reset_button->setToolTip(tr("Restore all priors to their default weakly informative values"));
	prior_grid->addWidget(m_prior_reset_button, row, 0, 1, 2, Qt::AlignLeft);

	// Column stretch: let column 2 (details) expand.
	prior_grid->setColumnStretch(2, 1);

	builder_layout->addWidget(m_prior_panel);

	// ── AR(1) residuals panel (collapsible, Gaussian GAMs only) ──
	//
	// mgcv's bam(..., rho, AR.start): within each series the residuals follow
	// an AR(1) process with coefficient ρ. Series are rows in data order, a
	// new one starting at each change of the series column (or where a
	// logical start column is TRUE), optionally sorted by a time column first;
	// with no column, the matches of a long-format concordance. Like the
	// Priors panel, it describes the model to fit, so it sits under the
	// formula and appears only when it applies: a formula with an s() term,
	// the Gaussian family and frequentist estimation (see arApplicable). The
	// values are used for each new fit and are not persisted; refits read
	// them from the model.
	auto *ar_header = new QHBoxLayout;
	ar_header->setSpacing(4);
	m_ar_toggle = makeDisclosure(tr("AR(1) residuals"));
	m_ar_toggle->setToolTip(tr("Show or hide the autocorrelation settings of the residuals (time series such as\n"
	                            "formant or f0 trajectories)"));
	ar_header->addWidget(m_ar_toggle);
	m_ar_summary_label = new QLabel;
	Theme::setTone(m_ar_summary_label, TextTone::Hint, true);
	ar_header->addWidget(m_ar_summary_label, 1);
	m_ar_header = new QWidget;
	m_ar_header->setLayout(ar_header);
	m_ar_header->setVisible(false);
	builder_layout->addWidget(m_ar_header);

	m_ar_panel = new QWidget;
	m_ar_panel->setObjectName(QStringLiteral("settingsCard"));
	m_ar_panel->setAttribute(Qt::WA_StyledBackground, true);
	m_ar_panel->setVisible(false);
	auto *ar_grid = new QGridLayout(m_ar_panel);
	ar_grid->setContentsMargins(14, 10, 14, 10);
	ar_grid->setHorizontalSpacing(10);
	ar_grid->setVerticalSpacing(8);

	m_ar_mode_combo = new QComboBox;
	m_ar_mode_combo->addItem(tr("None"), QStringLiteral("none"));
	m_ar_mode_combo->addItem(tr("Fixed rho"), QStringLiteral("fixed"));
	m_ar_mode_combo->addItem(tr("Estimate rho (profile REML)"), QStringLiteral("auto"));
	m_ar_mode_combo->setToolTip(tr("AR(1) autocorrelation of the residuals within each series, as mgcv's\n"
	                                "bam(..., rho, AR.start). Use it for time series such as formant or f0\n"
	                                "trajectories: without it, smooth-term p-values are anti-conservative.\n"
	                                "\"Estimate\" picks the rho that maximizes the restricted likelihood."));
	m_ar_rho_spin = new QDoubleSpinBox;
	m_ar_rho_spin->setRange(-0.99, 0.99);
	m_ar_rho_spin->setDecimals(3);
	m_ar_rho_spin->setSingleStep(0.05);
	m_ar_rho_spin->setValue(0.5);
	m_ar_rho_spin->setToolTip(tr("AR(1) coefficient rho, strictly between -1 and 1. A common starting value is\n"
	                              "the lag-1 autocorrelation of the residuals of the model fitted without AR(1)\n"
	                              "(see the Residual ACF plot in the Diagnostics tab)."));
	m_ar_series_combo = new QComboBox;
	m_ar_series_combo->setToolTip(tr("Column identifying the series (e.g. a token id): a new series starts at each change\n"
	                                  "of value, in data order. With no column, each match of a concordance in long format\n"
	                                  "is a series (one trajectory per match); for other data, all the rows form one series."));
	m_ar_start_check = new QCheckBox(tr("Column marks series starts (TRUE/FALSE)"));
	m_ar_start_check->setToolTip(tr("Read the series column as mgcv's AR.start: TRUE (or 1) on the first row of each series."));
	m_ar_time_combo = new QComboBox;
	m_ar_time_combo->setToolTip(tr("Optional: sort the rows by series and by this column before fitting.\n"
	                                "Without it, the data order is used, as in mgcv."));

	auto right_label = [](const QString &text) {
		auto *l = new QLabel(text);
		Theme::setTone(l, TextTone::Hint);
		return l;
	};
	ar_grid->addWidget(right_label(tr("Residuals")), 0, 0);
	ar_grid->addWidget(m_ar_mode_combo, 0, 1);
	ar_grid->addWidget(right_label(tr("Rho")), 0, 2);
	ar_grid->addWidget(m_ar_rho_spin, 0, 3);
	ar_grid->addWidget(right_label(tr("Series column")), 1, 0);
	ar_grid->addWidget(m_ar_series_combo, 1, 1);
	ar_grid->addWidget(m_ar_start_check, 1, 2, 1, 2);
	ar_grid->addWidget(right_label(tr("Time column")), 2, 0);
	ar_grid->addWidget(m_ar_time_combo, 2, 1);
	ar_grid->setColumnStretch(4, 1);
	builder_layout->addWidget(m_ar_panel);

	connect(m_ar_toggle, &QToolButton::toggled, this, [this](bool checked) {
		if (checked) refreshArColumns();
		m_ar_panel->setVisible(checked);
	});
	connect(m_ar_mode_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateArVisibility(); });
	connect(m_ar_rho_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updateArVisibility(); });
	connect(m_ar_start_check, &QCheckBox::toggled, this, [this](bool) { updateArVisibility(); });
	connect(m_ar_series_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateArVisibility(); });
	connect(m_ar_time_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateArVisibility(); });

	// Prior panel connections
	connect(m_prior_toggle, &QToolButton::toggled, this, [this](bool checked) {
		m_prior_panel->setVisible(checked);
	});
	connect(m_estimation_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, prior_header_widget](int idx) {
		bool bayesian = (idx == 1);
		prior_header_widget->setVisible(bayesian);
		if (!bayesian) {
			m_prior_toggle->setChecked(false);
			m_prior_panel->setVisible(false);
		}
		updatePriorDefaultsLabel();
		updateArVisibility();
		updateQuadratureVisibility();
	});
	connect(m_family_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
		updatePriorResidualVisibility();
		updatePriorDefaultsLabel();
		updateMethodVisibility();
		updateArVisibility();
	});
	connect(m_prior_reset_button, &QPushButton::clicked, this, &AnalysisView::resetPriorPanel);

	// Auto checkbox toggling: enable/disable the detail widgets.
	connect(m_prior_fixed_auto, &QCheckBox::toggled, this, [this, fixed_detail](bool checked) {
		fixed_detail->setEnabled(!checked);
		updatePriorDefaultsLabel();
	});
	connect(m_prior_variance_auto, &QCheckBox::toggled, this, [this, var_detail](bool checked) {
		var_detail->setEnabled(!checked);
		updatePriorDefaultsLabel();
	});
	connect(m_prior_residual_auto, &QCheckBox::toggled, this, [this, res_detail](bool checked) {
		res_detail->setEnabled(!checked);
		updatePriorDefaultsLabel();
	});

	// Update the summary label when any value changes.
	connect(m_prior_fixed_mean, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePriorDefaultsLabel(); });
	connect(m_prior_fixed_sd, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePriorDefaultsLabel(); });
	connect(m_prior_variance_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updatePriorPcAlphaVisibility(); updatePriorDefaultsLabel(); });
	connect(m_prior_variance_scale, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePriorDefaultsLabel(); });
	connect(m_prior_variance_alpha, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePriorDefaultsLabel(); });
	connect(m_prior_residual_type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updatePriorPcAlphaVisibility(); updatePriorDefaultsLabel(); });
	connect(m_prior_residual_scale, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePriorDefaultsLabel(); });
	connect(m_prior_residual_alpha, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { updatePriorDefaultsLabel(); });

	updatePriorResidualVisibility();
	updatePriorPcAlphaVisibility();
	updatePriorDefaultsLabel();
	updateMethodVisibility();
	refreshArColumns();
	updateArVisibility();

	// ── Main content ────────────────────────────────────────────────

	auto *splitter = new QSplitter(Qt::Horizontal);

	// Left panel
	auto *left_widget = new QWidget;
	auto *left_layout = new QVBoxLayout(left_widget);
	left_layout->setContentsMargins(0, 0, 0, 0);
	left_layout->setSpacing(4);

	// A section of the left panel: a small-capital heading with a count beside it, then the content.
	auto section = [](const QString &title, QLabel *&count) {
		auto *box = new QWidget;
		auto *layout = new QVBoxLayout(box);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(4);
		auto *header = new QHBoxLayout;
		header->setContentsMargins(8, 6, 8, 2);
		header->setSpacing(6);
		auto *label = new QLabel(title);
		Theme::makeSectionLabel(label);
		header->addWidget(label);
		count = new QLabel;
		Theme::setTone(count, TextTone::Hint);
		header->addWidget(count);
		header->addStretch();
		layout->addLayout(header);
		return std::make_pair(box, layout);
	};

	auto [col_group, col_layout] = section(tr("Columns"), m_column_count);
	// Filter, for data with many columns (shown by populateColumns()).
	m_column_filter = new QLineEdit;
	m_column_filter->setPlaceholderText(tr("Filter columns"));
	m_column_filter->setClearButtonEnabled(true);
	m_column_filter->addAction(Theme::icon(QStringLiteral(":/icons/filter.svg")), QLineEdit::LeadingPosition);
	m_column_filter->setVisible(false);
	{
		auto *filter_row = new QHBoxLayout;
		filter_row->setContentsMargins(6, 0, 6, 2);
		filter_row->addWidget(m_column_filter);
		col_layout->addLayout(filter_row);
	}
	connect(m_column_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
		for (int i = 0; i < m_column_list->count(); i++)
		{
			auto *item = m_column_list->item(i);
			item->setHidden(!text.isEmpty() && !item->text().contains(text, Qt::CaseInsensitive));
		}
	});
	m_column_list = new QListWidget;
	m_column_list->setToolTip(tr("Double-click to add to formula; right-click for options"));
	m_column_list->setContextMenuPolicy(Qt::CustomContextMenu);
	m_column_list->setItemDelegate(new ColumnCheckDelegate(m_check_icon, m_column_list));
	m_column_list->setFrameShape(QFrame::NoFrame);
	m_column_list->setObjectName(QStringLiteral("analysisList"));
	col_layout->addWidget(m_column_list);
	left_layout->addWidget(col_group, 1);

	auto [model_group, model_layout] = section(tr("Models"), m_model_count);
	m_model_list = new QListWidget;
	m_model_list->setObjectName(QStringLiteral("analysisList"));
	m_model_list->setProperty("modelList", true);   // for tools/test_scaled_residuals_view.cpp
	m_model_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_model_list->setFrameShape(QFrame::NoFrame);
	m_model_list->setMouseTracking(true);
	m_model_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_model_list->setItemDelegate(new ModelCardDelegate([this](int row) { return modelCardInfo(row); }, m_model_list));
	m_model_list->setToolTip(tr("Select two or more models, then click Compare for pairwise tests"));
	model_layout->addWidget(m_model_list, 1);

	// Shown instead of the cards before the first fit (it then takes their room, its text at the top).
	m_no_models = new QLabel(tr("No models yet. Write a formula above and click Fit."));
	m_no_models->setWordWrap(true);
	m_no_models->setContentsMargins(10, 4, 10, 4);
	m_no_models->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	m_no_models->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	Theme::setTone(m_no_models, TextTone::Hint);
	model_layout->addWidget(m_no_models, 1);
	auto updateModelCount = [this]() {
		int n = m_model_list->count();
		m_model_count->setText(n > 0 ? QString::number(n) : QString());
		m_no_models->setVisible(n == 0);
		m_model_list->setVisible(n > 0);
	};
	// The count label is the context: created before the list, it is also destroyed first, so these connections are
	// gone when the list resets its model while being destroyed (with the view).
	connect(m_model_list->model(), &QAbstractItemModel::rowsInserted, m_model_count, updateModelCount);
	connect(m_model_list->model(), &QAbstractItemModel::rowsRemoved, m_model_count, updateModelCount);
	connect(m_model_list->model(), &QAbstractItemModel::modelReset, m_model_count, updateModelCount);
	updateModelCount();

	// Under the cards: Compare, and the other model commands in a "⋯" menu.
	auto *model_buttons = new QHBoxLayout;
	model_buttons->setContentsMargins(6, 4, 6, 8);
	model_buttons->setSpacing(6);
	m_compare_button = new QPushButton(tr("Compare…"));
	m_compare_button->setToolTip(tr("Compare the selected models (all of them when fewer than two are selected)"));
	m_compare_button->setEnabled(false);
	model_buttons->addWidget(m_compare_button, 1);
	m_delete_action = new QAction(tr("Delete"), this);
	m_delete_action->setEnabled(false);
	auto *rename_action = new QAction(tr("Rename…"), this);
	connect(rename_action, &QAction::triggered, this, [this]() {
		if (auto *item = m_model_list->currentItem())
			onRenameModel(item);
	});
	auto *more_menu = new QMenu(this);
	more_menu->addAction(rename_action);
	more_menu->addAction(m_delete_action);
	more_menu->addSeparator();
	more_menu->addAction(m_add_to_data_action);
	connect(more_menu, &QMenu::aboutToShow, this, [this, rename_action]() {
		rename_action->setEnabled(m_model_list->currentItem() != nullptr);
	});
	auto *more = new QToolButton;
	more->setIcon(Theme::icon(QStringLiteral(":/icons/ellipsis.svg")));
	more->setToolTip(tr("Rename, delete, add the model's values to the data"));
	more->setPopupMode(QToolButton::InstantPopup);
	more->setMenu(more_menu);
	more->setProperty("framed", true);
	model_buttons->addWidget(more);
	model_layout->addLayout(model_buttons);

	// Enable right-click on the model list for Rename / Add to data / Delete.
	m_model_list->setContextMenuPolicy(Qt::CustomContextMenu);

	left_layout->addWidget(model_group, 1);
	left_widget->setMinimumWidth(160);
	left_widget->setMaximumWidth(280);
	splitter->addWidget(left_widget);

	// Right panel (tabbed)
	m_right_tabs = new QTabWidget;
	m_right_tabs->setObjectName(QStringLiteral("resultTabs"));
	m_right_tabs->setDocumentMode(true);

	// Summary tab: toolbar + text
	auto *summary_widget = new QWidget;
	auto *summary_layout = new QVBoxLayout(summary_widget);
	summary_layout->setContentsMargins(0, 0, 0, 0);
	summary_layout->setSpacing(0);

	auto *summary_toolbar = new QToolBar;
	summary_toolbar->setIconSize(QSize(16, 16));
	summary_toolbar->setMovable(false);

	add_output_menus(summary_toolbar, true);
	ToolbarKit::addGap(summary_toolbar, 12);
	m_blup_check = new QCheckBox(tr("Show random effects"));
	m_blup_check->setToolTip(tr("Show conditional modes (BLUPs) for each level of each grouping factor"));
	m_blup_check->setEnabled(false);
	summary_toolbar->addWidget(m_blup_check);

	// Report or R-style text: the same choice for the Summary and Comparison tabs.
	auto add_mode_switch = [this](QToolBar *toolbar) {
		auto *spacer = new QWidget;
		spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
		toolbar->addWidget(spacer);
		auto *mode = new SegmentedControl;
		mode->addSegment(Theme::icon(QStringLiteral(":/icons/file-text.svg")), tr("Report"),
		                 tr("Show the results as a report: tables, intervals and plots"));
		mode->addSegment(Theme::icon(QStringLiteral(":/icons/square-terminal.svg")), tr("R-style text"),
		                 tr("Show the results as plain text, like R's summary()"));
		connect(mode, &SegmentedControl::currentIndexChanged, this, [this](int index) { setTextMode(index == 1); });
		toolbar->addWidget(mode);
		return mode;
	};
	m_summary_mode = add_mode_switch(summary_toolbar);
	summary_layout->addWidget(summary_toolbar);

	m_summary_stack = new QStackedWidget;
	m_summary_report = new ReportView;
	m_summary_report->setPlaceholder(tr("Fit a model to see results here."));
	m_summary_stack->addWidget(m_summary_report);
	m_summary = new QPlainTextEdit;
	m_summary->setReadOnly(true);
	m_summary->setFont(codeFont());
	m_summary->setPlaceholderText(tr("Fit a model to see results here."));
	m_summary_stack->addWidget(m_summary);
	summary_layout->addWidget(m_summary_stack, 1);

	m_summary_tab = summary_widget;
	m_right_tabs->addTab(summary_widget, tr("Summary"));
	m_right_tabs->setTabToolTip(m_right_tabs->count() - 1, tr("Coefficient table and goodness-of-fit statistics for the selected model"));

	// Comparison tab: the last comparison of models (Compare button), as a report or as text.
	{
		auto *widget = new QWidget;
		auto *layout = new QVBoxLayout(widget);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(0);
		auto *toolbar = new QToolBar;
		toolbar->setIconSize(QSize(16, 16));
		toolbar->setMovable(false);
		add_output_menus(toolbar, false);
		m_comparison_mode = add_mode_switch(toolbar);
		layout->addWidget(toolbar);

		m_comparison_stack = new QStackedWidget;
		m_comparison_report = new ReportView;
		m_comparison_stack->addWidget(m_comparison_report);
		m_comparison_text = new QPlainTextEdit;
		m_comparison_text->setObjectName(QStringLiteral("comparisonText"));
		m_comparison_text->setReadOnly(true);
		m_comparison_text->setFont(codeFont());
		m_comparison_stack->addWidget(m_comparison_text);
		layout->addWidget(m_comparison_stack, 1);

		m_comparison_tab = widget;
		m_right_tabs->addTab(widget, tr("Comparison"));
		m_right_tabs->setTabToolTip(m_right_tabs->count() - 1, tr("Information criteria and tests comparing the selected models"));
		clearComparison();
	}

	// Reports bake in the theme's colours: build them again when it changes.
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		if (m_current_model >= 0 && m_current_model < m_analysis->model_count())
			updateSummaryReport(m_analysis->model(m_current_model));
		if (!m_comparison_indices.empty())
			compareModels(m_comparison_indices, false);
		if (m_posthoc_report)
			updatePostHoc();
	});
	try { setTextMode(Settings::get_boolean("analysis", "text_summary")); } catch (...) { setTextMode(false); }

	// Colors…, in the toolbar of each tab with a plot (created later).
	auto add_colors_action = [this](QToolBar *bar, PlotWidget *const *plot) {
		auto *action = new QAction(Theme::icon(QStringLiteral(":/icons/palette.svg")), tr("Colors…"), this);
		action->setToolTip(tr("Choose a palette or the color of each group. The plots of the analysis share these colors."));
		ToolbarKit::addTextToggle(bar, action);
		connect(action, &QAction::triggered, this, [this, plot]() { onChooseColors(*plot); });
	};
	// Order…, in the toolbar of the tabs whose plots show levels of categorical variables.
	auto add_order_action = [this](QToolBar *bar, Page page) {
		auto *action = new QAction(Theme::icon(QStringLiteral(":/icons/list-ordered.svg")), tr("Order…"), this);
		action->setToolTip(tr("Choose the order of the levels of categorical variables. The Explore and Effects tabs share it."));
		action->setEnabled(false);
		ToolbarKit::addTextToggle(bar, action);
		connect(action, &QAction::triggered, this, [this, page]() { onOrderLevels(page); });
		return action;
	};

	// Post-hoc tab: Copy ▾ and Save as ▾, the choices as a strip under them, and the results as a report.
	auto *posthoc_widget = new QWidget;
	auto *posthoc_layout = new QVBoxLayout(posthoc_widget);
	posthoc_layout->setContentsMargins(0, 0, 0, 0);
	posthoc_layout->setSpacing(0);

	auto *posthoc_toolbar = new QToolBar;
	posthoc_toolbar->setIconSize(QSize(16, 16));
	posthoc_toolbar->setMovable(false);
	{
		auto *copy_menu = new QMenu(this);
		auto *copy_text = copy_menu->addAction(Theme::icon(QStringLiteral(":/icons/file-text.svg")), tr("As text (tab-separated)"));
		auto *copy_latex = copy_menu->addAction(Theme::icon(QStringLiteral(":/icons/tex.svg")), tr("As LaTeX tables"));
		auto *copy_image = copy_menu->addAction(Theme::icon(QStringLiteral(":/icons/layers.svg")), tr("As image"));
		connect(copy_text, &QAction::triggered, this, &AnalysisView::onExportPostHoc);
		connect(copy_latex, &QAction::triggered, this, &AnalysisView::onExportPostHocLatex);
		connect(copy_image, &QAction::triggered, this, [this]() {
			copyReportImage(m_posthoc_report);
		});
		ToolbarKit::addMenuButton(posthoc_toolbar, QStringLiteral(":/icons/clipboard-copy.svg"), tr("Copy"),
		                          tr("Copy the post-hoc results"), copy_menu);

		auto *save_menu = new QMenu(this);
		auto *save_text = save_menu->addAction(Theme::icon(QStringLiteral(":/icons/file-text.svg")), tr("As text…"));
		auto *save_latex = save_menu->addAction(Theme::icon(QStringLiteral(":/icons/tex.svg")), tr("As LaTeX tables…"));
		save_menu->addSeparator();
		addSaveFigureActions(save_menu, this, tr("Save post-hoc results"), QStringLiteral("posthoc"),
		                     [this]() { return m_posthoc_report->figure(); });
		auto save = [this](const QString &title, const QString &filter, const QString &name, const QString &content) {
			if (content.isEmpty()) return;
			QString path = getSaveFileName(this, title, filter, name);
			if (path.isEmpty()) return;
			saveTextFile(this, title, path, content.toUtf8());
		};
		connect(save_text, &QAction::triggered, this, [this, save]() {
			save(tr("Save post-hoc results"), tr("Text file (*.txt)"), QStringLiteral("posthoc.txt"), postHocText());
		});
		connect(save_latex, &QAction::triggered, this, [this, save]() {
			save(tr("Save post-hoc results as LaTeX"), tr("LaTeX file (*.tex)"), QStringLiteral("posthoc.tex"), postHocLatex());
		});
		ToolbarKit::addMenuButton(posthoc_toolbar, QStringLiteral(":/icons/save.svg"), tr("Save as"),
		                          tr("Save the post-hoc results to a file"), save_menu);

		for (auto *menu : {copy_menu, save_menu})
		{
			connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
				bool available = m_posthoc_emm_table->rowCount() > 0;
				for (auto *action : menu->actions()) action->setEnabled(available);
			});
		}
	}
	posthoc_layout->addWidget(posthoc_toolbar);

	// The choices, as a strip that reads like a sentence: compare <factor> within <by>, ...
	auto *posthoc_controls = new QWidget;
	posthoc_controls->setObjectName(QStringLiteral("resultControls"));
	posthoc_controls->setAttribute(Qt::WA_StyledBackground, true);
	auto *posthoc_top = new QHBoxLayout(posthoc_controls);
	posthoc_top->setContentsMargins(12, 8, 12, 8);
	posthoc_top->setSpacing(6);
	auto addControl = [posthoc_top](const QString &label, QWidget *control, bool gap = true) {
		if (gap) posthoc_top->addSpacing(10);
		auto *text = new QLabel(label);
		Theme::setTone(text, TextTone::Hint);
		text->setBuddy(control);
		posthoc_top->addWidget(text);
		posthoc_top->addWidget(control);
	};

	m_posthoc_factor_combo = new QComboBox;
	m_posthoc_factor_combo->setObjectName(QStringLiteral("posthocFactor"));   // object names: for tools/test_posthoc.cpp
	m_posthoc_factor_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_posthoc_factor_combo->setToolTip(tr("The factor whose levels are compared"));
	addControl(tr("Compare"), m_posthoc_factor_combo, false);
	m_posthoc_by_combo = new QComboBox;
	m_posthoc_by_combo->setObjectName(QStringLiteral("posthocBy"));
	m_posthoc_by_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_posthoc_by_combo->setToolTip(tr("Condition pairwise contrasts on each level of this factor.\n"
	                                  "Leave as \"(None)\" to marginalize over all other factors."));
	addControl(tr("within"), m_posthoc_by_combo);
	m_posthoc_trend_combo = new QComboBox;
	m_posthoc_trend_combo->setObjectName(QStringLiteral("posthocTrend"));
	m_posthoc_trend_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_posthoc_trend_combo->setToolTip(tr("Select a numeric variable to estimate its slope at each level of the factor (emtrends).\n"
	                                     "Leave as \"(None)\" for estimated marginal means."));
	addControl(tr("slopes of"), m_posthoc_trend_combo);
	posthoc_top->addStretch();
	m_posthoc_adj_combo = new QComboBox;
	m_posthoc_adj_combo->addItem(tr("Holm"), QStringLiteral("holm"));
	m_posthoc_adj_combo->addItem(tr("Bonferroni"), QStringLiteral("bonferroni"));
	m_posthoc_adj_combo->addItem(tr("None"), QStringLiteral("none"));
	m_posthoc_adj_combo->setToolTip(tr("Adjustment of the p values for multiple comparisons"));
	addControl(tr("Adjustment"), m_posthoc_adj_combo, false);
	m_posthoc_conf_spin = new QDoubleSpinBox;
	m_posthoc_conf_spin->setRange(0.80, 0.99);
	m_posthoc_conf_spin->setSingleStep(0.01);
	m_posthoc_conf_spin->setDecimals(2);
	m_posthoc_conf_spin->setValue(0.95);
	m_posthoc_conf_spin->setToolTip(tr("Level of the confidence (or credible) intervals"));
	addControl(tr("Level"), m_posthoc_conf_spin);
	posthoc_layout->addWidget(posthoc_controls);

	m_posthoc_report = new ReportView;
	m_posthoc_report->setPlaceholder(tr("Fit a model with a categorical factor to compare its levels."));
	posthoc_layout->addWidget(m_posthoc_report, 1);

	// The tables hold the results for Copy and Save as (text and LaTeX); the report shows them.
	m_posthoc_emm_table = new QTableWidget(posthoc_widget);
	m_posthoc_emm_table->setObjectName(QStringLiteral("posthocMeans"));
	m_posthoc_emm_table->hide();
	m_posthoc_contrast_table = new QTableWidget(posthoc_widget);
	m_posthoc_contrast_table->setObjectName(QStringLiteral("posthocContrasts"));
	m_posthoc_contrast_table->hide();

	m_right_tabs->addTab(posthoc_widget, tr("Post-hoc"));
	m_right_tabs->setTabToolTip(m_right_tabs->count() - 1, tr("Estimated marginal means and pairwise contrasts for categorical factors"));

	// Diagnostics tab: Save as ▾ and Detach, the choice of plot as a strip, the plot, and the residual tests under it.
	auto *diag_widget = new QWidget;
	auto *diag_layout = new QVBoxLayout(diag_widget);
	diag_layout->setContentsMargins(0, 0, 0, 0);
	diag_layout->setSpacing(0);

	auto *diag_toolbar = new QToolBar;
	diag_toolbar->setIconSize(QSize(16, 16));
	diag_toolbar->setMovable(false);

	// The choice of plot, on the left.
	auto *diag_controls = new QWidget;
	auto *diag_top = new QHBoxLayout(diag_controls);
	diag_top->setContentsMargins(4, 0, 0, 0);
	diag_top->setSpacing(6);
	auto *plot_label = new QLabel(tr("Plot"));
	Theme::setTone(plot_label, TextTone::Hint);
	diag_top->addWidget(plot_label);
	m_plot_type_combo = new QComboBox;
	m_plot_type_combo->setObjectName(QStringLiteral("diagnosticPlot"));   // object names: for tools/test_scaled_residuals_view.cpp
	m_plot_type_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_plot_type_combo->addItem(tr("Residuals vs Fitted"));
	m_plot_type_combo->addItem(tr("Normal Q-Q"));
	m_plot_type_combo->addItem(tr("Scaled Residuals vs Predicted"));
	m_plot_type_combo->addItem(tr("Scaled Residuals Q-Q"));
	m_plot_type_combo->addItem(tr("Collinearity"));
	// "Posterior Predictive Check" and "Posterior Densities" are appended
	// dynamically in updateDiagnosticPlot() when a Bayesian model is selected,
	// so the entries only appear when they can do something useful.
	plot_label->setBuddy(m_plot_type_combo);
	diag_top->addWidget(m_plot_type_combo);

	// Predictor selector for the posterior-densities plot. Hidden unless that
	// plot is active on a Bayesian model.
	m_posterior_predictors_label = new QLabel(tr("Predictors"));
	Theme::setTone(m_posterior_predictors_label, TextTone::Hint);
	m_posterior_predictors_label->setVisible(false);
	diag_top->addSpacing(10);
	diag_top->addWidget(m_posterior_predictors_label);
	m_posterior_predictors_combo = new CheckableComboBox;
	m_posterior_predictors_combo->setToolTip(
		tr("Select which predictors to display. Axis scales adjust to the current selection."));
	m_posterior_predictors_combo->setMinimumWidth(160);
	m_posterior_predictors_combo->setVisible(false);
	diag_top->addWidget(m_posterior_predictors_combo);
	diag_toolbar->addWidget(diag_controls);
	ToolbarKit::addSpacer(diag_toolbar);

	// Save as ▾ and Detach, on the right.
	m_diag_detach.add_save_actions = [this](QMenu *menu) {
		addSaveFigureActions(menu, this, tr("Save plot"), QStringLiteral("diagnostics"), [this]() { return m_plot->figure(); });
	};
	add_colors_action(diag_toolbar, &m_plot);
	auto *diag_save_menu = new QMenu(this);
	m_diag_detach.add_save_actions(diag_save_menu);
	diag_save_menu->addSeparator();
	diag_save_menu->addAction(Theme::icon(QStringLiteral(":/icons/code.svg")), tr("Copy as script"), this,
	                          [this]() { copyPlotScript(Page::Diagnostics); });
	ToolbarKit::addMenuButton(diag_toolbar, QStringLiteral(":/icons/save.svg"), tr("Save as"),
	                          tr("Save the plot as PDF, SVG, PNG or TIFF, or copy the script that draws it"), diag_save_menu);
	auto *diag_detach_action = new QAction(Theme::icon(":/icons/maximize.svg"), tr("Detach"), this);
	diag_detach_action->setToolTip(tr("Open the plot in a resizable window"));
	ToolbarKit::addTextToggle(diag_toolbar, diag_detach_action);

	// The plot must stay at index 1 of the layout (detach/reattach logic below).
	diag_layout->addWidget(diag_toolbar);

	m_plot = new PlotWidget;
	diag_layout->addWidget(m_plot, 1);

	// Under the plot: the residual tests (scaled residual plots), or a note.
	m_test_results_group = new QWidget;
	m_test_results_group->setObjectName(QStringLiteral("diagnosticTests"));
	m_test_results_group->setAttribute(Qt::WA_StyledBackground, true);
	auto *tests_layout = new QVBoxLayout(m_test_results_group);
	tests_layout->setContentsMargins(12, 10, 12, 12);
	tests_layout->setSpacing(6);

	m_test_message = new QLabel;
	m_test_message->setObjectName(QStringLiteral("diagnosticMessage"));
	m_test_message->setWordWrap(true);
	m_test_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
	tests_layout->addWidget(m_test_message);

	m_test_cards = new QWidget;
	auto *cards_layout = new QHBoxLayout(m_test_cards);
	cards_layout->setContentsMargins(0, 0, 0, 0);
	cards_layout->setSpacing(8);
	auto makeTestCard = [&](const QString &title, const QString &tip) {
		TestCard tc;
		tc.card = new QWidget;
		tc.card->setObjectName(QStringLiteral("inspectorCard"));
		tc.card->setAttribute(Qt::WA_StyledBackground, true);
		tc.card->setToolTip(tip);
		auto *layout = new QVBoxLayout(tc.card);
		layout->setContentsMargins(12, 8, 12, 9);
		layout->setSpacing(2);
		auto *heading = new QLabel(title);
		Theme::makeSectionLabel(heading);
		layout->addWidget(heading);
		auto *values = new QHBoxLayout;
		values->setSpacing(10);
		tc.value = new QLabel;
		tc.value->setFont(SignalPainter::monoFont(13));
		tc.value->setTextInteractionFlags(Qt::TextSelectableByMouse);
		values->addWidget(tc.value);
		tc.p = new QLabel;
		tc.p->setFont(SignalPainter::monoFont(13));
		tc.p->setTextInteractionFlags(Qt::TextSelectableByMouse);
		Theme::setTone(tc.p, TextTone::Hint);
		values->addWidget(tc.p);
		values->addStretch();
		layout->addLayout(values);
		tc.verdict = new QLabel;
		tc.verdict->setWordWrap(true);
		layout->addWidget(tc.verdict);
		cards_layout->addWidget(tc.card, 1);
		return tc;
	};
	m_test_uniformity = makeTestCard(tr("Uniformity"),
		tr("Kolmogorov–Smirnov distance between the scaled residuals and the uniform distribution between 0 and 1, "
		   "compared with its values in data sets simulated from the model."));
	m_test_dispersion = makeTestCard(tr("Dispersion"),
		tr("Variance of the raw residuals around the predictions of the model, divided by its mean in data sets "
		   "simulated from the model. A ratio above 1 indicates overdispersion, below 1 underdispersion. "
		   "Informative for Poisson models only: for the other families the scale parameter is estimated from the "
		   "same residuals, or the variance is fixed by the mean (0/1 responses). For Poisson models the observed "
		   "variance is corrected for the estimated coefficients."));
	m_test_outliers = makeTestCard(tr("Outliers"),
		tr("Scaled residuals below 1/1001 or above 1000/1001 (for a continuous response, observations outside the "
		   "range of all their simulated values), compared with their number in data sets simulated from the "
		   "model."));
	m_test_dispersion.verdict->setObjectName(QStringLiteral("dispersionVerdict"));
	m_test_cards->setObjectName(QStringLiteral("diagnosticCards"));
	tests_layout->addWidget(m_test_cards);
	m_test_results_group->setVisible(false);
	diag_layout->addWidget(m_test_results_group);

	// Under the plot of the variance inflation factors: their table and interpretation.
	m_collinearity_report = new ReportView;
	m_collinearity_report->setObjectName(QStringLiteral("collinearityReport"));
	m_collinearity_report->setVisible(false);
	diag_layout->addWidget(m_collinearity_report, 1);

	// Wire the diagnostics DetachablePlot. The plot lives at index 1
	// of diag_layout (index 0 is diag_top, index 2 is the test-results
	// group); on reattach we re-insert at that same index.
	m_diag_detach.plot          = m_plot;
	m_diag_detach.home_layout   = diag_layout;
	m_diag_detach.home_index    = 1;
	m_diag_detach.home_stretch  = 1;
	m_diag_detach.window_title  = tr("Diagnostic plot");
	m_diag_detach.detach_action = diag_detach_action;
	m_diag_detach.placeholder_text = tr(
	    "Plot detached — close the floating window or click Reattach to return it here.");

	m_diag_tab = diag_widget;
	m_right_tabs->addTab(diag_widget, tr("Diagnostics"));
	m_right_tabs->setTabToolTip(m_right_tabs->count() - 1, tr("Residual plots to check model assumptions, and collinearity of the predictors"));

	// ── Effects tab ──────────────────────────────────────────────
	// A toolbar (display toggles, Save as ▾, Detach), the choices as a strip that reads like a sentence, the plot.
	auto *effects_widget = new QWidget;
	auto *effects_layout = new QVBoxLayout(effects_widget);
	effects_layout->setContentsMargins(0, 0, 0, 0);
	effects_layout->setSpacing(0);

	auto *effects_toolbar = new QToolBar;
	effects_toolbar->setIconSize(QSize(16, 16));
	effects_toolbar->setMovable(false);

	m_effects_show_ci_check = new QCheckBox(tr("Intervals"));
	m_effects_show_ci_check->setChecked(true);
	m_effects_show_ci_check->setToolTip(
		tr("Show the confidence (or credible) interval bands. Useful to hide with many "
		   "random-effects levels, where overlapping ribbons get visually noisy."));
	m_effects_show_legend_check = new QCheckBox(tr("Legend"));
	m_effects_show_legend_check->setChecked(true);
	m_effects_show_legend_check->setToolTip(
		tr("Show the legend that names each curve. Off by default when "
		   "more than eight curves are drawn — the legend would otherwise "
		   "consume too much of the plot."));
	{
		auto *toggles = new QWidget;
		auto *toggles_layout = new QHBoxLayout(toggles);
		toggles_layout->setContentsMargins(4, 0, 0, 0);
		toggles_layout->setSpacing(14);
		auto *show = new QLabel(tr("Show"));
		Theme::setTone(show, TextTone::Hint);
		toggles_layout->addWidget(show);
		toggles_layout->addWidget(m_effects_show_ci_check);
		toggles_layout->addWidget(m_effects_show_legend_check);
		effects_toolbar->addWidget(toggles);
	}
	ToolbarKit::addSpacer(effects_toolbar);

	m_effects_detach.add_save_actions = [this](QMenu *menu) {
		addSaveFigureActions(menu, this, tr("Save plot"), QStringLiteral("effects"), [this]() { return m_effects_plot->figure(); });
	};
	add_colors_action(effects_toolbar, &m_effects_plot);
	m_effects_order_action = add_order_action(effects_toolbar, Page::Effects);
	auto *effects_save_menu = new QMenu(this);
	m_effects_detach.add_save_actions(effects_save_menu);
	effects_save_menu->addSeparator();
	effects_save_menu->addAction(Theme::icon(QStringLiteral(":/icons/code.svg")), tr("Copy as script"), this,
	                             [this]() { copyPlotScript(Page::Effects); });
	ToolbarKit::addMenuButton(effects_toolbar, QStringLiteral(":/icons/save.svg"), tr("Save as"),
	                          tr("Save the plot as PDF, SVG, PNG or TIFF, or copy the script that draws it"), effects_save_menu);
	auto *effects_detach_action = new QAction(Theme::icon(":/icons/maximize.svg"), tr("Detach"), this);
	effects_detach_action->setToolTip(tr("Open the plot in a resizable window"));
	ToolbarKit::addTextToggle(effects_toolbar, effects_detach_action);

	// The choices: "Effect of <predictor> and <second axis> by <factor> · per <random group> <levels> · Data <points>",
	// which wrap when the tab is too narrow, and on the right, when a variable is transformed, the scale on which to show
	// it.
	auto *effects_controls = new QWidget;
	effects_controls->setObjectName(QStringLiteral("resultControls"));
	effects_controls->setAttribute(Qt::WA_StyledBackground, true);
	auto *effects_strip = new QHBoxLayout(effects_controls);
	effects_strip->setContentsMargins(12, 8, 12, 8);
	effects_strip->setSpacing(6);
	auto *effects_top = new FlowLayout(6, 4);
	effects_strip->addLayout(effects_top, 1);
	auto addEffectsControl = [effects_top](const QString &label, QWidget *control, int gap) {
		auto *text = new QLabel(label);
		text->setContentsMargins(gap, 0, 0, 0);
		Theme::setTone(text, TextTone::Hint);
		text->setBuddy(control);
		effects_top->addWidget(text);
		effects_top->addWidget(control);
	};

	m_effects_focal_combo = new QComboBox;
	m_effects_focal_combo->setToolTip(
		tr("Predictor to vary on the x-axis. Other predictors are held fixed."));
	m_effects_focal_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	addEffectsControl(tr("Effect of"), m_effects_focal_combo, 0);

	m_effects_y_combo = new QComboBox;
	m_effects_y_combo->setToolTip(
		tr("Optional second numeric predictor. When set, the plot shows the "
		   "prediction over both predictors as a color map with contour "
		   "lines (one panel per level of the By factor), as for a tensor "
		   "product smooth te(x, z)."));
	m_effects_y_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	addEffectsControl(tr("and"), m_effects_y_combo, 4);

	m_effects_by_combo = new QComboBox;
	m_effects_by_combo->setToolTip(
		tr("Optional categorical predictor to stratify the curves. "
		   "One curve per level of this predictor."));
	m_effects_by_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	addEffectsControl(tr("by"), m_effects_by_combo, 4);

	// Conditional prediction controls. The random-effects combobox lists the model's
	// random-effects groups (only populated for mixed-effects models; remains
	// "(None)" otherwise). Selecting a group switches the plot to one curve
	// per group level, using the saved BLUPs (Z·u contribution per row), and
	// disables the By dropdown — these two faceting modes don't compose.
	m_effects_re_combo = new QComboBox;
	m_effects_re_combo->setToolTip(
		tr("Optional random-effects group to condition on. "
		   "Selecting a group shows one curve per level of that group, "
		   "using the saved BLUPs."));
	m_effects_re_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	addEffectsControl(tr("per"), m_effects_re_combo, 14);

	m_effects_re_levels = new CheckableComboBox;
	m_effects_re_levels->setToolTip(
		tr("Levels of the random-effects group to draw. All levels are "
		   "selected by default."));
	m_effects_re_levels->setMinimumWidth(110);
	m_effects_re_levels->setEnabled(false);
	effects_top->addWidget(m_effects_re_levels);

	m_effects_data_combo = new QComboBox;
	m_effects_data_combo->setToolTip(
		tr("Data drawn behind the predictions: the observations (for a binary response, the observed proportions), their mean "
		   "for each level of a grouping factor such as the speaker, or the partial residuals, which are the observations "
		   "with the other predictors and the random effects held as they are for the curve."));
	m_effects_data_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	m_effects_data_combo->addItem(tr("None"), QString());
	addEffectsControl(tr("Data"), m_effects_data_combo, 8);
	connect(m_effects_data_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateEffectsPlot(); });

	// Scale of transformed variables: as in the model (log(ms)) or back on the original scale (ms). Only shown when a
	// variable is transformed.
	m_effects_scale_box = new QWidget;
	{
		auto *box = new QHBoxLayout(m_effects_scale_box);
		box->setContentsMargins(0, 0, 0, 0);
		box->setSpacing(6);
		auto *label = new QLabel(tr("Scale"));
		Theme::setTone(label, TextTone::Hint);
		label->setToolTip(tr("Scale of transformed variables"));
		box->addWidget(label);
		m_effects_scale = new SegmentedControl;
		m_effects_scale->addSegment(QIcon(), tr("Model"), tr("Show transformed variables as in the model, e.g. log(ms)"));
		m_effects_scale->addSegment(QIcon(), tr("Original"), tr("Undo the transformations: show the original variables, e.g. in ms"));
		m_effects_scale->setMinimumWidth(m_effects_scale->sizeHint().width());
		box->addWidget(m_effects_scale);
	}
	m_effects_scale_box->setVisible(false);
	connect(m_effects_scale, &SegmentedControl::currentIndexChanged, this, [this](int) { updateEffectsPlot(); });
	effects_strip->addWidget(m_effects_scale_box, 0, Qt::AlignTop);

	// The toolbar and the strip form one header, so that the plot stays at index 1 of the layout (detach/reattach).
	auto *effects_header = new QWidget;
	auto *effects_header_layout = new QVBoxLayout(effects_header);
	effects_header_layout->setContentsMargins(0, 0, 0, 0);
	effects_header_layout->setSpacing(0);
	effects_header_layout->addWidget(effects_toolbar);
	effects_header_layout->addWidget(effects_controls);
	effects_layout->addWidget(effects_header);

	m_effects_plot = new PlotWidget;
	effects_layout->addWidget(m_effects_plot, 1);

	// Message label, shown when the plot can't be drawn (unsupported model
	// type, missing source data, etc.). Hidden by default.
	m_effects_message = new QLabel;
	m_effects_message->setWordWrap(true);
	m_effects_message->setAlignment(Qt::AlignCenter);
	Theme::setTone(m_effects_message, TextTone::Hint, true);
	m_effects_message->setMargin(12);
	m_effects_message->setVisible(false);
	effects_layout->addWidget(m_effects_message);

	// Wire the effects DetachablePlot. The plot lives at index 1 of
	// effects_layout (index 0 is effects_top, index 2 is the message
	// label); on reattach we re-insert at that same index. The message
	// label and the plot are mutually exclusive — updateEffectsPlot()
	// auto-reattaches when entering message mode so the user sees the
	// explanation in the home tab rather than an empty floating window.
	m_effects_detach.plot          = m_effects_plot;
	m_effects_detach.home_layout   = effects_layout;
	m_effects_detach.home_index    = 1;
	m_effects_detach.home_stretch  = 1;
	m_effects_detach.window_title  = tr("Effects plot");
	m_effects_detach.detach_action = effects_detach_action;
	m_effects_detach.placeholder_text = tr(
	    "Plot detached — close the floating window or click Reattach to return it here.");

	m_effects_tab = effects_widget;
	m_right_tabs->addTab(effects_widget, tr("Effects"));
	m_right_tabs->setTabToolTip(m_right_tabs->count() - 1, tr(
		"Model-implied effect of a focal predictor with confidence or "
		"credible intervals. Other categorical predictors held at their "
		"reference level; other numeric predictors at their observed mean; the "
		"offset, if any, at its mean. "
		"Mixed-effects models: population-level prediction (random effects "
		"set to zero). Bayesian models: posterior mean and credible interval."));

	// Explore tab: a toolbar (Refresh, Customize, Save as ▾, Detach), the choices as a strip, then the plot and the
	// summary of the data, one above the other.
	auto *eda_widget = new QWidget;
	auto *eda_layout = new QVBoxLayout(eda_widget);
	eda_layout->setContentsMargins(0, 0, 0, 0);
	eda_layout->setSpacing(0);

	auto *eda_toolbar = new QToolBar;
	eda_toolbar->setIconSize(QSize(16, 16));
	eda_toolbar->setMovable(false);

	// Refresh action: re-runs updateEdaPlot(), which re-reads cells from the
	// underlying DataTable. Useful workflow: click an outlier point, jump to
	// its row in the dataset view, edit the value, return here, hit refresh.
	auto *eda_refresh_action = new QAction(Theme::icon(":/icons/refresh-cw.svg"), tr("Refresh"), this);
	eda_refresh_action->setToolTip(tr("Re-read the current data from the table "
	                                    "and redraw the plot. Use this after "
	                                    "editing values in the source dataset."));
	CommandRegistry::bind(eda_refresh_action, "analysis.refresh_plot");
	ToolbarKit::addTextToggle(eda_toolbar, eda_refresh_action);
	connect(eda_refresh_action, &QAction::triggered, this, &AnalysisView::onRefreshEdaPlot);

	// Customize action: opens a dialog where the user can override title,
	// axis labels, axis ranges, and facet panel-per-row count. The state
	// lives in m_eda_customization and is consulted by updateEdaPlot when
	// finalizing each render. Reset whenever the plot type changes.
	auto *eda_customize_action = new QAction(Theme::icon(":/icons/sliders-horizontal.svg"), tr("Customize…"), this);
	eda_customize_action->setToolTip(tr("Override title, axis labels, axis ranges, "
	                                     "and facet layout for the current plot"));
	ToolbarKit::addTextToggle(eda_toolbar, eda_customize_action);
	connect(eda_customize_action, &QAction::triggered, this, &AnalysisView::onCustomizeEda);
	add_colors_action(eda_toolbar, &m_eda_plot);
	m_eda_order_action = add_order_action(eda_toolbar, Page::Exploration);

	ToolbarKit::addSpacer(eda_toolbar);

	m_eda_detach.add_save_actions = [this](QMenu *menu) {
		addSaveFigureActions(menu, this, tr("Save plot"), QStringLiteral("plot"), [this]() { return m_eda_plot->figure(); },
		                     tr("Plot as %1…"));
	};
	auto *eda_save_menu = new QMenu(this);
	m_eda_detach.add_save_actions(eda_save_menu);
	eda_save_menu->addSeparator();
	eda_save_menu->addAction(Theme::icon(QStringLiteral(":/icons/sheet.svg")), tr("Summary…"), this, [this]() { onSaveEdaSummary(TableFormat::Default); });
	eda_save_menu->addSeparator();
	eda_save_menu->addAction(Theme::icon(QStringLiteral(":/icons/code.svg")), tr("Copy as script"), this,
	                         [this]() { copyPlotScript(Page::Exploration); });
	ToolbarKit::addMenuButton(eda_toolbar, QStringLiteral(":/icons/save.svg"), tr("Save as"),
	                          tr("Save the plot as PDF, SVG, PNG or TIFF, or the summary as XLSX or CSV, or copy the script that "
	                             "draws the plot"), eda_save_menu);

	auto *eda_detach_action = new QAction(Theme::icon(":/icons/maximize.svg"), tr("Detach"), this);
	eda_detach_action->setToolTip(tr("Open the plot in a resizable window"));
	ToolbarKit::addTextToggle(eda_toolbar, eda_detach_action);

	eda_layout->addWidget(eda_toolbar);

	// ── Plot area ──
	m_eda_plot = new PlotWidget;

	// ── Controls between plot and stats ──
	// Row 1: variable selectors
	// Both rows wrap when the tab is too narrow for all their choices (a label stays with its control).
	auto *eda_vars = new FlowLayout(6, 4);
	// Plot type combo — first element. "Auto" preserves the original
	// data-driven inference behavior; the other entries constrain the plot
	// to a specific kind, allowing plots that pure inference can't reach
	// (Formant chart, plus future Violin / Density / Ridgeline / etc.).
	m_eda_plot_type_label = new QLabel(tr("Plot"));
	eda_vars->addWidget(m_eda_plot_type_label);
	m_eda_plot_type_combo = new QComboBox;
	m_eda_plot_type_combo->addItem(tr("Auto"),          (int)EdaPlotType::Auto);
	m_eda_plot_type_combo->addItem(tr("Histogram"),     (int)EdaPlotType::Histogram);
	m_eda_plot_type_combo->addItem(tr("Bar chart"),     (int)EdaPlotType::BarChart);
	m_eda_plot_type_combo->addItem(tr("Boxplot"),       (int)EdaPlotType::BoxPlot);
	m_eda_plot_type_combo->addItem(tr("Scatter"),       (int)EdaPlotType::Scatter);
	m_eda_plot_type_combo->addItem(tr("Formant chart"), (int)EdaPlotType::FormantChart);
	m_eda_plot_type_combo->addItem(tr("Heatmap"),       (int)EdaPlotType::Heatmap);
	m_eda_plot_type_combo->addItem(tr("Means"),         (int)EdaPlotType::Means);
	m_eda_plot_type_combo->addItem(tr("Proportion"),    (int)EdaPlotType::Proportion);
	m_eda_plot_type_combo->addItem(tr("Trajectory"),    (int)EdaPlotType::Trajectory);
	m_eda_plot_type_combo->setToolTip(tr("Choose a plot type. \"Auto\" picks one "
	                                      "based on the variables you select."));
	eda_vars->addWidget(m_eda_plot_type_combo);

	m_eda_x_slot_label = new QLabel(tr("X"));
	eda_vars->addWidget(m_eda_x_slot_label);
	m_eda_x_combo = new QComboBox;
	m_eda_x_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	eda_vars->addWidget(m_eda_x_combo);
	m_eda_y_slot_label = new QLabel(tr("Y"));
	eda_vars->addWidget(m_eda_y_slot_label);
	m_eda_y_combo = new QComboBox;
	m_eda_y_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	eda_vars->addWidget(m_eda_y_combo);
	// Other measurements, each with a button that removes it, and the button that adds one.
	for (size_t i = 0; i < m_eda_more_y.size(); i++)
	{
		auto &measurement = m_eda_more_y[i];
		measurement.box = new QWidget;
		measurement.box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		auto *layout = new QHBoxLayout(measurement.box);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(2);
		measurement.combo = new QComboBox;
		measurement.combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		measurement.combo->setToolTip(tr("Another measurement, drawn in a row of panels of its own"));
		layout->addWidget(measurement.combo);
		auto *remove = new QToolButton;
		remove->setText(QStringLiteral("−"));
		remove->setAutoRaise(true);
		remove->setToolTip(tr("Remove this measurement"));
		connect(remove, &QToolButton::clicked, this, [this, i]() { removeMeasurement(i); });
		layout->addWidget(remove);
		measurement.box->setVisible(false);
		eda_vars->addWidget(measurement.box);
	}
	m_eda_add_y_button = new QToolButton;
	m_eda_add_y_button->setText(QStringLiteral("+"));
	m_eda_add_y_button->setAutoRaise(true);
	m_eda_add_y_button->setToolTip(tr("Add a measurement (e.g. F2 and F3 below F1): each has a row of panels with its own Y "
	                                  "axis, and the X axis is shared"));
	m_eda_add_y_button->setVisible(false);
	eda_vars->addWidget(m_eda_add_y_button);
	// Third variable of the 3D formant chart.
	m_eda_z_slot_label = new QLabel(tr("F3"));
	m_eda_z_slot_label->setVisible(false);
	eda_vars->addWidget(m_eda_z_slot_label);
	m_eda_z_combo = new QComboBox;
	m_eda_z_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_z_combo->setVisible(false);
	eda_vars->addWidget(m_eda_z_combo);

	// ── Trajectory: the column identifying each track ──
	m_eda_series_label = new QLabel(tr("Series"));
	m_eda_series_label->setVisible(false);
	eda_vars->addWidget(m_eda_series_label);
	m_eda_series_combo = new QComboBox;
	m_eda_series_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_series_combo->setToolTip(tr("Column identifying each track (e.g. a token id): the rows sharing a value form "
	                                  "one track. By default, each match of a concordance in long layout is a track."));
	m_eda_series_combo->setVisible(false);
	eda_vars->addWidget(m_eda_series_combo);

	// ── Grouped scatter / formant chart controls ──
	m_eda_group_label = new QLabel(tr("Group"));
	m_eda_group_label->setVisible(false);
	eda_vars->addWidget(m_eda_group_label);
	m_eda_group_combo = new QComboBox;
	m_eda_group_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_group_combo->setToolTip(tr("Color points by a categorical variable"));
	m_eda_group_combo->setVisible(false);
	eda_vars->addWidget(m_eda_group_combo);
	m_eda_color_label = new QLabel(tr("Color by"));
	m_eda_color_label->setVisible(false);
	eda_vars->addWidget(m_eda_color_label);
	m_eda_color_combo = new QComboBox;
	m_eda_color_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_color_combo->setToolTip(tr("Show a numeric variable (e.g. duration) with the color of the points or of the "
	                                 "tracks. It takes the place of the colors of Group. The limits of the scale can be "
	                                 "changed with Customize."));
	m_eda_color_combo->setVisible(false);
	eda_vars->addWidget(m_eda_color_combo);
	m_eda_cells_label = new QLabel(tr("Cells"));
	m_eda_cells_label->setVisible(false);
	eda_vars->addWidget(m_eda_cells_label);
	m_eda_cells_combo = new QComboBox;
	m_eda_cells_combo->addItem(tr("Counts"), (int) eda::CellValue::Count);
	m_eda_cells_combo->addItem(tr("Percent of the row"), (int) eda::CellValue::RowPercent);
	m_eda_cells_combo->addItem(tr("Percent of the column"), (int) eda::CellValue::ColumnPercent);
	m_eda_cells_combo->addItem(tr("Mean of..."), (int) eda::CellValue::Mean);
	m_eda_cells_combo->setToolTip(tr("The number of observations of each cell, its percentage of the row or of the column, "
	                                 "or the mean of a numeric variable"));
	m_eda_cells_combo->setVisible(false);
	eda_vars->addWidget(m_eda_cells_combo);
	m_eda_value_label = new QLabel(tr("Variable"));
	m_eda_value_label->setVisible(false);
	eda_vars->addWidget(m_eda_value_label);
	m_eda_value_combo = new QComboBox;
	m_eda_value_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_value_combo->setToolTip(tr("The numeric variable whose mean the cells show. The mean of a variable with the "
	                                 "values 0 and 1 is shown as a percentage."));
	m_eda_value_combo->setVisible(false);
	eda_vars->addWidget(m_eda_value_combo);
	m_eda_pool_label = new QLabel(tr("Pool by"));
	m_eda_pool_label->setVisible(false);
	eda_vars->addWidget(m_eda_pool_label);
	m_eda_pool_combo = new QComboBox;
	m_eda_pool_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_pool_combo->setToolTip(tr("Average the observations of each level of a variable (e.g. each speaker) before "
	                                "plotting. Scatter plots and formant charts then show one point per speaker, or "
	                                "per speaker and group. In the other plots, the means, the proportions, the boxes "
	                                "and their intervals are those of the speakers, who all have the same weight."));
	m_eda_pool_combo->setVisible(false);
	eda_vars->addWidget(m_eda_pool_combo);
	m_eda_style_label = new QLabel(tr("Style"));
	m_eda_style_label->setVisible(false);
	eda_vars->addWidget(m_eda_style_label);
	m_eda_style_combo = new QComboBox;
	m_eda_style_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_style_combo->setToolTip(tr("Show a second categorical variable (e.g. condition) with the type of the lines and "
	                                 "the shape of the points. Color still encodes the Group variable."));
	m_eda_style_combo->setVisible(false);
	eda_vars->addWidget(m_eda_style_combo);
	m_eda_label_label = new QLabel(tr("Label"));
	m_eda_label_label->setVisible(false);
	eda_vars->addWidget(m_eda_label_label);
	m_eda_label_combo = new QComboBox;
	m_eda_label_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_label_combo->setToolTip(tr("Render the value of a variable as text at each data point"));
	m_eda_label_combo->setVisible(false);
	eda_vars->addWidget(m_eda_label_combo);
	m_eda_path_label = new QLabel(tr("Path by"));
	m_eda_path_label->setVisible(false);
	eda_vars->addWidget(m_eda_path_label);
	m_eda_path_combo = new QComboBox;
	m_eda_path_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_path_combo->setToolTip(tr("Show the movement of each group in the vowel space instead of its points: its mean "
	                                "position at each time point, or at each level of a variable such as the decade or "
	                                "the age group, joined by a line that ends with an arrow"));
	m_eda_path_combo->setVisible(false);
	eda_vars->addWidget(m_eda_path_combo);
	m_eda_facet_label = new QLabel(tr("Facet"));
	m_eda_facet_label->setVisible(false);
	eda_vars->addWidget(m_eda_facet_label);
	m_eda_facet_combo = new QComboBox;
	m_eda_facet_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_facet_combo->setToolTip(tr("Split the plot into one panel per level of a categorical variable "
	                                  "(small multiples). Combines with Group: facet by speaker, group by "
	                                  "condition → overlaid histograms per speaker."));
	m_eda_facet_combo->setVisible(false);
	eda_vars->addWidget(m_eda_facet_combo);
	m_eda_facet_rows_label = new QLabel(tr("Facet rows"));
	m_eda_facet_rows_label->setVisible(false);
	eda_vars->addWidget(m_eda_facet_rows_label);
	m_eda_facet_rows_combo = new QComboBox;
	m_eda_facet_rows_combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_eda_facet_rows_combo->setToolTip(tr("Lay the panels out as a table: the levels of Facet are the columns, and those of "
	                                      "this variable the rows"));
	m_eda_facet_rows_combo->setVisible(false);
	eda_vars->addWidget(m_eda_facet_rows_combo);

	// Keep each combo's size hint content-independent: by default a combo
	// sizes its minimum to its widest item, so a single long column name
	// (e.g. "attractor. frequency") would inflate every variable combo and,
	// with eight of them in this non-wrapping row, push the EDA tab's
	// minimum width past what a 15" screen can grant while still leaving
	// room for the side docks. AdjustToMinimumContentsLengthWithIcon caps
	// the hint at a fixed character count instead; the combos stay
	// Expanding, so they still grow to fill width when space allows, and
	// the QScrollArea below absorbs any overflow at narrow widths.
	for (QComboBox *c : {m_eda_plot_type_combo, m_eda_x_combo, m_eda_y_combo, m_eda_z_combo, m_eda_series_combo,
	                     m_eda_group_combo, m_eda_pool_combo, m_eda_style_combo,
	                     m_eda_label_combo, m_eda_path_combo, m_eda_facet_combo, m_eda_color_combo,
	                     m_eda_value_combo, m_eda_facet_rows_combo, m_eda_more_y[0].combo, m_eda_more_y[1].combo,
	                     m_eda_more_y[2].combo})
	{
		c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		c->setMinimumContentsLength(14);
	}

	// The labels of the choices, in the secondary text colour (as in the other tabs' strips).
	for (QLabel *label : {m_eda_plot_type_label, m_eda_x_slot_label, m_eda_y_slot_label, m_eda_z_slot_label,
	                      m_eda_series_label,
	                      m_eda_group_label,
	                      m_eda_pool_label, m_eda_style_label, m_eda_label_label, m_eda_path_label,
	                      m_eda_facet_label, m_eda_facet_rows_label, m_eda_color_label, m_eda_cells_label, m_eda_value_label})
		Theme::setTone(label, TextTone::Hint);

	// Row 2: secondary options (bins, checkboxes, smoothing)
	auto *eda_options = new FlowLayout(6, 4);
	m_bins_label = new QLabel(tr("Bins"));
	eda_options->addWidget(m_bins_label);
	m_bins_spin = new QSpinBox;
	m_bins_spin->setRange(0, 200);
	m_bins_spin->setValue(0); // 0 = auto (Sturges' rule)
	m_bins_spin->setSpecialValueText(tr("Auto"));
	m_bins_spin->setToolTip(tr("Number of histogram bins (0 = automatic)"));
	eda_options->addWidget(m_bins_spin);
	m_eda_align_label = new QLabel(tr("Align"));
	m_eda_align_label->setVisible(false);
	eda_options->addWidget(m_eda_align_label);
	m_eda_align_combo = new QComboBox;
	m_eda_align_combo->addItem(tr("As is"), (int) eda::TimeAlignment::AsIs);
	m_eda_align_combo->addItem(tr("From onset"), (int) eda::TimeAlignment::FromOnset);
	m_eda_align_combo->addItem(tr("Normalized"), (int) eda::TimeAlignment::Normalized);
	m_eda_align_combo->setToolTip(tr("How the time of each track is aligned: as it is, as the time since the track's "
	                                 "first point, or rescaled from 0 to 1 within the track"));
	m_eda_align_combo->setVisible(false);
	eda_options->addWidget(m_eda_align_combo);
	m_eda_tracks_check = new QCheckBox(tr("Tracks"));
	m_eda_tracks_check->setChecked(true);
	m_eda_tracks_check->setToolTip(tr("Draw each track as a thin line. Click a track to open its source."));
	m_eda_tracks_check->setVisible(false);
	eda_options->addWidget(m_eda_tracks_check);
	m_eda_smooth_check = new QCheckBox(tr("Smooth"));
	m_eda_smooth_check->setChecked(true);
	m_eda_smooth_check->setToolTip(tr("Draw the tracks and the mean as smooth curves through the measured points "
	                                  "rather than straight segments. The curves never overshoot: their peaks and "
	                                  "valleys are at measured points."));
	m_eda_smooth_check->setVisible(false);
	eda_options->addWidget(m_eda_smooth_check);
	m_eda_centre_label = new QLabel(tr("Line"));
	m_eda_centre_label->setVisible(false);
	eda_options->addWidget(m_eda_centre_label);
	m_eda_centre_combo = new QComboBox;
	m_eda_centre_combo->addItem(tr("Mean"), QStringLiteral("mean"));
	m_eda_centre_combo->addItem(tr("Median"), QStringLiteral("median"));
	m_eda_centre_combo->addItem(tr("None"), QString());
	m_eda_centre_combo->setVisible(false);
	eda_options->addWidget(m_eda_centre_combo);
	m_eda_bar_layout_label = new QLabel(tr("Bars"));
	m_eda_bar_layout_label->setVisible(false);
	eda_options->addWidget(m_eda_bar_layout_label);
	m_eda_bar_layout_combo = new QComboBox;
	m_eda_bar_layout_combo->addItem(tr("Side by side"), (int) PlotWidget::BarLayout::Dodge);
	m_eda_bar_layout_combo->addItem(tr("Stacked"), (int) PlotWidget::BarLayout::Stack);
	m_eda_bar_layout_combo->addItem(tr("100 %"), (int) PlotWidget::BarLayout::Fill);
	m_eda_bar_layout_combo->setToolTip(tr("How the bars of the groups are laid out: side by side, stacked, or stacked "
	                                      "to 100 % to show the share of each group within each category"));
	m_eda_bar_layout_combo->setVisible(false);
	eda_options->addWidget(m_eda_bar_layout_combo);
	m_eda_errbar_label = new QLabel(tr("Error bars"));
	m_eda_errbar_label->setVisible(false);
	eda_options->addWidget(m_eda_errbar_label);
	m_eda_errbar_combo = new QComboBox;
	m_eda_errbar_combo->addItem(tr("95% CI"), (int) eda::ErrorBar::CI);
	m_eda_errbar_combo->addItem(tr("± 1 SE"), (int) eda::ErrorBar::SE);
	m_eda_errbar_combo->addItem(tr("± 1 SD"), (int) eda::ErrorBar::SD);
	m_eda_errbar_combo->addItem(tr("None"), (int) eda::ErrorBar::None);
	m_eda_errbar_combo->setToolTip(tr("What the error bars of the means show: a 95% confidence interval of the mean "
	                                  "(Student t), the mean ± 1 standard error, or the mean ± 1 standard deviation"));
	m_eda_errbar_combo->setVisible(false);
	eda_options->addWidget(m_eda_errbar_combo);
	m_eda_points_check = new QCheckBox(tr("Points"));
	m_eda_points_check->setToolTip(tr("Draw every value as a point, spread sideways so that they do not overlap. "
	                                  "Click a point to open its source."));
	m_eda_points_check->setVisible(false);
	eda_options->addWidget(m_eda_points_check);
	m_eda_violin_check = new QCheckBox(tr("Violins"));
	m_eda_violin_check->setToolTip(tr("Draw the distribution of each box as a violin (kernel density, over the range "
	                                  "of the values), with a narrower box inside"));
	m_eda_violin_check->setVisible(false);
	eda_options->addWidget(m_eda_violin_check);
	m_eda_regline_check = new QCheckBox(tr("Regression line"));
	m_eda_regline_check->setToolTip(tr("Overlay an OLS regression line on the scatter plot. "
	                                    "With grouping, draws one line per group, clipped to "
	                                    "each group's own x-range."));
	m_eda_regline_check->setVisible(false);
	eda_options->addWidget(m_eda_regline_check);
	m_eda_formant_pair_label = new QLabel(tr("Chart"));
	m_eda_formant_pair_label->setVisible(false);
	eda_options->addWidget(m_eda_formant_pair_label);
	m_eda_formant_pair_combo = new QComboBox;
	m_eda_formant_pair_combo->addItem(tr("F1 × F2"), (int) FormantPair::F1F2);
	m_eda_formant_pair_combo->addItem(tr("F2 × F3"), (int) FormantPair::F2F3);
	m_eda_formant_pair_combo->addItem(tr("F1 × F2 × F3 (3D)"), (int) FormantPair::F1F2F3);
	m_eda_formant_pair_combo->setToolTip(tr("The formants to plot: F1 against F2, F3 against F2 (e.g. for front rounded "
	                                        "vowels), or all three in a 3D chart that you can rotate"));
	m_eda_formant_pair_combo->setVisible(false);
	eda_options->addWidget(m_eda_formant_pair_combo);
	m_eda_scale_label = new QLabel(tr("Scale"));
	m_eda_scale_label->setVisible(false);
	eda_options->addWidget(m_eda_scale_label);
	m_eda_scale_combo = new QComboBox;
	m_eda_scale_combo->addItem(tr("Hz"), (int) FormantScale::Hz);
	m_eda_scale_combo->addItem(tr("Bark"), (int) FormantScale::Bark);
	m_eda_scale_combo->addItem(tr("ERB"), (int) FormantScale::Erb);
	m_eda_scale_combo->setToolTip(tr("Plot the frequencies in Hz, or converted to an auditory scale: Bark "
	                                 "(Traunmüller 1990) or ERB-rate (Glasberg & Moore 1990). Means and ellipses are "
	                                 "computed on the converted values."));
	m_eda_scale_combo->setVisible(false);
	eda_options->addWidget(m_eda_scale_combo);
	m_eda_loess_check = new QCheckBox(tr("LOESS"));
	m_eda_loess_check->setToolTip(tr("Overlay a LOESS smoother (local quadratic regression, as R's loess) with its 95% "
	                                 "confidence band: one curve per group, over the range of the group's values"));
	m_eda_loess_check->setVisible(false);
	eda_options->addWidget(m_eda_loess_check);
	m_eda_logistic_check = new QCheckBox(tr("Logistic curve"));
	m_eda_logistic_check->setToolTip(tr("Overlay the logistic regression of Y on X with its 95% confidence band: one curve per group. "
	                                    "With Pool by, the curve has no band, since it would treat the observations as independent."));
	m_eda_logistic_check->setVisible(false);
	eda_options->addWidget(m_eda_logistic_check);
	m_eda_span_label = new QLabel(tr("Span"));
	m_eda_span_label->setVisible(false);
	eda_options->addWidget(m_eda_span_label);
	m_eda_span_spin = new QDoubleSpinBox;
	m_eda_span_spin->setRange(0.10, 1.00);
	m_eda_span_spin->setSingleStep(0.05);
	m_eda_span_spin->setDecimals(2);
	m_eda_span_spin->setValue(0.75);
	m_eda_span_spin->setToolTip(tr("Fraction of the points in each local fit (R's default: 0.75). Smaller values follow "
	                               "the data more closely; larger values give a smoother curve."));
	m_eda_span_spin->setVisible(false);
	eda_options->addWidget(m_eda_span_spin);
	m_eda_hist_show_label = new QLabel(tr("Show"));
	m_eda_hist_show_label->setVisible(false);
	eda_options->addWidget(m_eda_hist_show_label);
	m_eda_hist_show_combo = new QComboBox;
	m_eda_hist_show_combo->addItem(tr("Bars"), QStringLiteral("bars"));
	m_eda_hist_show_combo->addItem(tr("Bars + density"), QStringLiteral("both"));
	m_eda_hist_show_combo->addItem(tr("Density"), QStringLiteral("density"));
	m_eda_hist_show_combo->addItem(tr("Ridgelines"), QStringLiteral("ridges"));
	m_eda_hist_show_combo->setToolTip(tr("Show the histogram's bars, the bars with a kernel density curve scaled to "
	                                     "them, or only the density curves (one per group, each of area 1, so that "
	                                     "groups of different sizes compare), in the same frame or each on a row of its own "
	                                     "(ridgelines)"));
	m_eda_hist_show_combo->setVisible(false);
	eda_options->addWidget(m_eda_hist_show_combo);
	m_eda_contour_check = new QCheckBox(tr("Contours"));
	m_eda_contour_check->setVisible(false);
	eda_options->addWidget(m_eda_contour_check);
	m_eda_bw_label = new QLabel(tr("Smoothing"));
	m_eda_bw_label->setVisible(false);
	eda_options->addWidget(m_eda_bw_label);
	m_eda_bw_slider = new QSlider(Qt::Horizontal);
	m_eda_bw_slider->setRange(10, 500);
	m_eda_bw_slider->setValue(100);
	m_eda_bw_slider->setFixedWidth(120);
	m_eda_bw_slider->setToolTip(tr("Bandwidth adjustment factor (1.00 = default Silverman rule, "
	                                "lower = more detail, higher = smoother)"));
	m_eda_bw_slider->setVisible(false);
	eda_options->addWidget(m_eda_bw_slider);
	m_eda_bw_spin = new QDoubleSpinBox;
	m_eda_bw_spin->setRange(0.10, 5.00);
	m_eda_bw_spin->setSingleStep(0.05);
	m_eda_bw_spin->setDecimals(2);
	m_eda_bw_spin->setValue(1.00);
	m_eda_bw_spin->setFixedWidth(65);
	m_eda_bw_spin->setVisible(false);
	eda_options->addWidget(m_eda_bw_spin);
	m_eda_mean_check = new QCheckBox(tr("Means"));
	m_eda_mean_check->setToolTip(tr("Show the mean of each group"));
	m_eda_mean_check->setVisible(false);
	eda_options->addWidget(m_eda_mean_check);
	m_eda_ellipse_check = new QCheckBox(tr("Ellipses"));
	m_eda_ellipse_check->setToolTip(tr("Show confidence ellipses around each group"));
	m_eda_ellipse_check->setVisible(false);
	eda_options->addWidget(m_eda_ellipse_check);
	m_eda_ellipse_spin = new QSpinBox;
	m_eda_ellipse_spin->setRange(50, 99);
	m_eda_ellipse_spin->setValue(68);
	m_eda_ellipse_spin->setSuffix(QStringLiteral("%"));
	m_eda_ellipse_spin->setToolTip(tr("Confidence level for the ellipses (68% \u2248 1\u03C3, 95% \u2248 2\u03C3)"));
	m_eda_ellipse_spin->setVisible(false);
	eda_options->addWidget(m_eda_ellipse_spin);
	m_eda_show_points_check = new QCheckBox(tr("Points"));
	m_eda_show_points_check->setToolTip(tr("Draw the points. If there are so many of them that they hide each other, contours or "
	                                       "ellipses alone may be easier to read."));
	m_eda_show_points_check->setChecked(true);
	m_eda_show_points_check->setVisible(false);
	eda_options->addWidget(m_eda_show_points_check);
	m_eda_formant_check = new QCheckBox(tr("Formant chart"));
	m_eda_formant_check->setToolTip(tr("Reverse both axes (high values at bottom-left, as in F1\u00D7F2 plots)"));
	m_eda_formant_check->setVisible(false);
	eda_options->addWidget(m_eda_formant_check);
	m_eda_same_panel_check = new QCheckBox(tr("Same panel"));
	m_eda_same_panel_check->setToolTip(tr("Draw all the measurements on the same axes, as in a chart of the formants over time. "
	                                      "They must have the same unit."));
	m_eda_same_panel_check->setVisible(false);
	eda_options->addWidget(m_eda_same_panel_check);
	m_eda_axes_label = new QLabel(tr("Shared axes"));
	m_eda_axes_label->setVisible(false);
	eda_options->addWidget(m_eda_axes_label);
	// The data of each entry: whether X (1) and Y (2) are free.
	m_eda_axes_combo = new QComboBox;
	m_eda_axes_combo->addItem(tr("Both"), 0);
	m_eda_axes_combo->addItem(tr("X only"), 2);
	m_eda_axes_combo->addItem(tr("Y only"), 1);
	m_eda_axes_combo->addItem(tr("None"), 3);
	m_eda_axes_combo->setToolTip(tr("The axes that have the same limits in every panel. The panels cannot be compared at a glance "
	                                "along an axis that is not shared. In a table of panels, such an axis is still the same within "
	                                "a column (X) or a row (Y)."));
	m_eda_axes_combo->setVisible(false);
	eda_options->addWidget(m_eda_axes_combo);
	auto make_scale = [&](QLabel *&label, QComboBox *&combo, const QString &text) {
		label = new QLabel(text);
		label->setVisible(false);
		eda_options->addWidget(label);
		combo = new QComboBox;
		combo->addItem(tr("Linear"), (int) AxisScale::Linear);
		combo->addItem(tr("Logarithmic"), (int) AxisScale::Log);
		combo->addItem(tr("Semitones"), (int) AxisScale::Semitones);
		combo->setToolTip(tr("The scale of the axis. The statistics are computed on it: with a logarithmic scale, or with semitones "
		                     "(relative to 100 Hz), the mean is the geometric mean. Zero and negative values cannot be shown."));
		combo->setVisible(false);
		eda_options->addWidget(combo);
	};
	make_scale(m_eda_x_scale_label, m_eda_x_scale_combo, tr("X scale"));
	make_scale(m_eda_y_scale_label, m_eda_y_scale_combo, tr("Y scale"));
	for (QLabel *label : { m_eda_axes_label, m_eda_x_scale_label, m_eda_y_scale_label }) Theme::setTone(label, TextTone::Hint);
	Theme::setTone(m_bins_label, TextTone::Hint);
	Theme::setTone(m_eda_bw_label, TextTone::Hint);
	Theme::setTone(m_eda_align_label, TextTone::Hint);
	Theme::setTone(m_eda_centre_label, TextTone::Hint);
	Theme::setTone(m_eda_span_label, TextTone::Hint);
	Theme::setTone(m_eda_formant_pair_label, TextTone::Hint);
	Theme::setTone(m_eda_scale_label, TextTone::Hint);
	Theme::setTone(m_eda_hist_show_label, TextTone::Hint);
	Theme::setTone(m_eda_bar_layout_label, TextTone::Hint);
	Theme::setTone(m_eda_errbar_label, TextTone::Hint);

	auto *eda_controls_layout = new QVBoxLayout;
	eda_controls_layout->setContentsMargins(12, 8, 12, 8);
	eda_controls_layout->setSpacing(6);
	eda_controls_layout->addLayout(eda_vars);
	eda_controls_layout->addLayout(eda_options);

	auto *eda_controls_widget = new QWidget;
	eda_controls_widget->setObjectName(QStringLiteral("resultControlsContent"));
	eda_controls_widget->setLayout(eda_controls_layout);

	// Host the controls in a QScrollArea so the toolbar's combined minimum
	// width does NOT propagate up to the EDA tab (and from there, via the
	// viewer, to the QMainWindow central widget — which would crush the
	// file-manager and information docks and leave their splitters
	// unmovable). The scroll area reports its own small minimum size hint,
	// so the EDA tab can shrink freely; the rows of choices wrap onto more
	// lines when the tab is narrow (FlowLayout), and the height is fixed to
	// that of the wrapped rows (see fitEdaControls), so the strip never
	// steals more vertical space from the plot than it needs.
	auto *eda_scroll = new QScrollArea;
	eda_scroll->setObjectName(QStringLiteral("resultControls"));
	eda_scroll->setWidget(eda_controls_widget);
	eda_scroll->setWidgetResizable(true);
	eda_scroll->setFrameShape(QFrame::NoFrame);
	eda_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	// The rows wrap instead of scrolling sideways.
	eda_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	eda_scroll->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	// The strip is as tall as its visible rows (the second one depends on the plot type), plus room for the
	// horizontal scroll bar when it is shown: see fitEdaControls(), called whenever the controls change.
	m_eda_controls_scroll = eda_scroll;
	eda_controls_widget->installEventFilter(this);
	eda_scroll->installEventFilter(this);
	fitEdaControls();

	// ── Summary table ──
	// The button strip mirrors the post-hoc tab pattern: a top row with
	// stretch + icon-and-label buttons, so the save/copy paths are visible
	// at a glance rather than hidden behind a right-click.
	auto *eda_summary_widget = new QWidget;
	auto *eda_summary_layout = new QVBoxLayout(eda_summary_widget);
	eda_summary_layout->setContentsMargins(0, 0, 0, 0);
	eda_summary_layout->setSpacing(4);

	// Heading in small capitals, with compact Copy and Save buttons on its right.
	auto *eda_summary_top = new QHBoxLayout;
	eda_summary_top->setContentsMargins(12, 8, 8, 2);
	eda_summary_top->setSpacing(4);
	auto *eda_summary_title = new QLabel(tr("Summary"));
	Theme::makeSectionLabel(eda_summary_title);
	eda_summary_top->addWidget(eda_summary_title);
	eda_summary_top->addStretch();
	auto makeSummaryButton = [](const QString &icon, const QString &text, const QString &tip) {
		auto *button = new QToolButton;
		button->setIcon(Theme::icon(icon));
		button->setText(text);
		button->setToolTip(tip);
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		button->setAutoRaise(true);
		return button;
	};
	auto *eda_summary_copy_button = makeSummaryButton(QStringLiteral(":/icons/clipboard-copy.svg"), tr("Copy"),
	                                                   tr("Copy the summary table to the clipboard as tab-separated values"));
	eda_summary_top->addWidget(eda_summary_copy_button);
	auto *eda_summary_save_button = makeSummaryButton(QStringLiteral(":/icons/save.svg"), tr("Save as…"),
	                                                   tr("Save the summary table (click the arrow to choose the format)"));
	eda_summary_save_button->setObjectName(QStringLiteral("save_eda_summary"));
	auto *eda_summary_save_menu = new QMenu(this);
	auto *summary_xlsx = eda_summary_save_menu->addAction(tr("Excel workbook (XLSX)..."), this, [this]() { onSaveEdaSummary(TableFormat::Xlsx); });
	auto *summary_csv = eda_summary_save_menu->addAction(tr("CSV file..."), this, [this]() { onSaveEdaSummary(TableFormat::Csv); });
	showDefaultFormatFirst(eda_summary_save_menu, summary_xlsx, summary_csv);
	eda_summary_save_button->setMenu(eda_summary_save_menu);
	eda_summary_save_button->setPopupMode(QToolButton::MenuButtonPopup);
	eda_summary_top->addWidget(eda_summary_save_button);
	eda_summary_layout->addLayout(eda_summary_top);

	m_eda_summary = new QTableWidget;
	m_eda_summary->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_eda_summary->setSelectionMode(QAbstractItemView::NoSelection);
	m_eda_summary->setAlternatingRowColors(true);
	m_eda_summary->verticalHeader()->setVisible(false);
	m_eda_summary->horizontalHeader()->setStretchLastSection(false);
	// Right-click anywhere in the table for Copy / Save as. The summary
	// is computed work the user wants to get out of the tab; without this
	// the only way to capture the numbers was to retype them.
	m_eda_summary->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_eda_summary, &QWidget::customContextMenuRequested,
	        this, &AnalysisView::onEdaSummaryContextMenu);
	connect(eda_summary_copy_button, &QToolButton::clicked,
	        this, &AnalysisView::onCopyEdaSummary);
	connect(eda_summary_save_button, &QToolButton::clicked,
	        this, [this]() { onSaveEdaSummary(TableFormat::Default); });
	eda_summary_layout->addWidget(m_eda_summary, 1);

	// ── Assemble: splitter between (plot + controls) and stats ──
	auto *eda_top = new QWidget;
	auto *eda_top_layout = new QVBoxLayout(eda_top);
	eda_top_layout->setContentsMargins(0, 0, 0, 0);
	eda_top_layout->setSpacing(4);
	eda_top_layout->addWidget(m_eda_plot, 1);

	// Empty-state hint shown just below the plot when the current variable
	// selection doesn't fit the requested plot type. Italic gray so it reads
	// as advisory text rather than chrome; hidden when validation passes.
	m_eda_hint_label = new QLabel;
	Theme::setTone(m_eda_hint_label, TextTone::Hint, true);
	m_eda_hint_label->setContentsMargins(8, 2, 8, 2);
	m_eda_hint_label->setVisible(false);
	m_eda_hint_label->setWordWrap(true);
	eda_top_layout->addWidget(m_eda_hint_label);

	// The choices sit above the plot, under the toolbar, as in the other tabs.
	eda_layout->addWidget(eda_scroll);

	// Wire the EDA DetachablePlot. The plot lives at index 0 of
	// eda_top_layout (above the hint label); on reattach we re-insert at
	// that same index.
	m_eda_detach.plot          = m_eda_plot;
	m_eda_detach.home_layout   = eda_top_layout;
	m_eda_detach.home_index    = 0;
	m_eda_detach.home_stretch  = 1;
	m_eda_detach.window_title  = tr("Explore plot");
	m_eda_detach.detach_action = eda_detach_action;
	m_eda_detach.placeholder_text = tr(
	    "Plot detached — close the floating window or click Reattach to return it here.");

	auto *eda_splitter = new QSplitter(Qt::Vertical);
	eda_splitter->addWidget(eda_top);
	eda_splitter->addWidget(eda_summary_widget);
	eda_splitter->setStretchFactor(0, 3);
	eda_splitter->setStretchFactor(1, 1);
	eda_layout->addWidget(eda_splitter, 1);

	m_eda_tab = eda_widget;
	m_right_tabs->addTab(eda_widget, tr("Explore"));
	m_right_tabs->setTabToolTip(m_right_tabs->count() - 1, tr("Explore the data: visualize variables before fitting a model"));

	splitter->addWidget(m_right_tabs);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	auto *content = new QWidget;
	auto *content_layout = new QVBoxLayout(content);
	content_layout->setContentsMargins(6, 6, 6, 6);
	content_layout->addWidget(splitter);
	main_layout->addWidget(content, 1);

	// ── Connections ─────────────────────────────────────────────────

	connect(m_fit_button, &QPushButton::clicked, this, &AnalysisView::onFit);
	connect(m_formula_edit, &QLineEdit::returnPressed, this, &AnalysisView::onFit);
	connect(m_model_list, &QListWidget::currentRowChanged, this, &AnalysisView::onModelSelected);
	connect(m_model_list, &QListWidget::itemSelectionChanged, this, [this]() {
		auto selected = m_model_list->selectedItems();
		if (selected.size() == 1)
		{
			int row = m_model_list->row(selected.first());
			if (row != m_current_model)
				return; // currentRowChanged will handle it
			// Current row didn't change but selection collapsed to one item
			// (e.g. after a Compare): force a display refresh.
			displayModel(row);
		}
	});
	connect(m_delete_action, &QAction::triggered, this, &AnalysisView::onDeleteModel);
	connect(m_compare_button, &QPushButton::clicked, this, &AnalysisView::onCompareModels);
	connect(m_add_to_data_action, &QAction::triggered, this, &AnalysisView::onAddToData);
	connect(m_export_r_action, &QAction::triggered, this, &AnalysisView::onExportToR);
	connect(m_model_list, &QListWidget::customContextMenuRequested,
	        this, &AnalysisView::onModelListContextMenu);
	connect(m_model_list, &QListWidget::itemDoubleClicked, this, &AnalysisView::onRenameModel);
	connect(m_column_list, &QListWidget::itemDoubleClicked, this, &AnalysisView::onColumnDoubleClicked);
	connect(m_column_list, &QListWidget::customContextMenuRequested, this, &AnalysisView::onColumnContextMenu);
	connect(m_plot_type_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onPlotTypeChanged);
	connect(m_posterior_predictors_combo, &CheckableComboBox::checkedItemsChanged,
	        this, [this](const QStringList &) { updateDiagnosticPlot(); });
	connect(m_blup_check, &QCheckBox::toggled, this, [this](bool) {
		if (m_current_model >= 0 && m_current_model < m_analysis->model_count()) {
			auto &m = m_analysis->model(m_current_model);
			m_summary->setPlainText(formatSummary(m));
			updateSummaryReport(m);
		}
	});
	connect(m_eda_y_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_x_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_bins_spin, QOverload<int>::of(&QSpinBox::valueChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_regline_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_hist_show_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_bw_slider, &QSlider::valueChanged, this, [this](int v) {
		m_eda_bw_spin->blockSignals(true);
		m_eda_bw_spin->setValue(v / 100.0);
		m_eda_bw_spin->blockSignals(false);
		onEdaChanged();
	});
	connect(m_eda_bw_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
		m_eda_bw_slider->blockSignals(true);
		m_eda_bw_slider->setValue(qRound(v * 100.0));
		m_eda_bw_slider->blockSignals(false);
		onEdaChanged();
	});
	connect(m_eda_group_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaGroupChanged);
	for (auto *combo : { m_eda_color_combo, m_eda_cells_combo, m_eda_value_combo })
		connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaColorChanged);
	connect(m_eda_pool_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_style_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_label_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_path_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_facet_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_series_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_align_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_tracks_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_smooth_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_centre_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_bar_layout_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_errbar_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_points_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_loess_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_logistic_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_z_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_scale_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_formant_pair_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
		applyFormantPair(true);
		onEdaChanged();
	});
	connect(m_eda_span_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_violin_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	for (auto *combo : { m_eda_facet_rows_combo, m_eda_axes_combo, m_eda_more_y[0].combo, m_eda_more_y[1].combo, m_eda_more_y[2].combo })
		connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaChanged);
	for (auto *combo : { m_eda_x_scale_combo, m_eda_y_scale_combo })
		connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaScaleChanged);
	connect(m_eda_same_panel_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_add_y_button, &QToolButton::clicked, this, [this]() {
		if (m_eda_more_y_count == m_eda_more_y.size()) return;
		QSignalBlocker blocker(m_eda_more_y[m_eda_more_y_count].combo);
		m_eda_more_y[m_eda_more_y_count++].combo->setCurrentIndex(0);
		onEdaChanged();
	});
	// Plot type uses its own slot so we can apply per-type defaults (Mean /
	// Ellipse / Density / Regline) once at the moment of change, before
	// triggering the redraw. onEdaChanged is invoked at the end of that slot.
	connect(m_eda_plot_type_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onEdaPlotTypeChanged);
	connect(m_eda_mean_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_ellipse_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_contour_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_show_points_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);
	connect(m_eda_ellipse_spin, QOverload<int>::of(&QSpinBox::valueChanged), this, &AnalysisView::onEdaChanged);
	connect(m_eda_formant_check, &QCheckBox::toggled, this, &AnalysisView::onEdaChanged);

	// Click-to-source on the EDA plot: forward to MainWindow with the current
	// analysis source. PlotWidget never emits INVALID_ROW, so no extra guard
	// is needed beyond checking that we still have a source.
	connect(m_eda_plot, &PlotWidget::pointClicked, this, [this](intptr_t row) {
		if (!m_analysis->has_source())
			return;
		emit requestOpenSourceRow(m_analysis->source(), row);
	});

	// Click-to-source on the Diagnostics plot: same as EDA. Source-row
	// vectors are populated by plotResidualsVsFitted / plotQQ /
	// plotScaledResidualsVsFitted / plotScaledResidualQQ when the model
	// carries source_rows; if it doesn't (e.g. older .phon-analysis files),
	// the plot is silently inert. Posterior-density plots are line plots
	// with no per-observation points, so they're inert by construction.
	connect(m_plot, &PlotWidget::pointClicked, this, [this](intptr_t row) {
		if (!m_analysis->has_source())
			return;
		emit requestOpenSourceRow(m_analysis->source(), row);
	});

	// The observations and the partial residuals of the Effects plot, likewise.
	connect(m_effects_plot, &PlotWidget::pointClicked, this, [this](intptr_t row) {
		if (!m_analysis->has_source())
			return;
		emit requestOpenSourceRow(m_analysis->source(), row);
	});

	connect(eda_detach_action, &QAction::triggered, this, &AnalysisView::onDetachEdaPlot);
	connect(diag_detach_action, &QAction::triggered, this, &AnalysisView::onDetachDiagPlot);
	connect(effects_detach_action, &QAction::triggered, this, &AnalysisView::onDetachEffectsPlot);
	connect(m_formula_edit, &QLineEdit::textChanged, this, &AnalysisView::updateColumnMarkers);
	connect(m_formula_edit, &QLineEdit::textChanged, this, [this](const QString &) {
		updateMethodVisibility();
		updateArVisibility();
	});
	connect(m_posthoc_factor_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onPostHocChanged);
	connect(m_posthoc_by_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onPostHocChanged);
	connect(m_posthoc_trend_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onPostHocChanged);
	connect(m_posthoc_adj_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AnalysisView::onPostHocChanged);
	connect(m_posthoc_conf_spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &AnalysisView::onPostHocChanged);

	connect(m_effects_focal_combo,
	        QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, [this](int) {
		        refreshEffectsSecondAxis();
		        onEffectsFocalChanged();
	        });
	connect(m_effects_by_combo,
	        QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &AnalysisView::onEffectsFocalChanged);
	connect(m_effects_y_combo,
	        QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &AnalysisView::onEffectsFocalChanged);
	// Random-group combobox: when the user switches groups, repopulate the
	// levels checklist and toggle the By-combo enabled state. Also triggers
	// a re-render via onEffectsFocalChanged at the end.
	connect(m_effects_re_combo,
	        QOverload<int>::of(&QComboBox::currentIndexChanged),
	        this, &AnalysisView::onEffectsRandomChanged);
	// Levels checklist: re-render whenever the user toggles a level.
	connect(m_effects_re_levels, &CheckableComboBox::checkedItemsChanged,
	        this, [this](const QStringList &) { updateEffectsPlot(); });
	// "Show CI" checkbox: re-render with the new flag.
	connect(m_effects_show_ci_check, &QCheckBox::toggled,
	        this, [this](bool) { updateEffectsPlot(); });
	// "Show legend" checkbox: re-render with the new flag.
	connect(m_effects_show_legend_check, &QCheckBox::toggled,
	        this, [this](bool) { updateEffectsPlot(); });

	// Initial enabled state for the three detach actions. Plots have
	// no data yet, so all three start disabled; updateDetachActionsEnabled()
	// is called whenever a plot is populated or cleared to keep this
	// in sync.
	updateDetachActionsEnabled();
}

} // namespace phonometrica
