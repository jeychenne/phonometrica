# Phonometrica Scripting Engine — Language Design

This document specifies the semantics and the syntax of the scripting language of
Phonometrica, with the reasons for the decisions that a maintainer could be tempted to
undo. Two companion documents describe the implementation:
[architecture.md](architecture.md) (the C++ architecture) and
[references.md](references.md) (first-class references). The tutorial for the authors of
scripts is in `docs/scripting/tutorial/`.

Comments in the sources cite the sections of the three documents by number, so the numbers
must stay as they are. The mark **[INVARIANT]**, in the documents and in the sources,
means "do not change without understanding the consequences": other parts of the engine
rely on the statement without checking it.

## 1. Goals and Constraints

The engine is a fast, embeddable scripting engine in C++ for Phonometrica, a program for
the analysis of speech. Its users are phoneticians and speech scientists who may know
Praat scripting, MATLAB, R or some Python.

Design constraints:

- Single-inheritance object model; all types derive from `Object`.
- Multiple dispatch: objects have no methods of their own; generic functions select the
  version to run according to the types of all the arguments.
- Multi-threading taken into account in the memory model from the outset (§2).
- Distinction between value types (Boolean, Integer, Float, String, List, Table, Set,
  Array, …) and reference types (e.g. File), with the possibility of passing a value type
  by reference.
- A specialized multi-dimensional numeric array type for fast numerical processing.
- NaN-boxing for the representation of values.
- 1-based indexing.

## 2. Threading Model

**Thread-confined heaps with message passing.** Each script thread owns its values. There
is no shared mutable state that a script can see.

- Values cross threads through channels, the arguments of `spawn`, the result of `wait`,
  and the copy of the module variables that a thread receives. They are copied in every
  case, apart from frozen values.
- Within a thread, reference counts are not synchronized, and the interpreter takes no
  lock.
- Frozen values have a **freeze-and-share** path: the immutable buffer of an array, or an
  immutable text, is shared between threads without a copy, and its reference count is
  atomic. This regime concerns a whole heap object, never the values inside it.
- Fine-grained data parallelism is **inside the runtime**: a C++ thread pool executes the
  elementwise array kernels above a size threshold, and `parallel_map`. Script-level
  threads with channels cover coarse-grained parallelism (background analysis, batch
  jobs).

Since a value belongs to one thread, the uniqueness check of copy-on-write is exact, not
racy.

## 3. Memory Management

**Reference counting with a Bacon–Rajan cycle collector** that runs at safepoints.
Rationale:

- Deterministic destruction: a `File` closes when its last reference disappears, and the
  C++ classes of the application follow RAII without finalizer complications.
- Reference counting makes copy-on-write cheap: `refcount == 1` implies unique ownership,
  so that a mutation happens in place; otherwise the value is cloned. This single check
  implements the mutation of all value types.
- Collections are short, which suits an engine embedded in a user interface.

The counts must be exact, not only safe: a register that keeps a value longer than needed
is a second owner, and a second owner turns a store in place into a copy. The compiler
therefore clears the registers that hold containers once they have been used (see
architecture §10.3 and references §7).

**Cell header:** each heap object starts with 8 bytes, namely a class id, a size class, a
saturating reference count, the color of the cycle collector and three flags
(architecture §3.2).

## 4. Value Representation

**NaN-boxing on 64 bits, favoring doubles.** Doubles are stored as they are; all other
values live in the quiet-NaN space (sign bit, 2 tag bits, 48-bit payload).

Tags: immediate (null, booleans), integer, interned symbol (32-bit index into a global
atom table; symbols are hot in dispatch and as field names), pointer to a heap cell, and
reference (pointer to a box, §7). The bit assignments are in architecture §3.1.

Details:

- **Integers** are signed and have **48 bits** (from −140,737,488,355,328 to
  140,737,488,355,327). Sample counts and byte offsets in long audio files exceed 2^31,
  and 2^47 covers all realistic indices. Integer overflow is an **error**: there is no
  silent promotion to Float and no wrap-around, including in literals, in `div` and in the
  results of native functions.
- **Division:** `/` and `^` always produce a Float. `div` and `mod` only accept integers;
  `div` rounds toward zero, and the result of `mod` has the sign of the first operand.
- **Missing values:** `nan` is an ordinary Float. It differs from all values, itself
  included, and every ordered comparison with it is false. The names `nan`, `inf`, `PI`
  and `E` are predefined constants (§11).
- The test "both operands are doubles" is very cheap, which is the main benefit of this
  representation.

## 5. Type System

Single-inheritance hierarchy rooted at `Object`. `null` is the only instance of `Null`.
The numeric types form a tower: `Object` → `Number` → `Real` → {`Integer`, `Float`}.
`Number` and `Real` are abstract; `Number` leaves room for a complex type beside `Real`.

- **Subtype test by interval.** The classes are numbered by a pre-order traversal of the
  hierarchy, so that each one owns a contiguous interval and a subtype test is two integer
  comparisons (architecture §6). This makes `is` and dispatch cheap.
- **Value classes and reference classes.** `class` defines a value type (the default);
  `ref class` defines a reference type. Value types have copy-on-write semantics;
  reference types have identity.
- **Classes are first-class values.** `Float` or `Sound` is an expression that denotes a
  class object. Each class has its own metaclass, so that class objects take part in
  dispatch.
