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
#include <cmath>
#include <QApplication>
#include <QHelpEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTextLayout>
#include <QToolTip>
#include <phon/gui/report_view.hpp>
#include <phon/gui/theme/plot_palette.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

constexpr int PAD_X = 24;          // left and right margins of the report
constexpr int PAD_TOP = 20;
constexpr int PAD_BOTTOM = 28;
constexpr int BLOCK_GAP = 16;      // between blocks
constexpr int MAX_WIDTH = 1120;    // the report does not grow wider than this

constexpr int CARD_PAD = 16;       // inside a card
constexpr int CHILD_GAP = 12;      // between the blocks of a card
constexpr int CELL_PAD = 10;       // horizontal padding of table cells
constexpr int HEADER_ROW = 30;
constexpr int BODY_ROW = 36;
constexpr int AXIS_ROW = 22;
constexpr int FOREST_PAD = 12;     // inside a forest cell, on each side of the axis

QColor withAlpha(QColor c, double a)
{
	c.setAlphaF(a);
	return c;
}

QFont pixelFont(int px, int weight = QFont::Normal)
{
	QFont f = QApplication::font();
	f.setPixelSize(px);
	f.setWeight(QFont::Weight(weight));
	return f;
}

void fillRounded(QPainter &p, const QRectF &r, qreal radius, const QColor &fill, const QColor &border = QColor())
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(border.isValid() ? QPen(border, 1) : Qt::NoPen);
	p.setBrush(fill.isValid() ? QBrush(fill) : Qt::NoBrush);
	QRectF rr = border.isValid() ? r.adjusted(0.5, 0.5, -0.5, -0.5) : r;
	p.drawRoundedRect(rr, radius, radius);
	p.restore();
}

struct ChipColors { QColor bg, fg; };

ChipColors chipColors(ReportTone tone, const ReportStyle &s)
{
	switch (tone)
	{
		case ReportTone::Accent: return {s.accentSoft, s.accentInk};
		case ReportTone::Good: return {s.okSoft, s.ok};
		case ReportTone::Warning: return {s.warningSoft, s.warning};
		default: return {s.raised2, s.text2};
	}
}

QColor numberColor(ReportTone tone, const ReportStyle &s)
{
	switch (tone)
	{
		case ReportTone::Strong: return s.text1;
		case ReportTone::Dim: return s.text3;
		default: return s.text2;
	}
}

// Size of a chip showing `text` in `font`.
QSize chipSize(const QFont &font, const QString &text)
{
	QFontMetrics fm(font);
	return {fm.horizontalAdvance(text) + 16, fm.height() + 6};
}

void paintChip(QPainter &p, const QRect &r, const QString &text, const ChipColors &c, const QFont &font)
{
	fillRounded(p, r, r.height() / 2.0, c.bg);
	p.setFont(font);
	p.setPen(c.fg);
	p.drawText(r, Qt::AlignCenter, text);
}

// Height of `text` wrapped at `width`.
int wrappedHeight(const QFont &font, const QString &text, int width)
{
	if (text.isEmpty())
		return 0;
	QFontMetrics fm(font);
	return fm.boundingRect(QRect(0, 0, std::max(width, 10), 100000), Qt::TextWordWrap, text).height();
}

// Icons drawn as strokes in a circle of diameter `d` at `r`.
enum class Glyph { Check, Bang, Info, Dash, Arrow };

void paintGlyph(QPainter &p, const QRectF &r, Glyph glyph, const QColor &color, qreal width = 2)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	QPen pen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	const qreal x = r.left(), y = r.top(), w = r.width(), h = r.height();
	switch (glyph)
	{
		case Glyph::Check:
		{
			QPainterPath path;
			path.moveTo(x + 0.22 * w, y + 0.52 * h);
			path.lineTo(x + 0.42 * w, y + 0.70 * h);
			path.lineTo(x + 0.78 * w, y + 0.32 * h);
			p.drawPath(path);
			break;
		}
		case Glyph::Bang:
			p.drawLine(QPointF(x + w / 2, y + 0.25 * h), QPointF(x + w / 2, y + 0.58 * h));
			p.drawPoint(QPointF(x + w / 2, y + 0.75 * h));
			break;
		case Glyph::Info:
			p.drawPoint(QPointF(x + w / 2, y + 0.27 * h));
			p.drawLine(QPointF(x + w / 2, y + 0.45 * h), QPointF(x + w / 2, y + 0.75 * h));
			break;
		case Glyph::Dash:
			p.drawLine(QPointF(x + 0.28 * w, y + h / 2), QPointF(x + 0.72 * w, y + h / 2));
			break;
		case Glyph::Arrow:
		{
			p.drawLine(QPointF(x + 0.2 * w, y + h / 2), QPointF(x + 0.8 * w, y + h / 2));
			QPainterPath head;
			head.moveTo(x + 0.55 * w, y + 0.25 * h);
			head.lineTo(x + 0.8 * w, y + h / 2);
			head.lineTo(x + 0.55 * w, y + 0.75 * h);
			p.drawPath(head);
			break;
		}
	}
	p.restore();
}

// "−" (a real minus) for negative numbers.
QString tickLabel(double v)
{
	if (std::abs(v) < 1e-12) return QStringLiteral("0");
	QString s = QString::number(v, 'g', 4);
	if (s.startsWith(QLatin1Char('-')))
		s.replace(0, 1, QChar(0x2212));
	return s;
}

} // namespace


// ── Style ───────────────────────────────────────────────────────────────────────────────────────────────────────────

ReportStyle ReportStyle::current()
{
	return fromTokens(Theme::instance().tokens());
}

ReportStyle ReportStyle::light()
{
	return Theme::isDark() ? fromTokens(Theme::instance().lightVariant()) : current();
}

