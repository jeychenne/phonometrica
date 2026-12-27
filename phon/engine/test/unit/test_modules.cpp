// Phonometrica engine — modules & imports (design §11). Copyright (C) 2019-2026
// Julien Eychenne. GPLv3.
//
// A module is a `.phon` file; `import M` compiles+runs it once and makes its public
// functions callable bare (they join the global dispatch table). Fixtures live in
// test/scripts/modules/.

#include "test_framework.hpp"

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/types/string.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace phonometrica;

namespace {

const std::string MODDIR = std::string(PHON_SCRIPTS_DIR) + "/modules";

TEST_CASE("modules: import M makes M's public functions callable bare")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	Variant r = rt.do_string("import greeting\ngreet(\"world\")");
	CHECK(String::from_value(r.value()) == "Hello, world!");
}

TEST_CASE("modules: the names of a module can be used in a thread")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	Variant r = rt.do_string("import threadlib\n"
	                         "import threadlib for factor as f\n"
	                         "var res = parallel_map([2], x -> [lib_scaled(x), x * threadlib.factor, x * f])\n"
	                         "to_string(res)");
	CHECK(String::from_value(r.value()) == "[[14 Hz, 14, 14]]");
}

TEST_CASE("modules: a `local` function is not exported to importers")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try
	{
		rt.do_string("import greeting\nsecret()");
	}
	catch (const SyntaxError &)
	{
		threw = true; // `secret` is `local` -> invisible across the module boundary
	}
	CHECK(threw);
}

TEST_CASE("modules: multiple imports each contribute their functions")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	Variant r = rt.do_string("import greeting\nimport mathx\ntriple(7)");
	CHECK(r.value().as_int() == 21);
}

TEST_CASE("modules: an imported module's top-level runs before the main chunk")
{
	// mathx's triple is only callable because mathx's top-level (its DEFMETHOD) ran first.
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	Variant r = rt.do_string("import mathx\ntriple(triple(2))");
	CHECK(r.value().as_int() == 18); // triple(triple(2)) = triple(6) = 18
}

TEST_CASE("modules: importing an unknown module is a compile error")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try
	{
		rt.do_string("import no_such_module_xyz");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("modules: qualified access M.x reads a module's public var/const")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import config\nconfig.MAX_ITEMS").value().as_int() == 100);
	CHECK(String::from_value(rt.do_string("import config\nconfig.version").value()) == "1.0");
}

TEST_CASE("modules: qualified access to a `local` member is a compile error")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try
	{
		rt.do_string("import config\nconfig.secret_key");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("modules: qualified access to a non-member is a compile error")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try
	{
		rt.do_string("import config\nconfig.nope");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("modules: a cached module is not re-run on a second import")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	rt.do_string("import mathx\ntriple(1)");
	// A second chunk imports the same module; it must resolve without re-running or error.
	Variant r = rt.do_string("import mathx\ntriple(5)");
	CHECK(r.value().as_int() == 15);
}

// --- Stage 3: `import M as A` and chained `import M1, M2` --------------------

TEST_CASE("modules: import M as A binds the alias for qualified access")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import config as cfg\ncfg.MAX_ITEMS").value().as_int() == 100);
	// Functions remain flat-global regardless of the alias (design §11).
	CHECK(rt.do_string("import greeting as g\ngreet(\"x\")").value().is_cell());
}

TEST_CASE("modules: an imported const cannot be reassigned")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try
	{
		rt.do_string("import config for MAX_ITEMS\nMAX_ITEMS += 1");
	}
	catch (const SyntaxError &e)
	{
		threw = std::string(e.what()).find("cannot assign to const 'MAX_ITEMS'") != std::string::npos;
	}
	CHECK(threw);
	// An imported var is still assignable.
	CHECK(String::from_value(rt.do_string("import config for version\nversion = \"2.0\"\nversion").value()) == "2.0");
}

TEST_CASE("modules: the original name is not bound when `as` renames it")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try { rt.do_string("import config as cfg\nconfig.MAX_ITEMS"); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

TEST_CASE("modules: chained import M1, M2 loads both")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	Variant r = rt.do_string("import greeting, mathx\ntriple(7)");
	CHECK(r.value().as_int() == 21);
}

TEST_CASE("modules: chained import with mixed `as` and qualified access")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	Variant r = rt.do_string("import mathx, config as cfg\ntriple(cfg.MAX_ITEMS)");
	CHECK(r.value().as_int() == 300);
}

// --- Stage 4: `import M for X, Y` and `for *` -------------------------------

TEST_CASE("modules: `for X` brings a public const into scope bare")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import config for MAX_ITEMS\nMAX_ITEMS").value().as_int() == 100);
}

TEST_CASE("modules: `for X as Z` renames the imported binding")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import config for MAX_ITEMS as cap\ncap + 1").value().as_int() == 101);
	// The original name is not bound under a rename.
	bool threw = false;
	try { rt.do_string("import config for MAX_ITEMS as cap\nMAX_ITEMS"); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

TEST_CASE("modules: `for X` on a private member is a compile error")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try { rt.do_string("import config for secret_key\nsecret_key"); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

TEST_CASE("modules: `for *` brings every public name into scope bare")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import config for *\nMAX_ITEMS").value().as_int() == 100);
	CHECK(String::from_value(rt.do_string("import config for *\nversion").value()) == "1.0");
}

// --- Stage 5: imported classes in `is` and type annotations -----------------

TEST_CASE("modules: `x is M.C` type-tests against an imported class")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import geometry\norigin() is geometry.Point").value().as_bool());
}

TEST_CASE("modules: `for C` makes the bare class name usable in `is`")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import geometry for Point, origin\norigin() is Point").value().as_bool());
}

TEST_CASE("modules: an imported class works as a parameter type annotation")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	const char *code =
	    "import geometry for Point, make_point\n"
	    "function tag(p as Point) as Float\n"
	    "    return p.x\n"
	    "end\n"
	    "tag(make_point(3.0, 4.0))";
	CHECK(rt.do_string(code).value().as_double() == 3.0);
}

