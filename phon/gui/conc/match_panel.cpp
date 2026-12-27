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

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/conc/concordance_view.hpp>
#include <phon/gui/conc/match_panel.hpp>
#include <phon/gui/unit_header_view.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// A one-line label that elides its text in the middle to fit its width (the full text is in its tooltip).
class ElidingLabel final : public QLabel
{
public:

	using QLabel::QLabel;

	void setFullText(const QString &text)
	{
		m_text = text;
		elide();
	}

	QSize minimumSizeHint() const override { return {16, QLabel::minimumSizeHint().height()}; }
	QSize sizeHint() const override { return {16, QLabel::sizeHint().height()}; }

protected:

	void resizeEvent(QResizeEvent *event) override
	{
		QLabel::resizeEvent(event);
		elide();
	}

private:

	void elide() { QLabel::setText(fontMetrics().elidedText(m_text, Qt::ElideMiddle, std::max(16, width()))); }

	QString m_text;
};

// Targets this short are also shown large, in the glyph box (a phone, a syllable).
constexpr int GLYPH_MAX_CHARS = 3;

QString seconds(double t)
{
	return QString::number(t, 'f', 3);
}

} // namespace

MatchPanel::MatchPanel(QWidget *parent) :
		QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(14, 6, 14, 4);
	layout->setSpacing(10);

	m_heading = new QLabel(this);
	Theme::makeSectionLabel(m_heading);
	layout->addWidget(m_heading);

	// The active target, large, with where the match is.
	auto *heading = new QHBoxLayout;
	heading->setSpacing(12);
	m_glyph = new QLabel(this);
	m_glyph->setObjectName(QStringLiteral("inspectorGlyph"));
	m_glyph->setFixedSize(54, 54);
	m_glyph->setAlignment(Qt::AlignCenter);
	QFont glyph_font = ipaFont();
	glyph_font.setPixelSize(24);
	m_glyph->setFont(glyph_font);
	heading->addWidget(m_glyph);
	auto *titles = new QVBoxLayout;
	titles->setSpacing(2);
	m_target = new QLabel(this);
	QFont target_font = ipaFont();
	if (target_font.pointSizeF() > 0) target_font.setPointSizeF(target_font.pointSizeF() * 1.15);
	target_font.setWeight(QFont::DemiBold);
	m_target->setFont(target_font);
	m_target->setWordWrap(true);
	m_target->setTextInteractionFlags(Qt::TextSelectableByMouse);
	titles->addWidget(m_target);
	// The file (elided to the width beside the glyph), then the times and the layer, each on its own line.
	m_file = new ElidingLabel(this);
	Theme::setTone(m_file, TextTone::Hint);
	titles->addWidget(m_file);
	m_where = new QLabel(this);
	m_where->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_target->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	Theme::setTone(m_where, TextTone::Hint);
	titles->addWidget(m_where);
	heading->addLayout(titles, 1);
	heading->setAlignment(titles, Qt::AlignVCenter);
	layout->addLayout(heading);

	// The context, with the target in it.
	m_context = new QLabel(this);
	m_context->setObjectName(QStringLiteral("inspectorCard"));
	m_context->setAttribute(Qt::WA_StyledBackground, true);
	m_context->setWordWrap(true);
	m_context->setTextFormat(Qt::RichText);
	m_context->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_context->setFont(ipaFont());
	m_context->setContentsMargins(10, 8, 10, 8);
	layout->addWidget(m_context);

	m_other_targets = new QLabel(this);
	m_other_targets->setWordWrap(true);
	m_other_targets->setTextInteractionFlags(Qt::TextSelectableByMouse);
	Theme::setTone(m_other_targets, TextTone::Hint);
	layout->addWidget(m_other_targets);

	// The measurements of the row.
	m_values_box = new QWidget(this);
	auto *values = new QVBoxLayout(m_values_box);
	values->setContentsMargins(0, 0, 0, 0);
	values->setSpacing(6);
	auto *values_title = new QLabel(tr("Measurements"), m_values_box);
	Theme::makeSectionLabel(values_title);
	values->addWidget(values_title);
	m_values = new QGridLayout;
	m_values->setHorizontalSpacing(8);
	m_values->setVerticalSpacing(4);
	m_values->setColumnStretch(0, 1);
	values->addLayout(m_values);
	layout->addWidget(m_values_box);

	// What to do with the match.
	auto *buttons = new QHBoxLayout;
	buttons->setSpacing(6);
	m_play = new QPushButton(Theme::icon(QStringLiteral(":/icons/play.svg")), tr("Play"), this);
	m_play->setToolTip(tr("Play the match (Space)"));
	m_open = new QPushButton(Theme::icon(QStringLiteral(":/icons/external-link.svg")), tr("Open"), this);
	CommandRegistry::setToolTip(m_open, tr("Open the match in its annotation"), "view.run");
	// Icon only: with the two others, it fits the inspector's usual width.
	m_bookmark = new QPushButton(Theme::icon(QStringLiteral(":/icons/book-marked.svg")), QString(), this);
	m_bookmark->setToolTip(tr("Bookmark the match"));
	// Play and Open share the width of the panel (they shrink with it rather than widen it), Bookmark keeps its size.
	for (auto *button : {m_play, m_open})
	{
		button->setFocusPolicy(Qt::NoFocus);
		button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		button->setMinimumWidth(40);
		buttons->addWidget(button, 1);
	}
	m_bookmark->setFocusPolicy(Qt::NoFocus);
	buttons->addWidget(m_bookmark);
	layout->addLayout(buttons);
	connect(m_play, &QPushButton::clicked, this, [this]() { if (m_view) m_view->playCurrentMatch(); });
	connect(m_open, &QPushButton::clicked, this, [this]() { if (m_view) m_view->viewCurrentMatch(); });
	connect(m_bookmark, &QPushButton::clicked, this, [this]() { if (m_view) m_view->bookmarkCurrentMatch(); });

	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(60);
	connect(m_timer, &QTimer::timeout, this, &MatchPanel::refresh);

	// The context's colours are written into its text: write it again when the theme changes.
	connect(&Theme::instance(), &Theme::themeChanged, this, &MatchPanel::refresh);

	setView(nullptr);
}