- **Open classes and generics.** Any module may derive a class from a class of a script,
  or add a version to a function, at any time. There is no sealing, and no modifier to opt
  out of it: an epoch counter per function invalidates the dispatch caches.
- **Base classes.** A script can derive a class from `Object`, `Error`, and its own or
  imported classes. Other built-in types (`Integer`, `List`, `Sound`, …) are refused:
  their content is not made of fields, and the functions that accept them expect it.
- **Errors** derive from the class `Error` (§12, Error handling).

**Typing contract.** Types are optional, and exist only where they are always enforced:
the parameters and the result of a function, its options, and the fields of a class.

- A variable or a constant has no type: `var x as Integer` is a syntax error. Enforcing it
  would require a check at every write, references and closures included, for little
  benefit in a script, and an annotation that is not enforced is misleading.
- The type of a parameter is checked at the call; the parameter is then an ordinary
  variable. A field is checked at every store, including through a reference.
- **`null` fits every declared type**, since it represents the absence of a value of this
  type. The exceptions are `this`, the result of a method `to_string`, and the typed
  parameters of native functions, whose C++ code needs a value.
- An annotation without type is `Object`, which accepts everything.

## 6. Generic Functions and Multiple Dispatch

Defining a function with an existing name and a new signature adds a version (a *method*)
to the generic function of this name. A definition with the same signature replaces the
previous version. A call selects the most specific version that applies to the types of
its arguments.

Dispatch pipeline, from fast to slow:

1. **Inline cache at the call site:** the last argument classes and the version they
   selected, for calls with one or two arguments.
2. **Memo table on the generic**, for the same arities.
3. **Full resolution:** the most specific applicable version, computed with interval
   subtype tests.

Policies:

- **Ambiguity is detected when a version is defined**, not when it is called. Two
  signatures that overlap without one being more specific than the other (`(Integer,
  Number)` and `(Number, Integer)`) are refused unless a version for their intersection
  exists already.
- **`null` arguments** do not help to choose, since `null` fits every type. The other
  arguments select the version; if several remain, a version that declares `Null`, or no
  type, for the null argument is preferred; otherwise the call is an error (*ambiguous
  call*).
- **Variadics.** A function may declare one trailing variadic parameter (`name as T...`)
  after its fixed parameters. It applies when there are at least as many arguments as
  fixed parameters and every remaining one is a `T`. Specificity compares the types first,
  position by position. Only when they are identical does a version with a fixed number of
  parameters precede a variadic one, and a variadic one with more fixed parameters
  another. A variadic parameter cannot be `ref`.
- **Options** (parameters with a default value) **do not take part in dispatch**, and are
  **keyword-only**: positional arguments fill the fixed and the variadic parameters, and
  nothing else. The parser thus splits every call into a dispatched part and a named part,
  and no confusion between overloads, variadic arguments and options is possible. The type
  of an option is checked after the version has been chosen.
- **Names for a function that takes a `Table`.** If no version accepts the positional
  arguments alone, the named arguments are gathered in a `Table`, passed as the last
  argument. Native functions receive their options in this way.
- **Construction** is the exception: the arguments of `init` can all be given by name
  (§12, Classes).
- `ref` is a uniform property of a generic (§7). It plays no part in the selection.
- **`local`, nested and anonymous functions are not dispatched**: they are values held by
  a variable. The types of their parameters are checked at each call by the same rule as
  dispatch.
- **Named functions are first-class values.** `var f = increment` holds the generic, not
  one of its versions: the call is dispatched at the call site, so that references and
  options reach the selected version, and versions added later are seen.
- **Operators are not dispatched.** The opcodes of `+`, `==`, `<`, `x[i]`, … handle the
  built-in types and raise an error for the others; `x[i]` on an instance calls its
  methods `get_item` and `set_item`. The parser accepts `function +(a as T, b as T)`, but
  no operator calls such a function (§15).

## 7. Value Semantics, `ref`, and Casting

**Value types** (String, List, Table, Set, Array, instances of a `class`, …) are heap
cells with value semantics: an assignment or the passing of an argument increments a
reference count; a mutation checks uniqueness and clones the value if it is shared. This
holds at every depth: `a[i][j] = v` and `t["k"].f = v` modify the container held by the
variable, and leave the other holders of `a`, of `a[i]` or of `t` unchanged. The store is
made in place when the path is the only owner of each container (architecture §10.3).

**Equality** compares values by content: numbers by value (`2 == 2.0`), lists, tables,
sets and arrays by their elements, and instances of a value class field by field, within
the same class. Reference types are equal only to themselves. Values nested more than 1000
levels deep cannot be compared nor converted to text: both are an error, rather than a
wrong result or an overflow of the C++ stack.

**First-class references.** `ref` is a property of the **parameter**, not of the call:
`trim(s)`, not `trim(ref s)`. A reference is a heap-allocated, reference-counted **box**
that stands for the value it holds; the model is that of PHP 7 (`zend_reference`). The
full specification is in [references.md](references.md). In brief:

- **Uniformity.** All the versions of a function must agree on the positions that are
  `ref`, so that `ref` is not a dimension of dispatch. `init` is the exception: its
  versions only have to agree within one class.
- **Promotion at the source.** The variable, element or field given as argument is
  replaced by a box that the caller and the callee share, so that a mutation reaches the
  caller without any copy back. A box that nothing else refers to collapses into a plain
  value.
