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
 * Purpose: application style: Fusion with the metrics and primitives that the stylesheet cannot express well (icon    *
 * sizes, focus rings, item-view decorations).                                                                         *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_THEME_STYLE_HPP
#define PHONOMETRICA_THEME_STYLE_HPP

#include <QProxyStyle>

namespace phonometrica {

class PhonStyle final : public QProxyStyle
{
	Q_OBJECT

public:

	PhonStyle();

	int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
	                const QWidget *widget = nullptr) const override;

	int styleHint(StyleHint hint, const QStyleOption *option = nullptr, const QWidget *widget = nullptr,
	              QStyleHintReturn *returnData = nullptr) const override;

	void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
	                   const QWidget *widget = nullptr) const override;

	// Tags push buttons for the stylesheet: "primary" for a dialog's accept button or explicit default button,
	// "iconOnly" for buttons without text.
	void polish(QWidget *widget) override;

	using QProxyStyle::polish;
};

} // namespace phonometrica

#endif // PHONOMETRICA_THEME_STYLE_HPP