ReportStyle ReportStyle::fromTokens(const ThemeTokens &tokens)
{
	ReportStyle s;
	s.tokens = tokens;
	s.text = pixelFont(13);
	s.small = pixelFont(12);
	s.tiny = pixelFont(11);
	s.label = SignalPainter::labelFont();
	s.title = pixelFont(20, QFont::DemiBold);
	s.heading = pixelFont(14, QFont::DemiBold);
	s.mono = SignalPainter::monoFont(12);
	s.monoSmall = SignalPainter::monoFont(10.5);
	s.monoBig = SignalPainter::monoFont(20);

	s.surface = tokens[ThemeRole::Surface];
	s.raised = tokens[ThemeRole::Raised];
	s.raised2 = tokens[ThemeRole::Raised2];
	s.border = tokens[ThemeRole::Border];
	s.borderStrong = tokens[ThemeRole::BorderStrong];
	s.text1 = tokens[ThemeRole::Text];
	s.text2 = tokens[ThemeRole::Text2];
	s.text3 = tokens[ThemeRole::Text3];
	s.accent = tokens[ThemeRole::Accent];
	s.accentInk = tokens[ThemeRole::AccentInk];
	s.accentSoft = tokens[ThemeRole::AccentSoft];
	s.onAccent = tokens[ThemeRole::OnAccent];
	s.ok = tokens[ThemeRole::Ok];
	s.okSoft = withAlpha(s.ok, tokens.dark ? 0.13 : 0.10);
	s.okLine = withAlpha(s.ok, 0.38);
	s.warning = tokens[ThemeRole::Warning];
	s.warningSoft = withAlpha(s.warning, tokens.dark ? 0.13 : 0.10);
	s.warningLine = withAlpha(s.warning, 0.40);
	s.error = tokens[ThemeRole::Error];
	s.errorSoft = withAlpha(s.error, 0.12);
	return s;
}

QColor ReportColor::resolve(const ThemeTokens &tokens) const
{
	switch (m_kind)
	{
		case Kind::None: break;
		case Kind::Role: return tokens[m_role];
		case Kind::Group: return plotPalette(tokens.dark).groups[size_t(m_group) % 10];
	}
	return {};
}

QString ReportBlock::toolTip(const QPoint &, const QRect &, const ReportStyle &) const
{
	return {};
}


// ── TitleBlock ──────────────────────────────────────────────────────────────────────────────────────────────────────

TitleBlock::TitleBlock(QString title, QString subtitle, QString mono, QString status, ReportTone status_tone) :
		m_title(std::move(title)), m_subtitle(std::move(subtitle)), m_mono(std::move(mono)), m_status(std::move(status)),
		m_status_tone(status_tone)
{

}

int TitleBlock::height(int, const ReportStyle &s) const
{
	int h = QFontMetrics(s.title).height();
	if (!m_mono.isEmpty())
		h += 6 + QFontMetrics(s.mono).height();
	return h;
}

void TitleBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	QFontMetrics tfm(s.title), sfm(s.text), mfm(s.mono);
	int status_w = 0;
	if (!m_status.isEmpty())
	{
		QFont f = s.small;
		f.setWeight(QFont::Medium);
		QSize cs = chipSize(f, m_status);
		cs.rwidth() += 18;  // room for the icon
		QRect chip(rect.right() - cs.width() + 1, rect.top() + (tfm.height() - 24) / 2, cs.width(), 24);
		auto colors = chipColors(m_status_tone, s);
		fillRounded(p, chip, 12, colors.bg);
		paintGlyph(p, QRectF(chip.left() + 8, chip.top() + 6, 12, 12), m_status_tone == ReportTone::Good ? Glyph::Check : Glyph::Bang,
		           colors.fg, 2);
		p.setFont(f);
		p.setPen(colors.fg);
		p.drawText(chip.adjusted(22, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, m_status);
		status_w = cs.width() + 12;
	}

	const int base = rect.top() + tfm.ascent();
	p.setFont(s.title);
	p.setPen(s.text1);
	QString title = tfm.elidedText(m_title, Qt::ElideRight, rect.width() - status_w);
	p.drawText(QPoint(rect.left(), base), title);
	int x = rect.left() + tfm.horizontalAdvance(title) + 10;
	if (!m_subtitle.isEmpty() && x < rect.right() - status_w)
	{
		p.setFont(pixelFont(14));
		p.setPen(s.text2);
		QFontMetrics fm(p.font());
		p.drawText(QPoint(x, base), fm.elidedText(m_subtitle, Qt::ElideRight, rect.right() - status_w - x));
	}
	if (!m_mono.isEmpty())
	{
		p.setFont(s.mono);
		p.setPen(s.text2);
		p.drawText(QPoint(rect.left(), rect.top() + tfm.height() + 6 + mfm.ascent()),
		           mfm.elidedText(m_mono, Qt::ElideRight, rect.width()));
	}
}


// ── ChipsBlock ──────────────────────────────────────────────────────────────────────────────────────────────────────

ChipsBlock::ChipsBlock(std::vector<Chip> chips) :
		m_chips(std::move(chips))
{

}

std::vector<QRect> ChipsBlock::layout(const QRect &rect, const ReportStyle &s) const
{
	std::vector<QRect> rects;
	QFontMetrics fm(s.small);
	QFont bold = s.small;
	bold.setWeight(QFont::Medium);
	QFontMetrics bfm(bold);
	int x = rect.left(), y = rect.top();
	for (auto &c : m_chips)
	{
		int w = 20 + bfm.horizontalAdvance(c.value) + (c.key.isEmpty() ? 0 : fm.horizontalAdvance(c.key) + 6);
		w = std::min(w, rect.width());
		if (x > rect.left() && x + w > rect.right())
		{
			x = rect.left();
			y += 24 + 6;
		}
		rects.emplace_back(x, y, w, 24);
		x += w + 6;
	}
	return rects;
}

int ChipsBlock::height(int width, const ReportStyle &s) const
{
	if (m_chips.empty())
		return 0;
	auto rects = layout(QRect(0, 0, width, 0), s);
	return rects.back().bottom() + 1;
}

void ChipsBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	auto rects = layout(rect, s);
	QFont bold = s.small;
	bold.setWeight(QFont::Medium);
	QFontMetrics fm(s.small);
	for (size_t i = 0; i < m_chips.size(); i++)
	{
		const QRect &r = rects[i];
		fillRounded(p, r, 12, s.raised, s.border);
		int x = r.left() + 10;
		if (!m_chips[i].key.isEmpty())
		{
			p.setFont(s.small);
			p.setPen(s.text3);
			p.drawText(QRect(x, r.top(), r.width(), r.height()), Qt::AlignVCenter | Qt::AlignLeft, m_chips[i].key);
			x += fm.horizontalAdvance(m_chips[i].key) + 6;
		}
		p.setFont(bold);
		p.setPen(s.text1);
		QFontMetrics bfm(bold);
		p.drawText(QRect(x, r.top(), r.right() - x - 8, r.height()), Qt::AlignVCenter | Qt::AlignLeft,
		           bfm.elidedText(m_chips[i].value, Qt::ElideRight, r.right() - x - 8));
	}
}