TEST_CASE("modules: a qualified class annotation `as M.C` resolves")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	const char *code =
	    "import geometry\n"
	    "function tag(p as geometry.Point) as Float\n"
	    "    return p.y\n"
	    "end\n"
	    "tag(make_point(3.0, 4.0))";
	CHECK(rt.do_string(code).value().as_double() == 4.0);
}

TEST_CASE("modules: an imported class can be constructed bare (via `for`)")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	// Point has no field defaults; constructing it and running its (inherited) init path
	// works across the module boundary now that construction needs no local ClassDecl.
	const char *code =
	    "import geometry for Point\n"
	    "var p = Point()\n"
	    "p.x = 3.0\n"
	    "p.y = 4.0\n"
	    "p.x + p.y";
	CHECK(rt.do_string(code).value().as_double() == 7.0);
}

TEST_CASE("modules: an imported class can be constructed qualified (`M.C()`)")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import geometry\nvar p = geometry.Point()\np.x = 5.0\np.x").value().as_double() ==
	      5.0);
}

TEST_CASE("modules: an imported class's field defaults resolve in its own module")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	// Widget's defaults name a module-private const (LABEL) and a module function
	// (base_scale) invisible to this importer — so a correct build resolves them in
	// geometry, not here. A regression would either miscompile or resolve to null.
	const char *code =
	    "import geometry for Widget\n"
	    "var w = Widget()\n"
	    "w.name & \"/\" & w.scale & \"/\" & w.count";
	CHECK(rt.do_string(code).to<String>() == String("geo/2/1"));
}

TEST_CASE("modules: inherited field defaults chain base→derived across a module boundary")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	// LabeledWidget is Widget: constructing it from here must apply Widget's defaults
	// (base) then LabeledWidget's own — every initializer resolved in geometry's scope.
	const char *code =
	    "import geometry for LabeledWidget\n"
	    "var w = LabeledWidget()\n"
	    "w.name & \"/\" & w.count & \"/\" & w.tag";
	CHECK(rt.do_string(code).to<String>() == String("geo/1/geo-tag"));
}

TEST_CASE("modules: defaults of a base in ANOTHER module resolve in that base's module")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	// BigWidget (module shapes) is Widget (module geometry). Constructing it here must run
	// Widget's thunk (its `name` default names geometry's private LABEL) AND BigWidget's
	// thunk (its `kind` default names shapes' private KIND) — each in its home module. This
	// is the case a construction-site-inlined default could never get right.
	const char *code =
	    "import shapes for BigWidget\n"
	    "var b = BigWidget()\n"
	    "b.name & \"/\" & b.count & \"/\" & b.kind & \"/\" & b.size";
	CHECK(rt.do_string(code).to<String>() == String("geo/1/big/100"));
}

TEST_CASE("modules: an option can have the type of an imported class")
{
	auto run = [](const std::string &code) {
		Runtime rt;
		rt.add_import_path(String(MODDIR.c_str()));
		try
		{
			Variant r = rt.do_string(code.c_str());
			return std::string(r.value().is_true() ? "true" : "other");
		}
		catch (const RuntimeError &e)
		{
			return std::string(e.message.data(), static_cast<size_t>(e.message.size()));
		}
		catch (const std::exception &e)
		{
			return std::string(e.what());
		}
	};
	const std::string qualified = "import geometry\nfunction f(geometry, p as geometry.Point = null)\n return p\nend\n";
	const std::string bare = "import geometry for Point\nfunction f(Point, p as Point = null)\n return p\nend\n";
	CHECK(run(qualified + "f(1) == null and f(1, p = origin()) is geometry.Point") == "true");
	CHECK(run(bare + "f(1) == null and f(1, p = origin()) is Point") == "true");
	CHECK(run(qualified + "f(1, p = 2)").find("option 'p' expects Point, not Integer") != std::string::npos);
	CHECK(run(bare + "f(1, p = 2)").find("option 'p' expects Point, not Integer") != std::string::npos);
	CHECK(run("import geometry\nfunction f(x, p as geometry.Nope = null)\n return p\nend")
	          .find("has no public class 'Nope'") != std::string::npos);
}

TEST_CASE("modules: `for *` brings an imported class into scope for `is`")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import geometry for *\norigin() is Point").value().as_bool());
}

TEST_CASE("modules: naming a public function in `for` is accepted (it is already bare)")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	CHECK(rt.do_string("import geometry for origin, Point\norigin() is Point").value().as_bool());
}