void MatchPanel::setView(ConcordanceView *view)
{
	for (auto &c : m_connections)
		disconnect(c);
	m_connections.clear();
	m_view = view;
	if (view)
		m_connections << connect(view, &ConcordanceView::currentMatchChanged, m_timer, qOverload<>(&QTimer::start));
	refresh();
}

void MatchPanel::refresh()
{
	m_timer->stop();
	ConcordanceView::MatchSummary match;
	if (!m_view || !m_view->currentMatch(match))
	{
		setVisible(false);
		return;
	}
	setVisible(true);

	// "Match 12 of 1,047 · point 3 of 5"
	QString heading = tr("Match %1 of %2").arg(QLocale().toString(match.match + 1), QLocale().toString(match.match_count));
	if (match.point >= 0)
		heading += QStringLiteral(" · ") + tr("point %1 of %2").arg(match.point + 1).arg(match.point_count);
	m_heading->setText(heading);
	Theme::makeSectionLabel(m_heading);

	const QString target = match.targets.value(match.active_target - 1);
	const bool glyph = !target.isEmpty() && target.size() <= GLYPH_MAX_CHARS;
	m_glyph->setText(target);
	m_glyph->setVisible(glyph);
	m_target->setText(target.isEmpty() ? tr("(empty)") : target);
	static_cast<ElidingLabel *>(m_file)->setFullText(match.file);
	m_file->setToolTip(match.file_path);
	m_where->setText(tr("%1–%2 s\nlayer %3").arg(seconds(match.start), seconds(match.end)).arg(match.layer + 1));

	// The context: "… left [target] right …", the target in the emphasis colour (as in the concordance table).
	if (match.left_context.isEmpty() && match.right_context.isEmpty())
	{
		m_context->setVisible(false);
	}
	else
	{
		const QString dim = Theme::color(ThemeRole::Text2).name();
		const QString emphasis = Theme::color(ThemeRole::Emphasis).name();
		m_context->setText(QStringLiteral("<span style=\"color:%1\">%2</span> <b style=\"color:%3\">%4</b> "
		                                  "<span style=\"color:%1\">%5</span>")
		                   .arg(dim, match.left_context.toHtmlEscaped(), emphasis, target.toHtmlEscaped(),
		                        match.right_context.toHtmlEscaped()));
		m_context->setVisible(true);
	}

	// The other targets of a complex query.
	QStringList others;
	for (int t = 0; t < match.targets.size(); t++)
	{
		if (t + 1 != match.active_target)
			others << tr("Target %1: %2").arg(t + 1).arg(match.targets[t]);
	}
	m_other_targets->setText(others.join(QLatin1Char('\n')));
	m_other_targets->setVisible(!others.isEmpty());

	// The measurements: one row per column, its unit in the secondary colour.
	while (auto *item = m_values->takeAt(0))
	{
		delete item->widget();
		delete item;
	}
	for (int i = 0; i < match.values.size(); i++)
	{
		const auto &v = match.values[i];
		const bool with_unit = !v.unit.isEmpty() && !UnitHeaderView::nameShowsUnit(v.name, v.unit);
		auto *key = new QLabel(!with_unit ? v.name.toHtmlEscaped() : QStringLiteral("%1 <span style=\"color:%2\">%3</span>")
		                       .arg(v.name.toHtmlEscaped(), Theme::color(ThemeRole::Text3).name(), v.unit.toHtmlEscaped()));
		auto *value = new QLabel(v.text.isEmpty() ? QStringLiteral("—") : v.text);
		value->setFont(SignalPainter::monoFont(12.5));
		value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		value->setTextInteractionFlags(Qt::TextSelectableByMouse);
		m_values->addWidget(key, i, 0);
		m_values->addWidget(value, i, 1);
	}
	m_values_box->setVisible(!match.values.isEmpty());

	m_play->setEnabled(match.has_sound);
	m_play->setToolTip(match.has_sound ? tr("Play the match (Space)") : tr("The annotation is not bound to a sound file"));
}

} // namespace phonometrica
