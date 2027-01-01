// Phonometrica — description of the values of a script for the user: type, one-line summary, elements.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_VALUE_INSPECTOR_HPP
#define PHONOMETRICA_VALUE_INSPECTOR_HPP

#include <vector>
#include <QString>
#include <phon/runtime.hpp>

namespace phonometrica {

class Document;

// The name of the type of a value.
QString value_type(const Variant &value);

// A value on one line: a number or a text as it is written in a script, the size and the first elements of a collection, the
// size of a data table… It never runs the code of a script (a class can have a method `to_string`).
QString value_summary(const Variant &value);

// The elements of a list, a table, a set or an array, the columns of a data table, and the fields of an object. The elements
// are numbered from 0; those of a table are sorted by key.
struct ValueElement
{
	QString name;
	QString type;
	QString summary;
	Variant value;   // null if there is no value behind the text, as for a column
};
intptr_t element_count(const Variant &value);
std::vector<ValueElement> value_elements(const Variant &value, intptr_t first, intptr_t count);

// The document, if the value is one.
Document *value_document(const Variant &value);

} // namespace phonometrica

#endif // PHONOMETRICA_VALUE_INSPECTOR_HPP
