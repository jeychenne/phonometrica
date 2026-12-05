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
 * Purpose: icon engine for the bundled Lucide SVG icons. It replaces currentColor with the theme colour that matches  *
 * the icon's mode and state, and redraws when the theme changes.                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_THEMED_ICON_HPP
#define PHONOMETRICA_THEMED_ICON_HPP

#include <QByteArray>
#include <QHash>
#include <QIconEngine>
#include <QPixmap>
#include <QString>

namespace phonometrica {

class ThemedIconEngine final : public QIconEngine
{
public:

	// `fixed_role`: a ThemeRole drawn in every state except Disabled, or -1 for the usual colours per state.
	explicit ThemedIconEngine(const QString &path, int fixed_role = -1);

	void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override;

	QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override;

	QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override;

	QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override;

	QIconEngine *clone() const override;

	QString key() const override;

	bool isNull() override;

private:

	const QByteArray &source();

	QString m_path;

	int m_fixed_role = -1;

	QByteArray m_source;

	bool m_loaded = false;

	int m_generation = -1;

	QHash<quint64, QPixmap> m_cache;
};

} // namespace phonometrica

#endif // PHONOMETRICA_THEMED_ICON_HPP
