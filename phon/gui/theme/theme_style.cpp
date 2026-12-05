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

#include <QAbstractItemView>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QRadioButton>
#include <QPainter>
#include <QPen>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/theme_style.hpp>

namespace phonometrica {

PhonStyle::PhonStyle() :
		QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion")))
{

}

int PhonStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const
{
	switch (metric)
	{
		case PM_ToolBarIconSize:
		case PM_SmallIconSize:
		case PM_ButtonIconSize:
			return 16;
		case PM_ScrollBarExtent:
			return 10;
		case PM_DockWidgetSeparatorExtent:
			return 1;
		case PM_ToolBarItemSpacing:
			return 4;
		case PM_ToolBarHandleExtent:
			return 8;
		default:
			return QProxyStyle::pixelMetric(metric, option, widget);
	}
}

int PhonStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                         QStyleHintReturn *returnData) const
{
	switch (hint)
	{
		case SH_EtchDisabledText:
		case SH_DitherDisabledText:
			return 0;
		case SH_ItemView_ShowDecorationSelected:
			return 0;
		default:
			return QProxyStyle::styleHint(hint, option, widget, returnData);
	}
}

void PhonStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                              const QWidget *widget) const
{
	// Fusion's tab bar "base" is a dark line and a light line along the tab bar's edge; under the menu bar's border it
	// read as a double separator. The tabs' own styling (the selected tab on the view's surface) is enough.
	if (element == PE_FrameTabBarBase)
		return;

	if (element == PE_FrameFocusRect)
	{
		// Item views show the current item through their selection colour: no dotted rectangle there.
		// Tab bars show the current tab through its own styling.
		if (qobject_cast<const QAbstractItemView *>(widget) || qobject_cast<const QTabBar *>(widget))
			return;

		// Only when the focus came from the keyboard (like CSS's :focus-visible): a click gives focus too, and a ring
		// then would only be noise.
		if (!(option->state & State_KeyboardFocusChange))
			return;

		// Elsewhere keyboard focus must stay visible: a thin accent ring. The style asks for it around the text
		// (option->rect), where it would cover the label: buttons get it along their outer edge instead, check boxes
		// and radio buttons a little outside their text, but inside the widget, whose painting is clipped to it.
		QRectF rect(option->rect);
		qreal radius = 5;
		bool is_check = qobject_cast<const QCheckBox *>(widget) || qobject_cast<const QRadioButton *>(widget);
		if (!is_check && qobject_cast<const QAbstractButton *>(widget))
		{
			rect = QRectF(widget->rect()).adjusted(0.75, 0.75, -0.75, -0.75);
			radius = 7;
		}
		else
		{
			rect.adjust(-2, -1, 2, 1);
			if (widget)
				rect = rect.intersected(QRectF(widget->rect()).adjusted(0.75, 0.75, -0.75, -0.75));
		}

		painter->save();
		painter->setClipping(false);
		painter->setRenderHint(QPainter::Antialiasing);
		painter->setPen(QPen(Theme::color(ThemeRole::AccentLine), 1.5));
		painter->setBrush(Qt::NoBrush);
		painter->drawRoundedRect(rect, radius, radius);
		painter->restore();
		return;
	}

	QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void PhonStyle::polish(QWidget *widget)
{
	QProxyStyle::polish(widget);

	auto *button = qobject_cast<QPushButton *>(widget);
	if (!button)
		return;

	// A focused auto-default button temporarily becomes the dialog's default, so ":default" in the stylesheet would
	// paint whichever button has focus as the primary one. The primary look is fixed here instead, once, from the
	// button's role: the accept button of a button box, or a button explicitly made default before it is shown.
	if (!button->property("primary").isValid())
	{
		bool primary = button->isDefault();
		if (auto *box = qobject_cast<QDialogButtonBox *>(button->parentWidget()))
		{
			auto role = box->buttonRole(button);
			primary = (role == QDialogButtonBox::AcceptRole || role == QDialogButtonBox::YesRole);
		}
		if (primary)
			button->setProperty("primary", true);
	}

	// Small fixed-size buttons (e.g. a "×" close button) have no room for the usual padding.
	button->setProperty("compact", button->maximumWidth() <= 30);

	// Buttons that only show an icon need no horizontal padding (with it, a small fixed-size button has no room left
	// for its icon).
	button->setProperty("iconOnly", button->text().isEmpty() && !button->icon().isNull());
}

} // namespace phonometrica
