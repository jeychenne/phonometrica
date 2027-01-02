// Phonometrica engine — standard library registration (architecture §12).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// One registration unit per module, each written against the typed registration front end (runtime/native_traits.hpp).
// init_runtime() calls these once at process start; they add methods to the shared
// builtin generics, so the functions are flat-global (no per-module namespace — the
// stdlib is always available).

#ifndef PHON_LIB_LIB_HPP
#define PHON_LIB_LIB_HPP

#include <vector>

namespace phonometrica {

class Isolate;
class String;
class Variant;

void register_math_lib();   // sin/cos/…, abs/round/min/max, PI/E
void register_random_lib(); // random/set_seed (shuffle and sample are in the list library)
void register_string_lib(); // find/count/contains/…, in-place trim/append/replace/…
void register_list_lib();   // contains/find/join/…, in-place append/pop/reverse/…
void register_array_lib();  // zeros/ones, sum/mean/min/max, elementwise sqrt/sin/…
void register_system_lib(); // paths/directories (Unicode-correct via base/file_system)
void register_file_lib();   // the File type + open/read/write/… (types/file)
void register_table_lib();  // contains/keys/values/…, in-place remove/clear
void register_regex_lib();  // the Regex + Match types + regex/match/group/… (phon/regex)
void register_json_lib();   // to_json / from_json (List/Table <-> JSON text)

// The arguments that get_arguments() returns to scripts: those that follow the path of the script on the command
// line. Set by the host before it runs the script.
void set_script_arguments(std::vector<String> args);

// The `from_json` builtin's parser, callable without a script: an embedder that stores
// data as JSON reads it back with this instead of running the file (Runtime::from_json
// wraps it with the host-boundary bookkeeping). Raises a script error, i.e. throws
// RuntimeError, if the text is not a JSON document.
Variant json_parse(Isolate &iso, const String &text);

// The serializer of the `to_json` builtin, compact form. Raises a script error if the value contains something that JSON
// cannot represent. See Runtime::to_json.
String json_text(Isolate &iso, const Variant &value);

} // namespace phonometrica

#endif // PHON_LIB_LIB_HPP
