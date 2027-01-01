// Phonometrica — implementation of protocol_file.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/application/protocol_file.hpp>

namespace phonometrica {

ProtocolFile::ProtocolFile(Directory *parent, String path) :
		Document(parent, std::move(path))
{

}

} // namespace phonometrica
