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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QApplication>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QPainter>
#include <QMouseEvent>
#include <QToolTip>
#include <phon/gui/y_axis_widget.hpp>
#include <phon/gui/waveform_widget.hpp>
#include <phon/gui/spectrogram_widget.hpp>
#include <phon/gui/pitch_widget.hpp>
#include <phon/gui/intensity_widget.hpp>
#include <phon/gui/layer_widget.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Width of the gutter on the left of the signal views.
static constexpr int Y_AXIS_WIDTH = 132;
static constexpr int PAD = 8;
// The menu button of a layer: a square on the right of its name.
static constexpr int MENU_BUTTON_SIZE = 22;
static constexpr int MENU_BUTTON_MARGIN = 5;

YAxisWidget::YAxisWidget(TimeModel *model, QWidget *parent) :
	QWidget(parent), m_model(model)
{
	setFixedWidth(Y_AXIS_WIDTH);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	// The layers' menu buttons react to the mouse.
	setMouseTracking(true);
	m_menu_icon = Theme::icon(QStringLiteral(":/icons/ellipsis-vertical.svg"));

	connect(m_model, &TimeModel::viewportChanged, this, qOverload<>(&QWidget::update));
	// The value under the tracked pointer follows it.
	connect(m_model, &TimeModel::cursorChanged, this, qOverload<>(&QWidget::update));
	connect(m_model, &TimeModel::cursorCleared, this, qOverload<>(&QWidget::update));
	// The focused layer is highlighted; focus usually changes with the selection.
	connect(m_model, &TimeModel::selectionChanged, this, qOverload<>(&QWidget::update));
	connect(m_model, &TimeModel::selectionCleared, this, qOverload<>(&QWidget::update));
}

void YAxisWidget::addWaveform(WaveformWidget *wf)
{
	m_waveforms.push_back(wf);
}

void YAxisWidget::addSpectrogram(SpectrogramWidget *sg)
{
	m_spectrograms.push_back(sg);
}

void YAxisWidget::addIntensity(IntensityWidget *iw)
{
	m_intensities.push_back(iw);
}

void YAxisWidget::addPitch(PitchWidget *pw)
{
	m_pitches.push_back(pw);
}

void YAxisWidget::addLayer(LayerWidget *lw)
{
	m_layers.push_back(lw);
}

void YAxisWidget::removeLayer(LayerWidget *lw)
{
	std::erase_if(m_layers, [lw](const QPointer<LayerWidget> &p) { return p.isNull() || p.data() == lw; });
	update();
}

QRect YAxisWidget::laneRect(const QWidget *lane) const
{
	// Lanes are siblings of the axis: map their position through global coordinates.
	QPoint top_left = mapFromGlobal(lane->mapToGlobal(QPoint(0, 0)));
	return QRect(0, top_left.y(), width(), lane->height());
}

QRect YAxisWidget::layerMenuButtonRect(const LayerWidget *lw) const
{
	if (!lw || !lw->isVisible())
		return QRect();
	QRect r = laneRect(lw);
	if (r.height() < MENU_BUTTON_SIZE + 2)
		return QRect();
	return QRect(width() - MENU_BUTTON_MARGIN - MENU_BUTTON_SIZE, r.top() + (r.height() - MENU_BUTTON_SIZE) / 2,
	             MENU_BUTTON_SIZE, MENU_BUTTON_SIZE);
}

LayerWidget *YAxisWidget::layerAt(const QPoint &pos) const
{
	for (const auto &lw : m_layers)
	{
		if (lw && lw->isVisible() && laneRect(lw).contains(pos))
			return lw;
	}
	return nullptr;
}

LayerWidget *YAxisWidget::menuButtonAt(const QPoint &pos) const
{
	for (const auto &lw : m_layers)
	{
		if (lw && layerMenuButtonRect(lw).contains(pos))
			return lw;
	}
	return nullptr;
}

void YAxisWidget::setHotLayer(LayerWidget *lw)
{
	if (m_hot_layer != lw)
	{
		m_hot_layer = lw;
		update();
	}
}

