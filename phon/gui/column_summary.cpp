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
#include <map>
#include <QAbstractItemModel>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QSet>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>
#include <phon/application/data_table.hpp>
#include <phon/gui/column_summary.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/unit_header_view.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// Levels listed with their bar; the others are summed up in "+ N more".
constexpr int MAX_LEVELS = 8;

QString number(double v, int decimals)
{
	if (!std::isfinite(v)) return QStringLiteral("—");
	QString s = QString::number(v, 'f', decimals);
	if (s.startsWith(QLatin1Char('-'))) s.replace(0, 1, QChar(0x2212));
	return s;
}

// Decimals for numbers of this magnitude (as in the tables): 1234.57, 38.12, 6.596, 0.6596.
int decimalsFor(double maxabs)
{
	int magnitude = maxabs > 0 && std::isfinite(maxabs) ? int(std::floor(std::log10(maxabs))) : 0;
	return std::clamp(3 - magnitude, 2, 4);
}

double median(std::vector<double> v)
{
	if (v.empty()) return std::nan("");
	size_t n = v.size();
	std::nth_element(v.begin(), v.begin() + n / 2, v.end());
	double hi = v[n / 2];
	if (n % 2) return hi;
	double lo = *std::max_element(v.begin(), v.begin() + n / 2);
	return (lo + hi) / 2;
}

// Small titled box holding one value, as in the inspector's other tabs.
QWidget *makeCard(const QString &title, QLabel *value)
{
	auto *card = new QWidget;
	card->setObjectName(QStringLiteral("inspectorCard"));
	card->setAttribute(Qt::WA_StyledBackground, true);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(10, 6, 10, 7);
	layout->setSpacing(2);
	auto *label = new QLabel(title, card);
	QFont small = SignalPainter::labelFont();
	small.setPixelSize(10);
	label->setFont(small);
	Theme::setTone(label, TextTone::Hint);
	layout->addWidget(label);
	value->setParent(card);
	value->setFont(SignalPainter::monoFont(12.5));
	value->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(value);
	return card;
}

QLabel *sectionLabel(const QString &text)
{
	auto *label = new QLabel(text);
	Theme::makeSectionLabel(label);
	return label;
}

} // namespace

// The "#" / "Aa" badge of the column's type.
class TypeBadge final : public QWidget
{
public:

	explicit TypeBadge(QWidget *parent = nullptr) : QWidget(parent) { setFixedSize(26, 20); }

	void setNumeric(bool numeric) { m_numeric = numeric; update(); }

protected:

	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		paintTypeBadge(&painter, QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), m_numeric);
	}

private:

	bool m_numeric = true;
};

// Distribution of the values as bars, with the smallest and largest values under it.
class HistogramWidget final : public QWidget
{
public:

	explicit HistogramWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(96); }

	void setValues(const std::vector<double> &values, int decimals)
	{
		m_counts.clear();
		m_decimals = decimals;
		if (values.empty()) { update(); return; }
		auto [lo, hi] = std::minmax_element(values.begin(), values.end());
		m_lo = *lo;
		m_hi = *hi;
		// Sturges' rule, within reason.
		int bins = std::clamp(int(std::ceil(std::log2(double(values.size())))) + 1, 1, 30);
		if (m_hi <= m_lo) bins = 1;
		m_counts.assign(size_t(bins), 0);
		double width = (m_hi - m_lo) / bins;
		for (double v : values)
		{
			int b = width > 0 ? int((v - m_lo) / width) : 0;
			m_counts[size_t(std::clamp(b, 0, bins - 1))]++;
		}
		update();
	}

protected:

	void paintEvent(QPaintEvent *) override
	{
		if (m_counts.empty()) return;
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const QFont mono = SignalPainter::monoFont(10);
		const int axis_h = QFontMetrics(mono).height() + 4;
		const QRectF area(0, 2, width(), height() - axis_h - 4);
		const int peak = *std::max_element(m_counts.begin(), m_counts.end());
		const double bw = area.width() / double(m_counts.size());
		p.setPen(Qt::NoPen);
		p.setBrush(Theme::color(ThemeRole::Accent));
		for (size_t i = 0; i < m_counts.size(); i++)
		{
			if (m_counts[i] == 0) continue;
			double h = std::max(1.5, area.height() * m_counts[i] / double(peak));
			QRectF bar(area.left() + i * bw + 1, area.bottom() - h, std::max(1.0, bw - 2), h);
			p.drawRoundedRect(bar, 1.5, 1.5);
		}
		p.setPen(QPen(Theme::color(ThemeRole::Border), 1));
		p.drawLine(QPointF(area.left(), area.bottom() + 0.5), QPointF(area.right(), area.bottom() + 0.5));
		p.setFont(mono);
		p.setPen(Theme::color(ThemeRole::Text3));
		QRectF axis(0, height() - axis_h, width(), axis_h);
		p.drawText(axis, Qt::AlignLeft | Qt::AlignVCenter, number(m_lo, m_decimals));
		if (m_hi > m_lo)
			p.drawText(axis, Qt::AlignRight | Qt::AlignVCenter, number(m_hi, m_decimals));
	}