- **Lvalues only.** A variable, an element of a List, a value of a Table and a field can
  be passed by reference. Another expression is refused in a direct call, and passed by
  value in an indirect one, whose callee is only known at run time. The elements of an
  Array (raw doubles), the members of a Set, the keys of a Table and the characters of a
  String have no reference.
- `ref` is only meaningful for value types, and is refused on a parameter whose declared
  type is a reference class, for which it would have no effect.
- A `const` cannot be passed to a `ref` parameter.
- Most mutations in place need no `ref`: compound assignment (`s &= ".txt"`), indexed
  assignment (`a[i] = 0`) and assignment to a slice (`a[1:3] = 0`) are lowered to
  copy-on-write stores.

**Casting.** `cast x as T` is a checked downcast that preserves the value: it returns `x`
if it is a `T`, and raises an error otherwise, `null` included. It converts nothing.
Conversions are functions: `to_int`, `to_float`, `to_string`. It lowers to a call of the
generic `cast(x, T)`, dispatched on the class object `T`; `cast` is a reserved word, so a
script cannot add a version.

## 8. Strings

- UTF-8 storage, and **indexing by grapheme cluster** (UAX #29), 1-based. A character is
  one that a reader would count as such: an IPA symbol and its diacritics form one
  character, whatever the number of code points. Phoneticians expect this of `s[i]`,
  `len(s)` and the positions that `find` returns. A code-point and byte-level API exists
  in C++ only.
- A lazy index (the byte offset of every 32nd grapheme) is built on the first random
  access, so that sequential scans never pay for it.
- Texts are compared byte by byte, which is the order of the code points. There is no
  Unicode normalization: a composed and a decomposed "é" are different texts of one
  character each.
- **Searching functions work on the text as it is written.** `split`, `count`, `replace`
  and `contains` match bytes, so that `split("a\r\nb", "\n")` divides the text although
  `\r\n` is one grapheme, and `join(split(s, sep), sep)` is `s`. Only positions are
  counted in characters.
- `s[a:b]` refuses a position outside the text, whereas `slice(s, a, b)` ignores the part
  of the range that is outside.
- Strings cannot be modified through an index: a character is not a storage slot.
- Grapheme boundaries, case mappings and the characters of identifiers come from the
  Unicode tables that `tools/unicode` generates.

## 9. The Array Type

The numeric workhorse, designed for signal processing:

- A **view** (rank, dimensions, strides, offset) and a separate reference-counted
  **buffer**: a slice is a view that shares the buffer, without a copy.
- **Column-major** layout, which matches the mental model of MATLAB and Praat, and the
  conventions of LAPACK, Eigen and FFTW.
- The elements are `double`s. Each additional type would multiply the overloads and the
  kernels.
- Literals: `@[1, 2, 3]` has one dimension, and `@[1, 2; 3, 4]` two (`;` separates the
  rows). Integers are converted to Float. `Array(list)` converts a list of numbers or of
  rows.
- `+ - * / ^` work element by element between two arrays of the same shape, or an array
  and a number. The functions of the math library (`sqrt`, `log`, …) have a version for
  arrays. `==` compares two whole arrays. The ordered comparisons, `div`, `mod`, the unary
  minus and logical masks are not defined on arrays.
- The kernels of these operators are C++ functions that the internal thread pool runs in
  parallel above a size threshold. Results do not depend on the number of threads.
- **1-based indexing is a boundary concern:** the opcodes convert indices, and everything
  below them is 0-based.
- Slices are **inclusive on both ends** (`a[1:n]` has n elements). Negative indices count
  from the end (`-1` is the last element).
- A slice can be assigned a number, which fills it, or an array of exactly the same shape.

## 10. Interpreter Architecture

- **Register-based bytecode** in the style of Lua: fixed 32-bit instructions, 8-bit
  opcode, contiguous register frames on a contiguous stack.
- Switch dispatch. The body of each opcode is self-contained.
- Shallow compiler pipeline: parse → AST → a single lowering pass with register allocation
  for locals and opcode specialization. There is no intermediate representation and no
  optimizer: the performance comes from the representation of values, the caches of
  dispatch and the array kernels.
- Notable lowerings:
  - `&` and string interpolation compile to one `CONCAT` over a range of registers (one
    buffer, no intermediate strings).
  - `for i = a to b [step s]` compiles to two counted-loop opcodes.
  - Stores through a module variable, a captured variable, a `ref`, a field or another
    container are made in place when that path is the only owner (`INPLACE`).

## 11. Scopes, Modules, and Execution Surfaces

### Storage tiers

The syntax of a declaration and the storage of a binding are independent. There are three
storage tiers:

- **Function locals.** `var` and `const` inside a function declare lexically scoped
  variables that live in registers.
- **Module bindings.** Every script file is a **module** with a namespace. `var`, `const`,
  `function` and `class` at the top level declare module bindings, including when the
  declaration of a variable is inside a loop or a condition of the top level. They are
  **public by default**, so that a plain analysis script can be imported as a library
  without any ceremony. The modifier `local` makes a top-level binding private.
- **Globals.** One namespace per session, declared in scripts with `global var` or
  `global const` (at the top level only) and by the host application with
  `Runtime::add_global` (the object `phon`, the current selection, …).

```
local var cache = {}          # private to the module
var threshold = 0.025         # public (default)
global var session_dir = ""   # visible in all the scripts of the session
```

### Name resolution

**Assignment never declares; it resolves.** The search order is: innermost lexical scope →
enclosing functions → module → names imported with `for` → globals → built-in and
registered classes → functions → predefined constants. An assignment or a read that
resolves to nothing is a compile error. Consequences:

- No `global` or `nonlocal` statement is needed inside a function: `total += x` resolves
  outward to the module binding.
- A misspelled name is an error before the script starts.
- Module bindings are accessed **by slot**: the names are only looked up at compile time,
  and the index of a slot never changes.

**A variable exists once its first value has been calculated.** In `var label = label &
"!"`, inside a function or a block, the second `label` is the variable that the new one is
about to hide. The same rule applies to the variables of conditions, and to the default
value of an option, which can use the parameters and the options that precede it. A
function stored in a variable is the exception (`var fact = function(n) … fact(n - 1) …
end`): its body runs later, so the name is in scope. Module variables exist from the start
of the script, and hold `null` until their declaration is executed.

**Constants.** A `const` is never bound again, whether it is local, captured, imported or
global, and cannot be passed by reference. The value itself is not immutable:
`VOWELS[1] = "e"` is allowed.

**Predefined constants.** `PI`, `E`, `nan` and `inf` cannot be declared again nor
assigned, since a script that hides one of them is wrong more often than not. They are not
reserved words: a field and a named argument of a call can have these names.

### Visibility rules of note

- **Functions are not qualified.** A public function adds a version to the generic of its
  name, which is shared by the whole session. Once a module is loaded, its public
  functions can be called without the name of the module, whatever the form of the
  `import`.
- **A `local function` is a variable of the module**, not a version of a generic: a
  private version of a shared function is not a coherent concept. It hides the public
  functions of the same name in its file.
- **`local class` makes the name private, not the type.** Public functions may return
  instances of a private class, and callers can hold them and dispatch on them.

### Imports

| Statement | Effect |
|---|---|
| `import M` | Loads `M`; `M.x` designates its public variables, constants and classes |
| `import M as A` | The same, with `A.x` |
| `import M for X, Y as Z` | Makes the chosen names available without a prefix |
| `import M for *` | The same for all the public names |
| `import M, N as A` | Several modules |

- `import` is only allowed at the top level, and is resolved at compile time. The modules
  are executed before the script that imports them, in the order of their dependencies.
- `M.x` is compiled as a direct access to the slot of `x`, not as the access to a field of
  an object. Assigning to `M.x` is an error; a name imported with `for` designates the
  variable of the module itself, and can be assigned.
- `import M` looks for `M.phon`, then `M/initialize.phon`, in the folder of the importing
  file, the folders added by the host, those of the environment variable
  `PHON_MODULE_PATH`, and finally the folders that the host added as last ones (those of
  the plugins, so that installing a plugin never changes the meaning of an existing
  `import`).
- A module is executed once per session and keeps its state. It is loaded again, as a new
  instance, if its file or that of a module it imports has changed.
- An import cycle is an error.
- The class of a module is constructed with `M.C(…)`. The default values of its fields are
  evaluated in the scope of the module that declares them (architecture §5.6).

### Two-pass top level

The top level of a module is processed in two passes. The first one collects the
declarations, so that the code can call functions that are defined later in the file, and
functions can be mutually recursive. Classes and functions are then registered, in this
order, before the statements are executed from top to bottom. Since the classes are
registered in the order of the file, a class must come after its base class and after the
classes that type its fields.

### Execution surfaces

- **Console.** A session is one persistent module; each command is a small chunk compiled
  against its namespace. In this mode only, an assignment to an unknown name declares it
  (reading an unknown name remains an error). The value of a trailing expression is the
  result of the chunk, which the console displays. Files never have this leniency
  (`Runtime::set_interactive`).
- **Script run from the editor.** Each run has a fresh namespace (`Runtime::run_scoped`):
  the functions of the previous run are retracted and its variables released, so that
  nothing stale remains. A selection is executed with the variables of the last run
  (`Runtime::run_part`).
- **Script run by the application** (the command of a plugin, `phonometrica -r`): a module
  of its own, with the modules of its context imported implicitly (`Runtime::run_file`),
  or the namespace of the session (`Runtime::do_file`).

### Registration journal (reload and unload)

The effects of a module are not confined to its namespace: it adds versions to public
functions, registers classes, and declares globals. The engine records these
registrations, and retracts those of a file when a script is run again, a module that was
edited is loaded again, or a plugin is unloaded:

- a version is removed, or replaced with the version that it had itself replaced (a
  built-in function gets its own code back);
- for a module or a plugin, the globals that its files declare are dropped, and their
  classes are *retired*: no code can name them any more.

Values that scripts still hold are not affected: a closure can still be called. One
limitation remains, as in every environment that reloads code: **the living instances of a
class that was defined again keep their old class**. `x is C` is false for the new `C`,
and the error raised when no function accepts such an object says that its class was
unloaded.

## 12. Syntax

There is no separate grammar: the parser (`compile/parser.cpp`) is a recursive-descent
parser whose functions correspond to the constructs below.

### Lexical rules

- Statements end at the end of the line, or with `;`. **A line continues if it ends with
  an operator, a comma, a colon, a period or an opening bracket**, and inside brackets.
  There is no continuation character. The body of an anonymous function written inside
  brackets is a block of statements that follows the ordinary rule. The `*` of `import M
  for *` is not an operator, and does not continue the line.
- Comments: `#` to the end of the line; `#* … *#` for blocks. A shebang line is a comment.
- Numbers: `_` separators and scientific notation are allowed; `1` is an Integer, `1.0` a
  Float.
- Identifiers follow UAX #31. Reserved words are never usable as names, even where the
  context would make them unambiguous; `get` and `set` are only special inside a field.
- Two families of strings: double quotes interpolate `{expr}` and process escapes; single
  quotes are raw (regular expressions, Windows paths). Each one has a triple-quoted form
  (`"""`, `'''`) that can span several lines. An unknown escape is an error, and a literal
  brace in double quotes is written `\{` or `\}`.

```
var path = 'C:\Corpus\s01.wav'
var n = 12
var msg = "Analyzing {path}: {n} intervals found"
var pat = '\b[aeiou]+\b'
```

### Declarations and annotations

`var` declares a variable, and `const` a binding that cannot change, which must have a
value. The scope follows the position (§11). The modifiers `local` and `global` precede
`ref`. Each declaration has a single target: there is no multiple assignment.

Types are introduced by `as`, and are always optional. They exist on parameters, options,
results and fields, where they are enforced (§5). `as` also appears in `cast … as`, `catch
… as` and `import … as`; a type is tested with `is`.

```
function analyze(name as String, count as Integer) as String
    var threshold = 0.025            # local to the function
    return "{name}: {count * threshold}"
end

const SR = 16000                     # public constant of the module
local var cache = {}                 # private variable of the module
global var session_dir = ""          # global
```

### Control flow

```
var total = 0
var count = 3

if count > 5 then
    print("many")
elsif count > 0 then
    print("some")
else
    print("none")
end

while count > 0 do
    count -= 1
end

repeat                               # the body runs at least once
    count += 1
until count == 3

for i = 1 to 10 step 2 do            # counted loop: for … = … to … [step …]
    total += i
end

for label in ["a", "", "u"] do       # iteration: for … in …
    if label == "" then
        continue
    end
    print(label)
end
```

- **Truth.** Only `false` and `null` are false. `0`, `""` and `[]` are true. `and` and
  `or` return one of their operands, and evaluate the second one only if necessary.
- **Counted loop.** The bounds are inclusive and evaluated once. `step` may be negative or
  a Float; a loop whose direction contradicts its step does not run. These are errors: a
  step of zero, a bound or a step that is `nan` (a missing value would otherwise go
  unnoticed, since no comparison with it is true), and a step too small to change the
  variable. The first value is the start as it is written; the following ones are obtained
  by adding the step.
- **Iteration.** `for x in expr` goes through a List, a Table (its values), a Set, a
  String (its characters), an Array with one dimension, or an instance that follows the
  iteration protocol. `for k, v in expr` also gives the key, or the position. The order of
  a Table and of a Set is unspecified. Iterating over an Array with two dimensions is an
  error, since rows, columns and elements are equally plausible.
- There is no Range value: evenly spaced numbers come from `linspace`, and the slice
  syntax only exists in brackets.
- **The variable of a loop is shared by all its passes**, so the functions created in the
  body see its last value. A variable declared in the body is a new one at each pass.

**Declaration in a condition.** `if var`, `elsif var` and `while var` declare a variable
and test its value. It exists in the guarded block only: neither in `else`, where it would
be `null`, nor in the following conditions. `while` evaluates the expression again before
each pass.

```
if var m = match(Regex('^([a-z]+)([0-9])$'), "a1") then
    print(get_group(m, 1), get_group(m, 2))
end

var queue = [1, 2, 3]
function take()
    return if is_empty(queue) then null else shift(queue) end
end
while var item = take() do
    print(item)
end
```

This form relies on functions that return `null` when they have nothing more to give, such
as `read_line` at the end of a file (an empty line is `""`, which is true).

**Conditional expression.** `if c then a elsif d then b else e end` is also an expression,
in which `else` is required.

**List comprehension.** `[y for v in c]`, `[y for v in c if f]` (filter: `y` is not
evaluated for a rejected item), and `[y for v in c if f else e]` (one result per item).
Two variables are allowed, `ref` is not. `[y for i = a to b step s]` goes through numbers, as the counted loop does.

```
var durations = [0.082, 0.015, 0.104]
print([d * 1000 for d in durations if d > 0.03])
print([k for k, v in {"a": 1, "b": 2} if v == 2])
```

### Functions

```
class Interval
    field xmin as Float = 0.0
    field xmax as Float = 0.0
end

function duration(i as Interval) as Float
    return i.xmax - i.xmin
end

function duration(samples as Array, rate as Number) as Float   # adds a version
    return len(samples) / rate
end

print(duration(Interval(xmin = 1.0, xmax = 1.5)))
print(duration(zeros(8000), 16000))
```

- A function without `return` returns `null`. The declared type of the result is checked
  at each `return`, after the `finally` blocks.
- **Options** are keyword-only, so dispatch stays unambiguous and calls with many
  parameters document themselves. A default value is evaluated at each call that needs it.

```
function pitch(samples as Array, floor as Number = 70, ceiling as Number = 500)
    return "{len(samples)} samples, {floor}-{ceiling} Hz"
end

print(pitch(zeros(100), ceiling = 300))    # pitch(zeros(100), 70, 300) is an error
```

- **Variadic parameter:** one trailing `name as T...` after the fixed parameters and
  before the options; the remaining arguments are gathered in a List. In a call, `xs...`
  gives the items of a List as separate arguments. Such a call passes values, and cannot
  have named arguments.

```
function log_run(tag as String, values as Object...)
    print("[" & tag & "]", values...)
end

log_run("f0", 120, 135)
```

- **Anonymous functions:** the full form `function(x) return x ^ 2 end`, and the arrow for
  one parameter and a single expression: `x -> x * 2`. They capture variables, not values.
- **Named functions inside a function** are local variables.
- **No dot-call sugar.** `play(snd)`, never `snd.play()`: no argument has a privileged
  place.
- **Parameters by reference.** The `ref` is in the signature only. The name and the
  documentation of a function must make it clear that it modifies its argument.

```
function normalize(ref x as Array)
    x /= max(abs(x))
end

var samples = @[0.1, -0.5, 0.25]
normalize(samples)                   # the variable is modified
print(samples)
```

### Classes

The body of a class contains **fields and a closed set of methods**. General behavior
lives in functions: any method name outside the set is an error, whose message suggests an
ordinary function.

| Method | Called by |
|---|---|
| `init(…)` | `C(…)` |
| `to_string()` | `print`, `&`, interpolation, `to_string(x)` |
| `get_item(i, …)` | `x[i, …]` |
| `set_item(i, …, value)` | `x[i, …] = value` |
| `iterate()` | `for … in x` |
| `next()` | `for … in x`, once for each item |

**A `method` is an ordinary version of a generic function** whose first parameter is
`this`. There is no second dispatch mechanism: overriding is specificity, and constructors
are inherited because a version for the base class applies to an instance of the derived
class.

```
class Interval                       # value class (default)
    field xmin as Number = 0
    field xmax as Number = 0
    field text as String

    method init(xmin as Number, xmax as Number, text as String)
        this.xmin = xmin
        this.xmax = xmax
        this.text = text
    end

    method to_string()
        return "[{this.xmin}, {this.xmax}] {this.text}"
    end
end

ref class Tier                       # reference class: identity semantics
    field name as String
    field intervals = []
end

class Word is Interval               # single inheritance
    field frequency as Number = null
end

var w = Word(0, 0.5, "chat")         # the init of Interval
print(w, w.frequency, w is Interval)
```

- **Fields.** The type and the default value are optional. A field without default value
  starts with the empty value of its type if this is a basic type (`false`, `0`, `0.0`,
  `""`, `[]`, `{}`, an empty `Set` or `Array`), and with `null` otherwise. The default
  value is evaluated for each new instance, in the scope of the module that declares the
  class; it may not use `this`. A typed field checks every store and does not convert:
  `field f1 as Float = 0` is an error when an instance is created, since `0` is an
  Integer. `Number` accepts both.
- **Construction.** `C(…)` makes an instance, applies the default values from the base
  class to the derived one, then calls the version of `init` that applies. The names of
  the arguments are those of the parameters of `init`. For a class that neither declares
  nor inherits an `init`, they are those of the fields: `Vowel(label = "i", f1 = 280)`.
- **Results.** `init` and `set_item` cannot return a value: they implicitly return `this`,
  which is how the modified instance of a value class reaches its variable. `to_string`
  must return a `String`.
- An instance has no other field than those of its class, and the period only gives access
  to fields.
- **Modifiers** have a fixed order: `local ref class`.
- The names of classes, functions and types share one convention: `Query(…)`, a function
  named after a type, makes a value and has no side effect, whereas `create_query(…)` also
  adds its result to the project, the disk or the screen. `C(…)` for a built-in or
  registered class calls the function of this name, if there is one.
- **Properties of built-in types:** a property that takes no argument and requires no work
  is a read-only field (`m.group_count`), one that takes an argument or computes is a
  function with `get_`. The core value types have no fields and keep functions with a bare
  noun (`len`, `keys`), since a period after a Table reads a key.

#### Field accessors (`get` / `set`)

A field may have a `get` block, a `set` block, or both, which intercept the reads and the
writes of the field.

```
class Circle
    field radius as Number = 1

    field area as Number             # read-only: no setter
        get
            return this.radius ^ 2 * PI
        end
    end

    field diameter as Number         # computed
        get
            return this.radius * 2
        end
        set(v as Number)
            this.radius = v / 2
        end
    end

    field count as Integer = 0       # validated storage
        set(v as Integer)
            assert(v >= 0, "count must not be negative")
            this.count = v           # the slot itself
        end
    end
end

var c = Circle()
c.diameter = 6
print(c.radius, c.area)
```

- **Recursion.** Inside the accessors of a field, `this.<the same field>` is the storage
  slot.
- Writing to a field that has a getter and no setter is an error. A field that has a
  setter and no getter reads its slot.
- Every field has a slot, even if it is purely computed.
- Accessors are inherited.
- The default value of a field is stored without calling the setter.

#### Private fields (`local field`)

A `local field` can only be reached through `this`, in the methods and accessors of the
class and of the classes derived from it. Anywhere else, reading or writing it, naming it
in a construction or taking a reference to it is an error. It cannot have accessors.

```
ref class Counter
    local field n = 0

    field value as Integer
        get
            return this.n
        end
    end

    method next()
        this.n += 1
        return if this.n <= 3 then this.n else null end
    end
end

for i in Counter() do
    print(i)
end
```

### Iteration protocol

The built-in collections are iterated by the interpreter itself, without an iterator
object nor a call. For an instance:

- If its class has a method `iterate`, the loop goes through the result of `iterate()`,
  which is a collection or an iterator. Returning a collection stored in a field is the
  usual case, and the loop then runs at the speed of a built-in loop.
- Otherwise, the instance must be an **iterator**: an object whose method `next` returns
  the next item, or `null` at the end. An item can therefore not be `null`. `next` is
  called when an item is needed, so that a loop left with `break` does not compute the
  others.
- The class of an iterator must be a `ref class`, because `next` changes the state of the
  object, and a value class would lose the change at each call.
- With two variables, the first one counts the items of an iterator from 1.

```
class Recording
    field labels = []

    method iterate()
        return this.labels
    end
end

for i, label in Recording(labels = ["a", "u"]) do
    print(i, label)
end
```

**Iteration by reference.** The value can be taken by reference, and writes then reach the
collection:

```
var samples = [1, 2, 3]
for ref sample in samples do
    sample *= 2
end

var table = {"a": 0.12, "i": 0.08}
for key, ref value in table do
    value = value * 1000
end
print(samples, table["a"])
```

`ref` only applies to the value, never to the key or the position. The collection is a
List or the values of a Table, and must be reachable for writing (a variable, a field, an
element). The loop works on a copy of its own, which replaces the collection when the loop
ends, including with `break` and `return`. If an error interrupts the loop, the collection
is unchanged. Inside the loop, the name of the collection gives its previous content.

### Operators

| Operator | Meaning |
|---|---|
| `+ - * /` | Arithmetic; `/` always gives a Float |
| `^` | Exponentiation (right-associative); always gives a Float |
| `div`, `mod` | Integer division, remainder |
| `== != < <= > >=` | Comparison; only numbers and texts are ordered |
| `and or not` | Logic (keywords) |
| `&` | Concatenation **with conversion to text** of the operands |
| `+` (lists) | Concatenation of two lists |
| `:`, `step` | Slices, in brackets only (`a[2:5]`, `a[1:9 step 2]`, `m[:, 3]`) |
| `is` | Type test |
| `cast … as` | Checked downcast |
| `+= -= *= /= &=` | Compound assignment |
| `->` | Anonymous function |

Precedence, from the lowest to the highest: `or`, `and`, `not`, comparisons and `is`, `&`,
`+ -`, `* / div mod`, unary `+ -`, `^`, then calls, indices and fields. Hence `-2 ^ 2` is
−4, and `"total: " & n + 1` joins the text and `n + 1`.

Principles:

- **`&` is the only operator that converts.** It stringifies its operands like `print` and
  interpolation, so that a class takes part in it with its method `to_string`.
- `+` never converts: `"3" + 1` is a type error, and so is `"a" + "b"`.
- No `+` on tables; merging needs an explicit policy for the keys that collide.
- No bitwise operators.
- **Evaluation order.** Operands, arguments and elements are evaluated from left to right,
  and each one keeps the value that it had when it was evaluated: in `x + f()`, the sum
  uses the value of `x` before the call, even if `f` modifies `x`.
- **Order of a store.** `t[i][j] = f()` evaluates the indices from left to right, then the
  value, and only then reads the containers and stores. Nothing can run between the read
  and the store, so that the stores made by `f` in `t` are kept (a recursive function that
  fills a memo table relies on it). A compound assignment reads the element first, then
  evaluates the value, and evaluates the indices once.
- `a or b` gives a default value for a result that may be `null`.

### Indexing and slicing

Indices are 1-based, slices include both ends, and negative indices count from the end.
The slice colon is **only legal inside brackets**. The stride uses `step`, the same word
as the counted loop. The three-part colon is deliberately rejected: MATLAB reads `1:2:100`
as from:step:to and NumPy reads `1:100:2` as start:stop:step, so a bare three-part form
would guarantee silent errors in this audience.

```
var a = @[1, 2, 3, 4, 5, 6]
print(a[2], a[2:5], a[-3:-1], a[3:])
a[1:5 step 2] = 0                    # assignment with a stride
print(a, a[6:1 step -1])

var m = @[1, 2; 3, 4]
print(m[:, 2], m[2, 1])              # bare colon: everything along the dimension
m[:, 1] = @[10, 30]
m[2, 2] += 0.5
print(m)
```

- An index outside a List, a String or an Array is an error.
- A slice of a List or of a String is a new value; a slice of an Array is a view.
- Assigning a list to a slice of a List requires the same length; any other value fills
  the slice.

Table literals use `:` inside braces; a literal with values only is a Set. `{}` is an
empty Table, and `Set()` an empty Set.

```
var codes = {"vowel": 1, "consonant": 2}
codes["glide"] = 3
codes.liquid = 4                     # same as codes["liquid"] = 4
print(codes.vowel, contains(codes, "stop"), get(codes, "stop", 0))

var seen = {"a", "i", "a"}
print(len(seen), contains(seen, "i"))
```

- **`t.name` is `t["name"]`**, so a Table has no fields. A function held by a key is
  called with `t.name(…)`.
- **Reading a missing key is an error**, so that a misspelled key does not go unnoticed.
  Use `contains(t, key)` or `get(t, key, default)`.
- Keys are compared by value for numbers and texts (`2` and `2.0` are the same key), and
  by identity for lists, tables and instances.

### Printing

`print` is an ordinary function with any number of arguments, separated by a space and
followed by a new line. Its output goes through a sink that the host can replace.

```
print("F1", 280, [1, 2])
```

### Error handling

Errors derive from the class `Error`, which has the fields `message`, `trace` (the calls
as a text) and `frames` (the same as a list of tables). A clause `catch e as T` catches
the instances of `T` and of its subclasses; the variable and the type are optional.

```
class LabelError is Error
    field label = ""
end

function check(label as String)
    if is_empty(label) then
        throw LabelError(message = "empty label", label = label)
    end
end

try
    check("")
catch e as LabelError
    print("label error: {e.message}")
catch e
    throw e
finally
    print("done")
end
```

- `throw` only accepts an `Error`. Throwing a caught error again with `throw e` preserves
  its trace, which is captured when the error is first raised, so no separate `rethrow` is
  needed.
- The errors raised by the engine are direct instances of `Error`, and their message
  starts with their category (`[Type error] …`).
- `finally` is executed however the `try` is left, including by `return`, `break` and
  `continue`, and by an error raised in a `catch` clause. Its block belongs to the scope
  that contains the `try`.
- **`return`, `break` and `continue` cannot leave a `finally` block.** In Java or Python,
  they would silently replace an error that is on its way.
- `exit(code)` ends the script, and cannot be caught.

### Debug statements

`debug <statement>` and `debug … end` mark code that is only compiled when the script is
run with the debugger (`Runtime::set_debug`), and is ignored otherwise. This is inclusion
at compile time, not a condition: the code costs nothing when it is left out. A `debug`
block opens no scope, so that a variable declared in one can be used in the next. The word
`option` is reserved and has no use.

```
debug print("only with the debugger")
```

### Concurrency surface

`spawn f(…)` starts a call in a new thread, and is an expression whose value is the handle
of the thread. `wait(t)` returns the result of the function, or raises the error that
ended it. Channels are ordinary values, and `send` and `receive` ordinary functions.

```
function worker(jobs, out)
    while var job = receive(jobs) do
        send(out, job ^ 2)
    end
    return "done"
end

var jobs = Channel()
var out = Channel()
var t = spawn worker(jobs, out)

for i = 1 to 3 do
    send(jobs, i)                    # values are copied; frozen ones are shared
end
send(jobs, null)
print(wait(t), receive(out), receive(out), receive(out))

print(parallel_map([1, 2, 3], x -> x * 10))
```

- `spawn` takes a public function, which captures nothing; `parallel_map` also accepts an
  anonymous function that captures nothing.
- Instances of a `ref class`, files, documents and functions cannot be sent. A Channel
  can.
- A thread works on a copy of the module variables that it uses. Modifying one of them in
  the thread is an error, since the change would be lost.
- The output of a thread is displayed by the thread of the session. An error that no
  `wait` can raise is displayed too.
- The threads of a script are joined when the session ends.

## 13. Sample Program

```
class Token
    field vowel as String
    field f1 as Number = nan
end

function mean_f1(tokens as List, vowel as String) as Number
    var values = [t.f1 for t in tokens if t.vowel == vowel and not is_nan(t.f1)]
    return if is_empty(values) then nan else mean(Array(values)) end
end

function parse_token(line as String)
    var fields = split(line, ",")
    var f1 = trim_text(fields[2])
    return Token(vowel = fields[1], f1 = if f1 == "" then nan else to_float(f1) end)
end

function trim_text(text as String)
    trim(text)                       # modifies the parameter, not the variable of the caller
    return text
end

var lines = ["i, 280", "a, 750", "a, 710", "i,", "u, 310"]
var tokens = [parse_token(line) for line in lines]

var tasks = {}
for vowel in {"a", "i", "u"} do
    tasks[vowel] = spawn mean_f1(tokens, vowel)
end

var vowels = keys(tasks)
sort(vowels)
for vowel in vowels do
    print("{vowel}: {wait(tasks[vowel])} Hz")
end
```

## 14. Design Principles (Recap)

- One meaning per construct: `as` declares a type, `is` tests one, `&` stringifies and
  joins, `+` combines like with like, `ref` marks a parameter that the function modifies.
- Verb-first, uniform call syntax; no privileged first argument.
- Value semantics by default; identity (`ref class`) is opt-in.
- Declaration is always explicit; an assignment never declares (the exception of the
  console never applies to files).
- What is written is enforced: no annotation, modifier or option is accepted and ignored.
- An error instead of a silent wrong result: missing keys, `nan` bounds, overflow, writes
  that would be lost.
- Loosening a rule later is compatible; tightening it breaks scripts. Start strict.

## 15. Open Items

- **Operators on the classes of a script.** `function +(a as T, b as T)` is parsed and
  registered, but the opcodes never call it. Either the slow path of the operators must
  dispatch to it, or the parser must refuse it.
- **Masks.** Comparisons of arrays element by element and logical indexing (`x[x > 0]`) do
  not exist; a comprehension or a loop replaces them.
- **Complex arrays**, and element types other than `double`.
- **Range values.** `..` is unused, so that a Range type can be added compatibly.
- **Splat.** `f(xs..., option = v)` and the forwarding of named options as a whole are
  refused.
- **Ambiguity of empty variadic calls.** Two functions whose only parameters are variadic,
  with unrelated types, both apply to a call without arguments; the definition is accepted
  and one of them is chosen.
- **Subclasses of `Error`** for the categories of the errors of the engine.