QString ChipsBlock::toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const
{
	auto rects = layout(rect, s);
	for (size_t i = 0; i < rects.size(); i++)
		if (rects[i].contains(pos))
			return m_chips[i].tip;
	return {};
}


// ── BannerBlock ─────────────────────────────────────────────────────────────────────────────────────────────────────

BannerBlock::BannerBlock(ReportTone tone, QString title, QString text) :
		m_tone(tone), m_title(std::move(title)), m_text(std::move(text))
{

}

int BannerBlock::height(int width, const ReportStyle &s) const
{
	int text_w = width - 16 - 28 - 14 - 18;
	int h = QFontMetrics(s.heading).height();
	if (!m_text.isEmpty())
		h += 4 + wrappedHeight(s.text, m_text, text_w);
	return std::max(h, 28) + 2 * 15;
}

void BannerBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	QColor bg, line, icon_bg, icon_fg;
	Glyph glyph = Glyph::Info;
	switch (m_tone)
	{
		case ReportTone::Good:
			bg = s.okSoft; line = s.okLine; icon_bg = s.ok; icon_fg = s.surface; glyph = Glyph::Check;
			break;
		case ReportTone::Warning:
			bg = s.warningSoft; line = s.warningLine; icon_bg = s.warning; icon_fg = s.surface; glyph = Glyph::Bang;
			break;
		default:
			bg = s.raised; line = s.border; icon_bg = s.raised2; icon_fg = s.text2; glyph = Glyph::Info;
			break;
	}
	fillRounded(p, rect, 10, bg, line);

	QRectF circle(rect.left() + 16, rect.top() + 15, 28, 28);
	p.save();
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(icon_bg);
	p.drawEllipse(circle);
	p.restore();
	paintGlyph(p, circle.adjusted(6, 6, -6, -6), glyph, icon_fg, 2.4);

	int x = rect.left() + 16 + 28 + 14;
	int w = rect.right() - 18 - x;
	QFontMetrics hfm(s.heading);
	int y = rect.top() + 15;
	if (m_text.isEmpty())
		y = rect.top() + (rect.height() - hfm.height()) / 2;
	p.setFont(s.heading);
	p.setPen(s.text1);
	p.drawText(QRect(x, y, w, hfm.height()), Qt::AlignLeft | Qt::AlignVCenter, hfm.elidedText(m_title, Qt::ElideRight, w));
	if (!m_text.isEmpty())
	{
		p.setFont(s.text);
		p.setPen(s.text2);
		p.drawText(QRect(x, y + hfm.height() + 4, w, rect.bottom() - y), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, m_text);
	}
}


// ── TilesBlock ──────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {
constexpr int TILE_GAP = 10;
constexpr int TILE_MIN = 170;

int tileHeight(const ReportStyle &s, bool with_bar)
{
	int h = 12 + QFontMetrics(s.small).height() + 6 + QFontMetrics(s.monoBig).height() + 6 + QFontMetrics(s.tiny).height() + 12;
	if (with_bar)
		h += 4 + 8;
	return h;
}
}

TilesBlock::TilesBlock(std::vector<Tile> tiles) :
		m_tiles(std::move(tiles))
{

}

int TilesBlock::columns(int width) const
{
	int n = (int) m_tiles.size();
	int fit = std::max(1, (width + TILE_GAP) / (TILE_MIN + TILE_GAP));
	return std::max(1, std::min(n, fit));
}

QRect TilesBlock::tileRect(int i, const QRect &rect, const ReportStyle &s) const
{
	int cols = columns(rect.width());
	int w = (rect.width() - (cols - 1) * TILE_GAP) / cols;
	int row = i / cols, col = i % cols;
	bool with_bar = std::any_of(m_tiles.begin(), m_tiles.end(), [](const Tile &t) { return t.bar >= 0; });
	int h = tileHeight(s, with_bar);
	return {rect.left() + col * (w + TILE_GAP), rect.top() + row * (h + TILE_GAP), w, h};
}

int TilesBlock::height(int width, const ReportStyle &s) const
{
	if (m_tiles.empty())
		return 0;
	int cols = columns(width);
	int rows = (int(m_tiles.size()) + cols - 1) / cols;
	bool with_bar = std::any_of(m_tiles.begin(), m_tiles.end(), [](const Tile &t) { return t.bar >= 0; });
	return rows * tileHeight(s, with_bar) + (rows - 1) * TILE_GAP;
}

void TilesBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	QFontMetrics sfm(s.small), bfm(s.monoBig), tfm(s.tiny);
	for (int i = 0; i < int(m_tiles.size()); i++)
	{
		const Tile &t = m_tiles[i];
		QRect r = tileRect(i, rect, s);
		fillRounded(p, r, 10, s.raised, s.border);
		int x = r.left() + 14, w = r.width() - 28;
		int y = r.top() + 12;
		p.setFont(s.small);
		p.setPen(s.text2);
		p.drawText(QRect(x, y, w, sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, sfm.elidedText(t.label, Qt::ElideRight, w));
		y += sfm.height() + 6;

		p.setFont(s.monoBig);
		p.setPen(s.text1);
		QString value = bfm.elidedText(t.value, Qt::ElideRight, w);
		p.drawText(QPoint(x, y + bfm.ascent()), value);
		if (!t.unit.isEmpty())
		{
			int ux = x + bfm.horizontalAdvance(value) + 6;
			p.setFont(s.small);
			p.setPen(s.text3);
			p.drawText(QPoint(ux, y + bfm.ascent()), sfm.elidedText(t.unit, Qt::ElideRight, r.right() - 14 - ux));
		}
		y += bfm.height() + 6;

		if (t.bar >= 0)
		{
			QRectF track(x, y + 2, w, 4);
			fillRounded(p, track, 2, s.raised2);
			QRectF fill(x, y + 2, w * std::clamp(t.bar, 0.0, 1.0), 4);
			if (fill.width() > 0)
				fillRounded(p, fill, 2, t.bar_color.isValid() ? t.bar_color.resolve(s.tokens) : s.accent);
			y += 12;
		}
		p.setFont(s.tiny);
		p.setPen(s.text3);
		p.drawText(QRect(x, y, w, tfm.height()), Qt::AlignLeft | Qt::AlignVCenter, tfm.elidedText(t.note, Qt::ElideRight, w));
	}
}

