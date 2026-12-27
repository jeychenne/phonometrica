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
 * Created: 12/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QToolButton>
#include <QPointer>
#include <QEnterEvent>
#include <QFocusEvent>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/start_view.hpp>
#include <phon/application/settings.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// A button whose content is laid out by a layout (icon, title, detail, shortcut): QPushButton's own size hints only
// know about its text and icon, so they come from the layout instead.
class RowButton final : public QPushButton
{
public:

	using QPushButton::QPushButton;

	QSize sizeHint() const override
	{
		return layout() ? layout()->totalSizeHint() : QPushButton::sizeHint();
	}

	QSize minimumSizeHint() const override
	{
		return layout() ? layout()->totalMinimumSize() : QPushButton::minimumSizeHint();
	}

	// A widget shown only while the pointer is over the row, or the row has keyboard focus (a recent project's
	// remove button). Handled here, not with an event filter: when a row is deleted under the pointer, Qt sends it
	// hover events while it is being destroyed, and a filter inspecting it then would crash.
	void setHoverWidget(QWidget *widget)
	{
		m_hover_widget = widget;
		widget->setVisible(underMouse() || hasFocus());
	}

protected:

	void enterEvent(QEnterEvent *event) override
	{
		QPushButton::enterEvent(event);
		if (m_hover_widget) m_hover_widget->show();
	}

	void leaveEvent(QEvent *event) override
	{
		QPushButton::leaveEvent(event);
		if (m_hover_widget && !hasFocus()) m_hover_widget->hide();
	}

	void focusInEvent(QFocusEvent *event) override
	{
		QPushButton::focusInEvent(event);
		if (m_hover_widget) m_hover_widget->show();
	}

	void focusOutEvent(QFocusEvent *event) override
	{
		QPushButton::focusOutEvent(event);
		if (m_hover_widget && !underMouse()) m_hover_widget->hide();
	}

private:

	QPointer<QWidget> m_hover_widget;
};

// Below this width, the two columns are stacked.
constexpr int STACK_WIDTH = 720;

// How many recent projects are listed.
constexpr int MAX_RECENT = 8;

// A heading in small capitals above a card; returns the card's layout.
QVBoxLayout *makeColumn(QBoxLayout *columns, const QString &title, QWidget *parent)
{
	auto *column = new QVBoxLayout;
	column->setSpacing(6);
	auto *heading = new QLabel(title, parent);
	Theme::makeSectionLabel(heading);
	heading->setContentsMargins(2, 0, 0, 0);
	column->addWidget(heading);

	auto *card = new QWidget(parent);
	card->setObjectName(QStringLiteral("settingsCard"));
	card->setAttribute(Qt::WA_StyledBackground, true);
	auto *layout = new QVBoxLayout(card);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(2);
	column->addWidget(card);
	column->addStretch();
	columns->addLayout(column, 1);
	return layout;
}

} // namespace

