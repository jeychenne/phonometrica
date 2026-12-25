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
 * Created: 09/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Thin wrappers around QFileDialog static methods that automatically read and update the                     *
 *          "last_directory" application setting so that every file/directory chooser in the GUI                       *
 *          remembers the most-recently visited location for the duration of the session.                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FILE_DIALOG_HPP
#define PHONOMETRICA_FILE_DIALOG_HPP

#include <QComboBox>
#include <QFileDialog>
#include <QLineEdit>
#include <QStringList>
#include <QWidget>
#include <phon/application/annotation.hpp>
#include <phon/application/constants.hpp>
#include <phon/application/settings.hpp>
#include <phon/string.hpp>

namespace phonometrica {

// Returns the last-used directory as a QString (empty string if not set).
inline QString lastDirectory()
{
    try
    {
        auto dir = Settings::get_last_directory();
        if (!dir.empty())
            return QString::fromUtf8(dir.data(), (int) dir.size());
    }
    catch (...) {}
    return QString();
}

// Persists a file or directory path so that its parent directory becomes the
// next starting point.  Passing an empty string is a no-op.
inline void setLastDirectory(const QString &path)
{
    if (!path.isEmpty())
    {
        auto bytes = path.toUtf8();
        Settings::set_last_directory(String(bytes.constData(), bytes.size()));
    }
}

// ── Annotation output format ──────────────────────────────────────────────────

// The extension of an annotation file decides its format when it is read back, so a dialog that writes an annotation
// keeps its format combo (whose items carry an Annotation::Type as data) and its path field in step.
// Put the extension of the format chosen in `format` on the path in `path`, if it has an annotation extension.
inline void applyAnnotationFormatToPath(QLineEdit *path, QComboBox *format)
{
    auto text = path->text();
    bool textgrid = format->currentData().toInt() == int(Annotation::Type::TextGrid);
    QString ext = textgrid ? QStringLiteral(".TextGrid") : QStringLiteral(PHON_EXT_ANNOTATION);
    for (auto known : { QStringLiteral(PHON_EXT_ANNOTATION), QStringLiteral(".TextGrid") })
    {
        if (text.endsWith(known, Qt::CaseInsensitive))
        {
            auto swapped = text.left(text.size() - known.size()) + ext;
            if (swapped != text) path->setText(swapped);
            return;
        }
    }
}

// Choosing a format changes the extension of the path; typing a path with an annotation extension selects its format.
inline void syncAnnotationFormat(QLineEdit *path, QComboBox *format)
{
    QObject::connect(format, &QComboBox::currentIndexChanged, path, [path, format]() {
        applyAnnotationFormatToPath(path, format);
    });
    QObject::connect(path, &QLineEdit::textChanged, format, [format](const QString &text) {
        Annotation::Type type = Annotation::Type::Undefined;
        if (text.endsWith(QStringLiteral(PHON_EXT_ANNOTATION), Qt::CaseInsensitive))
            type = Annotation::Type::Native;
        else if (text.endsWith(QStringLiteral(".TextGrid"), Qt::CaseInsensitive))
            type = Annotation::Type::TextGrid;
        int index = format->findData(int(type));
        if (type != Annotation::Type::Undefined && index >= 0 && index != format->currentIndex())
            format->setCurrentIndex(index);
    });
}

// ── Wrappers ──────────────────────────────────────────────────────────────────

// Normalize a document's label() for use as a save-dialog filename base.
//
// Document::label(), Note::label(), Script::label() etc. all return a
// human-readable placeholder ("Untitled", "Untitled note", "Untitled script")
// when the document has neither a path nor a user-set label.  Those strings
// are fine in the file browser but would surface in save dialogs as
// suggestions like "Untitled script.phon" — capitalized, with a redundant
// type word.  This helper folds every such placeholder back to a single
// lowercase "untitled" so all save dialogs propose the same fallback when
// no real label exists.  Real labels (e.g. "schwa coding") pass through
// unchanged.
inline QString normalizedSaveLabel(const String &label)
{
    auto q = QString::fromUtf8(label.data(), (int) label.size());
    if (q.isEmpty()
        || q == QLatin1String("Untitled")
        || q.startsWith(QLatin1String("Untitled "), Qt::CaseInsensitive))
    {
        q = QStringLiteral("untitled");
    }
    return q;
}

// Convenience: normalizedSaveLabel(label) + extension.  Most callers want
// "<label>.<ext>"; the few that need to compare the chosen base name to
// the suggested base (e.g. ConcordanceView::save) call normalizedSaveLabel
// directly so they can do the comparison without parsing the extension off.
inline QString defaultSaveName(const String &label, const QString &extension)
{
    return normalizedSaveLabel(label) + extension;
}

inline QString getOpenFileName(QWidget *parent,
                               const QString &caption,
                               const QString &filter = QString())
{
    auto path = QFileDialog::getOpenFileName(parent, caption, lastDirectory(), filter);
    setLastDirectory(path);
    return path;
}

inline QStringList getOpenFileNames(QWidget *parent,
                                    const QString &caption,
                                    const QString &filter = QString())
{
    auto paths = QFileDialog::getOpenFileNames(parent, caption, lastDirectory(), filter);
    if (!paths.isEmpty())
        setLastDirectory(paths.first());
    return paths;
}

// filter      – the file-type filter string, e.g. tr("CSV files (*.csv)")
// defaultName – optional filename suggestion (leaf name only), e.g. "untitled.phon"
//               Combined with lastDirectory() so the dialog opens in the right
//               folder and pre-fills the filename.
// directory   – optional folder to open the dialog in, instead of lastDirectory()
inline QString getSaveFileName(QWidget *parent,
                               const QString &caption,
                               const QString &filter = QString(),
                               const QString &defaultName = QString(),
                               const QString &directory = QString(),
                               QString *selectedFilter = nullptr)
{
    QString dir = directory.isEmpty() ? lastDirectory() : directory;
    QString startPath;
    if (!defaultName.isEmpty())
        startPath = dir.isEmpty() ? defaultName : dir + QLatin1Char('/') + defaultName;
    else
        startPath = dir;
    auto path = QFileDialog::getSaveFileName(parent, caption, startPath, filter, selectedFilter);
    setLastDirectory(path);
    return path;
}

inline QString getExistingDirectory(QWidget *parent, const QString &caption)
{
    auto dir = QFileDialog::getExistingDirectory(parent, caption, lastDirectory());
    setLastDirectory(dir);
    return dir;
}

} // namespace phonometrica

#endif // PHONOMETRICA_FILE_DIALOG_HPP