QString TilesBlock::toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const
{
	for (int i = 0; i < int(m_tiles.size()); i++)
		if (tileRect(i, rect, s).contains(pos))
			return m_tiles[i].tip;
	return {};
}


// ── CardBlock ───────────────────────────────────────────────────────────────────────────────────────────────────────

CardBlock::CardBlock(QString title, QString caption, std::vector<ReportBlockPtr> children) :
		m_title(std::move(title)), m_caption(std::move(caption)), m_children(std::move(children))
{

}

int CardBlock::headerHeight(int width, const ReportStyle &s) const
{
	QFontMetrics hfm(s.heading), cfm(s.small);
	int inner = width - 2 * CARD_PAD;
	int h = hfm.height();
	if (!m_caption.isEmpty())
	{
		int same_line = inner - hfm.horizontalAdvance(m_title) - 12;
		if (cfm.horizontalAdvance(m_caption) > same_line)
			h += 2 + wrappedHeight(s.small, m_caption, inner);
	}
	return 14 + h + 12;
}

std::vector<QRect> CardBlock::childRects(const QRect &rect, const ReportStyle &s) const
{
	std::vector<QRect> rects;
	int y = rect.top() + headerHeight(rect.width(), s);
	int inner = rect.width() - 2 * CARD_PAD;
	for (auto &child : m_children)
	{
		int h = child->height(inner, s);
		rects.emplace_back(rect.left() + CARD_PAD, y, inner, h);
		y += h + CHILD_GAP;
	}
	return rects;
}

int CardBlock::height(int width, const ReportStyle &s) const
{
	int h = headerHeight(width, s);
	int inner = width - 2 * CARD_PAD;
	for (size_t i = 0; i < m_children.size(); i++)
		h += m_children[i]->height(inner, s) + (i + 1 < m_children.size() ? CHILD_GAP : 0);
	return h + CARD_PAD;
}

void CardBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	fillRounded(p, rect, 10, QColor(), s.border);
	QFontMetrics hfm(s.heading), cfm(s.small);
	int x = rect.left() + CARD_PAD, inner = rect.width() - 2 * CARD_PAD;
	int y = rect.top() + 14;
	p.setFont(s.heading);
	p.setPen(s.text1);
	p.drawText(QPoint(x, y + hfm.ascent()), m_title);
	if (!m_caption.isEmpty())
	{
		int title_w = hfm.horizontalAdvance(m_title) + 12;
		p.setFont(s.small);
		p.setPen(s.text3);
		if (cfm.horizontalAdvance(m_caption) <= inner - title_w)
			p.drawText(QPoint(x + title_w, y + hfm.ascent()), m_caption);
		else
			p.drawText(QRect(x, y + hfm.height() + 2, inner, 1000), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, m_caption);
	}
	auto rects = childRects(rect, s);
	for (size_t i = 0; i < m_children.size(); i++)
		m_children[i]->paint(p, rects[i], s);
}

QString CardBlock::toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const
{
	auto rects = childRects(rect, s);
	for (size_t i = 0; i < m_children.size(); i++)
		if (rects[i].contains(pos))
			return m_children[i]->toolTip(pos, rects[i], s);
	return {};
}


// ── TableBlock ──────────────────────────────────────────────────────────────────────────────────────────────────────

TableBlock::TableBlock(std::vector<Column> columns, std::vector<Row> rows) :
		m_columns(std::move(columns)), m_rows(std::move(rows))
{

}

void TableBlock::setAxis(double lo, double hi, std::vector<double> ticks, QString label)
{
	m_lo = lo;
	m_hi = hi > lo ? hi : lo + 1;
	m_ticks = std::move(ticks);
	m_axis_label = std::move(label);
}

bool TableBlock::hasForest() const
{
	return std::any_of(m_columns.begin(), m_columns.end(), [](const Column &c) { return c.kind == Kind::Forest; });
}

std::vector<QRect> TableBlock::columnRects(const QRect &rect) const
{
	double total = 0;
	for (auto &c : m_columns) total += c.weight;
	std::vector<QRect> rects;
	double x = rect.left();
	for (auto &c : m_columns)
	{
		double w = rect.width() * c.weight / std::max(total, 1e-9);
		rects.emplace_back(int(std::round(x)), rect.top(), int(std::round(x + w)) - int(std::round(x)), rect.height());
		x += w;
	}
	return rects;
}

double TableBlock::axisX(double v, const QRect &cell) const
{
	double left = cell.left() + FOREST_PAD, right = cell.right() - FOREST_PAD;
	return left + (v - m_lo) / (m_hi - m_lo) * (right - left);
}

int TableBlock::height(int, const ReportStyle &) const
{
	return HEADER_ROW + int(m_rows.size()) * BODY_ROW + (hasForest() ? AXIS_ROW + 6 : 0);
}

void TableBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	auto cols = columnRects(rect);
	const int ncol = int(m_columns.size());
	auto padded = [&](int c, const QRect &r) {
		int l = (c == 0) ? 0 : CELL_PAD, rr = (c == ncol - 1) ? 0 : CELL_PAD;
		return r.adjusted(l, 0, -rr, 0);
	};

	// Header: small capitals, except for statistics symbols (t, z, p, pd...), which keep their case. The text itself is
	// put in capitals, since SVG files do not keep the capitalization of a font.
	QFont symbol_font = s.label;
	symbol_font.setCapitalization(QFont::MixedCase);
	p.setPen(s.text3);
	for (int c = 0; c < ncol; c++)
	{
		QString title = m_columns[c].title;
		const bool symbol = title.size() <= 3 && title == title.toLower();
		if (!symbol) title = title.toUpper();
		p.setFont(symbol ? symbol_font : s.label);
		QFontMetrics lfm(p.font());
		QRect r = padded(c, QRect(cols[c].left(), rect.top(), cols[c].width(), HEADER_ROW - 8));
		Qt::Alignment a = m_columns[c].kind == Kind::Forest ? Qt::AlignHCenter : m_columns[c].align;
		p.drawText(r, a | Qt::AlignVCenter, lfm.elidedText(title, Qt::ElideRight, r.width()));
	}

	// Rows.
	QFontMetrics tfm(s.text), mfm(s.mono), sfm(s.small);
	QFont strong = s.text;
	strong.setWeight(QFont::Medium);
	int y = rect.top() + HEADER_ROW;
	for (const Row &row : m_rows)
	{
		p.setPen(QPen(s.border, 1));
		p.drawLine(rect.left(), y, rect.right(), y);
		for (int c = 0; c < ncol && c < int(row.size()); c++)
		{
			const Cell &cell = row[c];
			const Column &col = m_columns[c];
			QRect full(cols[c].left(), y, cols[c].width(), BODY_ROW);
			QRect r = padded(c, full);
			switch (col.kind)
			{
				case Kind::Text:
				{
					QFont f = cell.tone == ReportTone::Strong ? strong : s.text;
					QFontMetrics fm(f);
					QString main = fm.elidedText(cell.text, Qt::ElideRight, r.width());
					p.setFont(f);
					p.setPen(cell.tone == ReportTone::Dim ? s.text2 : s.text1);
					p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, main);
					int used = fm.horizontalAdvance(main) + 6;
					if (!cell.sub.isEmpty() && used < r.width() - 20)
					{
						p.setFont(s.small);
						p.setPen(s.text3);
						p.drawText(r.adjusted(used, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
						           sfm.elidedText(cell.sub, Qt::ElideRight, r.width() - used));
					}
					break;
				}
				case Kind::Number:
					p.setFont(s.mono);
					p.setPen(numberColor(cell.tone, s));
					p.drawText(r, col.align | Qt::AlignVCenter, mfm.elidedText(cell.text, Qt::ElideLeft, r.width()));
					break;
				case Kind::Chip:
				{
					if (cell.text.isEmpty()) break;
					QFont f = s.mono;
					f.setPixelSize(11);
					QSize cs = chipSize(f, cell.text);
					cs.setHeight(20);
					int cx = (col.align & Qt::AlignRight) ? r.right() - cs.width() + 1
					         : (col.align & Qt::AlignHCenter) ? r.center().x() - cs.width() / 2 : r.left();
					paintChip(p, QRect(cx, r.center().y() - 10, cs.width(), 20), cell.text, chipColors(cell.tone, s), f);
					break;
				}
				case Kind::Forest:
				{
					double zx = axisX(0, full);
					if (m_lo < 0 && m_hi > 0)
					{
						p.setPen(QPen(s.borderStrong, 1));
						p.drawLine(QPointF(zx, y), QPointF(zx, y + BODY_ROW));
					}
					if (cell.has_mark)
					{
						QColor c2 = cell.filled ? s.accent : s.text3;
						double lx = std::clamp(axisX(cell.lower, full), double(full.left() + 2), double(full.right() - 2));
						double ux = std::clamp(axisX(cell.upper, full), double(full.left() + 2), double(full.right() - 2));
						double ex = std::clamp(axisX(cell.estimate, full), double(full.left() + 5), double(full.right() - 5));
						p.save();
						p.setRenderHint(QPainter::Antialiasing);
						p.setPen(QPen(c2, 2, Qt::SolidLine, Qt::RoundCap));
						p.drawLine(QPointF(lx, y + BODY_ROW / 2.0), QPointF(ux, y + BODY_ROW / 2.0));
						if (cell.filled)
						{
							p.setPen(Qt::NoPen);
							p.setBrush(c2);
						}
						else
						{
							p.setPen(QPen(c2, 2));
							p.setBrush(s.surface);
						}
						p.drawEllipse(QPointF(ex, y + BODY_ROW / 2.0), 4.5, 4.5);
						p.restore();
					}
					else if (!cell.text.isEmpty())
					{
						p.setFont(s.tiny);
						p.setPen(s.text3);
						p.drawText(full.adjusted(FOREST_PAD, 0, -FOREST_PAD, 0), Qt::AlignRight | Qt::AlignVCenter, cell.text);
					}
					break;
				}
				case Kind::Bar:
				{
					const int value_w = cell.text.isEmpty() ? 0 : std::max(46, mfm.horizontalAdvance(cell.text) + 4);
					QRect track_r(r.left(), r.center().y() - 3, r.width() - value_w - (value_w ? 8 : 0), 6);
					if (cell.bar >= 0)
					{
						fillRounded(p, track_r, 3, s.raised2);
						double frac = std::clamp(cell.bar, 0.0, 1.0);
						if (frac > 0)
						{
							QRectF fill(track_r.left(), track_r.top(), std::max(3.0, track_r.width() * frac), 6);
							fillRounded(p, fill, 3, cell.bar_color.isValid() ? cell.bar_color.resolve(s.tokens) : s.accent);
						}
					}
					else if (!cell.sub.isEmpty())
					{
						// A chip instead of a bar (e.g. "best").
						QFont f = s.tiny;
						f.setWeight(QFont::DemiBold);
						QSize cs = chipSize(f, cell.sub);
						paintChip(p, QRect(r.left(), r.center().y() - 10, cs.width(), 20), cell.sub, chipColors(cell.tone, s), f);
					}
					if (value_w)
					{
						p.setFont(s.mono);
						p.setPen(numberColor(cell.tone == ReportTone::Good ? ReportTone::Strong : cell.tone, s));
						p.drawText(QRect(r.right() - value_w + 1, y, value_w, BODY_ROW), Qt::AlignRight | Qt::AlignVCenter, cell.text);
					}
					break;
				}
			}
		}
		y += BODY_ROW;
	}

	// Axis under the forest column.
	if (hasForest())
	{
		p.setPen(QPen(s.border, 1));
		p.drawLine(rect.left(), y, rect.right(), y);
		for (int c = 0; c < ncol; c++)
		{
			if (m_columns[c].kind != Kind::Forest) continue;
			QRect full(cols[c].left(), y, cols[c].width(), AXIS_ROW + 6);
			p.setFont(s.monoSmall);
			p.setPen(s.text3);
			QFontMetrics tfm2(s.monoSmall);
			for (double v : m_ticks)
			{
				double x = axisX(v, full);
				QString label = tickLabel(v);
				int w = tfm2.horizontalAdvance(label);
				p.drawText(QRectF(x - w / 2.0 - 2, y + 6, w + 4, AXIS_ROW), Qt::AlignCenter, label);
			}
			if (!m_axis_label.isEmpty())
			{
				// The unit, in the next column's space if there is one (ticks may reach the forest column's edge).
				int lx = full.right() + 6;
				p.setFont(s.tiny);
				p.drawText(QRect(lx, y + 6, std::max(40, rect.right() - lx), AXIS_ROW), Qt::AlignLeft | Qt::AlignVCenter, m_axis_label);
			}
		}
	}
}

