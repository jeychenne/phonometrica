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

#include <algorithm>
#include <cmath>
#include <QFontMetrics>
#include <QPainter>
#include <phon/gui/time_model.hpp>
#include <phon/gui/time_readout.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

static constexpr int PAD_X = 12;

// Duration of the visible window: in milliseconds like the selection's, or in seconds from 10 s, so that it keeps
// fitting in the readout when the window shows a long file.
static QString windowDurationText(double seconds)
{
	const qint64 ms = qRound64(seconds * 1000);
	if (ms < 10000)
		return TimeReadout::tr("%1 ms").arg(ms);
	return TimeReadout::tr("%1 s").arg(seconds, 0, 'f', seconds < 100 ? 2 : 1);
}

TimeReadout::TimeReadout(TimeModel *model, QWidget *parent) :
		QWidget(parent), m_model(model)
{
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	setToolTip(tr("Current time, and the selection (or visible window) with its duration"));

	auto refresh = [this]() { update(); };
	connect(m_model, &TimeModel::selectionChanged, this, refresh);
	connect(m_model, &TimeModel::selectionCleared, this, refresh);
	connect(m_model, &TimeModel::viewportChanged, this, refresh);
	connect(m_model, &TimeModel::playbackTimeChanged, this, refresh);
	connect(m_model, &TimeModel::playbackCleared, this, refresh);
}

QSize TimeReadout::sizeHint() const
{
	QFontMetrics big(SignalPainter::monoFont(15));
	QFontMetrics small(SignalPainter::monoFont(10.5));
	// Wide enough for files of up to 1000 s; longer times still draw, slightly past the padding.
	int w = std::max(big.horizontalAdvance(QStringLiteral("000.000 s")),
	                 small.horizontalAdvance(QStringLiteral("view 000.000–000.000 · 0000 ms")));
	return {w + 2 * PAD_X, big.height() + small.height() + 6};
}

QSize TimeReadout::minimumSizeHint() const
{
	return sizeHint();
}

void TimeReadout::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);

	QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	p.setPen(QPen(Theme::color(ThemeRole::Border), 1));
	p.setBrush(Theme::color(ThemeRole::Lane));
	p.drawRoundedRect(box, 7, 7);

	// The selection (or cursor) is only shown while it is in the visible window; once the window has moved away from
	// it, the readout describes the window instead.
	const double w0 = m_model->windowStart(), w1 = m_model->windowEnd();
	const bool selection_visible = m_model->hasSelection() &&
			m_model->selectionEnd() >= w0 && m_model->selectionStart() <= w1;

	// Main value: where playback is, else the selection (or cursor), else the start of the window.
	double now;
	if (m_model->isPlaying())
		now = m_model->playbackTime();
	else if (selection_visible)
		now = m_model->selectionStart();
	else
		now = w0;

	QFont big = SignalPainter::monoFont(15);
	big.setWeight(QFont::Medium);
	QFont small = SignalPainter::monoFont(10.5);
	QFontMetrics bfm(big), sfm(small);

	int top = (height() - bfm.height() - sfm.height()) / 2;
	QString value = QString::number(now, 'f', 3);

	p.setFont(big);
	p.setPen(Theme::color(ThemeRole::Text));
	p.drawText(PAD_X, top + bfm.ascent(), value);
	p.setFont(small);
	p.setPen(Theme::color(ThemeRole::Text3));
	p.drawText(PAD_X + bfm.horizontalAdvance(value), top + bfm.ascent(), QStringLiteral(" s"));

	// Second line: the selection and its duration (in the accent colour), or the visible window and its duration (in
	// grey).
	int y2 = top + bfm.height() + sfm.ascent();
	p.setPen(Theme::color(ThemeRole::Text2));
	if (selection_visible && m_model->hasSpanSelection())
	{
		double s1 = m_model->selectionStart(), s2 = m_model->selectionEnd();
		QString span = tr("sel %1–%2 · ").arg(s1, 0, 'f', 3).arg(s2, 0, 'f', 3);
		p.drawText(PAD_X, y2, span);
		p.setPen(Theme::color(ThemeRole::AccentInk));
		p.drawText(PAD_X + sfm.horizontalAdvance(span), y2,
		           tr("%1 ms").arg(qRound64((s2 - s1) * 1000)));
	}
	else
	{
		QString span = tr("view %1–%2 · ").arg(w0, 0, 'f', 3).arg(w1, 0, 'f', 3);
		p.drawText(PAD_X, y2, span);
		p.setPen(Theme::color(ThemeRole::Text3));
		p.drawText(PAD_X + sfm.horizontalAdvance(span), y2, windowDurationText(w1 - w0));
	}
}

} // namespace phonometrica