void YAxisWidget::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::TextAntialiasing);
	const int w = width();

	painter.fillRect(rect(), Theme::color(ThemeRole::Chrome));

	const QFont label_font = SignalPainter::labelFont();
	const QFont tick_font = SignalPainter::monoFont(10);
	QFont small_font = QApplication::font();
	small_font.setPixelSize(11);
	QFont name_font = QApplication::font();
	name_font.setPixelSize(12);
	name_font.setWeight(QFont::DemiBold);
	const QFontMetrics lfm(label_font), tfm(tick_font), sfm(small_font), nfm(name_font);

	// Separator under a lane, aligned with the 1 px separator widgets between the plots.
	auto drawSeparator = [&](int y) {
		painter.setPen(QPen(Theme::color(ThemeRole::Border), 1));
		painter.drawLine(QPointF(0, y + 0.5), QPointF(w, y + 0.5));
	};

	// Lane name (upper case, with a swatch of the series colour) in the top-left corner. Room is left on the right
	// for the tick values.
	auto drawName = [&](const QRect &r, const QString &name, const QColor &swatch, const QString &top_tick) -> int {
		if (r.height() < lfm.height() * 2)
			return r.top();
		int y = r.top() + PAD;
		int x = PAD;
		if (swatch.isValid())
		{
			painter.setPen(Qt::NoPen);
			painter.setBrush(swatch);
			painter.drawRoundedRect(QRectF(x, y + (lfm.height() - 8) / 2.0, 8, 8), 2, 2);
			x += 14;
		}
		painter.setFont(label_font);
		painter.setPen(Theme::color(ThemeRole::Text2));
		// Leave room for the top tick value, drawn on the same line at the right.
		int room = w - x - PAD - tfm.horizontalAdvance(top_tick) - 6;
		QString text = lfm.elidedText(name, Qt::ElideRight, room);
		painter.drawText(x, y + lfm.ascent(), text);
		return y + lfm.height();
	};

	// A tick value, right-aligned, vertically centred on `frac` of the lane height (kept inside the lane).
	auto drawTick = [&](const QRect &r, double frac, const QString &text) {
		painter.setFont(tick_font);
		painter.setPen(Theme::color(ThemeRole::Text3));
		int th = tfm.height();
		int y = r.top() + int(frac * r.height()) - th / 2;
		y = std::clamp(y, r.top() + 2, r.bottom() - th - 1);
		int tw = tfm.horizontalAdvance(text);
		painter.drawText(w - PAD - tw, y + tfm.ascent(), text);
	};

	// Unit in the bottom-left corner.
	auto drawUnit = [&](const QRect &r, const QString &unit) {
		if (r.height() < lfm.height() * 3)
			return;
		painter.setFont(tick_font);
		painter.setPen(Theme::color(ThemeRole::Text3));
		painter.drawText(PAD, r.bottom() - 4 - tfm.descent(), unit);
	};

	// The channel is only named when several lanes of the same kind are visible (e.g. a stereo file).
	auto visibleCount = [](const auto &lanes) {
		int n = 0;
		for (auto *lane : lanes)
			n += lane->isVisible() ? 1 : 0;
		return n;
	};
	auto channelName = [this](const QString &base, int channel, int visible) {
		if (visible <= 1)
			return base;
		return channel == 0 ? tr("%1 · avg").arg(base) : tr("%1 · ch. %2").arg(base).arg(channel);
	};
	const int n_waves = visibleCount(m_waveforms);
	const int n_spectrograms = visibleCount(m_spectrograms);
	const int n_pitches = visibleCount(m_pitches);
	const int n_intensities = visibleCount(m_intensities);

	// Frequencies of 1000 Hz and more are shown in kHz to keep the gutter narrow ("5k", "5.5k").
	auto hertz = [](double f) {
		if (f >= 1000)
			return QString::number(f / 1000.0, 'g', 3) + QLatin1Char('k');
		return QString::number(int(f));
	};

	// Next to the ruler: the duration of the visible window.
	if (m_time_axis && m_time_axis->isVisible())
	{
		QRect r = laneRect(m_time_axis);
		drawSeparator(r.bottom());
		double dur = m_model->windowDuration();
		int decimals = dur < 10 ? 3 : (dur < 100 ? 2 : 1);
		painter.setFont(tick_font);
		painter.setPen(Theme::color(ThemeRole::Text3));
		QString text = tr("window %1 s").arg(dur, 0, 'f', decimals);
		painter.drawText(QRect(PAD, r.top(), w - 2 * PAD, r.height()), Qt::AlignLeft | Qt::AlignVCenter,
		                 tfm.elidedText(text, Qt::ElideRight, w - 2 * PAD));
	}

	for (auto *wf : m_waveforms)
	{
		if (!wf->isVisible())
			continue;
		QRect r = laneRect(wf);
		drawSeparator(r.bottom() + 1);
		if (r.height() < tfm.height() * 3)
			continue;

		double mag = wf->magnitude();
		QString top = QString("+%1").arg(mag, 0, 'f', 1);
		drawName(r, channelName(tr("Wave"), wf->channel(), n_waves), Theme::color(ThemeRole::Wave), top);
		drawTick(r, 0.0, top);
		drawTick(r, 0.5, QStringLiteral("0"));
		drawTick(r, 1.0, QString::fromUtf8("\u2212%1").arg(mag, 0, 'f', 1));
	}

	for (auto *sg : m_spectrograms)
	{
		if (!sg->isVisible())
			continue;
		QRect r = laneRect(sg);
		drawSeparator(r.bottom() + 1);
		if (r.height() < tfm.height() * 2)
			continue;

		QString top = hertz(sg->maxFrequency());
		int y = drawName(r, channelName(tr("Spectrogram"), sg->channel(), n_spectrograms), QColor(), top);
		// The overlays, one per line under the name.
		if (sg->showFormants() && y + sfm.height() + 4 < r.bottom() - tfm.height())
		{
			int fy = y + 4;
			// Two dots: odd and even formants are drawn in two shades.
			painter.setPen(Qt::NoPen);
			painter.setBrush(Theme::color(ThemeRole::Formant));
			painter.drawEllipse(QRectF(PAD, fy + (sfm.height() - 7) / 2.0, 7, 7));
			painter.setBrush(Theme::color(ThemeRole::FormantAlt));
			painter.drawEllipse(QRectF(PAD + 9, fy + (sfm.height() - 7) / 2.0, 7, 7));
			painter.setFont(small_font);
			painter.setPen(Theme::color(ThemeRole::Text2));
			painter.drawText(PAD + 22, fy + sfm.ascent(), tr("Formants"));
			y = fy + sfm.height();
		}
		if (sg->showPitch() && y + sfm.height() + 4 < r.bottom() - tfm.height())
		{
			int py = y + 4;
			// A stroke of the contour, and its scale: the pitch range spans the height of the plot, whatever the
			// frequency range of the spectrogram.
			painter.setPen(Qt::NoPen);
			painter.setBrush(Theme::color(ThemeRole::Pitch));
			painter.drawRoundedRect(QRectF(PAD, py + (sfm.height() - 3) / 2.0, 16, 3), 1.5, 1.5);
			QString text;
			switch (sg->pitchRange())
			{
				case PitchContour::Range::Ok:
					text = tr("Pitch %1\u2013%2 Hz").arg(int(sg->minPitch())).arg(int(sg->maxPitch()));
					break;
				case PitchContour::Range::TooLong:
					text = tr("Pitch: zoom in");
					break;
				case PitchContour::Range::TooShort:
					text = tr("Pitch: zoom out");
					break;
			}
			painter.setFont(small_font);
			painter.setPen(Theme::color(ThemeRole::Text2));
			painter.drawText(PAD + 22, py + sfm.ascent(), sfm.elidedText(text, Qt::ElideRight, w - 2 * PAD - 22));
		}
		drawTick(r, 0.0, top);
		drawTick(r, 1.0, QStringLiteral("0"));
		drawUnit(r, tr("Hz"));
	}

	for (auto *pw : m_pitches)
	{
		if (!pw->isVisible())
			continue;
		QRect r = laneRect(pw);
		drawSeparator(r.bottom() + 1);
		if (r.height() < tfm.height() * 2)
			continue;

		QString top = QString::number(int(pw->maxPitch()));
		drawName(r, channelName(tr("Pitch"), pw->channel(), n_pitches), Theme::color(ThemeRole::Pitch), top);
		drawTick(r, 0.0, top);
		drawTick(r, 1.0, QString::number(int(pw->minPitch())));
		drawUnit(r, tr("Hz"));
	}

	for (auto *iw : m_intensities)
	{
		if (!iw->isVisible())
			continue;
		QRect r = laneRect(iw);
		drawSeparator(r.bottom() + 1);
		if (r.height() < tfm.height() * 2)
			continue;

		QString top = QString::number(int(iw->maxIntensity()));
		drawName(r, channelName(tr("Intensity"), iw->channel(), n_intensities), Theme::color(ThemeRole::Intensity), top);
		drawTick(r, 0.0, top);
		drawTick(r, 1.0, QString::number(int(iw->minIntensity())));
		drawUnit(r, tr("dB"));
	}

	for (const auto &lw : m_layers)
	{
		if (!lw || !lw->isVisible())
			continue;
		QRect r = laneRect(lw);

		if (lw->isFocused())
			painter.fillRect(r, Theme::color(ThemeRole::AccentSoft));
		drawSeparator(r.bottom());

		if (r.height() < nfm.height())
			continue;

		QString name = lw->layerName();
		if (name.isEmpty())
			name = tr("Layer %1").arg(lw->layerIndex() + 1);
		QString meta = (lw->hasInstants() ? tr("instants · %1") : tr("intervals · %1")).arg(lw->eventCount());

		bool two_lines = r.height() >= nfm.height() + sfm.height() + 4;
		int block = two_lines ? nfm.height() + sfm.height() : nfm.height();
		int y = r.top() + (r.height() - block) / 2;

		// The menu button takes the right of the row: the texts stop before it.
		const QRect button = layerMenuButtonRect(lw);
		const int room = (button.isValid() ? button.left() - 4 : w - PAD) - PAD;

		painter.setFont(name_font);
		painter.setPen(Theme::color(ThemeRole::Text));
		painter.drawText(PAD, y + nfm.ascent(), nfm.elidedText(name, Qt::ElideRight, room));

		if (two_lines)
		{
			painter.setFont(small_font);
			painter.setPen(Theme::color(ThemeRole::Text3));
			painter.drawText(PAD, y + nfm.height() + sfm.ascent(), sfm.elidedText(meta, Qt::ElideRight, room));
		}

		if (button.isValid())
		{
			const bool hot = (m_hot_layer == lw);
			if (hot)
			{
				painter.setPen(Qt::NoPen);
				painter.setBrush(Theme::color(ThemeRole::Raised2));
				painter.drawRoundedRect(button, 6, 6);
			}
			const int icon_size = 16;
			QRect icon_rect(0, 0, icon_size, icon_size);
			icon_rect.moveCenter(button.center());
			m_menu_icon.paint(&painter, icon_rect, Qt::AlignCenter, hot ? QIcon::Active : QIcon::Normal);
		}
	}

	// Right edge.
	painter.setPen(QPen(Theme::color(ThemeRole::Border), 1));
	painter.drawLine(QPointF(w - 0.5, 0), QPointF(w - 0.5, height()));

	// Mouse tracking: the value under the pointer, at its height, next to the plot it is over. With the line that
	// the plot draws at that height, this is the horizontal arm of the crosshair.
	if (m_model->hasCursor() && m_model->cursorLane())
	{
		const QWidget *lane = nullptr;
		auto find = [&](const auto &lanes) {
			for (auto *candidate : lanes)
			{
				if (candidate == m_model->cursorLane() && candidate->isVisible())
					lane = candidate;
			}
		};
		find(m_waveforms);
		find(m_spectrograms);
		find(m_pitches);
		find(m_intensities);

		if (lane && !m_model->cursorValue().isEmpty())
		{
			const QRect r = laneRect(lane);
			const QFont value_font = SignalPainter::monoFont();
			const QFontMetricsF vfm(value_font);
			const double pad_x = 6, pad_y = 2;
			const double bw = vfm.horizontalAdvance(m_model->cursorValue()) + 2 * pad_x;
			const double bh = vfm.height() + 2 * pad_y;
			// Centred on the pointer's height, kept inside the lane, against the edge that the plot starts at.
			double by = r.top() + m_model->cursorY() - bh / 2;
			by = std::clamp(by, double(r.top()) + 1, std::max(double(r.top()) + 1, r.bottom() - bh));
			const QRectF badge(w - 3 - bw, by, bw, bh);
			painter.setPen(QPen(Theme::color(ThemeRole::BorderStrong), 1));
			painter.setBrush(Theme::color(ThemeRole::Raised2));
			painter.drawRoundedRect(badge.adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);
			painter.setFont(value_font);
			painter.setPen(Theme::color(ThemeRole::Text));
			painter.drawText(QPointF(badge.left() + pad_x, badge.top() + pad_y + vfm.ascent()), m_model->cursorValue());
		}
	}
}

