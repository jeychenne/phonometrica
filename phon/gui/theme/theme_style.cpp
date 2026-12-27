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
#include <QEvent>
#include <QGroupBox>
#include <phon/gui/theme/signal_painter.hpp>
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
		// Qt's default is 16 px scaled by the logical DPI (12 px at macOS's 72 dpi), which leaves a small cross once the
		// stylesheet's margins are taken out and puts it against the tab's edge. The same box on every platform; see
		// QTabBar::close-button in theme_qss.cpp for how it is shared.
		case PM_TabCloseIndicatorWidth:
			return 28;
		case PM_TabCloseIndicatorHeight:
			return 18;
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
		// Desktops with Qt's GTK integration (GNOME, Cinnamon...) ask for icons on the standard buttons (OK, Cancel, Save),
		// and icon themes often only have very old ones for them: text only, on every platform.
		case SH_DialogButtonBox_ButtonsHaveIcons:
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

namespace {

// Geometry of a group box drawn as a section.
constexpr int GROUP_TITLE_GAP = 6;       // between the heading and the card
constexpr int GROUP_PADDING_X = 12;      // inside the card
constexpr int GROUP_PADDING_Y = 10;
constexpr int GROUP_INDICATOR = 14;      // check box of a checkable group box
constexpr int GROUP_INDICATOR_GAP = 6;
constexpr qreal GROUP_RADIUS = 10;

int groupTitleHeight(const QStyleOptionGroupBox *box)
{
	if (box->text.isEmpty() && !(box->subControls & QStyle::SC_GroupBoxCheckBox))
		return 0;
	return std::max(QFontMetrics(SignalPainter::labelFont()).height(), GROUP_INDICATOR) + 2;
}

// The stylesheet does not reach a check box drawn by the style, and Fusion's own one is almost invisible in the dark theme:
// the same colours as QCheckBox::indicator in theme_qss.cpp.
void drawGroupIndicator(QPainter *painter, const QRect &rect, bool checked, bool enabled)
{
	ThemeRole fill = enabled ? ThemeRole::Lane : ThemeRole::Chrome;
	ThemeRole border = enabled ? ThemeRole::BorderStrong : ThemeRole::Border;
	if (checked)
		fill = border = enabled ? ThemeRole::Accent : ThemeRole::Raised2;

	painter->save();
	painter->setPen(QPen(Theme::color(border), 1));
	painter->setBrush(Theme::color(fill));
	painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 3.5, 3.5);
	if (checked)
	{
		// The tick of check-on-accent.svg (theme.cpp), on a grid of 24 units.
		const qreal unit = (rect.width() - 2) / 24.0;
		painter->translate(rect.left() + 1, rect.top() + 1);
		painter->scale(unit, unit);
		painter->setPen(QPen(Theme::color(enabled ? ThemeRole::OnAccent : ThemeRole::Text3), 3.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		const QPointF tick[] = {{20, 6}, {9, 17}, {4, 12}};
		painter->drawPolyline(tick, 3);
	}
	painter->restore();
}

} // namespace

QRect PhonStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl sub,
                                const QWidget *widget) const
{
	auto *box = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
	if (control != CC_GroupBox || !box)
		return QProxyStyle::subControlRect(control, option, sub, widget);

	const QRect rect = box->rect;
	const int title_h = groupTitleHeight(box);
	const bool checkable = box->subControls & SC_GroupBoxCheckBox;
	const bool flat = box->features & QStyleOptionFrame::Flat;
	const int frame_top = title_h > 0 ? title_h + GROUP_TITLE_GAP : 0;

	switch (sub)
	{
		case SC_GroupBoxCheckBox:
			if (!checkable)
				return {};
			return {rect.left() + 2, rect.top() + (title_h - GROUP_INDICATOR) / 2, GROUP_INDICATOR, GROUP_INDICATOR};
		case SC_GroupBoxLabel:
		{
			int x = rect.left() + 2 + (checkable ? GROUP_INDICATOR + GROUP_INDICATOR_GAP : 0);
			int w = QFontMetrics(SignalPainter::labelFont()).horizontalAdvance(box->text) + 4;
			return QRect(x, rect.top(), std::min(w, rect.right() - x), title_h);
		}
		case SC_GroupBoxFrame:
			return rect.adjusted(0, frame_top, 0, 0);
		case SC_GroupBoxContents:
			if (flat)
				return rect.adjusted(0, frame_top, 0, 0);
			return rect.adjusted(GROUP_PADDING_X, frame_top + GROUP_PADDING_Y, -GROUP_PADDING_X, -GROUP_PADDING_Y);
		default:
			return QProxyStyle::subControlRect(control, option, sub, widget);
	}
}