private:

	std::vector<int> m_counts;
	double m_lo = 0, m_hi = 0;
	int m_decimals = 2;
};

// The most frequent levels: name, a bar proportional to its count, the count and its share.
class LevelBarsWidget final : public QWidget
{
public:

	struct Level { QString name; int count = 0; };

	explicit LevelBarsWidget(QWidget *parent = nullptr) : QWidget(parent) {}

	void setLevels(std::vector<Level> levels, int total)
	{
		m_levels = std::move(levels);
		m_total = total;
		setFixedHeight(int(m_levels.size()) * ROW);
		update();
	}

protected:

	void paintEvent(QPaintEvent *) override
	{
		if (m_levels.empty()) return;
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);
		const int peak = m_levels.front().count;
		const QFont mono = SignalPainter::monoFont(11);
		const QFontMetrics mfm(mono), fm(font());
		const int count_w = mfm.horizontalAdvance(QStringLiteral("00000 · 100%"));
		const int name_w = std::min(width() / 3, 110);
		for (size_t i = 0; i < m_levels.size(); i++)
		{
			const auto &level = m_levels[i];
			int y = int(i) * ROW;
			p.setFont(font());
			p.setPen(Theme::color(ThemeRole::Text));
			p.drawText(QRect(0, y, name_w - 6, ROW), Qt::AlignLeft | Qt::AlignVCenter,
			           fm.elidedText(level.name.isEmpty() ? QStringLiteral("(empty)") : level.name, Qt::ElideRight, name_w - 6));
			QRectF track(name_w, y + ROW / 2.0 - 4, std::max(10, width() - name_w - count_w - 8), 8);
			p.setPen(Qt::NoPen);
			p.setBrush(Theme::color(ThemeRole::Raised2));
			p.drawRoundedRect(track, 4, 4);
			QRectF bar = track;
			bar.setWidth(std::max(4.0, track.width() * level.count / double(peak)));
			p.setBrush(Theme::color(ThemeRole::Accent));
			p.drawRoundedRect(bar, 4, 4);
			p.setFont(mono);
			p.setPen(Theme::color(ThemeRole::Text2));
			int share = m_total > 0 ? qRound(100.0 * level.count / m_total) : 0;
			p.drawText(QRect(width() - count_w, y, count_w, ROW), Qt::AlignRight | Qt::AlignVCenter,
			           QStringLiteral("%1 · %2%").arg(level.count).arg(share));
		}
	}

private:

	static constexpr int ROW = 24;
	std::vector<Level> m_levels;
	int m_total = 0;
};

