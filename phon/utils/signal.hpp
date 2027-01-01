// Phonometrica — signal class similar to Qt's signal.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// We use this mainly to avoid multiple inheritance when we would need to inherit from QObject to get access to Qt's
// signal/slot mechanism.

#ifndef PHONOMETRICA_SIGNAL_HPP
#define PHONOMETRICA_SIGNAL_HPP

#include <phon/third_party/sigslot/signal.hpp>

namespace phonometrica {

template <typename... T>
using Signal = sigslot::signal<T...>;

// RAII connection handle: disconnects automatically when it goes out of scope (including
// during stack unwinding). Use this instead of a raw connection whenever a slot must not
// outlive the scope that set it up, so an exception can't leak a live connection.
using ScopedConnection = sigslot::scoped_connection;

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_HPP
