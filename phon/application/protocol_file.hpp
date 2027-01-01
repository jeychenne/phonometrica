// Phonometrica — a coding protocol file (.phon-protocol) in the project, listed with the queries.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The document holds no content of its own: whoever uses the protocol reads the file (see Protocol), so that a protocol
// saved again from the protocol builder is used as it now is.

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