ColumnSummary::ColumnSummary(QWidget *parent) :
		QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(14, 6, 14, 14);
	layout->setSpacing(12);

	m_empty = new QLabel(tr("Click a cell to see a summary of its column."), this);
	m_empty->setWordWrap(true);
	m_empty->setAlignment(Qt::AlignCenter);
	Theme::setTone(m_empty, TextTone::Hint);
	layout->addWidget(m_empty);

	m_content = new QWidget(this);
	auto *content = new QVBoxLayout(m_content);
	content->setContentsMargins(0, 0, 0, 0);
	content->setSpacing(12);

	// Heading: badge, name, then type and unit, and the formula of a transformed column.
	auto *heading = new QHBoxLayout;
	heading->setSpacing(10);
	m_badge = new TypeBadge(m_content);
	heading->addWidget(m_badge, 0, Qt::AlignTop);
	auto *titles = new QVBoxLayout;
	titles->setSpacing(2);
	m_name = new QLabel(m_content);
	QFont title_font = font();
	title_font.setWeight(QFont::DemiBold);
	m_name->setFont(title_font);
	m_name->setWordWrap(true);
	titles->addWidget(m_name);
	m_subtitle = new QLabel(m_content);
	Theme::setTone(m_subtitle, TextTone::Hint);
	titles->addWidget(m_subtitle);
	m_origin = new QLabel(m_content);
	m_origin->setFont(SignalPainter::monoFont(11.5));
	m_origin->setWordWrap(true);
	Theme::setTone(m_origin, TextTone::Hint);
	titles->addWidget(m_origin);
	heading->addLayout(titles, 1);
	content->addLayout(heading);

	auto *cards = new QGridLayout;
	cards->setSpacing(8);
	m_count = new QLabel;
	m_missing = new QLabel;
	cards->addWidget(makeCard(tr("Values"), m_count), 0, 0);
	cards->addWidget(makeCard(tr("Missing"), m_missing), 0, 1);
	content->addLayout(cards);

	// ── Numbers ──
	m_numeric = new QWidget(m_content);
	auto *numeric = new QVBoxLayout(m_numeric);
	numeric->setContentsMargins(0, 0, 0, 0);
	numeric->setSpacing(6);
	numeric->addWidget(sectionLabel(tr("Statistics")));
	auto *grid = new QGridLayout;
	grid->setHorizontalSpacing(8);
	grid->setVerticalSpacing(4);
	auto addRow = [&](int row, const QString &name, QLabel *&value) {
		auto *key = new QLabel(name);
		value = new QLabel(QStringLiteral("—"));
		value->setFont(SignalPainter::monoFont(12.5));
		value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		value->setTextInteractionFlags(Qt::TextSelectableByMouse);
		grid->addWidget(key, row, 0);
		grid->addWidget(value, row, 1);
	};
	addRow(0, tr("Mean"), m_mean);
	addRow(1, tr("Standard deviation"), m_sd);
	addRow(2, tr("Minimum"), m_min);
	addRow(3, tr("Median"), m_median);
	addRow(4, tr("Maximum"), m_max);
	grid->setColumnStretch(0, 1);
	numeric->addLayout(grid);
	numeric->addSpacing(6);
	numeric->addWidget(sectionLabel(tr("Distribution")));
	m_histogram = new HistogramWidget(m_numeric);
	numeric->addWidget(m_histogram);
	content->addWidget(m_numeric);

	// ── Text ──
	m_text = new QWidget(m_content);
	auto *text = new QVBoxLayout(m_text);
	text->setContentsMargins(0, 0, 0, 0);
	text->setSpacing(6);
	m_levels_title = sectionLabel(tr("Levels"));
	text->addWidget(m_levels_title);
	m_levels = new LevelBarsWidget(m_text);
	text->addWidget(m_levels);
	m_more_levels = new QLabel(m_text);
	Theme::setTone(m_more_levels, TextTone::Hint);
	text->addWidget(m_more_levels);
	content->addWidget(m_text);

	// ── Selected rows ──
	m_selection = new QWidget(m_content);
	m_selection->setObjectName(QStringLiteral("inspectorCard"));
	m_selection->setAttribute(Qt::WA_StyledBackground, true);
	auto *selection = new QVBoxLayout(m_selection);
	selection->setContentsMargins(10, 8, 10, 9);
	selection->setSpacing(3);
	m_selection_title = sectionLabel(QString());
	selection->addWidget(m_selection_title);
	auto *selection_grid = new QGridLayout;
	selection_grid->setHorizontalSpacing(8);
	selection_grid->setVerticalSpacing(3);
	for (int i = 0; i < 3; i++)
	{
		m_selection_keys[i] = new QLabel(m_selection);
		m_selection_values[i] = new QLabel(m_selection);
		m_selection_values[i]->setFont(SignalPainter::monoFont(12));
		m_selection_values[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		m_selection_values[i]->setTextInteractionFlags(Qt::TextSelectableByMouse);
		selection_grid->addWidget(m_selection_keys[i], i, 0);
		selection_grid->addWidget(m_selection_values[i], i, 1);
	}
	selection_grid->setColumnStretch(0, 1);
	selection->addLayout(selection_grid);
	content->addWidget(m_selection);

	layout->addWidget(m_content);
	layout->addStretch();

	m_timer = new QTimer(this);
	m_timer->setSingleShot(true);
	m_timer->setInterval(120);
	connect(m_timer, &QTimer::timeout, this, &ColumnSummary::refresh);

	setTable(nullptr);
}