QString TableBlock::toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &) const
{
	auto cols = columnRects(rect);
	int c = -1;
	for (int i = 0; i < int(cols.size()); i++)
		if (pos.x() >= cols[i].left() && pos.x() <= cols[i].right()) c = i;
	if (c < 0) return {};
	int y = pos.y() - rect.top();
	if (y < HEADER_ROW)
		return m_columns[c].tip;
	int row = (y - HEADER_ROW) / BODY_ROW;
	if (row >= 0 && row < int(m_rows.size()) && c < int(m_rows[row].size()))
		return m_rows[row][c].tip;
	return {};
}


// ── ShareBlock ──────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {
constexpr int SHARE_BAR = 14;
constexpr int LEGEND_ITEM = 46;
}

ShareBlock::ShareBlock(std::vector<Item> items, bool show_bar) :
		m_items(std::move(items)), m_show_bar(show_bar)
{

}

int ShareBlock::columns(int width) const
{
	return std::max(1, std::min(int(m_items.size()), width / 220));
}

int ShareBlock::height(int width, const ReportStyle &) const
{
	int cols = columns(width);
	int rows = (int(m_items.size()) + cols - 1) / cols;
	return (m_show_bar ? SHARE_BAR + 14 : 0) + rows * LEGEND_ITEM + std::max(0, rows - 1) * 6;
}

void ShareBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	int y = rect.top();
	if (m_show_bar)
	{
		// Segments separated by 2 px gaps, inside one rounded track.
		QPainterPath clip;
		clip.addRoundedRect(QRectF(rect.left(), y, rect.width(), SHARE_BAR), 4, 4);
		p.save();
		p.setRenderHint(QPainter::Antialiasing);
		p.setClipPath(clip);
		double x = rect.left();
		double total_w = rect.width() - 2.0 * std::max(0, int(m_items.size()) - 1);
		for (size_t i = 0; i < m_items.size(); i++)
		{
			double w = total_w * std::clamp(m_items[i].share, 0.0, 1.0);
			if (i + 1 == m_items.size()) w = rect.right() + 1 - x;
			p.fillRect(QRectF(x, y, std::max(0.0, w), SHARE_BAR), m_items[i].color.resolve(s.tokens));
			x += w + 2;
		}
		p.restore();
		y += SHARE_BAR + 14;
	}

	int cols = columns(rect.width());
	int cw = rect.width() / cols;
	QFont name_font = s.text;
	name_font.setWeight(QFont::Medium);
	QFont value_font = SignalPainter::monoFont(15);
	QFontMetrics nfm(name_font), vfm(value_font), sfm(s.small);
	for (size_t i = 0; i < m_items.size(); i++)
	{
		const Item &it = m_items[i];
		int x = rect.left() + int(i % cols) * cw;
		int top = y + int(i / cols) * (LEGEND_ITEM + 6);
		int w = cw - 16;
		fillRounded(p, QRectF(x, top + 4, 10, 10), 3, it.color.resolve(s.tokens));
		int tx = x + 18;
		p.setFont(name_font);
		p.setPen(s.text1);
		QString name = nfm.elidedText(it.name, Qt::ElideRight, w - 18);
		p.drawText(QPoint(tx, top + nfm.ascent()), name);
		if (!it.detail.isEmpty())
		{
			p.setFont(s.small);
			p.setPen(s.text3);
			int dx = tx + nfm.horizontalAdvance(name) + 6;
			p.drawText(QPoint(dx, top + nfm.ascent()), sfm.elidedText(it.detail, Qt::ElideRight, x + w - dx));
		}
		int vy = top + nfm.height() + 4;
		p.setFont(value_font);
		p.setPen(s.text1);
		p.drawText(QPoint(tx, vy + vfm.ascent()), it.value);
		if (!it.note.isEmpty())
		{
			int nx = tx + vfm.horizontalAdvance(it.value) + 8;
			p.setFont(s.small);
			p.setPen(s.text2);
			p.drawText(QPoint(nx, vy + vfm.ascent()), sfm.elidedText(it.note, Qt::ElideRight, x + w - nx));
		}
	}
}


// ── StepsBlock ──────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {
constexpr int STEP_ROW = 44;
constexpr int STEP_GAP = 8;
}

StepsBlock::StepsBlock(std::vector<Step> steps) :
		m_steps(std::move(steps))
{

}

int StepsBlock::height(int, const ReportStyle &) const
{
	int n = int(m_steps.size());
	return n * STEP_ROW + std::max(0, n - 1) * STEP_GAP;
}

void StepsBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	QFont bold = s.text;
	bold.setWeight(QFont::DemiBold);
	QFont chip_font = s.small;
	chip_font.setWeight(QFont::Medium);
	QFontMetrics bfm(bold), mfm(s.mono);
	int y = rect.top();
	for (const Step &st : m_steps)
	{
		QRect r(rect.left(), y, rect.width(), STEP_ROW);
		fillRounded(p, r, 8, s.raised);
		int x = r.left() + 14;
		const int cy = r.center().y();

		// Verdict chip on the right.
		QSize vs = chipSize(chip_font, st.verdict);
		vs.rwidth() += 18;
		QRect vr(r.right() - 12 - vs.width(), cy - 12, vs.width(), 24);
		auto colors = chipColors(st.tone, s);
		fillRounded(p, vr, 12, colors.bg);
		Glyph g = st.tone == ReportTone::Good ? Glyph::Check : st.tone == ReportTone::Warning ? Glyph::Bang : Glyph::Dash;
		paintGlyph(p, QRectF(vr.left() + 8, vr.top() + 6, 12, 12), g, colors.fg, 2);
		p.setFont(chip_font);
		p.setPen(colors.fg);
		p.drawText(vr.adjusted(22, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, st.verdict);

		// from → to
		p.setFont(bold);
		p.setPen(s.text1);
		p.drawText(QRect(x, r.top(), 200, r.height()), Qt::AlignVCenter | Qt::AlignLeft, st.from);
		x += bfm.horizontalAdvance(st.from) + 6;
		paintGlyph(p, QRectF(x, cy - 8, 16, 16), Glyph::Arrow, s.text3, 1.8);
		x += 22;
		p.setFont(bold);
		p.setPen(s.text1);
		p.drawText(QRect(x, r.top(), 200, r.height()), Qt::AlignVCenter | Qt::AlignLeft, st.to);
		x += std::max(bfm.horizontalAdvance(st.to), 24) + 16;

		int limit = vr.left() - 14;
		if (!st.added.isEmpty() && x < limit)
		{
			QString added = mfm.elidedText(st.added, Qt::ElideRight, std::min(limit - x - 12, 280));
			QSize as = chipSize(s.mono, added);
			as.setHeight(22);
			paintChip(p, QRect(x, cy - 11, as.width(), 22), added, {s.accentSoft, s.accentInk}, s.mono);
			x += as.width() + 14;
		}
		if (x < limit)
		{
			p.setFont(s.mono);
			p.setPen(s.text2);
			p.drawText(QRect(x, r.top(), limit - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft,
			           mfm.elidedText(st.stat, Qt::ElideRight, limit - x));
		}
		y += STEP_ROW + STEP_GAP;
	}
}

QString StepsBlock::toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &) const
{
	int i = (pos.y() - rect.top()) / (STEP_ROW + STEP_GAP);
	if (i >= 0 && i < int(m_steps.size()))
		return m_steps[i].tip;
	return {};
}


// ── ModelCardsBlock ─────────────────────────────────────────────────────────────────────────────────────────────────

namespace {
constexpr int CARD_GAP = 10;

// Lay out the pieces of a formula, wrapping between pieces; returns the bottom.
int layoutFormula(const std::vector<std::pair<QString, bool>> &pieces, const QFont &font, int left, int top, int width,
                  std::vector<QRect> *out)
{
	QFontMetrics fm(font);
	const int line = fm.height() + 6;
	int x = left, y = top;
	for (auto &piece : pieces)
	{
		int w = fm.horizontalAdvance(piece.first) + (piece.second ? 8 : 0);
		w = std::min(w, width);
		if (x > left && x + w > left + width)
		{
			x = left;
			y += line;
		}
		if (out) out->emplace_back(x, y, w, fm.height() + 2);
		x += w + (piece.second ? 4 : 0);
	}
	return y + line;
}
}

ModelCardsBlock::ModelCardsBlock(std::vector<Card> cards) :
		m_cards(std::move(cards))
{

}

int ModelCardsBlock::columns(int width) const
{
	return std::max(1, std::min(int(m_cards.size()), (width + CARD_GAP) / (240 + CARD_GAP)));
}

int ModelCardsBlock::cardHeight(int card_width, const ReportStyle &s) const
{
	int h = 0;
	QFont f = s.mono;
	f.setPixelSize(12);
	for (auto &card : m_cards)
	{
		int formula_bottom = layoutFormula(card.formula, f, 0, 0, card_width - 28, nullptr);
		h = std::max(h, 14 + 22 + 8 + formula_bottom + 8);
	}
	return h;
}

int ModelCardsBlock::height(int width, const ReportStyle &s) const
{
	if (m_cards.empty()) return 0;
	int cols = columns(width);
	int rows = (int(m_cards.size()) + cols - 1) / cols;
	int cw = (width - (cols - 1) * CARD_GAP) / cols;
	return rows * cardHeight(cw, s) + (rows - 1) * CARD_GAP;
}

void ModelCardsBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	int cols = columns(rect.width());
	int cw = (rect.width() - (cols - 1) * CARD_GAP) / cols;
	int ch = cardHeight(cw, s);
	QFont name_font = pixelFont(15, QFont::DemiBold);
	QFont formula_font = s.mono;
	formula_font.setPixelSize(12);
	QFont best_font = s.tiny;
	best_font.setWeight(QFont::DemiBold);
	QFontMetrics nfm(name_font), sfm(s.small), ffm(formula_font);
	for (int i = 0; i < int(m_cards.size()); i++)
	{
		const Card &card = m_cards[i];
		QRect r(rect.left() + (i % cols) * (cw + CARD_GAP), rect.top() + (i / cols) * (ch + CARD_GAP), cw, ch);
		fillRounded(p, r, 10, card.best ? s.raised : QColor(), card.best ? s.okLine : s.border);
		int x = r.left() + 14, y = r.top() + 14;
		p.setFont(name_font);
		p.setPen(s.text1);
		p.drawText(QRect(x, y, r.width(), 22), Qt::AlignLeft | Qt::AlignVCenter, card.name);
		int mx = x + nfm.horizontalAdvance(card.name) + 8;
		int right = r.right() - 14;
		if (card.best)
		{
			QSize bs = chipSize(best_font, QObject::tr("Best"));
			bs.setHeight(20);
			paintChip(p, QRect(right - bs.width() + 1, y + 1, bs.width(), 20), QObject::tr("Best"), chipColors(ReportTone::Good, s), best_font);
			right -= bs.width() + 8;
		}
		p.setFont(s.small);
		p.setPen(s.text3);
		p.drawText(QRect(mx, y, std::max(0, right - mx), 22), Qt::AlignLeft | Qt::AlignVCenter,
		           sfm.elidedText(card.meta, Qt::ElideRight, std::max(0, right - mx)));

		std::vector<QRect> rects;
		layoutFormula(card.formula, formula_font, x, y + 22 + 8, r.width() - 28, &rects);
		p.setFont(formula_font);
		for (size_t k = 0; k < card.formula.size(); k++)
		{
			const auto &piece = card.formula[k];
			QRect pr = rects[k];
			if (piece.second)
			{
				fillRounded(p, pr.adjusted(0, -1, 0, 1), 4, s.accentSoft);
				p.setPen(s.accentInk);
				p.drawText(pr, Qt::AlignCenter, ffm.elidedText(piece.first, Qt::ElideRight, pr.width() - 8));
			}
			else
			{
				p.setPen(s.text2);
				p.drawText(pr, Qt::AlignLeft | Qt::AlignVCenter, ffm.elidedText(piece.first, Qt::ElideRight, pr.width()));
			}
		}
	}
}