void YAxisWidget::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton)
	{
		if (auto *lw = menuButtonAt(event->pos()))
		{
			// The button stays highlighted while its menu is open (the menu runs its own event loop, and may
			// remove the layer).
			const QRect button = layerMenuButtonRect(lw);
			setHotLayer(lw);
			m_menu_open = true;
			emit layerMenuRequested(lw, mapToGlobal(button.bottomLeft() + QPoint(0, 2)));
			m_menu_open = false;
			setHotLayer(menuButtonAt(mapFromGlobal(QCursor::pos())));
			return;
		}
	}
	m_model->clearSelection();
}

void YAxisWidget::mouseMoveEvent(QMouseEvent *event)
{
	if (!m_menu_open)
		setHotLayer(menuButtonAt(event->pos()));
	QWidget::mouseMoveEvent(event);
}

void YAxisWidget::leaveEvent(QEvent *event)
{
	if (!m_menu_open)
		setHotLayer(nullptr);
	QWidget::leaveEvent(event);
}

void YAxisWidget::contextMenuEvent(QContextMenuEvent *event)
{
	if (auto *lw = layerAt(event->pos()))
	{
		emit layerMenuRequested(lw, event->globalPos());
		event->accept();
		return;
	}
	QWidget::contextMenuEvent(event);
}

bool YAxisWidget::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip)
	{
		auto *help = static_cast<QHelpEvent *>(event);
		if (menuButtonAt(help->pos()))
			QToolTip::showText(help->globalPos(), tr("Rename, duplicate, move, hide or remove this layer"), this);
		else
			QToolTip::hideText();
		return true;
	}
	return QWidget::event(event);
}

} // namespace phonometrica