QStyle::SubControl PhonStyle::hitTestComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                                    const QPoint &pos, const QWidget *widget) const
{
	if (control == CC_GroupBox)
	{
		// The check box of a checkable group box, and its title, toggle it.
		for (auto sub : {SC_GroupBoxCheckBox, SC_GroupBoxLabel, SC_GroupBoxContents, SC_GroupBoxFrame})
		{
			if ((option->subControls & sub) || sub == SC_GroupBoxFrame)
			{
				QRect r = subControlRect(control, option, sub, widget);
				if (r.isValid() && r.contains(pos))
					return sub;
			}
		}
		return SC_None;
	}
	return QProxyStyle::hitTestComplexControl(control, option, pos, widget);
}

void PhonStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter,
                                   const QWidget *widget) const
{
	auto *box = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
	if (control != CC_GroupBox || !box)
	{
		QProxyStyle::drawComplexControl(control, option, painter, widget);
		return;
	}

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing);
	const bool enabled = box->state & State_Enabled;

	// The card.
	if (!(box->features & QStyleOptionFrame::Flat))
	{
		QRectF frame = QRectF(subControlRect(control, option, SC_GroupBoxFrame, widget)).adjusted(0.5, 0.5, -0.5, -0.5);
		painter->setPen(QPen(Theme::color(ThemeRole::Border), 1));
		painter->setBrush(Theme::color(ThemeRole::Surface));
		painter->drawRoundedRect(frame, GROUP_RADIUS, GROUP_RADIUS);
	}

	// The heading.
	if (!box->text.isEmpty())
	{
		QRect label = subControlRect(control, option, SC_GroupBoxLabel, widget);
		painter->setFont(SignalPainter::labelFont());
		painter->setPen(Theme::color(enabled ? ThemeRole::Text2 : ThemeRole::Text3));
		// A trailing colon ("Spectrogram type:") reads oddly in a heading.
		QString text = box->text;
		if (text.endsWith(QLatin1Char(':')))
			text.chop(1);
		painter->drawText(label, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextHideMnemonic, text);
	}

	// The check box of a checkable group box, drawn like the other check boxes.
	if (box->subControls & SC_GroupBoxCheckBox)
	{
		drawGroupIndicator(painter, subControlRect(control, option, SC_GroupBoxCheckBox, widget), box->state & State_On, enabled);
		if ((box->state & State_HasFocus) && (box->state & State_KeyboardFocusChange))
		{
			QStyleOptionFocusRect focus;
			focus.QStyleOption::operator=(*box);
			focus.rect = subControlRect(control, option, SC_GroupBoxLabel, widget);
			proxy()->drawPrimitive(PE_FrameFocusRect, &focus, painter, widget);
		}
	}
	painter->restore();
}

bool PhonStyle::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::Paint)
	{
		if (auto *box = qobject_cast<QGroupBox *>(watched))
		{
			QStyleOptionGroupBox opt;
			opt.initFrom(box);
			opt.text = box->title();
			opt.lineWidth = 1;
			opt.midLineWidth = 0;
			opt.textAlignment = box->alignment();
			opt.subControls = SC_GroupBoxFrame;
			if (!opt.text.isEmpty())
				opt.subControls |= SC_GroupBoxLabel;
			if (box->isCheckable())
			{
				opt.subControls |= SC_GroupBoxCheckBox;
				opt.state |= box->isChecked() ? State_On : State_Off;
			}
			if (box->isFlat())
				opt.features |= QStyleOptionFrame::Flat;
			QPainter painter(box);
			drawComplexControl(CC_GroupBox, &opt, &painter, box);
			return true;
		}
	}
	return QProxyStyle::eventFilter(watched, event);
}

void PhonStyle::unpolish(QWidget *widget)
{
	if (qobject_cast<QGroupBox *>(widget))
		widget->removeEventFilter(this);
	QProxyStyle::unpolish(widget);
}

void PhonStyle::polish(QWidget *widget)
{
	QProxyStyle::polish(widget);

	if (qobject_cast<QGroupBox *>(widget))
	{
		widget->removeEventFilter(this);
		widget->installEventFilter(this);
		return;
	}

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