StartView::StartView(QWidget *parent) : QWidget(parent)
{
	// The page scrolls rather than impose its width on the main window (which would narrow the side panels).
	auto *page_layout = new QVBoxLayout(this);
	page_layout->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setObjectName(QStringLiteral("startScroll"));
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidgetResizable(true);
	page_layout->addWidget(scroll);
	auto *page = new QWidget(scroll);
	page->setObjectName(QStringLiteral("startPage"));
	scroll->setWidget(page);

	auto *outer = new QVBoxLayout(page);
	outer->setContentsMargins(32, 24, 32, 24);

	auto *container = new QWidget(page);
	container->setMaximumWidth(880);
	auto *layout = new QVBoxLayout(container);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(28);

	// ── Header: logo, name and version ─────────────────────────────
	auto *header = new QHBoxLayout;
	header->setSpacing(16);
	auto *icon_label = new QLabel(container);
	// Render the SVG at the label's device pixel ratio so the logo stays sharp on HiDPI.
	icon_label->setPixmap(QIcon(QStringLiteral(":/icons/phonometrica.svg"))
			.pixmap(QSize(60, 60), icon_label->devicePixelRatioF()));
	header->addWidget(icon_label);

	auto *titles = new QVBoxLayout;
	titles->setSpacing(2);
	auto *title = new QLabel(QStringLiteral("Phonometrica"), container);
	QFont title_font = font();
	title_font.setPixelSize(26);
	title_font.setWeight(QFont::DemiBold);
	title->setFont(title_font);
	titles->addWidget(title);
	auto version = QString::fromStdString(utils::get_version());
	auto *subtitle = new QLabel(tr("Version %1").arg(version), container);
	Theme::setTone(subtitle, TextTone::Hint);
	titles->addWidget(subtitle);
	header->addLayout(titles, 1);
	header->setAlignment(titles, Qt::AlignVCenter);
	layout->addLayout(header);

	// ── Two columns: actions, recent projects ──────────────────────
	m_columns = new QBoxLayout(QBoxLayout::LeftToRight);
	m_columns->setSpacing(24);
	layout->addLayout(m_columns);

	auto *actions = makeColumn(m_columns, tr("Start"), container);
	auto addAction = [&](const QString &icon, const QString &name, const QString &detail, const char *command,
	                     void (StartView::*signal)()) {
		auto *row = makeRow(icon, name, detail, command, true, container);
		connect(row, &QPushButton::clicked, this, signal);
		actions->addWidget(row);
	};
	addAction(QStringLiteral(":/icons/folder-open.svg"), tr("Open project..."),
	          tr("Continue working on a project"), "project.open", &StartView::openProjectRequested);
	addAction(QStringLiteral(":/icons/circle-plus.svg"), tr("Add files..."),
	          tr("Sounds, annotations, datasets or scripts"), "project.add_files", &StartView::addFilesRequested);
	addAction(QStringLiteral(":/icons/annotation.svg"), tr("New annotation..."),
	          tr("Annotate a sound of the project"), "annotation.new", &StartView::newAnnotationRequested);
	addAction(QStringLiteral(":/icons/statistics.svg"), tr("Analyze data..."),
	          tr("Fit statistical models to a dataset"), "data.analyze", &StartView::analyzeDataRequested);
	addAction(QStringLiteral(":/icons/circle-help.svg"), tr("Documentation"),
	          tr("The user manual and the scripting reference"), "help.documentation", &StartView::documentationRequested);

	// ── Tip, just below the Start card and centred on it ───────────
	// It belongs to the Start column, so that a long list of recent projects doesn't push it down. The column holds the
	// heading, the card and a stretch: the tip goes before the stretch.
	auto *tip = new QLabel(container);
	CommandRegistry::followKeys(tip, [tip]() {
		const auto key = CommandRegistry::keyText("window.command_palette");
		tip->setText(tr("Tip: press %1 to find any command or file of the project.").arg(key));
		tip->setVisible(!key.isEmpty());
	});
	tip->setWordWrap(true);
	tip->setAlignment(Qt::AlignHCenter);
	tip->setContentsMargins(0, 6, 0, 0); // 12 px below the card with the column's spacing
	Theme::setTone(tip, TextTone::Hint);
	auto *start_column = static_cast<QVBoxLayout *>(m_columns->itemAt(0)->layout());
	start_column->insertWidget(2, tip);

	auto *recent = makeColumn(m_columns, tr("Recent projects"), container);
	m_recent_layout = new QVBoxLayout;
	m_recent_layout->setContentsMargins(0, 0, 0, 0);
	m_recent_layout->setSpacing(2);
	recent->addLayout(m_recent_layout);

	m_no_recent = new QWidget(container);
	auto *empty = new QVBoxLayout(m_no_recent);
	empty->setContentsMargins(10, 10, 10, 12);
	empty->setSpacing(4);
	empty->addWidget(new QLabel(tr("No recent projects"), m_no_recent));
	auto *empty_hint = new QLabel(tr("The projects you open or save will be listed here."), m_no_recent);
	empty_hint->setWordWrap(true);
	Theme::setTone(empty_hint, TextTone::Hint);
	empty->addWidget(empty_hint);
	recent->addWidget(m_no_recent);

	refreshRecentProjects();

	// ── Final assembly: centred, a little above the middle ─────────
	// The container takes the available width, up to its maximum, centred.
	auto *centre = new QHBoxLayout;
	centre->addStretch(1);
	centre->addWidget(container, 100);
	centre->addStretch(1);
	outer->addStretch(2);
	outer->addLayout(centre);
	outer->addStretch(3);

	connect(&Theme::instance(), &Theme::themeChanged, this, &StartView::refreshIcons);
}

QPushButton *StartView::makeRow(const QString &icon, const QString &title, const QString &detail,
                                const char *command, bool tile, QWidget *parent)
{
	auto *row = new RowButton(parent);
	row->setProperty("startRow", true);
	row->setCursor(Qt::PointingHandCursor);
	row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

	auto *layout = new QHBoxLayout(row);
	layout->setContentsMargins(10, 6, 12, 6);
	layout->setSpacing(12);

	auto *icon_label = new QLabel(row);
	icon_label->setAlignment(Qt::AlignCenter);
	if (tile)
	{
		icon_label->setObjectName(QStringLiteral("startIcon"));
		icon_label->setFixedSize(34, 34);
	}
	else
	{
		icon_label->setFixedSize(20, 34);
	}
	m_icons.append({icon_label, icon});
	layout->addWidget(icon_label);

	auto *text = new QVBoxLayout;
	text->setSpacing(1);
	auto *title_label = new QLabel(title, row);
	QFont title_font = title_label->font();
	title_font.setWeight(QFont::DemiBold);
	title_label->setFont(title_font);
	text->addWidget(title_label);
	if (!detail.isEmpty())
	{
		auto *detail_label = new QLabel(detail, row);
		Theme::setTone(detail_label, TextTone::Hint);
		detail_label->setObjectName(QStringLiteral("startDetail"));
		text->addWidget(detail_label);
	}
	layout->addLayout(text, 1);

	if (command)
	{
		auto *keys = new QLabel(row);
		CommandRegistry::followKeys(keys, [keys, command]() {
			keys->setText(CommandRegistry::keyText(command));
			keys->setVisible(!keys->text().isEmpty());
		});
		keys->setFont(SignalPainter::monoFont(11));
		Theme::setTone(keys, TextTone::Hint);
		layout->addWidget(keys);
	}

	// Clicks anywhere on the row go to the button.
	for (auto *child : row->findChildren<QWidget *>())
		child->setAttribute(Qt::WA_TransparentForMouseEvents);

	refreshIcons();
	return row;
}

