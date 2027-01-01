// Phonometrica engine — the names of a script, for the script editor.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Links every name written in a script to the thing that it stands for: two variables called `x` in two functions are two
// names, whereas all the versions of a function are one. The scopes are those of the compiler (compile/lower.cpp): a name
// declared at the top level is known everywhere in the script, even in the blocks of the top level, and one declared in a
// function is known from there to the end of its block.
//
// The script is parsed but nothing is compiled, and no other file is read: a name that the script does not declare is an
// External one, and it is up to the caller to look for it in the modules that the script imports.

#ifndef PHON_LANGUAGE_NAME_RESOLVER_HPP
#define PHON_LANGUAGE_NAME_RESOLVER_HPP

#include <phon/engine/language/token_scan.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace phonometrica {

enum class NameSort : uint8_t
{
	Variable, Constant, Parameter, Function, Class, Field,
	Option,   // the option of a function that the script does not declare: `parent` is the function
	Module,   // the name of an imported module, or its alias: `module` is the module
	Imported, // the name `member` of the module `module`
	External  // declared elsewhere: a function of Phonometrica, a name of the session…
};

struct ScriptName
{
	NameSort sort = NameSort::External;
	std::string name;
	bool local = false;     // declared in a function or a block, and unknown outside of it
	bool is_private = false; // `local` at the top level, or the field of a class
	bool is_global = false; // `global`: known in the other scripts of the session
	bool plain = false;     // a variable declared by an ordinary `var`, rather than by a loop, a condition…
	int parent = -1;        // the class of a field, or the function of an option (a ScriptName), or -1
	std::string module;     // see NameSort
	std::string member;
	bool alias = false;     // the name was chosen by the script: `import M as alias`, `for x as alias`
};

// A place where a name is written. Positions and lengths are in bytes, lines and columns from 0.
struct NameUse
{
	intptr_t pos = 0;
	intptr_t length = 0;
	int line = 0;
	int column = 0;
	int name = -1;            // a ScriptName
	bool declaration = false;
	bool write = false;       // the name gets another value: `x = 1`
	bool uncertain = false;   // a field of a value whose type is not known, linked to the only class that has such a field
};

struct FunctionParameter
{
	std::string name;
	std::string type;         // as it is written, or empty
	bool by_ref = false;
	int id = -1;              // a ScriptName
};

struct FunctionOption
{
	std::string name;
	int id = -1;              // a ScriptName, which is that of a parameter
};

// A version of a function of the script (`function`, `method`, or a function in a function).
struct FunctionVersion
{
	int name = -1;            // a ScriptName
	int klass = -1;           // the class of a method (a ScriptName), or -1
	intptr_t pos = 0;         // of its name
	std::vector<FunctionParameter> parameters; // without the options
	std::vector<FunctionOption> options;
	bool variadic = false;    // the last parameter accepts any number of arguments
	bool is_method = false;   // its first argument is the object, which is not one of its parameters
	bool gives_value = false; // it contains `return` with a value, or it always fails
};

// A class of the script.
struct ScriptClass
{
	int name = -1;            // a ScriptName
	int parent = -1;          // the class of the script that it is based on (a ScriptName), or -1
	int base = -1;            // the name of the class it is based on, whatever it is (a ScriptName), or -1
	bool is_error = false;    // it is based directly on Error
	bool unknown_base = false; // it is based on a class that the script does not declare
	bool has_init = false;    // it declares a method `init`
};

// The call of a function by its name.
struct FunctionCall
{
	int name = -1;            // a ScriptName
	intptr_t pos = 0;         // of the name
	intptr_t length = 0;
	int arguments = 0;        // without the options
	bool splat = false;       // the number of arguments is not known: `f(list...)`
	bool value_used = false;  // the result is given to a variable, returned, or part of an expression
	std::vector<NameUse> options; // their `name` is a ScriptName
};

struct ScriptNames
{
	std::vector<ScriptName> names;
	std::vector<NameUse> uses;             // in the order of the text
	std::vector<FunctionVersion> functions;
	std::vector<FunctionCall> calls;
	std::vector<ScriptClass> classes;
	std::vector<std::pair<intptr_t, intptr_t>> unreachable; // the statements after a `return`…: position and length

	// Modules whose names can all be used directly (`import M for *`).
	std::vector<std::string> opened;

	// All the modules that the script imports: their functions can be called without the name of the module.
	std::vector<std::string> modules;

	bool complete = false;  // false if the end of a block is missing: there is no name at all
	bool valid = false;     // the script has no syntax error: no use is missing

	// The name at a position, or directly before it, or null.
	const NameUse *at(intptr_t pos) const;

	std::vector<NameUse> uses_of(int name) const;

	// The first declaration of a name, or null.
	const NameUse *declaration(int name) const;

	// The name that the other scripts know as `name`: public function, class or variable of the top level. -1 if there is none.
	int public_name(std::string_view name) const;

	// A class of the script, or null.
	const ScriptClass *class_of(int name) const;

	// A parameter or an option of the methods `init` that a class declares itself, or one of its own fields. -1 if there is none.
	int init_argument(int klass, std::string_view name) const;
	int own_field(int klass, std::string_view name) const;

	// The meaning of `name` in `Vowel(name = 1)`: a parameter of `init`, or a field if there is no `init`. -1 if there is none.
	int named_argument(int klass, std::string_view name) const;

	// Whether a parameter is one of a method `init`: it can be given by name when an object is created.
	bool is_init_parameter(int name) const;

	// The number of an External name, or -1.
	int external(std::string_view name) const;
};

// Never throws on account of the text.
ScriptNames resolve_names(std::string_view text, const TokenScan &scan);

} // namespace phonometrica

#endif // PHON_LANGUAGE_NAME_RESOLVER_HPP
