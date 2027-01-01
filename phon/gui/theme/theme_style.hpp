// Phonometrica — application style: Fusion with the metrics and primitives that the stylesheet cannot express well
// (icon sizes, focus rings, item-view decorations).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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

	// Group boxes are drawn as the sections of the rest of the interface: a heading in small capitals (with its check
	// box, if the group box is checkable) above a rounded card that holds the content.
	void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter,
	                        const QWidget *widget = nullptr) const override;

	QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl sub,
	                     const QWidget *widget = nullptr) const override;

	SubControl hitTestComplexControl(ComplexControl control, const QStyleOptionComplex *option, const QPoint &pos,
	                                 const QWidget *widget = nullptr) const override;

	// Tags push buttons for the stylesheet: "primary" for a dialog's accept button or explicit default button,
	// "iconOnly" for buttons without text.
	void polish(QWidget *widget) override;

	void unpolish(QWidget *widget) override;

	using QProxyStyle::polish;
	using QProxyStyle::unpolish;

protected:

	// Paints group boxes (see drawComplexControl): the stylesheet engine would otherwise draw them itself.
	bool eventFilter(QObject *watched, QEvent *event) override;
};

} // namespace phonometrica

#endif // PHONOMETRICA_THEME_STYLE_HPP