void StartView::refreshIcons()
{
	for (auto &[label, path] : m_icons)
	{
		bool tile = label->objectName() == QLatin1String("startIcon");
		int size = tile ? 18 : 16;
		label->setPixmap(Theme::icon(path).pixmap(QSize(size, size), label->devicePixelRatioF(),
		                                          tile ? QIcon::Active : QIcon::Normal));
	}
}

void StartView::refreshRecentProjects()
{
	// Clear existing entries, and forget their icons.
	while (auto *item = m_recent_layout->takeAt(0))
	{
		if (auto *w = item->widget())
		{
			m_icons.erase(std::remove_if(m_icons.begin(), m_icons.end(), [w](const QPair<QLabel *, QString> &p) {
				return w->isAncestorOf(p.first);
			}), m_icons.end());
			// Deleted from the event loop, not here: the row may be under the pointer, or handling a click.
			w->hide();
			w->deleteLater();
		}
		delete item;
	}

	int count = 0;
	try
	{
		auto lst = Settings::get_list("recent_projects");

		for (intptr_t i = 1; i <= lst.size() && count < MAX_RECENT; i++)
		{
			auto path = lst.get(i).to<String>();
			auto qpath = QString::fromUtf8(path.data(), (int) path.size());
			QFileInfo info(qpath);

			// The project's name, and the folder it is in (shortened to the home directory).
			QString name = info.completeBaseName().isEmpty() ? qpath : info.completeBaseName();
			QString folder = QDir::toNativeSeparators(info.absolutePath());
			QString home = QDir::toNativeSeparators(QDir::homePath());
			if (folder.startsWith(home))
				folder = QStringLiteral("~") + folder.mid(home.size());
			bool exists = info.exists();
			if (!exists)
				folder = tr("Not found: %1").arg(folder);

			auto *entry = makeRow(QStringLiteral(":/icons/folder.svg"), name, folder, nullptr, false, this);
			entry->setToolTip(QDir::toNativeSeparators(qpath));
			if (auto *detail = entry->findChild<QLabel *>(QStringLiteral("startDetail")))
			{
				// Long paths are shortened in the middle, the full path being in the tooltip.
				detail->setText(detail->fontMetrics().elidedText(folder, Qt::ElideMiddle, 320));
				if (!exists)
					Theme::setTone(detail, TextTone::Emphasis);
			}

			connect(entry, &QPushButton::clicked, this, [this, path]() {
				emit recentProjectRequested(path);
			});

			// A cross on the right, shown on hover, removes the project from the list.
			auto *remove = new QToolButton(entry);
			remove->setObjectName(QStringLiteral("startRemove"));
			remove->setIcon(Theme::icon(QStringLiteral(":/icons/x.svg")));
			remove->setIconSize(QSize(14, 14));
			remove->setAutoRaise(true);
			remove->setCursor(Qt::ArrowCursor);
			remove->setFocusPolicy(Qt::NoFocus);
			remove->setToolTip(exists ? tr("Remove from recent projects")
			                          : tr("Remove from recent projects (the project no longer exists)"));
			// Hidden, it keeps its room, so that the text does not move when it appears.
			auto policy = remove->sizePolicy();
			policy.setRetainSizeWhenHidden(true);
			remove->setSizePolicy(policy);
			entry->layout()->addWidget(remove);
			static_cast<RowButton *>(entry)->setHoverWidget(remove);
			connect(remove, &QToolButton::clicked, this, [this, path]() {
				// The row (and this button) are deleted when the list is rebuilt: not while the click is handled.
				QMetaObject::invokeMethod(this, [this, path]() { removeRecentProject(path); }, Qt::QueuedConnection);
			});

			m_recent_layout->addWidget(entry);
			count++;
		}
	}
	catch (...)
	{
	}

	m_no_recent->setVisible(count == 0);
}

void StartView::removeRecentProject(const String &path)
{
	try
	{
		auto lst = Settings::get_list("recent_projects");
		auto pos = lst.index_of(Variant::make(path));
		if (pos != 0)
		{
			lst.remove_at(pos);
			// The list is CoW: persist the mutation.
			Settings::set_value("recent_projects", Variant::make(lst));
		}
	}
	catch (...)
	{
	}
	refreshRecentProjects();
	emit recentProjectsChanged();
}

void StartView::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	refreshRecentProjects();
}

void StartView::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	auto direction = event->size().width() < STACK_WIDTH ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
	if (m_columns->direction() != direction)
		m_columns->setDirection(direction);
}

} // namespace phonometrica
