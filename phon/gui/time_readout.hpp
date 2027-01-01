// Phonometrica — time display in the toolbar of sound and annotation views: the current time in large digits (playback
// position, cursor or start of the selection) and, below it, the span and duration of the selection or, without one, of
// the visible window.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_TIME_READOUT_HPP
#define PHONOMETRICA_TIME_READOUT_HPP

#include <QWidget>

namespace phonometrica {

class TimeModel;

class TimeReadout final : public QWidget
{
	Q_OBJECT

public:

	explicit TimeReadout(TimeModel *model, QWidget *parent = nullptr);

	QSize sizeHint() const override;

	QSize minimumSizeHint() const override;

protected:

	void paintEvent(QPaintEvent *event) override;

private:

	TimeModel *m_model;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TIME_READOUT_HPP