// ── MonoTextBlock ───────────────────────────────────────────────────────────────────────────────────────────────────

MonoTextBlock::MonoTextBlock(QString text) :
		m_lines(text.split(QLatin1Char('\n')))
{
	while (!m_lines.isEmpty() && m_lines.last().trimmed().isEmpty())
		m_lines.removeLast();
}

int MonoTextBlock::height(int, const ReportStyle &s) const
{
	return int(m_lines.size()) * QFontMetrics(s.mono).lineSpacing();
}

void MonoTextBlock::paint(QPainter &p, const QRect &rect, const ReportStyle &s) const
{
	QFontMetrics fm(s.mono);
	p.setFont(s.mono);
	p.setPen(s.text2);
	int y = rect.top();
	for (auto &line : m_lines)
	{
		p.drawText(QPoint(rect.left(), y + fm.ascent()), fm.elidedText(line, Qt::ElideRight, rect.width()));
		y += fm.lineSpacing();
	}
}


// ── ReportView ──────────────────────────────────────────────────────────────────────────────────────────────────────

ReportView::ReportView(QWidget *parent) :
		QAbstractScrollArea(parent)
{
	setObjectName(QStringLiteral("reportView"));
	setFrameShape(QFrame::NoFrame);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	viewport()->setAutoFillBackground(false);
	verticalScrollBar()->setSingleStep(40);
	m_style = ReportStyle::current();
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		relayout();
		viewport()->update();
	});
}

ReportView::~ReportView() = default;

void ReportView::setBlocks(std::vector<ReportBlockPtr> blocks)
{
	m_blocks = std::move(blocks);
	m_placeholder.clear();
	verticalScrollBar()->setValue(0);
	relayout();
	viewport()->update();
}

void ReportView::setPlaceholder(const QString &text)
{
	m_blocks.clear();
	m_placeholder = text;
	relayout();
	viewport()->update();
}

int ReportView::contentWidth(int viewport_width) const
{
	return std::max(200, std::min(viewport_width - 2 * PAD_X, MAX_WIDTH));
}

void ReportView::relayout()
{
	m_style = ReportStyle::current();
	const int w = contentWidth(viewport()->width());
	m_rects.clear();
	int y = PAD_TOP;
	for (auto &block : m_blocks)
	{
		int h = block->height(w, m_style);
		m_rects.emplace_back(PAD_X, y, w, h);
		y += h + (h > 0 ? BLOCK_GAP : 0);
	}
	m_content_height = m_blocks.empty() ? 0 : y - BLOCK_GAP + PAD_BOTTOM;
	auto *bar = verticalScrollBar();
	bar->setRange(0, std::max(0, m_content_height - viewport()->height()));
	bar->setPageStep(viewport()->height());
}

void ReportView::paintContent(QPainter &p, int width, const ReportStyle &style) const
{
	const int w = width;  // the content width
	int y = PAD_TOP;
	for (auto &block : m_blocks)
	{
		int h = block->height(w, style);
		if (h > 0)
		{
			block->paint(p, QRect(PAD_X, y, w, h), style);
			y += h + BLOCK_GAP;
		}
	}
}

int ReportView::contentHeight(int width, const ReportStyle &style) const
{
	int y = PAD_TOP;
	for (auto &block : m_blocks)
	{
		const int h = block->height(width, style);
		y += h + (h > 0 ? BLOCK_GAP : 0);
	}
	return y - BLOCK_GAP + PAD_BOTTOM;
}

void ReportView::paintEvent(QPaintEvent *)
{
	QPainter p(viewport());
	p.fillRect(viewport()->rect(), m_style.surface);
	if (m_blocks.empty())
	{
		if (!m_placeholder.isEmpty())
		{
			p.setFont(m_style.text);
			p.setPen(m_style.text3);
			p.drawText(viewport()->rect().adjusted(PAD_X, 0, -PAD_X, 0), Qt::AlignCenter | Qt::TextWordWrap, m_placeholder);
		}
		return;
	}
	const int offset = verticalScrollBar()->value();
	p.translate(0, -offset);
	const QRect visible = viewport()->rect().translated(0, offset);
	for (size_t i = 0; i < m_blocks.size(); i++)
	{
		if (m_rects[i].height() > 0 && m_rects[i].intersects(visible))
			m_blocks[i]->paint(p, m_rects[i], m_style);
	}
}

void ReportView::resizeEvent(QResizeEvent *event)
{
	QAbstractScrollArea::resizeEvent(event);
	relayout();
}

bool ReportView::viewportEvent(QEvent *event)
{
	if (event->type() == QEvent::ToolTip)
	{
		auto *help = static_cast<QHelpEvent *>(event);
		QPoint pos = help->pos() + QPoint(0, verticalScrollBar()->value());
		for (size_t i = 0; i < m_blocks.size(); i++)
		{
			if (m_rects[i].contains(pos))
			{
				QString tip = m_blocks[i]->toolTip(pos, m_rects[i], m_style);
				if (!tip.isEmpty())
				{
					QToolTip::showText(help->globalPos(), tip, viewport());
					return true;
				}
			}
		}
		QToolTip::hideText();
		event->ignore();
		return true;
	}
	return QAbstractScrollArea::viewportEvent(event);
}

void ReportView::changeEvent(QEvent *event)
{
	QAbstractScrollArea::changeEvent(event);
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
	{
		relayout();
		viewport()->update();
	}
}

Figure ReportView::figure() const
{
	Figure figure;
	if (m_blocks.empty()) return figure;
	const auto style = ReportStyle::light();
	const int w = contentWidth(viewport()->width());
	figure.size = QSizeF(w + 2 * PAD_X, contentHeight(w, style));
	figure.unit = 0.75;    // the sizes of the report are in pixels of a 96 dpi screen
	figure.background = style.surface;
	figure.paint = [this, w, style](QPainter &p) { paintContent(p, w, style); };
	return figure;
}

} // namespace phonometrica
