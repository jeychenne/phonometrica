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
 * Created: 16/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: a coding protocol file (.phon-protocol) in the project, listed with the queries. The document holds no     *
 *          content of its own: whoever uses the protocol reads the file (see Protocol), so that a protocol saved      *
 *          again from the protocol builder is used as it now is.                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PROTOCOL_FILE_HPP
#define PHONOMETRICA_PROTOCOL_FILE_HPP

#include <phon/application/vfs.hpp>

namespace phonometrica {

class ProtocolFile final : public Document
{
public:

	// Part of the project file format (the class attribute of the document's entry).
	String class_name() const override { return "CodingProtocol"; }

	explicit ProtocolFile(Directory *parent, String path = String());

private:

	void load() override { }

	void write() override { }
};

} // namespace phonometrica

#endif // PHONOMETRICA_PROTOCOL_FILE_HPP
