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
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: writes the method init of a class from its fields, for the script editor: one parameter for each field that *
 * has no default value, and the line that gives it to the field.                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_CLASS_INIT_HPP
#define PHONOMETRICA_CLASS_INIT_HPP

#include <string_view>
#include <QString>
#include <QStringList>
#include <QVector>
#include <phon/engine/language/token_scan.hpp>

namespace phonometrica {

struct ClassInit
{
	enum Status
	{
		NoClass,    // the place is not in a class
		NoField,    // all the fields have a default value or are private
		Create,     // the class has no method init
		Extend,     // some fields are missing in its method init
		Complete,   // none is missing
		Several,    // it has several methods init: which one to change is not known
		Unfinished  // the method init is not closed
	};

	// A piece of text to insert (position in bytes).
	struct Edit
	{
		long pos = 0;
		QString text;
	};

	Status status = NoClass;
	QString class_name;
	QStringList fields;      // those that the edits initialize
	QString unknown_base;    // the base class, if its fields are not known because the script does not declare it
	QVector<Edit> edits;     // in the order of the text
	int caret = 0;           // where to leave the caret, in the text of the last edit (in characters)

	bool canApply() const { return status == Create || status == Extend; }
};

// A field whose value can be given by its name when an object is created.
struct NamedField
{
	QString name;
	QString type;            // or empty
	QString default_value;   // as it is written, or else the value that the type gives, such as `0.0` or `null`
	const OutlineItem *item; // null for that of a class of Phonometrica
	bool settable = true;    // false for a private or a read-only field, whose value cannot be given
	bool has_default = false; // the declaration gives the default value
};

// The members that a class declares itself, without those of the class that it is based on.
QVector<const OutlineItem *> class_inits(const TokenScan &scan, std::string_view text, const OutlineItem &klass);
QVector<NamedField> class_fields(const TokenScan &scan, std::string_view text, const OutlineItem &klass);

// The class that a class is based on, as it is written (`Segment`, `module.Segment`), or an empty text.
std::string class_base(const TokenScan &scan, std::string_view text, const OutlineItem &klass);

// How to write or complete the method init of the class around a line. `unit` is one step of indentation.
ClassInit plan_class_init(const TokenScan &scan, std::string_view text, int line, const QString &unit);

// The method init to write at a line that is directly in the body of a class, as a template of the editor, without the
// word `method`. Empty if the class already has one on another line, or if there is no field to initialize.
QString class_init_template(const TokenScan &scan, std::string_view text, int line);

} // namespace phonometrica

#endif // PHONOMETRICA_CLASS_INIT_HPP
