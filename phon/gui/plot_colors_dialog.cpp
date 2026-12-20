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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>
#include <phon/gui/plot_colors_dialog.hpp>
#include <phon/gui/plot_widget.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

constexpr int SWATCH = 14;

// Colors side by side.
QIcon swatches(const std::vector<QColor> &colors, qreal dpr)
{
	const int gap = 2;
	QPixmap pixmap(QSize(int(colors.size()) * (SWATCH + gap) - gap, SWATCH) * dpr);
	pixmap.setDevicePixelRatio(dpr);
	pixmap.fill(Qt::transparent);
	QPainter p(&pixmap);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Theme::color(ThemeRole::BorderStrong));
	for (size_t i = 0; i < colors.size(); i++)
	{
		p.setBrush(colors[i]);
		p.drawRoundedRect(QRectF(double(i) * (SWATCH + gap) + 0.5, 0.5, SWATCH - 1, SWATCH - 1), 3, 3);
	}
	return pixmap;
}

} // namespace

PlotColorsDialog::PlotColorsDialog(const PlotWidget *plot, QWidget *parent) :
	QDialog(parent), m_plot(plot), m_names(plot->colorNames()), m_initial(plot->colors()), m_colors(plot->colors())
{
	setWindowTitle(tr("Plot colors"));

	// Colors that a script gave in order become those of the groups.
	if (!m_colors.sequence.isEmpty())
	{
		for (size_t i = 0; i < m_names.size(); i++)
			if (!m_colors.custom.contains(m_names[i]))
				m_colors.custom[m_names[i]] = m_colors.sequence[qsizetype(i) % m_colors.sequence.size()];
		m_colors.sequence.clear();
	}

	m_palette_combo = new QComboBox;
	m_palette_combo->setObjectName(QStringLiteral("palette"));
	constexpr int SHOWN = 6;
	m_palette_combo->setIconSize(QSize(SHOWN * (SWATCH + 2) - 2, SWATCH));
	for (auto &id : plotPaletteIds())
	{
		PlotColors colors;
		if (id != plotPaletteIds().first()) colors.palette = id;
		// As the groups of a plot: with a name.
		auto groups = plotPalette(Theme::isDark(), colors, { id }).groups;
		groups.resize(SHOWN);
		m_palette_combo->addItem(swatches(groups, devicePixelRatioF()), plotPaletteName(id), colors.palette);
	}
	m_palette_combo->setCurrentIndex(std::max(0, m_palette_combo->findData(m_colors.palette)));
	m_palette_combo->setToolTip(tr("Choosing a palette replaces the colors chosen one by one"));
	connect(m_palette_combo, &QComboBox::activated, this, [this](int index) {
		PlotColors colors;
		colors.palette = m_palette_combo->itemData(index).toString();
		setColors(colors);
	});

	auto *form = new QFormLayout;
	form->addRow(tr("Palette:"), m_palette_combo);

	// The groups, in the order of the legend.
	auto *groups = new QWidget;
	auto *groups_layout = new QVBoxLayout(groups);
	groups_layout->setContentsMargins(0, 0, 0, 0);
	groups_layout->setSpacing(4);
	for (int i = 0; i < int(m_names.size()); i++)
	{
		const QString &name = m_names[size_t(i)];
		if (name.isEmpty() && i > 0) continue;   // not a group: a curve that is not in the legend
		const QString text = name.isEmpty() ? tr("Main color") : name;
		auto *button = new QPushButton;
		button->setAccessibleName(text);
		button->setIconSize(QSize(SWATCH, SWATCH));
		button->setToolTip(tr("Choose another color"));
		button->setProperty("group", i);
		connect(button, &QPushButton::clicked, this, [this, i]() { chooseColor(i); });
		auto *label = new QLabel(text);
		label->setTextFormat(Qt::PlainText);
		auto *row = new QHBoxLayout;
		row->addWidget(button);
		row->addWidget(label, 1);
		groups_layout->addLayout(row);
		m_buttons.push_back(button);
	}
	groups_layout->addStretch();
	if (m_buttons.empty())
	{
		m_palette_combo->setEnabled(false);
		auto *note = new QLabel(tr("The colors of this plot cannot be changed."));
		Theme::setTone(note, TextTone::Hint);
		form->addRow(note);
		delete groups;
	}
	else
	{
		auto *scroll = new QScrollArea;
		scroll->setFrameShape(QFrame::NoFrame);
		scroll->setWidgetResizable(true);
		scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		scroll->setWidget(groups);
		const QSize hint = groups->sizeHint();
		scroll->setMinimumSize(hint.width() + scroll->verticalScrollBar()->sizeHint().width(), std::min(hint.height(), 320));
		form->addRow(m_buttons.size() > 1 ? tr("Groups:") : tr("Color:"), scroll);
	}

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, this, [this]() {
		m_palette_combo->setCurrentIndex(0);
		setColors(PlotColors());
	});

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addWidget(buttons);
	updateButtons();
}

void PlotColorsDialog::reject()
{
	m_colors = m_initial;
	emit colorsChanged(m_initial);
	QDialog::reject();
}

void PlotColorsDialog::setColors(const PlotColors &colors)
{
	m_colors = colors;
	emit colorsChanged(m_colors);
	updateButtons();
}

void PlotColorsDialog::chooseColor(int index)
{
	const QString &name = m_names[size_t(index)];
	// Start from the color in saved figures: on a dark background, some are shown lighter.
	const QColor current = plotPalette(false, m_colors, m_names).groups[size_t(index)];
	const QColor color = QColorDialog::getColor(current, this, name.isEmpty() ? tr("Main color") : tr("Color of %1").arg(name));
	if (!color.isValid()) return;
	auto colors = m_colors;
	colors.custom[name] = color;
	setColors(colors);
}

void PlotColorsDialog::updateButtons()
{
	const auto groups = plotPalette(Theme::isDark(), m_colors, m_names).groups;
	for (auto *button : m_buttons)
		button->setIcon(swatches({ groups[size_t(button->property("group").toInt())] }, devicePixelRatioF()));
}

} // namespace phonometrica
