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
 * Purpose: A scrolling, painted report made of blocks (heading, chips, tiles, tables with forest plots, bars...), in  *
 *          the interface's theme. Used by the analysis view to present model summaries and comparisons in a more      *
 *          readable form than R-style text.                                                                           *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_REPORT_VIEW_HPP
#define PHONOMETRICA_REPORT_VIEW_HPP

#include <memory>
#include <vector>
#include <QAbstractScrollArea>
#include <QColor>
#include <QFont>
#include <QString>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/theme/theme_tokens.hpp>

class QPainter;

namespace phonometrica {

// Fonts and colours shared by the blocks, taken from the current theme.
// A colour chosen by the content of a report: a colour of the theme, or that of a group in plots. It is looked up when
// the report is drawn, so that it follows the theme, and the light colours of saved figures.
class ReportColor
{
public:

	ReportColor() = default;
	ReportColor(ThemeRole role) : m_kind(Kind::Role), m_role(role) { }
	static ReportColor group(int index) { ReportColor c; c.m_kind = Kind::Group; c.m_group = index; return c; }

	bool isValid() const { return m_kind != Kind::None; }
	QColor resolve(const ThemeTokens &tokens) const;

private:

	enum class Kind { None, Role, Group };
	Kind m_kind = Kind::None;
	ThemeRole m_role = ThemeRole::Text;
	int m_group = 0;
};

struct ReportStyle
{
	ThemeTokens tokens;

	QFont text;       // body text, 13 px
	QFont small;      // secondary text, 12 px
	QFont tiny;       // notes, 11 px
	QFont label;      // small capitals (column headers, tile labels)
	QFont title;      // report title, 20 px semibold
	QFont heading;    // card titles, 13.5 px semibold
	QFont mono;       // numbers, 12 px
	QFont monoSmall;  // axis ticks, 10.5 px
	QFont monoBig;    // tile values, 20 px

	QColor surface, raised, raised2, border, borderStrong;
	QColor text1, text2, text3;
	QColor accent, accentInk, accentSoft, onAccent;
	QColor ok, okSoft, okLine;
	QColor warning, warningSoft, warningLine;
	QColor error, errorSoft;

	static ReportStyle current();
	static ReportStyle light();    // for figures, whatever the interface theme

private:

	static ReportStyle fromTokens(const ThemeTokens &tokens);
};

// How a value or a chip is shown.
enum class ReportTone
{
	Normal,     // ordinary text
	Strong,     // emphasised (a significant estimate)
	Dim,        // de-emphasised (a non-significant estimate)
	Accent,     // accent chip (p < .05)
	Good,       // green chip (best model, improves the fit)
	Neutral,    // grey chip
	Warning     // amber chip
};

class ReportBlock
{
public:

	virtual ~ReportBlock() = default;

	// Height of the block at the given width.
	virtual int height(int width, const ReportStyle &s) const = 0;

	virtual void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const = 0;

	// Tooltip at `pos` (in the block's rectangle `rect`), if any.
	virtual QString toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const;
};

using ReportBlockPtr = std::unique_ptr<ReportBlock>;


// ── Blocks ──────────────────────────────────────────────────────────────────────────────────────────────────────────

// Title, a subtitle beside it, a monospaced line under it (e.g. the formula) and a status chip on the right.
class TitleBlock final : public ReportBlock
{
public:

	TitleBlock(QString title, QString subtitle, QString mono, QString status = {}, ReportTone status_tone = ReportTone::Good);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;

private:

	QString m_title, m_subtitle, m_mono, m_status;
	ReportTone m_status_tone;
};

// A row of "key value" chips that wraps.
class ChipsBlock final : public ReportBlock
{
public:

	struct Chip { QString key, value, tip = QString(); };

	explicit ChipsBlock(std::vector<Chip> chips);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;
	QString toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const override;

private:

	std::vector<QRect> layout(const QRect &rect, const ReportStyle &s) const;

	std::vector<Chip> m_chips;
};

// A coloured message with an icon: a verdict (Good), a warning or a note (Neutral).
class BannerBlock final : public ReportBlock
{
public:

	BannerBlock(ReportTone tone, QString title, QString text);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;

private:

	ReportTone m_tone;
	QString m_title, m_text;
};

// Headline numbers in a grid of tiles.
class TilesBlock final : public ReportBlock
{
public:

	struct Tile
	{
		QString label, value, unit, note, tip;
		double bar = -1;     // 0..1 shows a bar under the value; < 0: none
		ReportColor bar_color = ReportColor();
	};

	explicit TilesBlock(std::vector<Tile> tiles);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;
	QString toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const override;

private:

	int columns(int width) const;
	QRect tileRect(int i, const QRect &rect, const ReportStyle &s) const;

	std::vector<Tile> m_tiles;
};

// A framed section with a title and a caption, holding other blocks.
class CardBlock final : public ReportBlock
{
public:

