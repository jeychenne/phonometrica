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

#include <cmath>
#include <QFile>
#include <QPainter>
#include <QSvgRenderer>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/themed_icon.hpp>

namespace phonometrica {

namespace {

QColor iconColor(QIcon::Mode mode, QIcon::State state)
{
	switch (mode)
	{
		case QIcon::Disabled:
		{
			QColor c = Theme::color(ThemeRole::Text3);
			c.setAlphaF(0.6f);
			return c;
		}
		// Selected rows are drawn on Raised2 or AccentSoft, not on the accent itself.
		case QIcon::Selected:
		case QIcon::Active:
			return Theme::color(ThemeRole::Text);
		default:
			return state == QIcon::On ? Theme::color(ThemeRole::Text) : Theme::color(ThemeRole::Text2);
	}
}

} // namespace

ThemedIconEngine::ThemedIconEngine(const QString &path, int fixed_role) :
		m_path(path), m_fixed_role(fixed_role)
{

}

const QByteArray &ThemedIconEngine::source()
{
	if (!m_loaded)
	{
		m_loaded = true;
		QFile file(m_path);
		if (file.open(QIODevice::ReadOnly))
			m_source = file.readAll();
	}
	return m_source;
}

void ThemedIconEngine::paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state)
{
	qreal scale = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
	QPixmap pm = scaledPixmap(rect.size(), mode, state, scale);
	painter->drawPixmap(rect, pm);
}

QPixmap ThemedIconEngine::pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state)
{
	return scaledPixmap(size, mode, state, 1.0);
}

QPixmap ThemedIconEngine::scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale)
{
	if (size.isEmpty())
		return {};

	int generation = Theme::instance().generation();
	if (generation != m_generation)
	{
		m_cache.clear();
		m_generation = generation;
	}

	QSize device_size(static_cast<int>(std::lround(size.width() * scale)),
	                  static_cast<int>(std::lround(size.height() * scale)));
	quint64 key = (quint64(device_size.width()) << 32) | (quint64(device_size.height()) << 16) |
	              (quint64(mode) << 4) | quint64(state);

	auto it = m_cache.constFind(key);
	if (it != m_cache.constEnd())
		return it.value();

	QPixmap pm(device_size);
	pm.fill(Qt::transparent);

	const auto &svg = source();
	if (!svg.isEmpty())
	{
		QColor color = (m_fixed_role >= 0 && mode != QIcon::Disabled)
				? Theme::color(static_cast<ThemeRole>(m_fixed_role)) : iconColor(mode, state);
		QByteArray data = svg;
		data.replace("currentColor", color.name(QColor::HexRgb).toLatin1());

		QSvgRenderer renderer(data);
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing);
		if (color.alphaF() < 1.0f)
			p.setOpacity(color.alphaF());
		renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(device_size)));
	}

	pm.setDevicePixelRatio(scale);
	m_cache.insert(key, pm);
	return pm;
}

QSize ThemedIconEngine::actualSize(const QSize &size, QIcon::Mode, QIcon::State)
{
	return size;
}

QIconEngine *ThemedIconEngine::clone() const
{
	auto *engine = new ThemedIconEngine(m_path, m_fixed_role);
	engine->m_source = m_source;
	engine->m_loaded = m_loaded;
	return engine;
}

QString ThemedIconEngine::key() const
{
	return QStringLiteral("phon-themed-svg");
}

bool ThemedIconEngine::isNull()
{
	return source().isEmpty();
}

} // namespace phonometrica