void ColumnSummary::setTable(QTableView *table)
{
	for (auto &c : m_connections)
		disconnect(c);
	m_connections.clear();
	m_table = table;

	if (table && table->model() && table->selectionModel())
	{
		auto *model = table->model();
		auto *selection = table->selectionModel();
		auto later = [this]() { schedule(); };
		m_connections << connect(selection, &QItemSelectionModel::currentChanged, this, later);
		m_connections << connect(selection, &QItemSelectionModel::selectionChanged, this, later);
		m_connections << connect(model, &QAbstractItemModel::dataChanged, this, later);
		m_connections << connect(model, &QAbstractItemModel::modelReset, this, later);
		m_connections << connect(model, &QAbstractItemModel::layoutChanged, this, later);
		m_connections << connect(model, &QAbstractItemModel::rowsInserted, this, later);
		m_connections << connect(model, &QAbstractItemModel::rowsRemoved, this, later);
		m_connections << connect(model, &QAbstractItemModel::columnsInserted, this, later);
		m_connections << connect(model, &QAbstractItemModel::columnsRemoved, this, later);
		m_connections << connect(model, &QAbstractItemModel::headerDataChanged, this, later);
	}
	refresh();
}

void ColumnSummary::schedule()
{
	m_timer->start();
}

void ColumnSummary::refresh()
{
	m_timer->stop();
	QAbstractItemModel *model = m_table ? m_table->model() : nullptr;
	int col = (m_table && m_table->selectionModel()) ? m_table->selectionModel()->currentIndex().column() : -1;
	if (!model || col < 0 || col >= model->columnCount())
	{
		m_empty->setVisible(true);
		m_content->setVisible(false);
		return;
	}
	m_empty->setVisible(false);
	m_content->setVisible(true);

	// ── The column: name, type, unit, origin ──
	const QString name = model->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
	const QString unit = model->headerData(col, Qt::Horizontal, UnitHeaderView::UnitRole).toString();
	const QString origin = model->headerData(col, Qt::Horizontal, ColumnOriginRole).toString();
	const bool numeric = model->headerData(col, Qt::Horizontal, UnitHeaderView::KindRole).toInt() == int(ColumnKind::Numeric);
	m_badge->setNumeric(numeric);
	m_name->setText(name);
	QStringList subtitle;
	subtitle << (numeric ? tr("Numeric") : tr("Text"));
	if (!unit.isEmpty()) subtitle << unit;
	m_subtitle->setText(subtitle.join(QStringLiteral(" · ")));
	m_origin->setText(origin.isEmpty() ? QString() : QStringLiteral("= ") + origin);
	m_origin->setVisible(!origin.isEmpty());

	// ── The values of the rows shown (a filter applies), and of the selected rows ──
	const int nrow = model->rowCount();
	QSet<int> selected_rows;
	if (auto *selection = m_table->selectionModel())
	{
		for (const auto &index : selection->selectedIndexes())
			selected_rows.insert(index.row());
	}
	const bool with_selection = selected_rows.size() >= 2;

	std::vector<double> values, selected_values;
	std::map<QString, int> counts, selected_counts;
	int missing = 0, present = 0, selected_present = 0;
	for (int r = 0; r < nrow; r++)
	{
		QString cell = model->data(model->index(r, col), Qt::EditRole).toString();
		QByteArray utf8 = cell.toUtf8();
		std::string_view view(utf8.constData(), size_t(utf8.size()));
		bool in_selection = with_selection && selected_rows.contains(r);
		if (cell.trimmed().isEmpty() || DataTable::is_missing_value_token(view))
		{
			missing++;
			continue;
		}
		present++;
		if (in_selection) selected_present++;
		if (numeric)
		{
			// The number as stored: a concordance's text is rounded to the display precision.
			QVariant number = model->data(model->index(r, col), NumberRole);
			double v = number.isValid() ? number.toDouble() : DataTable::parse_numeric_cell(view);
			if (!std::isfinite(v)) continue;
			values.push_back(v);
			if (in_selection) selected_values.push_back(v);
		}
		else
		{
			counts[cell]++;
			if (in_selection) selected_counts[cell]++;
		}
	}

	m_count->setText(QLocale().toString(present));
	m_missing->setText(QLocale().toString(missing));
	m_count->setToolTip(tr("Non-missing values among the %1 rows shown").arg(QLocale().toString(nrow)));

	m_numeric->setVisible(numeric);
	m_text->setVisible(!numeric);

	auto stats = [](const std::vector<double> &v, double &mean, double &sd) {
		mean = sd = std::nan("");
		if (v.empty()) return;
		double sum = 0;
		for (double x : v) sum += x;
		mean = sum / double(v.size());
		if (v.size() > 1)
		{
			double ss = 0;
			for (double x : v) ss += (x - mean) * (x - mean);
			sd = std::sqrt(ss / double(v.size() - 1));
		}
	};

	if (numeric)
	{
		double mean, sd, maxabs = 0;
		stats(values, mean, sd);
		bool integers = true;
		for (double v : values)
		{
			maxabs = std::max(maxabs, std::abs(v));
			if (integers && v != std::floor(v)) integers = false;
		}
		const int dec = decimalsFor(maxabs);
		const int exact = integers ? 0 : dec;    // values themselves: as precise as the data
		m_mean->setText(number(mean, integers ? 1 : dec));
		m_sd->setText(number(sd, integers ? 1 : dec));
		if (values.empty())
		{
			m_min->setText(QStringLiteral("—"));
			m_median->setText(QStringLiteral("—"));
			m_max->setText(QStringLiteral("—"));
		}
		else
		{
			auto [lo, hi] = std::minmax_element(values.begin(), values.end());
			m_min->setText(number(*lo, exact));
			m_max->setText(number(*hi, exact));
			double med = median(values);
			m_median->setText(number(med, (integers && med == std::floor(med)) ? 0 : std::max(exact, 1)));
		}
		for (QLabel *label : {m_mean, m_sd, m_min, m_median, m_max})
			label->setToolTip(unit.isEmpty() ? QString() : unit);
		m_histogram->setValues(values, exact);
	}
	else
	{
		std::vector<LevelBarsWidget::Level> levels;
		for (auto &[level, n] : counts)
			levels.push_back({level, n});
		std::stable_sort(levels.begin(), levels.end(), [](auto &a, auto &b) { return a.count > b.count; });
		const int nlevels = int(levels.size());
		m_levels_title->setText(nlevels == 1 ? tr("1 level") : tr("%1 levels").arg(QLocale().toString(nlevels)));
		Theme::makeSectionLabel(m_levels_title);
		if (nlevels > MAX_LEVELS)
		{
			int rest = 0;
			for (int i = MAX_LEVELS; i < nlevels; i++) rest += levels[size_t(i)].count;
			m_more_levels->setText(tr("+ %1 more levels (%2 values)").arg(nlevels - MAX_LEVELS).arg(rest));
			levels.resize(MAX_LEVELS);
		}
		m_more_levels->setVisible(nlevels > MAX_LEVELS);
		m_levels->setLevels(std::move(levels), present);
	}

	// ── Selected rows ──
	m_selection->setVisible(with_selection);
	if (with_selection)
	{
		m_selection_title->setText(tr("%1 selected rows").arg(QLocale().toString(selected_rows.size())));
		Theme::makeSectionLabel(m_selection_title);
		auto setRow = [this](int i, const QString &key, const QString &value) {
			m_selection_keys[i]->setText(key);
			m_selection_values[i]->setText(value);
		};
		if (numeric)
		{
			double mean, sd, sum = 0, maxabs = 0;
			bool integers = true;
			stats(selected_values, mean, sd);
			for (double v : selected_values)
			{
				sum += v;
				maxabs = std::max(maxabs, std::abs(v));
				if (integers && v != std::floor(v)) integers = false;
			}
			// As for the whole column: whole numbers keep one decimal for their mean, the sum stays whole.
			const int dec = decimalsFor(maxabs);
			setRow(0, tr("Mean"), number(mean, integers ? 1 : dec));
			setRow(1, tr("Standard deviation"), number(sd, integers ? 1 : dec));
			setRow(2, tr("Sum"), number(sum, integers ? 0 : dec));
		}
		else
		{
			// The most frequent level of the selection.
			QString top;
			int top_n = 0;
			for (auto &[level, n] : selected_counts)
				if (n > top_n) { top = level; top_n = n; }
			setRow(0, tr("Values"), QLocale().toString(selected_present));
			setRow(1, tr("Levels"), QLocale().toString(qint64(selected_counts.size())));
			setRow(2, tr("Most frequent"), top_n > 0 ? QStringLiteral("%1 (%2)").arg(top).arg(top_n) : QStringLiteral("—"));
		}
	}
}

} // namespace phonometrica