	CardBlock(QString title, QString caption, std::vector<ReportBlockPtr> children);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;
	QString toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const override;

private:

	int headerHeight(int width, const ReportStyle &s) const;
	std::vector<QRect> childRects(const QRect &rect, const ReportStyle &s) const;

	QString m_title, m_caption;
	std::vector<ReportBlockPtr> m_children;
};

// A table. Columns share the width by weight; a Forest column draws each row's estimate and interval on a common axis,
// whose ticks are shown under the table.
class TableBlock final : public ReportBlock
{
public:

	enum class Kind { Text, Number, Chip, Forest, Bar };

	struct Column
	{
		QString title;
		double weight = 1;
		Kind kind = Kind::Text;
		Qt::Alignment align = Qt::AlignLeft;
		QString tip = QString();
	};

	struct Cell
	{
		QString text;
		QString sub;                     // Text cells: secondary text after the main text
		ReportTone tone = ReportTone::Normal;
		QString tip;
		// Forest cells
		bool has_mark = false;
		double estimate = 0, lower = 0, upper = 0;
		bool filled = true;              // filled dot (significant) or hollow
		// Bar cells (0..1)
		double bar = -1;
		ReportColor bar_color;
	};

	using Row = std::vector<Cell>;

	TableBlock(std::vector<Column> columns, std::vector<Row> rows);

	// Common axis of the Forest column, with its ticks (shown under the table) and an optional unit label at its right
	// end. A line is drawn at zero.
	void setAxis(double lo, double hi, std::vector<double> ticks, QString label = QString());

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;
	QString toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const override;

private:

	std::vector<QRect> columnRects(const QRect &rect) const;
	bool hasForest() const;
	double axisX(double v, const QRect &cell) const;

	std::vector<Column> m_columns;
	std::vector<Row> m_rows;
	double m_lo = 0, m_hi = 1;
	std::vector<double> m_ticks;
	QString m_axis_label;
};

// Shares of a whole as one segmented bar, with a legend.
class ShareBlock final : public ReportBlock
{
public:

	struct Item
	{
		QString name, detail, value, note;
		double share = 0;    // 0..1 (segments are drawn only when the shares are meaningful)
		ReportColor color;
	};

	ShareBlock(std::vector<Item> items, bool show_bar);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;

private:

	int columns(int width) const;

	std::vector<Item> m_items;
	bool m_show_bar;
};

// Steps between models: "M1 → M2  + context  χ²(2) = 84.4, p < .001  [Improves the fit]".
class StepsBlock final : public ReportBlock
{
public:

	struct Step { QString from, to, added, stat, verdict, tip; ReportTone tone = ReportTone::Neutral; };

	explicit StepsBlock(std::vector<Step> steps);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;
	QString toolTip(const QPoint &pos, const QRect &rect, const ReportStyle &s) const override;

private:

	std::vector<Step> m_steps;
};

// One card per model: name, a short description, and the formula with the terms it adds highlighted.
class ModelCardsBlock final : public ReportBlock
{
public:

	struct Card
	{
		QString name, meta;
		std::vector<std::pair<QString, bool>> formula; // pieces of the formula; true: highlighted (added) term
		bool best = false;
	};

	explicit ModelCardsBlock(std::vector<Card> cards);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;

private:

	int columns(int width) const;
	int cardHeight(int card_width, const ReportStyle &s) const;

	std::vector<Card> m_cards;
};

// Preformatted monospaced lines (e.g. the priors of a Bayesian model).
class MonoTextBlock final : public ReportBlock
{
public:

	explicit MonoTextBlock(QString text);

	int height(int width, const ReportStyle &s) const override;
	void paint(QPainter &p, const QRect &rect, const ReportStyle &s) const override;

private:

	QStringList m_lines;
};


// ── The view ────────────────────────────────────────────────────────────────────────────────────────────────────────

class ReportView final : public QAbstractScrollArea
{
	Q_OBJECT

public:

	explicit ReportView(QWidget *parent = nullptr);

	~ReportView() override;

	void setBlocks(std::vector<ReportBlockPtr> blocks);

	// Remove the blocks and show `text` in the middle of the view.
	void setPlaceholder(const QString &text);

	// The whole report (not only the visible part) as a figure that can be saved (see figure_export.hpp), in light
	// colours. Empty if there is no report. It must not outlive the view.
	Figure figure() const;

protected:

	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	bool viewportEvent(QEvent *event) override;
	void changeEvent(QEvent *event) override;

private:

	void relayout();
	int contentWidth(int viewport_width) const;
	void paintContent(QPainter &p, int width, const ReportStyle &style) const;
	int contentHeight(int width, const ReportStyle &style) const;

	std::vector<ReportBlockPtr> m_blocks;
	std::vector<QRect> m_rects;      // block rectangles in content coordinates
	int m_content_height = 0;
	QString m_placeholder;
	ReportStyle m_style;
};

} // namespace phonometrica

#endif // PHONOMETRICA_REPORT_VIEW_HPP
