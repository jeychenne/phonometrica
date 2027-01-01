// Phonometrica — implementation of view_header.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <QHBoxLayout>
#include <phon/gui/view_header.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

ViewHeader::ViewHeader(View *view, QWidget *parent) :
	QWidget(parent), m_view(view)
{
	setFixedHeight(28);

	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(6, 0, 2, 0);
	layout->setSpacing(4);

	m_label = new QLabel;
	m_label->setObjectName(QStringLiteral("viewHeaderLabel"));
	layout->addWidget(m_label, 1);

	m_detach_btn = new QToolButton;
	m_detach_btn->setIcon(Theme::icon(QStringLiteral(":/icons/maximize.svg")));
	m_detach_btn->setIconSize(QSize(16, 16));
	m_detach_btn->setAutoRaise(true);
	m_detach_btn->setFixedSize(24, 24);
	m_detach_btn->setToolTip(tr("Detach to own tab"));
	layout->addWidget(m_detach_btn);

	m_close_btn = new QToolButton;
	m_close_btn->setIcon(Theme::icon(QStringLiteral(":/icons/circle-x.svg")));
	m_close_btn->setIconSize(QSize(16, 16));
	m_close_btn->setAutoRaise(true);
	m_close_btn->setFixedSize(24, 24);
	m_close_btn->setToolTip(tr("Close view"));
	layout->addWidget(m_close_btn);

	// Subtle bottom border to separate the header from the view (styled by the theme).
	setObjectName(QStringLiteral("viewHeader"));
	setAttribute(Qt::WA_StyledBackground, true);

	updateLabel();

	connect(m_detach_btn, &QToolButton::clicked, this, [this]() {
		emit detachRequested(m_view);
	});

	connect(m_close_btn, &QToolButton::clicked, this, [this]() {
		emit closeRequested(m_view);
	});

	connect(m_view, &View::titleChanged, this, [this]() {
		updateLabel();
	});
}

void ViewHeader::updateLabel()
{
	m_label->setText(m_view->label());
}

void ViewHeader::setDetachVisible(bool visible)
{
	m_detach_btn->setVisible(visible);
}

void ViewHeader::setCloseVisible(bool visible)
{
	m_close_btn->setVisible(visible);
}

} // namespace phonometrica