TEST_CASE("modules: `for` on a name that does not exist is a compile error")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try { rt.do_string("import config for nope"); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

TEST_CASE("modules: `import` nested inside a function is a compile error")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try { rt.do_string("function f()\n  import config\nend"); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

// --- plugin surface: load_module / run_file / read_literal_file -----------------

const std::string PLUGDIR = MODDIR + "/plugins";

String plug(const std::string &rel)
{
	return String((PLUGDIR + "/" + rel).c_str());
}

bool compile_error(Runtime &rt, const char *code)
{
	try { rt.do_string(code); }
	catch (const SyntaxError &) { return true; }
	return false;
}

TEST_CASE("plugins: two modules declaring the same names keep separate state")
{
	Runtime rt;
	ModuleRef a = rt.load_module(plug("plug_a/initialize.phon"));
	ModuleRef b = rt.load_module(plug("plug_b/initialize.phon"));
	CHECK(a);
	CHECK(b);
	CHECK(!(a == b));
	// Each public function calls its own module's `local` helper.
	CHECK(rt.do_string("plug_a_hello()").to<String>() == String("helper of a"));
	CHECK(rt.do_string("plug_b_hello()").to<String>() == String("helper of b"));
	// The modules' variables are not in the console's namespace.
	CHECK(compile_error(rt, "re"));
	CHECK(compile_error(rt, "counter"));
}

TEST_CASE("plugins: run_file sees the context module and writes through")
{
	Runtime rt;
	ModuleRef a = rt.load_module(plug("plug_a/initialize.phon"));
	CHECK(rt.run_file(plug("plug_a/Scripts/bump.phon"), {a}).value().as_int() == 1);
	// State persists in the module across runs; the script's own `var seen` is
	// declared afresh each run (no redeclaration error).
	CHECK(rt.run_file(plug("plug_a/Scripts/bump.phon"), {a}).value().as_int() == 2);
}

TEST_CASE("plugins: a script's declaration shadows the context module's name")
{
	Runtime rt;
	ModuleRef a = rt.load_module(plug("plug_a/initialize.phon"));
	CHECK(rt.run_file(plug("plug_a/Scripts/shadow.phon"), {a}).to<String>() == String("own"));
	// The module's own `re` is untouched: the next script still reads "a".
	CHECK(rt.run_file(plug("plug_a/Scripts/bump.phon"), {a}).value().as_int() == 1);
}

TEST_CASE("plugins: a script's top-level variables do not reach the console")
{
	Runtime rt;
	CHECK(rt.run_file(plug("plug_a/Scripts/leak.phon")).value().as_int() == 3);
	CHECK(compile_error(rt, "tasks"));
	// The console can still declare the same name.
	rt.do_string("var tasks = \"mine\"");
	CHECK(rt.run_file(plug("plug_a/Scripts/leak.phon")).value().as_int() == 3);
	CHECK(rt.do_string("tasks").to<String>() == String("mine"));
}

TEST_CASE("plugins: run_file predefines variables for this run only")
{
	Runtime rt;
	Runtime::Variables vars = {{String("n"), Variant::from_int(20)}};
	const String path((PLUGDIR + "/predefined.phon").c_str()); // not read: the text is given
	CHECK(rt.run_file_text("n + 1", path, {}, vars).value().as_int() == 21);
	CHECK(rt.run_file_text("n = n * 2\nn", path, {}, vars).value().as_int() == 40);
	CHECK(rt.run_file_text("var n = 3\nn", path, {}, vars).value().as_int() == 3);
	CHECK(rt.run_file_text("local function f() return n end\nf()", path, {}, vars).value().as_int() == 20);
	// Neither the console nor a later run sees it.
	CHECK(compile_error(rt, "n"));
	bool threw = false;
	try { rt.run_file_text("n", path); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

TEST_CASE("plugins: run_file from a native while a script runs")
{
	Runtime rt;
	const String path((PLUGDIR + "/nested.phon").c_str()); // not read: the text is given
	// A native that runs a chunk with `n` predefined, as run(query) runs the script of a query.
	rt.add_function("nested", [&rt, path](const String &code, int64_t n) -> Variant {
		return rt.run_file_text(code, path, {}, {{String("n"), Variant::from_int(n)}});
	});
	// The caller's registers and variables are intact after the chunk, which has its own loop and function.
	CHECK(rt.do_string("var a = [1, 2]\n"
	                   "var r = 10 + nested(\"local function sq(x) return x * x end\\n"
	                   "var t = 0\\nfor i = 1 to n do t += sq(i) end\\nt\", 3)\n"
	                   "r + a[2]").value().as_int() == 26);
	// An error in the chunk unwinds its frames only: the caller catches it and goes on.
	CHECK(rt.do_string("var msg = \"\"\n"
	                   "try\n  nested(\"var u = [1]\\nu[n]\", 5)\ncatch e\n  msg = e.message\nend\n"
	                   "msg & \"/\" & a[1]").to<String>() == String("[Index error] List index out of range/1"));
	// Uncaught, it reaches the host as from any script.
	bool threw = false;
	try { rt.do_string("nested(\"[1][n]\", 9)"); }
	catch (const RuntimeError &) { threw = true; }
	CHECK(threw);
	CHECK(rt.do_string("a[1] + 1").value().as_int() == 2);
}

TEST_CASE("plugins: run_file never gets the REPL leniencies")
{
	Runtime rt;
	rt.set_interactive(true); // as if called while the console is compiling
	bool threw = false;
	try { rt.run_file(plug("plug_a/Scripts/bare.phon")); }
	catch (const SyntaxError &) { threw = true; }
	CHECK(threw);
}

TEST_CASE("plugins: run_file without a context does not see a plugin's variables")
{
	Runtime rt;
	rt.load_module(plug("plug_a/initialize.phon"));
	bool threw = false;
	try { rt.run_file(plug("plug_a/Scripts/bump.phon")); }
	catch (const SyntaxError &) { threw = true; } // `re` and `counter` are unknown here
	CHECK(threw);
}

TEST_CASE("plugins: run_file imports modules from the script's own folder")
{
	Runtime rt; // no import path added
	CHECK(rt.run_file(plug("plug_a/Scripts/uses_local.phon")).value().as_int() == 42);
}

TEST_CASE("plugins: load_module makes a new instance on every call")
{
	Runtime rt;
	ModuleRef a1 = rt.load_module(plug("plug_a/initialize.phon"));
	rt.run_file(plug("plug_a/Scripts/bump.phon"), {a1});
	rt.run_file(plug("plug_a/Scripts/bump.phon"), {a1});
	ModuleRef a2 = rt.load_module(plug("plug_a/initialize.phon"));
	CHECK(!(a1 == a2));
	CHECK(rt.run_file(plug("plug_a/Scripts/bump.phon"), {a2}).value().as_int() == 1);
	CHECK(rt.run_file(plug("plug_a/Scripts/bump.phon"), {a1}).value().as_int() == 3);
}

TEST_CASE("plugins: a runtime error in run_file names the file and line")
{
	Runtime rt;
	bool threw = false;
	try { rt.run_file(plug("plug_a/Scripts/fails.phon")); }
	catch (const RuntimeError &e)
	{
		threw = true;
		REQUIRE(!e.frames.empty());
		CHECK(e.frames.front().file.find("fails.phon") != std::string::npos);
		CHECK(e.frames.front().line == 3);
	}
	CHECK(threw);
}

TEST_CASE("plugins: a script that declares a public function can run twice")
{
	Runtime rt;
	CHECK(rt.run_file(plug("plug_a/Scripts/defines.phon")).value().as_int() == 2);
	CHECK(rt.run_file(plug("plug_a/Scripts/defines.phon")).value().as_int() == 2);
}

TEST_CASE("plugins: load_module of a missing file throws")
{
	Runtime rt;
	bool threw = false;
	try { rt.load_module(plug("no_such_plugin/initialize.phon")); }
	catch (const std::exception &) { threw = true; }
	CHECK(threw);
}

// Write `text` to a scratch file and read it back with read_literal_file.
Variant read_literal(Runtime &rt, const std::string &text)
{
	auto path = std::filesystem::temp_directory_path() / "phon_test_literal.phon";
	{
		std::ofstream out(path, std::ios::binary);
		out << text;
	}
	return rt.read_literal_file(String(path.string().c_str()));
}

int literal_error_line(Runtime &rt, const std::string &text)
{
	try { read_literal(rt, text); }
	catch (const SyntaxError &e) { return static_cast<int>(e.line); }
	return 0;
}

TEST_CASE("plugins: read_literal_file builds a manifest without running it")
{
	Runtime rt;
	Variant v = read_literal(rt,
	    "# a manifest\n"
	    "{\n"
	    "    \"name\": \"PFC\",\n"
	    "    \"version\": \"0.5.0\",\n"
	    "    \"count\": -3, \"ratio\": 0.5, \"on\": true, \"none\": null,\n"
	    "    \"description\": [\"Line 1\\n\", \"See http://www.projet-pfc.net\"],\n"
	    "    \"actions\": [ { \"name\": \"Add metadata\", \"target\": \"add_metadata.phon\" } ]\n"
	    "}\n");
	REQUIRE(v.is<Table>());
	rt.add_global("manifest", v);
	CHECK(rt.do_string("manifest[\"name\"]").to<String>() == String("PFC"));
	CHECK(rt.do_string("manifest[\"count\"]").value().as_int() == -3);
	CHECK(rt.do_string("manifest[\"ratio\"]").value().as_double() == 0.5);
	CHECK(rt.do_string("manifest[\"on\"]").value().as_bool());
	CHECK(rt.do_string("manifest[\"description\"][1]").to<String>() == String("Line 1\n"));
	CHECK(rt.do_string("manifest[\"actions\"][1][\"target\"]").to<String>() == String("add_metadata.phon"));
}

TEST_CASE("plugins: read_literal_file refuses code and names the line")
{
	Runtime rt;
	CHECK(literal_error_line(rt, "{\n  \"name\": get_name()\n}") == 2);   // call
	CHECK(literal_error_line(rt, "{\n\n  \"name\": x\n}") == 3);          // variable
	CHECK(literal_error_line(rt, "{ \"name\": \"a\" & \"b\" }") == 1);   // operator
	CHECK(literal_error_line(rt, "{ \"name\": \"{1 + 2}\" }") == 1);     // interpolation
	CHECK(literal_error_line(rt, "var t = {}\nt") == 1);                 // statement
	CHECK(literal_error_line(rt, "{}\n{}") == 2);                        // two values
	CHECK(literal_error_line(rt, "# nothing\n") == 1);                    // empty
	CHECK(literal_error_line(rt, "{\n\"id\": 281474976710656\n}") == 2); // beyond the range of Integer
	CHECK(literal_error_line(rt, "[-140737488355329]") == 1);
	CHECK(read_literal(rt, "-140737488355328").value().as_int() == Value::INT_MIN_VALUE);
	// Nothing ran: a call inside the manifest never executed.
	CHECK(literal_error_line(rt, "{ \"x\": print(\"ran\") }") == 1);
}

TEST_CASE("modules: a compile error names the file it is in, whatever its kind")
{
	auto dir = std::filesystem::temp_directory_path() / "phon_test_error_file";
	std::filesystem::create_directories(dir);
	auto write = [&dir](const char *name, const char *text) {
		std::ofstream out(dir / name, std::ios::binary);
		out << text;
	};
	write("ef_name.phon", "var a = 1\nef_undeclared(a)\n");
	write("ef_syntax.phon", "var a = 1\n\nvar b = (\n");
	write("ef_one.phon", "import ef_two\n");
	write("ef_two.phon", "var a = 1\nimport ef_one\n");
	Runtime rt;
	rt.add_import_path(String(dir.string().c_str()));

	auto check = [&rt](const char *code, const char *path, const std::string &file, int line) {
		bool threw = false;
		try { rt.do_string(code, path); }
		catch (const SyntaxError &e)
		{
			threw = true;
			CHECK(std::filesystem::path(e.file).filename().string() == file);
			CHECK(e.line == line);
		}
		CHECK(threw);
	};
	check("\nef_undeclared(1)", "/x/main.phon", "main.phon", 2);
	check("\nvar = 1", "/x/main.phon", "main.phon", 2);
	check("\nef_undeclared(1)", "", "", 2); // code without a file
	check("\nvar = 1", "", "", 2);
	check("import ef_name", "/x/main.phon", "ef_name.phon", 2);
	check("import ef_missing", "/x/main.phon", "main.phon", 1);
	check("import ef_one", "/x/main.phon", "ef_two.phon", 2); // cycle: the import that closes it
	try { rt.do_string("import ef_syntax", "/x/main.phon"); CHECK(false); }
	catch (const SyntaxError &e) { CHECK(std::filesystem::path(e.file).filename().string() == "ef_syntax.phon"); }
	std::filesystem::remove_all(dir);
}

TEST_CASE("modules: a module that fails to compile can be imported again once fixed")
{
	auto dir = std::filesystem::temp_directory_path() / "phon_test_refix";
	std::filesystem::create_directories(dir);
	auto mod = dir / "refix_mod.phon";
	{
		std::ofstream out(mod, std::ios::binary);
		out << "function refix_f()\n  return (\nend\n"; // syntax error
	}
	Runtime rt;
	rt.add_import_path(String(dir.string().c_str()));
	CHECK(compile_error(rt, "import refix_mod"));
	// The second attempt reports the syntax error again, not an import cycle.
	bool cycle = false;
	try { rt.do_string("import refix_mod"); }
	catch (const SyntaxError &e) { cycle = std::string(e.what()).find("cycle") != std::string::npos; }
	CHECK(!cycle);
	std::filesystem::remove_all(dir);
}

// A runtime error raised by the top level of an imported module must reach the host as an ordinary error with its
// trace. The closure of that top level used to be released before the handler unwound the frames that still
// pointed to it, so unwinding read freed memory (a segfault in the application's script runner).
static void check_failing_top_error(const RuntimeError &e)
{
	CHECK(std::string(e.message.data(), static_cast<size_t>(e.message.size())).find("failing_top: top level failed") !=
	      std::string::npos);
	REQUIRE(!e.frames.empty());
	CHECK(e.frames.front().file.find("failing_top.phon") != std::string::npos);
	CHECK(e.frames.front().line == 4);
}

TEST_CASE("modules: a runtime error in an imported module's top level is reported, not a crash")
{
	Runtime rt;
	rt.add_import_path(String(MODDIR.c_str()));
	bool threw = false;
	try { rt.do_string("import failing_top\n1"); }
	catch (const RuntimeError &e)
	{
		threw = true;
		check_failing_top_error(e);
	}
	CHECK(threw);
	// The session is still usable, and the module, whose top level never completed, fails again when imported.
	CHECK(rt.do_string("2 + 3").value().as_int() == 5);
	bool again = false;
	try { rt.do_string("import failing_top\n1"); }
	catch (const RuntimeError &) { again = true; }
	CHECK(again);
}

TEST_CASE("modules: a runtime error in a module imported by a file is reported, not a crash")
{
	Runtime rt; // the file imports from its own folder
	const String path((MODDIR + "/imports_failing.phon").c_str());
	bool threw = false;
	try { rt.do_file(path); }
	catch (const RuntimeError &e)
	{
		threw = true;
		check_failing_top_error(e);
	}
	CHECK(threw);
}

TEST_CASE("modules: a failing imported module in a file run from a native can be caught by the caller")
{
	Runtime rt;
	const String path((MODDIR + "/imports_failing.phon").c_str());
	rt.add_function("run_it", [&rt, path]() -> Variant { return rt.run_file(path); });
	// The nested run unwinds its own frames only: the caller catches the error and goes on.
	CHECK(rt.do_string("var a = [7]\nvar msg = \"\"\n"
	                   "try\n  run_it()\ncatch e\n  msg = e.message\nend\n"
	                   "msg & \"/\" & a[1]").to<String>() == String("[Assertion failed] failing_top: top level failed/7"));
}

// --- unload_directory (Reload all plugins) -------------------------------------

struct TempPlugin
{
	std::filesystem::path dir;
	explicit TempPlugin(const char *name)
	{
		dir = std::filesystem::temp_directory_path() / name;
		std::filesystem::remove_all(dir);
		std::filesystem::create_directories(dir / "Scripts");
	}
	~TempPlugin() { std::filesystem::remove_all(dir); }
	String write(const std::string &rel, const std::string &text) const
	{
		std::ofstream out(dir / rel, std::ios::binary);
		out << text;
		return String((dir / rel).string().c_str());
	}
	String path() const { return String(dir.string().c_str()); }
	// Rewrite a file as an edit would, with a modification time clearly later than before (file systems may
	// give two writes in the same few milliseconds the same time).
	String edit(const std::string &rel, const std::string &text) const
	{
		auto before = std::filesystem::last_write_time(dir / rel);
		String p = write(rel, text);
		std::filesystem::last_write_time(dir / rel, before + std::chrono::seconds(2));
		return p;
	}
};

bool throws(Runtime &rt, const char *code)
{
	try { rt.do_string(code); }
	catch (const std::exception &) { return true; }
	return false;
}

TEST_CASE("unload: an edited imported module is read again after unload_directory")
{
	TempPlugin tp("phon_test_unload_import");
	tp.write("Scripts/unload_util.phon", "function unload_util_value()\n  return 1\nend\n");
	String act = tp.write("Scripts/act.phon", "import unload_util\nunload_util_value()\n");
	Runtime rt;
	CHECK(rt.run_file(act).value().as_int() == 1);
	// Same size and, written this fast, possibly the same modification time: an edit the loader cannot see.
	tp.write("Scripts/unload_util.phon", "function unload_util_value()\n  return 2\nend\n");
	rt.unload_directory(tp.path());
	CHECK(rt.run_file(act).value().as_int() == 2);
}

TEST_CASE("modules: the last import paths come after the others")
{
	TempPlugin own("phon_test_path_own"), shared("phon_test_path_shared"), first("phon_test_path_first"), second("phon_test_path_second");
	first.write("Scripts/path_a.phon", "const WHERE = \"first\"\n");
	second.write("Scripts/path_a.phon", "const WHERE = \"second\"\n");
	second.write("Scripts/path_b.phon", "const WHERE = \"second\"\n");
	auto dir = [](const TempPlugin &p) { return String((p.dir / "Scripts").string().c_str()); };
	Runtime rt;
	rt.add_import_path(dir(first), true);
	rt.add_import_path(dir(second), true);
	rt.add_import_path(dir(second), true); // once
	auto where = [&](const char *name) { return rt.do_string((std::string("import ") + name + "\n" + name + ".WHERE").c_str()).to<String>(); };
	CHECK(where("path_a") == String("first"));
	CHECK(where("path_b") == String("second"));
	shared.write("Scripts/path_a.phon", "const WHERE = \"shared\"\n");
	rt.add_import_path(dir(shared));
	CHECK(where("path_a") == String("shared"));
	own.write("Scripts/path_a.phon", "const WHERE = \"own\"\n");
	String script = own.write("Scripts/main.phon", "import path_a\npath_a.WHERE");
	CHECK(rt.run_file(script).to<String>() == String("own"));
	CHECK(rt.check(String("import path_b\nprint(path_b.WHERE)")).empty()); // the script editor finds them too
	rt.remove_import_path(dir(second));
	CHECK(throws(rt, "import path_b"));
}

TEST_CASE("unload: a module outside the folder that imports one of its modules starts afresh")
{
	TempPlugin plugin("phon_test_unload_dep_plugin"), user("phon_test_unload_dep_user");
	plugin.write("Scripts/dep_low.phon", "function dep_low_value()\n  return 1\nend\n");
	user.write("Scripts/dep_mid.phon", "import dep_low\nfunction dep_mid_value()\n  return 10 + dep_low_value()\nend\n");
	user.write("Scripts/dep_top.phon", "import dep_mid\nfunction dep_top_value()\n  return 100 + dep_mid_value()\nend\n");
	String main = user.write("Scripts/main.phon", "import dep_top\ndep_top_value()\n");
	Runtime rt;
	rt.add_import_path(String((plugin.dir / "Scripts").string().c_str()), true);
	CHECK(rt.run_file(main).value().as_int() == 111);
	plugin.write("Scripts/dep_low.phon", "function dep_low_value()\n  return 2\nend\n");
	rt.unload_directory(plugin.path());
	CHECK(rt.run_file(main).value().as_int() == 112);
}

TEST_CASE("modules: an edited module is compiled again at its next import")
{
	TempPlugin tp("phon_test_edit_import");
	tp.write("Scripts/edit_util.phon", "function edit_util_value()\n  return 1\nend\n");
	String act = tp.write("Scripts/act.phon", "import edit_util\nedit_util_value()\n");
	Runtime rt;
	CHECK(rt.run_file(act).value().as_int() == 1);
	tp.edit("Scripts/edit_util.phon", "function edit_util_value()\n  return 22\nend\n");
	CHECK(rt.run_file(act).value().as_int() == 22);
	// From the console too.
	rt.add_import_path(String((tp.dir / "Scripts").string().c_str()));
	tp.edit("Scripts/edit_util.phon", "function edit_util_value()\n  return 333\nend\n");
	CHECK(rt.do_string("import edit_util\nedit_util_value()").value().as_int() == 333);
}

TEST_CASE("modules: an unchanged module is not run again and keeps its state")
{
	TempPlugin tp("phon_test_keep_state");
	tp.write("Scripts/keep_counter.phon", "var n = 0\nfunction keep_bump()\n  n += 1\n  return n\nend\n");
	String act = tp.write("Scripts/act.phon", "import keep_counter\nkeep_bump()\n");
	Runtime rt;
	CHECK(rt.run_file(act).value().as_int() == 1);
	CHECK(rt.run_file(act).value().as_int() == 2);
}

TEST_CASE("modules: a module that imports an edited module is compiled again too")
{
	TempPlugin tp("phon_test_edit_dep");
	tp.write("Scripts/edit_dep_b.phon", "var value = 1\n");
	tp.write("Scripts/edit_dep_a.phon", "import edit_dep_b\nfunction edit_dep_a_value()\n  return edit_dep_b.value\nend\n");
	String act = tp.write("Scripts/act.phon", "import edit_dep_a\nedit_dep_a_value()\n");
	Runtime rt;
	CHECK(rt.run_file(act).value().as_int() == 1);
	tp.edit("Scripts/edit_dep_b.phon", "var value = 42\n");
	CHECK(rt.run_file(act).value().as_int() == 42);
}

TEST_CASE("modules: a function deleted from an edited module is gone")
{
	TempPlugin tp("phon_test_edit_delete");
	tp.write("Scripts/edit_del.phon", "function edit_del_kept()\n  return 1\nend\nfunction edit_del_gone()\n  return 2\nend\n");
	String act = tp.write("Scripts/act.phon", "import edit_del\nedit_del_kept() + edit_del_gone()\n");
	String act2 = tp.write("Scripts/act2.phon", "import edit_del\nedit_del_kept()\n");
	Runtime rt;
	CHECK(rt.run_file(act).value().as_int() == 3);
	tp.edit("Scripts/edit_del.phon", "function edit_del_kept()\n  return 10\nend\n");
	CHECK(rt.run_file(act2).value().as_int() == 10);
	CHECK(throws(rt, "edit_del_gone()"));
}

TEST_CASE("unload: functions defined in the folder are retracted")
{
	TempPlugin tp("phon_test_unload_retract");
	String init = tp.write("initialize.phon", "function unload_only_here()\n  return 7\nend\n");
	Runtime rt;
	rt.load_module(init);
	CHECK(rt.do_string("unload_only_here()").value().as_int() == 7);
	rt.unload_directory(tp.path());
	CHECK(throws(rt, "unload_only_here()"));
	// Loading the folder again defines it again.
	rt.load_module(init);
	CHECK(rt.do_string("unload_only_here()").value().as_int() == 7);
}

TEST_CASE("unload: a function the folder redefined gets its previous code back")
{
	TempPlugin tp("phon_test_unload_restore");
	String init = tp.write("initialize.phon", "function unload_shared(x)\n  return \"plugin\"\nend\n");
	Runtime rt;
	rt.do_string("function unload_shared(x)\n  return \"console\"\nend");
	rt.load_module(init);
	CHECK(rt.do_string("unload_shared(1)").to<String>() == String("plugin"));
	rt.unload_directory(tp.path());
	CHECK(rt.do_string("unload_shared(1)").to<String>() == String("console"));
}

TEST_CASE("redefinition hook: called when a file replaces the function of another file")
{
	TempPlugin a("phon_test_redefine_a"), b("phon_test_redefine_b");
	String first = a.write("initialize.phon", "function redef_same(x as String, n as Integer)\n  return 1\nend\n"
	                       "function redef_types(x as String)\n  return 1\nend\nlocal function redef_local(x)\n  return 1\nend\n");
	String second = b.write("initialize.phon", "function redef_same(x as String, n as Integer)\n  return 2\nend\n"
	                        "function redef_types(x as Integer)\n  return 2\nend\nlocal function redef_local(x)\n  return 2\nend\n"
	                        "function len(x as String)\n  return 2\nend\n");
	std::vector<std::string> calls;
	Runtime rt;
	rt.set_redefinition_hook([&](const String &function, const std::string &old_file, const std::string &new_file) {
		calls.push_back(std::string(function.data(), size_t(function.size())));
		CHECK(old_file.find("phon_test_redefine_a") != std::string::npos);
		CHECK(new_file.find("phon_test_redefine_b") != std::string::npos);
	});
	rt.load_module(first);
	rt.load_module(first); // its own functions
	CHECK(calls.empty());
	rt.load_module(second); // other types, local functions and builtins are not reported
	REQUIRE(calls.size() == 1);
	CHECK(calls[0] == "redef_same(String, Integer)");
	rt.do_string("function redef_same(x as String, n as Integer)\n  return 3\nend"); // the console has no file
	CHECK(calls.size() == 1);
	rt.set_redefinition_hook(nullptr);
	rt.load_module(first);
	CHECK(calls.size() == 1);
}

TEST_CASE("unload: a later redefinition from elsewhere is kept")
{
	TempPlugin tp("phon_test_unload_keep");
	String init = tp.write("initialize.phon", "function unload_kept(x)\n  return \"plugin\"\nend\n");
	Runtime rt;
	rt.load_module(init);
	rt.do_string("function unload_kept(x)\n  return \"console\"\nend");
	rt.unload_directory(tp.path());
	CHECK(rt.do_string("unload_kept(1)").to<String>() == String("console"));
}

TEST_CASE("unload: redefinitions inside the folder unwind to the code before them")
{
	TempPlugin tp("phon_test_unload_layers");
	String act = tp.write("Scripts/defs.phon", "function unload_layered(x)\n  return \"plugin\"\nend\n");
	Runtime rt;
	rt.do_string("function unload_layered(x)\n  return \"console\"\nend");
	rt.run_file(act); // replaces the console's definition
	rt.run_file(act); // replaces the first run's definition
	CHECK(rt.do_string("unload_layered(1)").to<String>() == String("plugin"));
	rt.unload_directory(tp.path());
	CHECK(rt.do_string("unload_layered(1)").to<String>() == String("console"));
}

TEST_CASE("unload: other folders are not affected")
{
	TempPlugin a("phon_test_unload_a");
	TempPlugin b("phon_test_unload_ab"); // a prefix of the name is not the folder
	String ia = a.write("initialize.phon", "function unload_from_a()\n  return 1\nend\n");
	String ib = b.write("initialize.phon", "function unload_from_ab()\n  return 2\nend\n");
	Runtime rt;
	rt.load_module(ia);
	rt.load_module(ib);
	rt.unload_directory(a.path());
	CHECK(throws(rt, "unload_from_a()"));
	CHECK(rt.do_string("unload_from_ab()").value().as_int() == 2);
}

// --- plugin modules: imports from Scripts/, globals, classes -------------------------------------------------

TEST_CASE("plugins: a plugin module imports from the extra search folders")
{
	TempPlugin tp("phon_test_search_dirs");
	tp.write("Scripts/plug_shared.phon", "function plug_shared_value()\n  return 5\nend\n");
	String init = tp.write("initialize.phon", "import plug_shared\nvar shared = plug_shared_value()\n");
	String act = tp.write("Scripts/act.phon", "shared\n");
	Runtime rt;
	bool threw = false;
	try { rt.load_module(init); }
	catch (const SyntaxError &) { threw = true; } // Scripts/ is not searched by default
	CHECK(threw);
	ModuleRef m = rt.load_module(init, { String((tp.dir / "Scripts").string().c_str()) });
	CHECK(rt.run_file(act, {m}).value().as_int() == 5);
}

TEST_CASE("unload: global variables declared in the folder are dropped")
{
	TempPlugin tp("phon_test_unload_global");
	String init = tp.write("initialize.phon", "global var unload_global_value = 5\n");
	Runtime rt;
	rt.load_module(init);
	CHECK(rt.do_string("unload_global_value").value().as_int() == 5);
	rt.unload_directory(tp.path());
	CHECK(throws(rt, "unload_global_value"));
	// Loading again declares it afresh.
	rt.load_module(init);
	CHECK(rt.do_string("unload_global_value").value().as_int() == 5);
}

TEST_CASE("modules: a global variable removed from an edited module is dropped")
{
	TempPlugin tp("phon_test_edit_global");
	tp.write("Scripts/edit_glob.phon", "global var edit_glob_value = 1\nfunction edit_glob_f()\n  return 1\nend\n");
	String act = tp.write("Scripts/act.phon", "import edit_glob\nedit_glob_f()\n");
	Runtime rt;
	rt.run_file(act);
	CHECK(rt.do_string("edit_glob_value").value().as_int() == 1);
	tp.edit("Scripts/edit_glob.phon", "function edit_glob_f()\n  return 2\nend\n");
	CHECK(rt.run_file(act).value().as_int() == 2);
	CHECK(throws(rt, "edit_glob_value"));
}

TEST_CASE("dispatch: the message of a failed call gives the types of the arguments")
{
	Runtime rt;
	rt.do_string("function de_norm(x as Number, sd as Number)\n  return x / sd\nend\n");
	const std::string cls = "class DeVowel\n  field f1 = 0\n  method init(f1 as Number)\n    this.f1 = f1\n  end\nend\n";
	auto message = [&rt](const std::string &code) {
		try { rt.do_string(String(code.c_str())); }
		catch (const RuntimeError &e) { return std::string(e.what()); }
		return std::string();
	};
	CHECK(message("de_norm(\"550\", 50)") == "[Dispatch error] function 'de_norm' cannot be called with (String, Integer)");
	CHECK(message("de_norm(null, 0.5, true)") ==
	      "[Dispatch error] function 'de_norm' cannot be called with (null, Float, Boolean)");
	CHECK(message("de_norm()") == "[Dispatch error] function 'de_norm' cannot be called without arguments");
	CHECK(message("var f = de_norm\nf([1])") == "[Dispatch error] function 'de_norm' cannot be called with (List)");
	CHECK(message(cls + "DeVowel(\"a\")") == "[Dispatch error] cannot create a 'DeVowel' with (String)");
	CHECK(message(cls + "DeVowel()") == "[Dispatch error] cannot create a 'DeVowel' without arguments");
	CHECK(message(cls + "de_norm(DeVowel(1), 2)") ==
	      "[Dispatch error] function 'de_norm' cannot be called with (DeVowel, Integer)");
}

TEST_CASE("dispatch: a call with keyword options blames the right argument")
{
	Runtime rt;
	rt.do_string("function kw_opt(x as Number, scale = 1)\n  return x * scale\nend\n"
	             "function kw_none(x as Number)\n  return x\nend\n");
	auto message = [&rt](const char *code) {
		try { rt.do_string(code); }
		catch (const RuntimeError &e) { return std::string(e.what()); }
		return std::string();
	};
	CHECK(rt.do_string("kw_opt(2, scale = 3)").value().as_int() == 6);
	CHECK(message("kw_opt(\"a\", scale = 2)") ==
	      "[Dispatch error] function 'kw_opt' cannot be called with (String) and keyword options");
	CHECK(message("kw_opt(scale = 2)") == "[Dispatch error] function 'kw_opt' cannot be called with keyword options only");
	CHECK(message("kw_none(\"a\", scale = 2)") == "[Argument error] 'kw_none' does not accept keyword options");
	CHECK(message("len([1], scale = 2)") == "[Argument error] 'len' does not accept keyword options");
}

TEST_CASE("session: a class can be used by the chunks that follow its declaration")
{
	Runtime rt;
	auto run = [&rt](const char *code) { return rt.do_string(code).value().as_int(); };
	rt.do_string("class SeV\n  field a = 1\n  method init(a as Number)\n    this.a = a\n  end\nend");
	CHECK(run("SeV(5).a") == 5);
	CHECK(run("function se_get(x as SeV)\n  return x.a\nend\nse_get(SeV(6))") == 6);
	CHECK(run("class SeW is SeV\n  field b = 2\nend\nSeW(3).a + SeW(3).b") == 5);
	CHECK(run("SeW(4).a") == 4);
	CHECK(run("function se_make()\n  return SeV(7)\nend\nse_make().a") == 7);
	// A local variable hides it.
	CHECK(run("function se_hide(SeV)\n  return SeV(7)\nend\nse_hide(function(x) return x * 2 end)") == 14);
	// It can be replaced by another class, a variable or a function.
	CHECK(run("class SeV\n  field c = 9\nend\nSeV().c") == 9);
	CHECK(run("SeV().c") == 9);
	rt.do_string("SeV = function(x) return 40 + x end");
	CHECK(run("SeV(1)") == 41);
	rt.do_string("var SeW = function(x) return 50 + x end");
	CHECK(run("SeW(1)") == 51);
	rt.do_string("class SeF\n  field a = 1\nend");
	CHECK(run("function SeF(x)\n  return 60 + x\nend\nSeF(1)") == 61);
	CHECK(run("SeF(2)") == 62);
	// The class of a chunk that does not compile does not exist, and a class it would have replaced stays.
	CHECK(compile_error(rt, "class SeBad\n  field a = 1\nend\nse_undeclared(1)"));
	CHECK(compile_error(rt, "SeBad()"));
	CHECK(compile_error(rt, "function se_bad(x as SeBad)\n  return 1\nend"));
	rt.do_string("class SeKeep\n  field a = 3\nend");
	CHECK(compile_error(rt, "function SeKeep(x)\n  return se_undeclared(x)\nend"));
	CHECK(run("SeKeep().a") == 3);
	// Its declaration did not run, because a module that the chunk imports failed.
	TempPlugin failing("phon_test_session_failing");
	failing.write("se_raises.phon", "assert(false, \"no\")\n");
	rt.add_import_path(failing.path());
	CHECK(throws(rt, "import se_raises\nclass SeLost\n  field a = 1\nend"));
	CHECK(throws(rt, "function se_lost(x as SeLost)\n  return 1\nend"));
	CHECK(throws(rt, "SeLost()"));
	// A class declared in a run namespace of its own does not leak into the session.
	TempPlugin tp("phon_test_session_class");
	rt.run_file(tp.write("Scripts/own.phon", "class SeOwn\n  field a = 1\nend\nSeOwn().a\n"));
	CHECK(throws(rt, "SeOwn()"));
}

TEST_CASE("session: an imported class comes before a class of an earlier chunk")
{
	TempPlugin tp("phon_test_session_import");
	tp.write("se_mod.phon", "class SeI\n  field a = 2\nend\n");
	Runtime rt;
	rt.add_import_path(tp.path());
	rt.do_string("class SeI\n  field a = 1\nend");
	CHECK(rt.do_string("import se_mod for SeI\nSeI().a").value().as_int() == 2);
	CHECK(rt.do_string("SeI().a").value().as_int() == 1);
}

TEST_CASE("unload: using an object of an unloaded class says so")
{
	TempPlugin tp("phon_test_unload_class");
	String init = tp.write("initialize.phon",
	    "class UnloadPoint\n  field x = 1\nend\n"
	    "function unload_make_point()\n  return UnloadPoint()\nend\n"
	    "function unload_describe(p as UnloadPoint)\n  return \"point\"\nend\n");
	Runtime rt;
	rt.load_module(init);
	rt.do_string("var p = unload_make_point()");
	CHECK(rt.do_string("unload_describe(p)").to<String>() == String("point"));
	rt.unload_directory(tp.path());
	rt.load_module(init); // the new version: unload_describe takes the new UnloadPoint
	std::string message;
	try { rt.do_string("unload_describe(p)"); }
	catch (const RuntimeError &e) { message = e.what(); }
	CHECK(message.find("previous version of") != std::string::npos);
	CHECK(message.find("UnloadPoint") != std::string::npos);
	CHECK(message.find("initialize.phon") != std::string::npos);
	// A new object works.
	CHECK(rt.do_string("unload_describe(unload_make_point())").to<String>() == String("point"));
}

} // namespace
