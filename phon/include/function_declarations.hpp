#include <vector>
#include <utility>
#include <QString>

static std::vector<std::pair<const char*, std::vector<QString>>> function_declarations = {

	// ── Core builtins ───────────────────────────────────────────
	{ "print",  {
		"print(arg1, arg2, ...)\nPrints its arguments (separated by a space) to the console, followed by a new line."
	}},
	{ "len",  {
		"len(list as List)\nReturns the number of elements in the list.\002",
		"len(string as String)\nReturns the number of characters in the string.\001\002",
		"len(table as Table)\nReturns the number of key/value pairs in the table.\001\002",
		"len(set as Set)\nReturns the number of elements in the set.\001\002",
		"len(array as Array)\nReturns the number of values in the array.\001"
	}},
	{ "to_string",  {
		"to_string(object as Object)\nReturns a string representation of `object`.\002",
		"to_string(x as Number, ndigits as Integer)\nReturns `x` with `ndigits` digits after the decimal point, rounded.\001"
	}},
	{ "to_int",  {
		"to_int(string as String)\nParses `string` as an integer; raises an error if it is not a valid integer.\002",
		"to_int(x as Number)\nReturns `x` without its decimals (2.7 gives 2, and -2.7 gives -2).\001"
	}},
	{ "to_float",  {
		"to_float(string as String)\nParses `string` as a floating-point number; raises an error if it is not a valid number.\002",
		"to_float(x as Number)\nReturns `x` as a floating-point number.\001"
	}},
	{ "cast",  {
		"cast value as Type\nReturns `value` if it is of type `Type`, and raises an error otherwise. Nothing is converted."
	}},
	{ "assert",  {
		"assert(condition as Boolean)\nRaises an error if `condition` is false or null.\002",
		"assert(condition as Boolean, message as String)\nRaises an error with `message` if `condition` is false or null.\001"
	}},
	{ "freeze",  {
		"freeze(object as Object)\nReturns a string or an array that threads can share without copying it."
	}},
	{ "collect_garbage",  {
		"collect_garbage()\nForces a garbage-collection pass over cyclic references."
	}},

	// ── Concurrency ─────────────────────────────────────────────
	{ "Channel",  {
		"Channel()\nCreates a channel of unlimited capacity, for communication between threads started with `spawn`.\002",
		"Channel(capacity as Integer)\nCreates a channel that contains at most `capacity` values: `send` waits while it is full.\001"
	}},
	{ "send",  {
		"send(channel as Channel, value as Object)\nSends `value` on the channel, blocking if the channel is full."
	}},
	{ "receive",  {
		"receive(channel as Channel)\nReceives the next value from the channel, blocking until one is available."
	}},
	{ "wait",  {
		"wait(thread as Thread)\nWaits until a thread started with `spawn` has ended, and returns the result of its function. Raises an error if the thread ended with one."
	}},
	{ "parallel_map",  {
		"parallel_map(items as List, fn as Function)\nApplies `fn` to each element of `items` in parallel and returns the list of results."
	}},

	// ── JSON ────────────────────────────────────────────────────
	{ "to_json",  {
		"to_json(value as Object)\nSerializes `value` (lists, tables, strings, numbers, booleans, null) as a JSON string.\002",
		"to_json(value as Object, options as Table)\nAs above, pretty-printed with option \"indent\" (spaces per level).\001"
	}},
	{ "from_json",  {
		"from_json(text as String)\nParses the JSON string `text` and returns the corresponding value. Never evaluates code."
	}},

	// ── Math functions ──────────────────────────────────────────
	{ "abs",  {
		"abs(x as Number)\nReturns the absolute value of `x`.\002",
		"abs(x as Array)\nReturns a copy of the array in which `abs` has been applied to each element.\001"
	}},
	{ "acos",  {
		"acos(x as Number)\nReturns the arccosine of `x`."
	}},
	{ "asin",  {
		"asin(x as Number)\nReturns the arcsine of `x`."
	}},
	{ "atan",  {
		"atan(x as Number)\nReturns the arctangent of `x`."
	}},
	{ "atan2",  {
		"atan2(y as Number, x as Number)\nReturns the four-quadrant inverse tangent of `y` and `x`."
	}},
	{ "ceil",  {
		"ceil(x as Number)\nReturns the smallest integer no smaller than `x`.\002",
		"ceil(x as Array)\nReturns a copy of the array in which `ceil` has been applied to each element.\001"
	}},
	{ "cos",  {
		"cos(x as Number)\nReturns the cosine of `x`.\002",
		"cos(x as Array)\nReturns a copy of the array in which `cos` has been applied to each element.\001"
	}},
	{ "exp",  {
		"exp(x as Number)\nReturns the exponential of `x`.\002",
		"exp(x as Array)\nReturns a copy of the array in which `exp` has been applied to each element.\001"
	}},
	{ "floor",  {
		"floor(x as Number)\nReturns the largest integer that is no larger than `x`.\002",
		"floor(x as Array)\nReturns a copy of the array in which `floor` has been applied to each element.\001"
	}},
	{ "log",  {
		"log(x as Number)\nReturns the natural logarithm of `x`.\002",
		"log(x as Array)\nReturns a copy of the array in which `log` has been applied to each element.\001"
	}},
	{ "log2",  {
		"log2(x as Number)\nReturns the logarithm of `x` in base 2."
	}},
	{ "log10",  {
		"log10(x as Number)\nReturns the logarithm of `x` in base 10."
	}},
	{ "max",  {
		"max(x as Number, y as Number)\nReturns the larger value between `x` and `y`.\002",
		"max(x as Array)\nReturns the maximum value in the array (raises an error on an empty array).\001"
	}},
	{ "min",  {
		"min(x as Number, y as Number)\nReturns the smaller value between `x` and `y`.\002",
		"min(x as Array)\nReturns the minimum value in the array (raises an error on an empty array).\001"
	}},
	{ "random",  {
		"random()\nReturns a pseudo-random value in the interval [0, 1[ according to a uniform distribution."
	}},
	{ "round",  {
		"round(x as Number)\nRounds `x` to the nearest integer.\002",
		"round(x as Number, n as Integer)\nRounds `x` to `n` decimal places.\001"
	}},
	{ "sin",  {
		"sin(x as Number)\nReturns the sine of `x`.\002",
		"sin(x as Array)\nReturns a copy of the array in which `sin` has been applied to each element.\001"
	}},
	{ "sqrt",  {
		"sqrt(x as Number)\nReturns the square root of `x`.\002",
		"sqrt(x as Array)\nReturns a copy of the array in which `sqrt` has been applied to each element.\001"
	}},
	{ "tan",  {
		"tan(x as Number)\nReturns the tangent of `x`."
	}},

	// ── Array creation & inspection ─────────────────────────────
	{ "Array",  {
		"Array(list as List)\nCreates an array from a list of numbers (`null` gives a missing value), or from a list of rows."
	}},
	{ "zeros",  {
		"zeros(n as Integer)\nCreates a one-dimensional array of size `n` filled with zeros.\002",
		"zeros(nrow as Integer, ncol as Integer)\nCreates a two-dimensional array of size `nrow` x `ncol` filled with zeros.\001"
	}},
	{ "ones",  {
		"ones(n as Integer)\nCreates a one-dimensional array of size `n` filled with ones.\002",
		"ones(nrow as Integer, ncol as Integer)\nCreates a two-dimensional array of size `nrow` x `ncol` filled with ones.\001"
	}},
	{ "nrow",  {
		"nrow(x as Array)\nReturns the number of rows in the array."
	}},
	{ "ncol",  {
		"ncol(x as Array)\nReturns the number of columns in the array (1 for a one-dimensional array)."
	}},
	{ "ndim",  {
		"ndim(x as Array)\nReturns the number of dimensions of the array."
	}},
	{ "sum",  {
		"sum(x as Array)\nReturns the sum of the elements in the array `x`.\002",
		"sum(x as Array, dim as Integer)\nReturns the sums along dimension `dim` (1 = columns, 2 = rows).\001"
	}},
	{ "mean",  {
		"mean(x as Array)\nReturns the mean of the array `x`.\002",
		"mean(x as Array, dim as Integer)\nReturns the means along dimension `dim` (1 = columns, 2 = rows).\001"
	}},
	{ "std",  {
		"std(x as Array)\nReturns the standard deviation of the array `x`.\002",
		"std(x as Array, dim as Integer)\nReturns the standard deviations along dimension `dim`.\001"
	}},
	{ "median",  {
		"median(x as Array)\nReturns the median of `x` (missing values left out)."
	}},
	{ "quantile",  {
		"quantile(x as Array, p as Number)\nReturns the quantile p of `x` (R's type 7; missing values left out).\002",
		"quantile(x as Array, p as Array)\nReturns the quantiles of `x` at each p.\001"
	}},
	{ "count_values",  {
		"count_values(values as List)\nReturns a Table from each distinct value to the number of times it occurs."
	}},
	{ "t_test",  {
		"t_test(x as Array [, options as Table])\nOne-sample t test (option mu); returns t, df, p, estimate.\002",
		"t_test(x as Array, y as Array [, options as Table])\nWelch (default), Student (equal_variance) or paired t test; option alternative.\001"
	}},
	{ "chi_square",  {
		"chi_square(table as List)\nPearson's chi-squared test on a contingency table (no continuity correction); returns chi2, df, p."
	}},
	{ "correlation",  {
		"correlation(x as Array, y as Array)\nPearson's r and its t test; returns r, t, df, p."
	}},
	{ "variance",  {
		"variance(x as Array)\nReturns the sample variance of the array `x`."
	}},

	// ── String functions ────────────────────────────────────────
	{ "contains",  {
		"contains(table as Table, key as Object)\nReturns `true` if there is an element in the table whose key is equal to `key`, and `false` otherwise.\002",
		"contains(list as List, item as Object)\nReturns `true` if `item` is in the list and `false` otherwise.\001\002",
		"contains(string as String, substring as String)\nReturns `true` if `string` contains `substring`, and `false` otherwise.\001\002",
		"contains(set as Set, item as Object)\nReturns `true` if `item` is in the set.\001"
	}},
	{ "starts_with",  {
		"starts_with(string as String, prefix as String)\nReturns true if the string starts with `prefix`, and `false` otherwise."
	}},
	{ "ends_with",  {
		"ends_with(string as String, suffix as String)\nReturns true if the string ends with `suffix`, and `false` otherwise."
	}},
	{ "find",  {
		"find(list as List, item as Object)\nReturns the index of `item` in the list, or 0 if it is not found.\002",
		"find(list as List, item as Object, pos as Integer)\nReturns the index of `item` in the list, starting the search at index `pos`.\001\002",
		"find(string as String, substring as String)\nReturns the start position of `substring` in `string`, or 0 if it is not found.\001\002",
		"find(string as String, substring as String, pos as Integer)\nReturns the start position of `substring` in `string`, starting at `pos`.\001"
	}},
	{ "find_back",  {
		"find_back(list as List, item as Object)\nReturns the index of `item` in the list, starting the search from the end."
	}},
	{ "left",  {
		"left(string as String, n as Integer)\nGet the substring corresponding to the `n` first characters of the string.\002",
		"left(list as List, n as Integer)\nReturns a new list containing the `n` first elements of the list.\001"
	}},
	{ "right",  {
		"right(string as String, n as Integer)\nGet the substring corresponding to the `n` last characters of the string.\002",
		"right(list as List, n as Integer)\nReturns a new list containing the `n` last elements of the list.\001"
	}},
	{ "slice",  {
		"slice(string as String, from as Integer)\nReturns the substring starting at index `from` until the end of the string.\002",
		"slice(string as String, from as Integer, to as Integer)\nReturns the substring starting at index `from` and ending at index `to` (inclusive).\001"
	}},
	{ "count",  {
		"count(string as String, substring as String)\nReturns the number of times `substring` appears in `string`."
	}},
	{ "to_upper",  {
		"to_upper(string as String)\nReturns a copy of the string where each character has been converted to upper case."
	}},
	{ "to_lower",  {
		"to_lower(string as String)\nReturns a copy of the string where each character has been converted to lower case."
	}},
	{ "char",  {
		"char(string as String, pos as Integer)\nGet character at position `pos`."
	}},
	{ "split",  {
		"split(string as String, delim as String)\nReturns a List of strings which have been split at each occurrence of the substring `delim`.\002",
		"split(string as String, re as Regex)\nReturns the pieces of the string between the matches of `re` (empty pieces kept).\001"
	}},
	{ "append",  {
		"append(ref list as List, item as Object)\nInserts `item` at the end of `list`.\002",
		"append(ref string as String, suffix as String)\nInserts `suffix` at the end of `string`.\001"
	}},
	{ "prepend",  {
		"prepend(ref list as List, item as Object)\nInserts `item` at the beginning of the list.\002",
		"prepend(ref string as String, prefix as String)\nInserts `prefix` at the beginning of `string`.\001"
	}},
	{ "insert",  {
		"insert(ref list as List, pos as Integer, item as Object)\nInserts the element `item` at index `pos`.\002",
		"insert(ref set as Set, item as Object)\nAdds `item` to the set, unless it is already present.\001"
	}},
	{ "trim",  {
		"trim(ref string as String)\nRemoves whitespace characters at both ends of the string (in place)."
	}},
	{ "ltrim",  {
		"ltrim(ref string as String)\nRemoves whitespace characters at the left end of the string (in place)."
	}},
	{ "rtrim",  {
		"rtrim(ref string as String)\nRemoves whitespace characters at the right end of the string (in place)."
	}},
	{ "remove",  {
		"remove(ref table as Table, key as Object)\nRemoves the element whose key is equal to `key`.\002",
		"remove(ref list as List, item as Object)\nRemoves all the elements in the list that are equal to `item`.\001\002",
		"remove(ref string as String, sub as String)\nRemoves all (non-overlapping) instances of the substring `sub`.\001\002",
		"remove(ref set as Set, item as Object)\nRemoves `item` from the set, if it is present.\001"
	}},
	{ "remove_first",  {
		"remove_first(ref list as List, item as Object)\nRemoves the first element in the list that is equal to `item`."
	}},
	{ "remove_last",  {
		"remove_last(ref list as List, item as Object)\nRemoves the last element in the list that is equal to `item`."
	}},
	{ "remove_at",  {
		"remove_at(ref list as List, pos as Integer)\nRemoves the element at index `pos`."
	}},
	{ "replace",  {
		"replace(ref string as String, old as String, new as String)\nReplaces all (non-overlapping) instances of the substring `old` by `new` (in place).\002",
		"replace(ref string as String, re as Regex, replacement as String)\nReplaces every match of `re` (in place); the replacement may use $1...$9, ${n}, $0 and $$.\001"
	}},
	{ "reverse",  {
		"reverse(ref list as List)\nReverses the order of the elements in the list.\002",
		"reverse(ref string as String)\nReverses all characters in the string.\001"
	}},
	{ "is_empty",  {
		"is_empty(table as Table)\nReturns `true` if the table contains no element.\002",
		"is_empty(list as List)\nReturns `true` if the list is empty.\001\002",
		"is_empty(string as String)\nReturns `true` if the string is empty.\001\002",
		"is_empty(set as Set)\nReturns `true` if the set is empty.\001"
	}},

	// ── List functions ──────────────────────────────────────────
	{ "first",  {
		"first(list as List)\nReturns the first element in the list."
	}},
	{ "last",  {
		"last(list as List)\nReturns the last element in the list."
	}},
	{ "join",  {
		"join(items as List, delim as String)\nReturns a string in which all the elements in `items` have been joined with the separator `delim`."
	}},
	{ "clear",  {
		"clear(ref list as List)\nEmpty the content of the list.\002",
		"clear(ref table as Table)\nRemoves all the elements in the table.\001\002",
		"clear(ref x as Array)\nSets all the elements in the array to 0.\001\002",
		"clear(ref set as Set)\nRemoves all the elements in the set.\001"
	}},
	{ "pop",  {
		"pop(ref list as List)\nRemoves the last element from the list and returns it."
	}},
	{ "shift",  {
		"shift(ref list as List)\nRemoves the first element from the list and returns it."
	}},
	{ "sort",  {
		"sort(ref list as List)\nSorts the elements in the list in increasing order.\002",
		"sort(ref list as List, comparator as Function)\nSorts with a comparator: fn(a, b) is true when a comes before b (stable).\001"
	}},
	{ "sorted_find",  {
		"sorted_find(list as List, item as Object)\nFinds the index of `item` in a sorted list, or 0 if it is not found."
	}},
	{ "sorted_insert",  {
		"sorted_insert(ref list as List, item as Object)\nInserts `item` into the sorted list at the correct position."
	}},
	{ "is_sorted",  {
		"is_sorted(list as List)\nReturns true if all the elements are sorted in ascending order."
	}},
	{ "sample",  {
		"sample(list as List, n as Integer)\nReturns a list containing `n` elements from the list drawn at random."
	}},
	{ "shuffle",  {
		"shuffle(ref list as List)\nRandomizes the order of the elements in the list."
	}},
	{ "intersect",  {
		"intersect(list1 as List, list2 as List)\nReturns a new list which contains all the elements that are in both lists.\002",
		"intersect(table1 as DataTable, table2 as DataTable [, options as Table])\nReturns a new table with the rows that are in both tables.\001"
	}},
	{ "unite",  {
		"unite(list1 as List, list2 as List)\nReturns a new list which contains all the elements that are in either list.\002",
		"unite(table1 as DataTable, table2 as DataTable [, options as Table])\nReturns a new table with the rows that are in either table (both datasets or both concordances).\001"
	}},
	{ "subtract",  {
		"subtract(list1 as List, list2 as List)\nReturns a new list which contains all the elements that are in `list1` but not in `list2`.\002",
		"subtract(table1 as DataTable, table2 as DataTable [, options as Table])\nReturns a new table with the rows of table1 that are not in table2.\001"
	}},

	// ── Table functions ─────────────────────────────────────────
	{ "keys",  {
		"keys(table as Table)\nReturns the keys of the table as a List (in unspecified order)."
	}},
	{ "values",  {
		"values(table as Table)\nReturns the values of the table as a List (in unspecified order)."
	}},

	// ── File I/O ────────────────────────────────────────────────
	{ "File",  {
		"File(path as String)\nOpens the file named `path` for reading and returns a File handle.\002",
		"File(path as String, mode as String)\nOpens the file with the specified mode (\"r\", \"w\", \"a\", ...).\001\002",
		"File(path as String, mode as String, encoding as String)\nOpens the file with the specified mode and text encoding.\001"
	}},
	{ "close",  {
		"close(file as File)\nCloses the file."
	}},
	{ "read",  {
		"read(file as File)\nReads and returns the entire content of the file as a string."
	}},
	{ "read_file",  {
		"read_file(path as String)\nReturn the content of the file named `path` as a string (the encoding is auto-detected)."
	}},
	{ "read_line",  {
		"read_line(file as File)\nReads a line from `file`, or returns `null` once the file is exhausted."
	}},
	{ "read_lines",  {
		"read_lines(file as File)\nReturns the content of the file as a list whose elements are the lines of the file."
	}},
	{ "write",  {
		"write(file as File, text as String)\nWrites `text` to `file`."
	}},
	{ "write_line",  {
		"write_line(file as File, text as String)\nWrites `text` to `file`, and appends a new line separator."
	}},
	{ "write_lines",  {
		"write_lines(file as File, lines as List)\nWrites each string in `lines` to `file`, and appends a new line separator after each of them."
	}},
	{ "seek",  {
		"seek(file as File, pos as Integer)\nSets the position of the cursor in the file to `pos`."
	}},
	{ "tell",  {
		"tell(file as File)\nReturns the current position of the cursor in the file."
	}},
	{ "rewind",  {
		"rewind(file as File)\nRewinds the cursor to the beginning of the file."
	}},
	{ "eof",  {
		"eof(file as File)\nReturns `true` if the cursor is positioned at the end of the file."
	}},

	{ "Set",  {
		"Set()\nReturns an empty set.\002",
		"Set(items as List)\nReturns a set containing the items of the list, without duplicates.\001"
	}},

	// ── Regular expressions ─────────────────────────────────────
	{ "Regex",  {
		"Regex(pattern as String)\nCompiles `pattern` and returns a Regex object.\002",
		"Regex(pattern as String, flags as String)\nCompiles `pattern` with the given flags (e.g. \"i\" for case-insensitive).\001"
	}},
	{ "match",  {
		"match(re as Regex, subject as String)\nMatches `re` against `subject`; returns a Match object, or `null` if there is no match.\002",
		"match(re as Regex, subject as String, pos as Integer)\nMatches `re` against `subject`, starting at position `pos`.\001"
	}},
	{ "get_group",  {
		"get_group(m as Match, nth as Integer)\nReturns the `nth` captured group in the match (group 0 is the whole match), or `null` for a non-participating group."
	}},
	{ "get_group_start",  {
		"get_group_start(m as Match, nth as Integer)\nReturns the position of the first character of the `nth` group in the subject string (0 if the group is absent)."
	}},
	{ "get_group_end",  {
		"get_group_end(m as Match, nth as Integer)\nReturns the position that follows the last character of the `nth` group in the subject string (0 if the group is absent)."
	}},

	// ── File system ─────────────────────────────────────────────
	{ "exists",  {
		"exists(path as String)\nReturn `true` if the path exists, `false` otherwise."
	}},
	{ "is_document",  {
		"is_document(path as String)\nReturn `true` if `path` exists and is a file."
	}},
	{ "is_directory",  {
		"is_directory(path as String)\nReturn `true` if `path` exists and is a directory."
	}},
	{ "list_directory",  {
		"list_directory(path as String)\nReturn a list containing the names of the files in `path`.\002",
		"list_directory(path as String, options as Table)\nThe same; option \"include_hidden\".\001"
	}},
	{ "create_directory",  {
		"create_directory(path as String)\nCreate a new directory at the specified path."
	}},
	{ "remove_directory",  {
		"remove_directory(path as String)\nRemoves an empty directory.\002",
		"remove_directory(path as String, options as Table)\nThe same; option \"recursive\" (true: removes all contents).\001"
	}},
	{ "remove_file",  {
		"remove_file(path as String)\nRemoves a file."
	}},
	{ "remove_path",  {
		"remove_path(path as String)\nRemoves a file or directory."
	}},
	{ "rename",  {
		"rename(old_name as String, new_name as String)\nRenames a file."
	}},
	{ "get_extension",  {
		"get_extension(path as String)\nGet the file's extension, starting with a dot.\002",
		"get_extension(path as String, options as Table)\nThe same; option \"lower\" (true: in lower case).\001"
	}},
	{ "strip_extension",  {
		"strip_extension(path as String)\nReturn `path` without extension."
	}},
	{ "split_extension",  {
		"split_extension(path as String)\nReturn a list whose first element is `path` with the extension removed, and whose second element is the extension."
	}},
	{ "join_path",  {
		"join_path(s1 as String, s2 as String)\nConcatenate `s1` and `s2` using the native path separator."
	}},
	{ "genericize",  {
		"genericize(path as String)\nOn Windows, converts the native path separator to the generic separator `/`."
	}},
	{ "nativize",  {
		"nativize(path as String)\nOn Windows, converts the generic path separator to the native separator `\\`."
	}},
	{ "get_path_separator",  {
		"get_path_separator()\nGet the native path separator on the current platform."
	}},
	{ "get_user_directory",  {
		"get_user_directory()\nReturns the path of the user's home directory."
	}},
	{ "get_current_directory",  {
		"get_current_directory()\nReturns the current working directory."
	}},
	{ "set_current_directory",  {
		"set_current_directory(path as String)\nSets the current working directory to `path`."
	}},
	{ "get_script_path",  {
		"get_script_path()\nReturns the absolute path of the script file currently being interpreted. Use `get_directory(get_script_path())` to obtain the directory containing the script, and `join_path(...)` to build sibling paths portably."
	}},
	{ "get_temp_directory",  {
		"get_temp_directory()\nReturns the path of the system's temporary directory."
	}},
	{ "get_temp_name",  {
		"get_temp_name()\nReturns a unique temporary file name."
	}},
	{ "get_os_name",  {
		"get_os_name()\nReturns the name of the operating system."
	}},
	{ "get_full_path",  {
		"get_full_path(path as String)\nReturns the absolute path for the given path."
	}},
	{ "get_base_name",  {
		"get_base_name(path as String)\nReturns the file name component of the path."
	}},
	{ "get_directory",  {
		"get_directory(path as String)\nReturns the directory component of the path."
	}},
	{ "get_settings_directory",  {
		"get_settings_directory()\nReturns the path of the application settings directory."
	}},
	{ "get_metadata_directory",  {
		"get_metadata_directory()\nReturns the path of the metadata directory."
	}},
	{ "get_plugin_directory",  {
		"get_plugin_directory()\nReturns the path of the plugin directory."
	}},
	{ "get_script_directory",  {
		"get_script_directory()\nReturns the path of the standard scripts directory."
	}},
	{ "get_config_path",  {
		"get_config_path()\nReturns the path to the application configuration file."
	}},

	// ── Project & document access ───────────────────────────────
	{ "get_annotations",  {
		"get_annotations()\nReturn a list of all the annotations in the current project."
	}},
	{ "get_annotation",  {
		"get_annotation(path as String)\nReturn the Annotation object from the current project whose path is `path`, or `null`."
	}},
	{ "get_sounds",  {
		"get_sounds()\nReturn a list of all the sounds in the current project."
	}},
	{ "get_sound",  {
		"get_sound(path as String)\nReturn the Sound object from the current project whose path is `path`, or `null`."
	}},
	{ "get_concordances",  {
		"get_concordances()\nReturn a list of all the concordances in the current project."
	}},
	{ "get_concordance",  {
		"get_concordance(path as String)\nReturn the Concordance object from the current project whose path is `path`, or `null`."
	}},
	{ "get_queries",  {
		"get_queries()\nReturn a list of all the queries in the current project."
	}},
	{ "get_query",  {
		"get_query(path as String)\nReturn the Query object from the current project whose path is `path`, or `null`."
	}},
	{ "Query",  {
		"Query(spec as Table)\nBuilds a query from a table that mirrors the query editor: \"measure\" (text, formants, pitch, intensity, spectral_moments, voice_quality), \"text\", \"layer\", \"op\" or \"constraints\", \"properties\", \"files\", and the settings of the measure."
	}},
	{ "create_query",  {
		"create_query(spec as Table)\nSame as Query(spec), and adds the query to the project as an unsaved query."
	}},
	{ "run",  {
		"run(query as Query)\nRuns the query on the annotations of the project and returns the resulting Concordance, after running the query's script if it has one (key \"script\")."
	}},
	{ "remove_rows",  {
		"remove_rows(table as DataTable, rows as List)\nRemoves the rows whose numbers are in `rows` (in a concordance, the matches of those rows)."
	}},
	{ "remove_column",  {
		"remove_column(table as DataTable, col as Object)\nRemoves a column, given by number or name (in a concordance, added columns only)."
	}},
	{ "rename_column",  {
		"rename_column(table as DataTable, col as Object, name as String)\nRenames a column, given by number or name."
	}},
	{ "move_column",  {
		"move_column(table as Dataset, col as Object, position as Integer)\nMoves a column of a dataset to `position`."
	}},
	{ "duplicate_column",  {
		"duplicate_column(table as Dataset, col as Object, name as String)\nInserts a copy of a column of a dataset after it."
	}},
	{ "subset",  {
		"subset(table as DataTable, rows as List)\nReturns a new table with the rows given, added to the project.\002",
		"subset(table as DataTable, rows as List, options as Table)\nThe same; option \"label\".\001"
	}},
	{ "get_match",  {
		"get_match(conc as Concordance, row as Integer)\nReturns the match of a row: fields annotation, sound, target (the reference event), targets, text (the text that matched) and texts."
	}},
	{ "create_concordance",  {
		"create_concordance(rows as List)\nCreates a concordance whose rows are events: each row is an Event, or a list of events of the same annotation (one per target).\002",
		"create_concordance(rows as List, options as Table)\nThe same; options label, reference, context, context_length, include_duration, duration_in_ms.\001"
	}},
	{ "add_columns",  {
		"add_columns(conc as Concordance, names as List, f as Function)\nCalls f with each match (see get_match) and adds the values that it returns as columns. f returns a list with one value per name (null if missing)."
	}},
	{ "set_layout",  {
		"set_layout(conc as Concordance, layout as String)\nShows several measurement points in the \"wide\" or the \"long\" layout."
	}},
	{ "import_columns",  {
		"import_columns(conc as Concordance, path as String [, options as Table])\nAdds columns of a delimited file. Options: mode (line, id, lookup), key, file_key, columns, ignore_case, missing, separator, header."
	}},
	{ "add_metric_column",  {
		"add_metric_column(table as DataTable, columns as Object, metric as String, name as String)\nAdds a metric column: zscore, modified_zscore, abs_zscore, abs_modified_zscore, percentile (one column), euclidean, mahalanobis (several).\002",
		"add_metric_column(table as DataTable, columns as Object, metric as String, name as String, options as Table)\nAs above; option \"groups\" (columns).\001"
	}},
	{ "normalize_vowels",  {
		"normalize_vowels(table as DataTable, method as String, formants as Object, options as Table)\nAdds normalised formant columns (lobanov, nearey1, nearey2, watt_fabricius) and returns their names. Options: \"speaker\" (required), \"vowel\" (each vowel has the same weight; required by watt_fabricius), \"point_vowels\", \"suffix\"."
	}},
	{ "get_datasets",  {
		"get_datasets()\nReturn a list of all the datasets in the current project."
	}},
	{ "get_dataset",  {
		"get_dataset(path as String)\nReturn the Dataset object from the current project whose path is `path`, or `null`."
	}},

	// ── Properties ──────────────────────────────────────────────
	{ "set_description",  {
		"set_description(doc as Document, text as String)\nSets the description of a document (every document has a description field)."
	}},
	{ "add_property",  {
		"add_property(doc as Document, category as String, value as Object)\nAdds a metadata property with the given category and value (String, Number or Boolean) to `doc`."
	}},
	{ "remove_property",  {
		"remove_property(doc as Document, category as String)\nRemoves the metadata property with the given category from `doc`."
	}},
	{ "write_as_elan",  {
		"write_as_elan(annot as Annotation [, path as String])\nExports the annotation as an ELAN file (.eaf)."
	}},
	{ "import_elan",  {
		"import_elan(path as String, output_path as String [, options as Table])\nReads an ELAN file into an annotation written to output_path. Option: sound."
	}},
	{ "fill_layer",  {
		"fill_layer(annot as Annotation, layer, lines as List [, options as Table])\nPuts lines into the intervals of a layer. Options: target (empty, labelled, all_except), label, partial."
	}},
	{ "anonymize",  {
		"anonymize(annot as Annotation, layer, sound_path as String [, options as Table])\nReplaces the stretches a layer marks in the annotation's sound. Options: match, pattern, signal, annotation_path, labels, replacement..."
	}},
	{ "get_protocols",  {
		"get_protocols()\nReturns the coding protocols of the project."
	}},
	{ "get_protocol",  {
		"get_protocol(path as String)\nReturns the coding protocol of the project with this path, or null."
	}},
	{ "validate_layer",  {
		"validate_layer(annot as Annotation, layer, protocol)\nChecks the labels of a layer against a coding protocol; returns checked and mismatches."
	}},
	{ "apply_protocol",  {
		"apply_protocol(conc as Concordance, column, protocol [, options as Table])\nSplits a column of codes into one column per field. Option: translate."
	}},
	{ "create_analysis",  {
		"create_analysis(data as DataTable, models as List, path as String)\nWrites an analysis with models fitted on data and adds it to the project."
	}},
	{ "get_models",  {
		"get_models(analysis as Analysis)\nReturns the models of an analysis."
	}},
	{ "get_analyses",  {
		"get_analyses()\nReturns the analyses of the project."
	}},
	{ "get_selection",  {
		"get_selection()\nReturns the selection of the current view as [start, end], or null (GUI only)."
	}},
	{ "get_window",  {
		"get_window()\nReturns the visible stretch of the current view as [start, end], or null (GUI only)."
	}},
	{ "set_selection",  {
		"set_selection(t1 as Number, t2 as Number)\nSelects a stretch in the current view (GUI only)."
	}},
	{ "get_current_layer",  {
		"get_current_layer()\nReturns the number of the focused layer of the current annotation view, or null (GUI only)."
	}},
	{ "get_selected_event",  {
		"get_selected_event()\nReturns the selected event (layer, event, start, end, text), or null (GUI only)."
	}},
	{ "get_zero_crossing",  {
		"get_zero_crossing(sound as Sound, channel as Integer, time as Number)\nReturns the time of the nearest zero crossing (NaN if none)."
	}},
	{ "reset_unit",  {
		"reset_unit(conc as Concordance, column)\nGives a concordance column its default unit again."
	}},
	{ "recode",  {
		"recode(table, column, mapping as Table, name as String)\nAdds a text column with each value replaced by its value in the mapping."
	}},
	{ "transform",  {
		"transform(table as DataTable, formula as String, columns, name as String)\nAdds a numeric column calculated with a formula; `columns` is a column or a list of 1 to 9 (x, y, z or x1 to x9 in the formula)."
	}},
	{ "format_column",  {
		"format_column(table, template as String, columns, name as String)\nAdds a text column from a template (% or %1-%9 for the values, %% for %)."
	}},
	{ "reset_settings",  {
		"reset_settings(category as String)\nGives a category of phon.settings its default values."
	}},
	{ "play",  {
		"play(sound as Sound [, t1 as Number, t2 as Number] [, options as Table])\nPlays a sound or a stretch of it. Option: wait (GUI only)."
	}},
	{ "align",  {
		"align(annot as Annotation, layer [, options as Table])\nAligns the transcription of a layer with the sound, and adds a layer of words and a layer of phones. Options: see the manual (input, language, dictionary...)."
	}},
	{ "tag_layer",  {
		"tag_layer(annot as Annotation, layer [, options as Table])\nTags the parts of speech of a transcription in new layers. Options: pos, lemma, features, pos_layer, lemma_layer, features_layer, model."
	}},
	{ "phonetize",  {
		"phonetize(annot as Annotation, layer [, options as Table])\nAppends a phonemic transcription of a layer. Options: input, dictionary, user_dictionary, language, layer.\002",
		"phonetize(text as String [, options as Table])\nReturns the phonemic transcription of a text.\001"
	}},
	{ "run_process",  {
		"run_process(program as String, args as List [, options as Table])\nRuns a program (no shell) and returns status, output and error. Options: input, directory, timeout."
	}},
	{ "get_dictionaries",  {
		"get_dictionaries()\nReturns the pronunciation dictionaries that come with the installed plugins, as a list of tables: id, name, description, path, language, license, citation, plugin, version."
	}},
	{ "get_tagging_models",  {
		"get_tagging_models()\nReturns the part-of-speech tagging models of the installed plugins, as a list of tables: id, name, description, path (empty if not downloaded), language, license, citation, plugin, version."
	}},
	{ "get_missing_words",  {
		"get_missing_words(annot as Annotation, layer [, options as Table])\nWords (with suggestions) and symbols align() cannot align with these options."
	}},
	{ "add_pronunciation",  {
		"add_pronunciation(word as String, pronunciation as String [, options as Table])\nAdds a pronunciation to the user dictionary (checked against the model)."
	}},
	{ "get_properties",  {
		"get_properties(doc as Document)\nReturns every property of the document, as a Table from category to value."
	}},
	{ "add_bookmark",  {
		"add_bookmark(annot as Annotation, layer, t1 as Number, t2 as Number, title as String [, notes as String])\nAdds a bookmark on a stretch of a layer and returns it."
	}},
	{ "get_property",  {
		"get_property(doc as Document, category as String)\nReturns the value of the metadata property with the given category, or `null`."
	}},

	// ── Annotation ──────────────────────────────────────────────
	{ "bind_to_sound",  {
		"bind_to_sound(annot as Annotation, path as String)\nBinds the annotation to the sound file at `path`."
	}},
	{ "get_layer_label",  {
		"get_layer_label(annot as Annotation, layer as Integer)\nReturns the label of the given layer."
	}},
	{ "set_layer_label",  {
		"set_layer_label(annot as Annotation, layer as Integer, label as String)\nSets the label of the given layer."
	}},
	{ "get_event_count",  {
		"get_event_count(annot as Annotation, layer as Integer)\nReturns the number of events on the given layer."
	}},
	{ "get_event_start",  {
		"get_event_start(annot as Annotation, layer as Integer, event as Integer)\nReturns the start time of the event."
	}},
	{ "get_event_end",  {
		"get_event_end(annot as Annotation, layer as Integer, event as Integer)\nReturns the end time of the event."
	}},
	{ "get_event_text",  {
		"get_event_text(annot as Annotation, layer as Integer, event as Integer)\nReturns the text label of the event."
	}},
	{ "set_event_text",  {
		"set_event_text(annot as Annotation, layer as Integer, event as Integer, text as String)\nSets the text label of the event."
	}},
	{ "get_event_index",  {
		"get_event_index(annot as Annotation, layer as Integer, time as Number)\nReturns the index of the event at the given time."
	}},
	{ "get_event",  {
		"get_event(annot as Annotation, layer as Integer, event as Integer)\nReturns an Event: fields annotation, layer, index, start_time, end_time and text."
	}},
	{ "get_events",  {
		"get_events(annot as Annotation, layer as Integer)\nReturns the list of the events of a layer.\002",
		"get_events(annot as Annotation, layer as Integer, t1 as Number, t2 as Number)\nReturns the events of a layer between two times.\001"
	}},
	{ "get_previous",  {
		"get_previous(event as Event)\nReturns the preceding event of the same layer, or null."
	}},
	{ "get_next",  {
		"get_next(event as Event)\nReturns the following event of the same layer, or null."
	}},
	{ "add_interval",  {
		"add_interval(annot as Annotation, layer as Integer, start as Number, end as Number, text as String)\nAdds an interval with the given boundaries and text on the specified layer."
	}},
	{ "add_instant",  {
		"add_instant(annot as Annotation, layer as Integer, time as Number, text as String)\nAdds a point event at the given time on the specified layer."
	}},
	{ "remove_interval",  {
		"remove_interval(annot as Annotation, layer as Integer, start as Number, end as Number)\nRemoves the interval with the given boundaries from the specified layer."
	}},
	{ "remove_events",  {
		"remove_events(annot as Annotation, layer as Integer)\nRemoves all events from the specified layer."
	}},
	{ "create_layer",  {
		"create_layer(annot as Annotation, index as Integer, name as String, has_instants as Boolean)\nCreates a new, empty annotation layer at the given index. If `has_instants` is true, the layer\ncontains point events; otherwise, it contains intervals."
	}},
	{ "remove_layer",  {
		"remove_layer(annot as Annotation, index as Integer)\nRemoves the annotation layer at the given index."
	}},
	{ "clear_layer",  {
		"clear_layer(annot as Annotation, index as Integer)\nClears the text of all the events on the layer at the given index. The events are kept."
	}},
	{ "duplicate_layer",  {
		"duplicate_layer(annot as Annotation, index as Integer, new_index as Integer)\nDuplicates the layer at `index` and inserts the copy at `new_index`."
	}},
	{ "move_layer",  {
		"move_layer(annot as Annotation, index as Integer, new_index as Integer)\nMoves the layer at `index` to `new_index`. The layers in between shift by one position."
	}},
	{ "layer_has_instants",  {
		"layer_has_instants(annot as Annotation, index as Integer)\nReturns `true` if the layer contains point events, `false` if it contains intervals."
	}},
	{ "get_layer_index",  {
		"get_layer_index(annot as Annotation, label as String)\nReturns the number of the first layer whose label is `label`, or 0."
	}},
	{ "replace_in_layer",  {
		"replace_in_layer(annot as Annotation, layer as Integer, pattern as Regex, replacement as String)\nReplaces every match in the labels of a layer (0: every layer); returns the number of events changed.\002",
		"replace_in_layer(annot as Annotation, layer as Integer, text as String, replacement as String)\nReplaces every occurrence of `text` (case-sensitive).\001"
	}},
	{ "find_silences",  {
		"find_silences(sound as Sound)\nReturns a new annotation bound to the sound, with a layer of speech and silence intervals (the dialog's last settings).\002",
		"find_silences(sound as Sound, options as Table)\nAs above. Options: \"layer\", \"detector\" (silero, intensity), \"vad_model\", \"vad_threshold\", \"silence_threshold\", \"min_speech\", \"min_silence\", \"padding\", \"speech_label\", \"silence_label\".\001"
	}},
	{ "transcribe",  {
		"transcribe(sound as Sound)\nTranscribes the sound with whisper and returns a new annotation bound to it (the dialog's last settings).\002",
		"transcribe(sound as Sound, options as Table)\nAs above. Options: \"model\", \"language\", \"keep_hesitations\", \"layer\", \"pauses\", \"split_at_pauses\", \"pause_layer\", \"speakers\", \"speaker_model\", \"threads\", and those of find_silences.\001"
	}},
	{ "add_anchor",  {
		"add_anchor(annot as Annotation, layer as Integer, time as Number)\nSplits the interval at `time`, or adds an empty instant."
	}},
	{ "remove_anchor",  {
		"remove_anchor(annot as Annotation, layer as Integer, time as Number)\nMerges the two intervals around `time` (texts joined), or removes the instant.\002",
		"remove_anchor(annot as Annotation, layer as Integer, time as Number, options as Table)\nAs above; option \"text\": \"join\", \"left\" or \"right\".\001"
	}},
	{ "move_anchor",  {
		"move_anchor(annot as Annotation, layer as Integer, from as Number, to as Number)\nMoves the anchor at `from` to `to`, keeping the order of the events."
	}},
	{ "remove_event",  {
		"remove_event(annot as Annotation, layer as Integer, event as Integer)\nRemoves one event, given by its number."
	}},
	{ "load",  {
		"load(path as String)\nOpens a file, adds it to the project if necessary, and returns it."
	}},
	{ "save",  {
		"save(annot as Annotation)\nSaves the annotation to disk in its current format.\002",
		"save(query as Query)\nWrites the query to its file.\001\002",
		"save(query as Query, path as String)\nWrites the query to `path` (.phon-query) and adds it to the project if it is not there yet.\001\002",
		"save(table as DataTable)\nWrites a dataset (CSV) or a concordance (.phon-conc) to its file.\001\002",
		"save(table as DataTable, path as String)\nWrites the table to `path`; a table without a file is added to the project's data.\001"
	}},
	{ "write_as_native",  {
		"write_as_native(annot as Annotation)\nSaves the annotation in Phonometrica's native XML format.\002",
		"write_as_native(annot as Annotation, path as String)\nSaves the annotation in native format at the specified `path`.\001"
	}},
	{ "write_as_textgrid",  {
		"write_as_textgrid(annot as Annotation)\nExports the annotation as a Praat TextGrid file.\002",
		"write_as_textgrid(annot as Annotation, path as String)\nExports the annotation as a TextGrid at the specified `path`.\001"
	}},
	{ "Annotation",  {
		"Annotation()\nCreates and returns a new, empty Annotation."
	}},
	{ "duplicate",  {
		"duplicate(annot as Annotation, path as String)\nDuplicates the annotation and saves the copy at `path`; returns the new Annotation."
	}},
	{ "extract_layers",  {
		"extract_layers(annot as Annotation, layers as List, path as String)\nCreates a new annotation at `path` containing only the given layers (a list of indices)."
	}},
	{ "merge_layers",  {
		"merge_layers(annot as Annotation, layer1 as Integer, layer2 as Integer, name as String)\nAppends a layer called `name` that merges the labelled events of two layers.\002",
		"merge_layers(annot as Annotation, layer1 as Integer, layer2 as Integer, name as String, options as Table)\nAs above. Options: \"separator\" (\" \"), \"fuse_overlaps\" (false).\001"
	}},
	{ "merge",  {
		"merge(base as Annotation, others as List, path as String)\nMerges the layers of `base` and of the annotations in `others` into a new annotation saved at `path`.\002",
		"merge(base as Annotation, others as List, path as String, options as Table)\nAs above; option \"layers\": one list of layer indices per annotation, base first.\001\002",
		"merge(table1 as DataTable, table2 as DataTable [, options as Table])\nA new table with the columns of both, row by row. Options: \"columns\", \"overwrite\", \"suffix\", \"label\".\001"
	}},
	{ "extract_slice",  {
		"extract_slice(annot as Annotation, t1 as Number, t2 as Number, path as String)\nExtracts the portion of the annotation between `t1` and `t2` into a new annotation saved at `path`.\002",
		"extract_slice(annot as Annotation, t1 as Number, t2 as Number, path as String, options as Table)\nAs above; option \"clip_partial\" (true: events straddling the boundaries are clipped).\001\002",
		"extract_slice(sound as Sound, t1 as Number, t2 as Number, path as String)\nExtracts the portion of the sound between `t1` and `t2` into a new sound file saved at `path`.\001"
	}},
	{ "concatenate",  {
		"concatenate(items as List, path as String)\nConcatenates the annotations, or the sounds, in `items` (in order) into a new file saved at `path`.\002",
		"concatenate(items as List, path as String, options as Table)\nAs above; option \"durations\" (annotations: the duration of each source).\001"
	}},

	// ── Sound & acoustic measurement ────────────────────────────
	{ "get_pitch",  {
		"get_pitch(sound as Sound, channel as Integer, time as Number)\nReturns the F0 value (Hz) at the given time, using the global pitch-tracking settings.\002",
		"get_pitch(sound as Sound, channel as Integer, time as Number, options as Table)\nReturns the F0 value (Hz). Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\", \"octave_jump_cost\", \"voicing_cost\", \"silence_threshold\", \"octave_cost\", \"use_gaussian\". Unspecified keys fall back to the global pitch-tracking settings.\001"
	}},
	{ "get_mean_pitch",  {
		"get_mean_pitch(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the mean F0 value (Hz) between `t1` and `t2`, using the global pitch-tracking settings.\002",
		"get_mean_pitch(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nReturns the mean F0 value (Hz). Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\", \"octave_jump_cost\", \"voicing_cost\", \"silence_threshold\", \"octave_cost\", \"time_step\", \"use_gaussian\". Unspecified keys fall back to the global pitch-tracking settings.\001"
	}},
	{ "get_formants",  {
		"get_formants(sound as Sound, channel as Integer, time as Number)\nReturns an array of formant values (Hz) at the given time, using the global formant settings.\002",
		"get_formants(sound as Sound, channel as Integer, time as Number, options as Table)\nReturns formant values at the given time. Options keys (any subset, named-argument syntax supported): \"nformant\", \"max_frequency\" (or \"nyquist\"), \"window_size\", \"lpc_order\". Unspecified keys fall back to the global formant settings.\001"
	}},
	{ "get_mean_formants",  {
		"get_mean_formants(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the mean formants between t1 and t2 (nformant rows: frequency, bandwidth), from frames every time_step.\002",
		"get_mean_formants(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: those of get_formants, \"time_step\", \"automatic\" (Fast Track), \"max_freq_low\", \"max_freq_high\", \"fast_track_steps\", \"fast_track_coefficients\", \"fast_track_smooth\".\001"
	}},
	{ "get_formant_track",  {
		"get_formant_track(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns a Table with \"times\", \"F1\"... \"B1\"... (Arrays) and \"ceiling\": the formants every time_step from t1 to t2.\002",
		"get_formant_track(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: those of get_mean_formants.\001"
	}},
	{ "get_voice_report",  {
		"get_voice_report(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns a Table with jitter, shimmer, HNR and pulse-summary measurements over [t1, t2), using Praat's voice-report F0 defaults (75–600 Hz).\002",
		"get_voice_report(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nReturns a Table with voice-quality measurements. Options keys (any subset, named-argument syntax supported): \"f0_min\", \"f0_max\".\001"
	}},
	{ "get_intensity",  {
		"get_intensity(sound as Sound, channel as Integer, time as Number)\nReturns the intensity (dB) at the given time, computed as in Praat with the minimum pitch of the intensity settings.\002",
		"get_intensity(sound as Sound, channel as Integer, time as Number, options as Table)\nReturns the intensity (dB) at the given time. Options keys (named-argument syntax supported): \"min_pitch\" (Hz; the window lasts 6.4 / min_pitch). It defaults to the intensity settings.\001"
	}},
	{ "get_mean_intensity",  {
		"get_mean_intensity(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the mean intensity (dB) between `t1` and `t2`, averaged in energy as in Praat, with the minimum pitch of the intensity settings.\002",
		"get_mean_intensity(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nReturns the mean intensity (dB) between `t1` and `t2`. Options keys (any subset, named-argument syntax supported): \"min_pitch\" (Hz), \"time_step\" (s; 0 = 0.8 / min_pitch). Unspecified keys fall back to the intensity settings.\001"
	}},
	{ "get_spectral_level",  {
		"get_spectral_level(sound as Sound, channel as Integer, time as Number, frequency as Number)\nReturns the spectral level (dB) at `frequency` (Hz) in a 25 ms window centred on `time`, on the scale of the FFT spectrum view, with the window type and pre-emphasis of the spectrogram settings.\002",
		"get_spectral_level(sound as Sound, channel as Integer, time as Number, frequency as Number, options as Table)\nReturns the spectral level (dB) at `frequency` (Hz) around `time`. Options keys (any subset, named-argument syntax supported): \"window_size\" (s, default 0.025), \"window_type\", \"preemphasis\" (Hz, 0 = none). Unspecified keys fall back to the spectrogram settings.\001\002",
		"get_spectral_level(sound as Sound, channel as Integer, t1 as Number, t2 as Number, frequency as Number)\nReturns the spectral level (dB) at `frequency` (Hz) of the window [t1, t2].\001\002",
		"get_spectral_level(sound as Sound, channel as Integer, t1 as Number, t2 as Number, frequency as Number, options as Table)\nReturns the spectral level (dB) at `frequency` (Hz) of the window [t1, t2]. Options keys: \"window_type\", \"preemphasis\" (Hz, 0 = none).\001"
	}},
	{ "get_h1h2",  {
		"get_h1h2(sound as Sound, channel as Integer, time as Number)\nReturns H1-H2 (dB), the difference between the amplitudes of the first two harmonics at `time` (NaN if unvoiced), using the pitch and formant settings.\002",
		"get_h1h2(sound as Sound, channel as Integer, time as Number, options as Table)\nReturns H1-H2 (dB), the difference between the amplitudes of the first two harmonics at `time` (NaN if unvoiced). Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\" (pitch tracker), \"nyquist\", \"window_size\", \"lpc_order\" (formant tracker), \"periods\" (window length in pitch periods, default 4). Unspecified keys fall back to the pitch and formant settings.\001"
	}},
	{ "get_mean_h1h2",  {
		"get_mean_h1h2(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the mean H1-H2 (dB) over the voiced frames between `t1` and `t2`, using the pitch and formant settings.\002",
		"get_mean_h1h2(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nReturns the mean H1-H2 (dB) over the voiced frames between `t1` and `t2`. Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\" (pitch tracker), \"nyquist\", \"window_size\", \"lpc_order\" (formant tracker), \"periods\" (window length in pitch periods, default 4), \"time_step\". Unspecified keys fall back to the pitch and formant settings.\001"
	}},
	{ "get_h1h2_corrected",  {
		"get_h1h2_corrected(sound as Sound, channel as Integer, time as Number)\nReturns H1*-H2* (dB) at `time`: H1-H2 corrected for the boost of F1 and F2 (Iseli & Alwan 2004), NaN if unvoiced or if the formants cannot be measured, using the pitch and formant settings.\002",
		"get_h1h2_corrected(sound as Sound, channel as Integer, time as Number, options as Table)\nReturns H1*-H2* (dB) at `time`: H1-H2 corrected for the boost of F1 and F2 (Iseli & Alwan 2004), NaN if unvoiced or if the formants cannot be measured. Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\" (pitch tracker), \"nyquist\", \"window_size\", \"lpc_order\" (formant tracker), \"periods\" (window length in pitch periods, default 4). Unspecified keys fall back to the pitch and formant settings.\001"
	}},
	{ "get_mean_h1h2_corrected",  {
		"get_mean_h1h2_corrected(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the mean H1*-H2* (dB) over the voiced frames between `t1` and `t2`, using the pitch and formant settings.\002",
		"get_mean_h1h2_corrected(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nReturns the mean H1*-H2* (dB) over the voiced frames between `t1` and `t2`. Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\" (pitch tracker), \"nyquist\", \"window_size\", \"lpc_order\" (formant tracker), \"periods\" (window length in pitch periods, default 4), \"time_step\". Unspecified keys fall back to the pitch and formant settings.\001"
	}},
	{ "get_harmonic_amplitudes",  {
		"get_harmonic_amplitudes(sound as Sound, channel as Integer, time as Number)\nReturns a Table with f0, h1, h2, h1h2, h1_frequency, h2_frequency, f1, b1, f2, b2, h1_corrected, h2_corrected, h1h2_corrected and voiced_frames at `time`, using the pitch and formant settings.\002",
		"get_harmonic_amplitudes(sound as Sound, channel as Integer, time as Number, options as Table)\nReturns a Table with f0, h1, h2, h1h2, h1_frequency, h2_frequency, f1, b1, f2, b2, h1_corrected, h2_corrected, h1h2_corrected and voiced_frames at `time`. Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\" (pitch tracker), \"nyquist\", \"window_size\", \"lpc_order\" (formant tracker), \"periods\" (window length in pitch periods, default 4). Unspecified keys fall back to the pitch and formant settings.\001"
	}},
	{ "get_mean_harmonic_amplitudes",  {
		"get_mean_harmonic_amplitudes(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns a Table with the same keys as get_harmonic_amplitudes, each averaged over the voiced frames between `t1` and `t2`, using the pitch and formant settings.\002",
		"get_mean_harmonic_amplitudes(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nReturns a Table with the same keys as get_harmonic_amplitudes, each averaged over the voiced frames between `t1` and `t2`. Options keys (any subset, named-argument syntax supported): \"method\", \"min_pitch\", \"max_pitch\", \"threshold\" (pitch tracker), \"nyquist\", \"window_size\", \"lpc_order\" (formant tracker), \"periods\" (window length in pitch periods, default 4), \"time_step\". Unspecified keys fall back to the pitch and formant settings.\001"
	}},
	{ "convert",  {
		"convert(sound as Sound, format as String, path as String)\nConverts the sound to the given format (e.g. \"wav\", \"flac\") and saves it at `path`.\002",
		"convert(sound as Sound, format as String, path as String, options as Table)\nAs above; option \"sample_rate\".\001"
	}},
	{ "resample",  {
		"resample(sound as Sound, sample_rate as Number, path as String)\nWrites the sound at another sample rate to `path` and returns the new Sound."
	}},
	{ "convert_to_mono",  {
		"convert_to_mono(sound as Sound, path as String)\nWrites the average of the channels to `path` and returns the new Sound."
	}},
	{ "extract_channel",  {
		"extract_channel(sound as Sound, channel as Integer, path as String)\nWrites one channel (from 1) to `path` and returns the new Sound."
	}},
	{ "low_pass_filter",  {
		"low_pass_filter(sound as Sound, cutoff as Number, path as String [, options as Table])\nKeeps the frequencies below `cutoff`; options \"transition\", \"attenuation\"."
	}},
	{ "high_pass_filter",  {
		"high_pass_filter(sound as Sound, cutoff as Number, path as String [, options as Table])\nKeeps the frequencies above `cutoff`; options \"transition\", \"attenuation\"."
	}},
	{ "band_pass_filter",  {
		"band_pass_filter(sound as Sound, f1 as Number, f2 as Number, path as String [, options as Table])\nKeeps the frequencies between `f1` and `f2`; options \"transition\", \"attenuation\"."
	}},
	{ "band_stop_filter",  {
		"band_stop_filter(sound as Sound, f1 as Number, f2 as Number, path as String [, options as Table])\nRemoves the frequencies between `f1` and `f2`; options \"transition\", \"attenuation\"."
	}},
	{ "change_level",  {
		"change_level(sound as Sound, db as Number, path as String)\nWrites a copy louder or softer by `db` decibels to `path`."
	}},
	{ "scale_peak",  {
		"scale_peak(sound as Sound, peak as Number, path as String)\nWrites a copy whose highest absolute sample is `peak` (1 = full scale) to `path`."
	}},
	{ "scale_intensity",  {
		"scale_intensity(sound as Sound, db as Number, path as String)\nWrites a copy whose average intensity is `db` dB (as in Praat) to `path`."
	}},

	// ── Frequency conversion ────────────────────────────────────
	{ "hertz_to_bark",  {
		"hertz_to_bark(f as Number)\nConverts frequency `f` (in Hertz) to bark.\002",
		"hertz_to_bark(f as Array)\nConverts an array of frequencies (in Hertz) to bark.\001"
	}},
	{ "bark_to_hertz",  {
		"bark_to_hertz(z as Number)\nConverts frequency `z` (in bark) to Hertz.\002",
		"bark_to_hertz(z as Array)\nConverts an array of frequencies (in bark) to Hertz.\001"
	}},
	{ "hertz_to_erb",  {
		"hertz_to_erb(f as Number)\nConverts frequency `f` (in Hertz) to ERB units.\002",
		"hertz_to_erb(f as Array)\nConverts an array of frequencies (in Hertz) to ERB units.\001"
	}},
	{ "erb_to_hertz",  {
		"erb_to_hertz(e as Number)\nConverts frequency `e` (in ERB units) to Hertz.\002",
		"erb_to_hertz(e as Array)\nConverts an array of frequencies (in ERB units) to Hertz.\001"
	}},
	{ "hertz_to_mel",  {
		"hertz_to_mel(f as Number)\nConverts frequency `f` (in Hertz) to mel.\002",
		"hertz_to_mel(f as Array)\nConverts an array of frequencies (in Hertz) to mel.\001"
	}},
	{ "mel_to_hertz",  {
		"mel_to_hertz(mel as Number)\nConverts frequency `mel` (in mel) to Hertz.\002",
		"mel_to_hertz(mel as Array)\nConverts an array of frequencies (in mel) to Hertz.\001"
	}},
	{ "hertz_to_semitones",  {
		"hertz_to_semitones(f0 as Number)\nConverts frequency `f0` (in Hertz) to semitones, using the default reference frequency.\002",
		"hertz_to_semitones(f0 as Number, ref as Number)\nConverts frequency `f0` (in Hertz) to semitones, using `ref` as a reference frequency.\001"
	}},
	{ "semitones_to_hertz",  {
		"semitones_to_hertz(st as Number)\nConverts the number of semitones `st` to Hertz, using the default reference frequency.\002",
		"semitones_to_hertz(st as Number, ref as Number)\nConverts the number of semitones `st` to Hertz, using `ref` as a reference frequency.\001"
	}},

	// ── Spectrum & spectral moments ─────────────────────────────
	{ "get_spectrum",  {
		"get_spectrum(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nComputes an FFT spectrum from the sound between `t1` and `t2` and returns a Spectrum object (fields frequencies, levels, lpc_levels...).\002",
		"get_spectrum(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: \"window_type\", \"zero_padding\", \"preemphasis\", \"max_frequency\", \"dynamic_range\", \"lpc_order\".\001"
	}},
	{ "get_pitch_contour",  {
		"get_pitch_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns a Table with \"times\" and \"values\" (Hz, 0 if voiceless): the pitch frames between t1 and t2.\002",
		"get_pitch_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: those of get_pitch.\001"
	}},
	{ "report_pitch",  {
		"report_pitch(time as Number)\nDisplays the pitch of the sound in the current view, with the settings of this view."
	}},
	{ "report_mean_pitch",  {
		"report_mean_pitch(t1 as Number, t2 as Number)\nDisplays the mean pitch of the sound in the current view, with the settings of this view."
	}},
	{ "report_formants",  {
		"report_formants(time as Number)\nDisplays the formants of the sound in the current view, with the settings of this view."
	}},
	{ "report_mean_formants",  {
		"report_mean_formants(t1 as Number, t2 as Number)\nDisplays the mean formants of the sound in the current view, with the settings of this view."
	}},
	{ "report_intensity",  {
		"report_intensity(time as Number)\nDisplays the intensity of the sound in the current view, with the settings of this view."
	}},
	{ "report_mean_intensity",  {
		"report_mean_intensity(t1 as Number, t2 as Number)\nDisplays the mean intensity of the sound in the current view, with the settings of this view."
	}},
	{ "get_intensity_contour",  {
		"get_intensity_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns a Table with \"times\" and \"values\" (dB): the intensity frames between t1 and t2.\002",
		"get_intensity_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: \"min_pitch\", \"time_step\".\001"
	}},
	{ "get_spectrogram",  {
		"get_spectrogram(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns a Table with \"times\", \"frequencies\" and \"power\" (dB, times x frequencies).\002",
		"get_spectrogram(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: \"time_step\", \"window_size\", \"max_frequency\", \"preemphasis\", \"window_type\".\001"
	}},
	{ "get_glottal_pulses",  {
		"get_glottal_pulses(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the times of the glottal pulses between t1 and t2 (those of the voice report).\002",
		"get_glottal_pulses(sound as Sound, channel as Integer, t1 as Number, t2 as Number, options as Table)\nAs above. Options: \"f0_min\", \"f0_max\".\001"
	}},
	{ "get_samples",  {
		"get_samples(sound as Sound, channel as Integer)\nReturns the samples of a channel (0 = average) as an Array of numbers between -1 and 1.\002",
		"get_samples(sound as Sound, channel as Integer, t1 as Number, t2 as Number)\nReturns the samples from t1 to t2.\001"
	}},
	{ "export_figure",  {
		"export_figure(sound as Sound, path as String)\nWrites a figure of the sound (waveform and spectrogram) to a PDF, SVG, PNG or TIFF file.\002",
		"export_figure(sound as Sound, path as String, options as Table)\nWrites a figure of the sound with options (panels, t1, t2, width, height...).\001\002",
		"export_figure(annot as Annotation, path as String)\nWrites a figure of the annotation and its sound to a PDF, SVG, PNG or TIFF file.\001\002",
		"export_figure(annot as Annotation, path as String, options as Table)\nWrites a figure of the annotation with options (layers, panels, t1, t2...).\001\002",
		"export_figure(plot as Plot, path as String)\nWrites a plot to a PDF, SVG, PNG or TIFF file (16 x 10 cm).\001\002",
		"export_figure(plot as Plot, path as String, options as Table)\nWrites a plot with options: width, height (cm), dpi, title.\001"
	}},
	{ "get_spectral_moments",  {
		"get_spectral_moments(sound as Sound, channel as Integer, time as Number,\n                     window as Number, min_freq as Number, max_freq as Number)\nComputes the four spectral moments (centre of gravity, spread, skewness, kurtosis)\nat the given time. Returns a Table with keys \"cog\", \"spread\", \"skewness\", \"kurtosis\".\002",
		"get_spectral_moments(sound as Sound, channel as Integer, time as Number,\n                     window as Number, min_freq as Number, max_freq as Number, options as Table)\nSame, with options: window_type, preemphasis (Hz), frames (Welch's method).\001"
	}},
	{ "get_spectral_flatness",  {
		"get_spectral_flatness(sound as Sound, channel as Integer, time as Number,\n                      window as Number, min_freq as Number, max_freq as Number)\nReturns the spectral flatness (Wiener entropy) in dB between min_freq and max_freq:\n0 dB for a flat spectrum, lower for a peaky one.\002",
		"get_spectral_flatness(sound as Sound, channel as Integer, time as Number,\n                      window as Number, min_freq as Number, max_freq as Number, options as Table)\nSame, with options: window_type, preemphasis (Hz), frames (Welch's method),\nscale (\"dB\" or \"linear\": the ratio, between 0 and 1).\001"
	}},

	// ── Data table access ───────────────────────────────────────
	{ "get_cell",  {
		"get_cell(table as DataTable, row as Integer, col as Object)\nReturns a cell with its column's type: a number (null if missing), true/false, or a string. Column by number or name."
	}},
	{ "set_cell",  {
		"set_cell(table as DataTable, row as Integer, col as Object, value as Object)\nSets a cell: a number, a boolean, a string, or null (missing). Column by number or name."
	}},
	{ "get_header",  {
		"get_header(table as DataTable, col as Object)\nReturns the header (column name) of a column, given by number or name."
	}},
	{ "get_unit",  {
		"get_unit(table as DataTable, col as Object)\nReturns the unit of a column, given by number or name (empty if none)."
	}},
	{ "set_unit",  {
		"set_unit(table as DataTable, col as Object, unit as String)\nSets the unit of a column, given by number or name (empty: no unit)."
	}},
	{ "get_column",  {
		"get_column(table as DataTable, col as Object)\nReturns the values of a column (by number or name): an Array if numeric, a List of strings otherwise."
	}},
	{ "get_column_type",  {
		"get_column_type(table as DataTable, col as Object)\nReturns the type of a column (by number or name): \"numeric\", \"text\", or \"boolean\"."
	}},
	{ "add_column",  {
		"add_column(table as DataTable, values as List, name as String)\nAppends a new column named `name` with the given values to the table.\002",
		"add_column(table as DataTable, values as Array, name as String)\nAppends a new numeric column named `name` with the given values to the table.\001"
	}},
	{ "to_csv",  {
		"to_csv(table as DataTable, path as String)\nExports the table to a CSV file at `path`.\002",
		"to_csv(table as DataTable, path as String, options as Table)\nThe same. Options: \"separator\" (\",\"), \"units\" (true).\001"
	}},
	{ "filter",  {
		"filter(table as DataTable, expression as String)\nReturns a new table with the rows that match: ==, !=, <, <=, >, >=, contains, matches, in [..], not in [..], is missing, is not missing; and, or.\002",
		"filter(table as DataTable, expression as String, options as Table)\nThe same; options \"label\", or \"flag\" (adds a 0/1 column to the table and returns the number of matches).\001"
	}},
	{ "create_dataset",  {
		"create_dataset(names as List, columns as List)\nReturns a new dataset whose columns are named `names` and hold `columns` (Arrays, or Lists\nof numbers or text, all of the same length). It is added to the project in memory only.\002",
		"create_dataset(names as List, columns as List, options as Table)\nThe same; option \"label\".\001"
	}},

	// ── Statistical modeling ────────────────────────────────────
	{ "fit",  {
		"fit(formula as String, data as DataTable)\nFits a frequentist statistical model (Gaussian family) to the data.\002",
		"fit(formula as String, data as DataTable, family as String)\nFits a frequentist model with the specified family (\"gaussian\", \"binomial\", \"poisson\", \"negbin\").\002",
		"fit(formula as String, data as DataTable, options as Table)\nFits a frequentist Gaussian model with options.\nSupported options: fit_method=\"ML\" (default) or fit_method=\"REML\".\nREML applies only to mixed models with at least one random effect;\nit is silently coerced to ML otherwise.\002",
		"fit(formula as String, data as DataTable, family as String, options as Table)\nFits a frequentist model with the specified family and options.\nSupported options: fit_method=\"ML\" (default) or fit_method=\"REML\".\002",
		"fit(formula as String, data as DataTable, priors as PriorSpec)\nFits a Bayesian model (Gaussian family) using INLA-style approximate inference.\002",
		"fit(formula as String, data as DataTable, family as String, priors as PriorSpec)\nFits a Bayesian model with the specified family using INLA-style approximate inference.\001"
	}},
	{ "summarize",  {
		"summarize(model as Model)\nPrints a detailed summary of the fitted model.\002",
		"summarize(plot as Plot)\nPrints the title and the summary table of a plot (see its `summary` field).\001"
	}},
	{ "plot",  {
		"plot(formula as String, data as DataTable)\nReturns a plot of the data, of the kind that the types of the variables call for (as Auto in the Explore tab).\002",
		"plot(formula as String, data as DataTable, kind as String)\nReturns a plot of the data: kind is \"auto\", \"histogram\", \"bar\", \"means\", \"proportion\", \"boxplot\", \"scatter\", \"heatmap\", \"formant\" or \"trajectory\".\001\002",
		"plot(formula as String, data as DataTable, options as Table)\nReturns a plot of the data with options, usually given as named arguments: plot(\"f1 ~ vowel\", ds, group = \"gender\").\001\002",
		"plot(formula as String, data as DataTable, kind as String, options as Table)\nReturns a plot of the data of the given kind, with options: plot(\"F1 ~ F2\", ds, \"formant\", group = \"vowel\", ellipses = true).\001\002",
		"plot(model as Model, data as DataTable)\nReturns the effects plot of a model fitted on `data`.\001\002",
		"plot(model as Model, data as DataTable, kind as String)\nReturns a plot of a model: kind is \"effects\", \"residuals\", \"qq\", \"scaled_residuals\", \"scaled_qq\", \"acf\", \"ppc\" or \"posterior\".\001\002",
		"plot(model as Model, data as DataTable, options as Table)\nReturns the effects plot of a model, with options: term, by, re_form, levels, intervals, legend, scale.\001\002",
		"plot(model as Model, data as DataTable, kind as String, options as Table)\nReturns a plot of a model of the given kind, with options.\001"
	}},
	{ "view",  {
		"view(plot as Plot)\nShows a plot: a plot of data in the Explore tab of an analysis of its data,\na plot of a model in the Effects or Diagnostics tab of a new analysis.\002",
		"view(document as Document [, options as Table])\nOpens a file of the project in a view. Options for sounds and annotations: t1, t2, layer.\001"
	}},
	{ "get_coef",  {
		"get_coef(model as Model)\nReturns the coefficient table of the fitted model as an Array."
	}},
	{ "compare",  {
		"compare(model1 as Model, model2 as Model)\nCompares two models and returns a Table: \"models\" and \"tests\" (frequentist) or \"pairs\" (Bayesian), \"notes\", \"warnings\".\002",
		"compare(model1 as Model, model2 as Model, options as Table)\nAs above; option \"print\".\001\002",
		"compare(models as List)\nCompares two or more models.\001\002",
		"compare(models as List, options as Table)\nAs above; option \"print\".\001"
	}},
	{ "emmeans",  {
		"emmeans(model as Model, factor as String)\nReturns a Table with the estimated marginal means of `factor` (\"means\", a Dataset) and \"warning\".\002",
		"emmeans(model as Model, factor as String, options as Table)\nAs above. Options: \"adjust\" (holm, bonferroni, none: adds \"contrasts\"), \"by\", \"level\", \"print\".\001"
	}},
	{ "emtrends",  {
		"emtrends(model as Model, factor as String, variable as String)\nReturns a Table with the slopes of `variable` at each level of `factor` (\"means\") and \"warning\".\002",
		"emtrends(model as Model, factor as String, variable as String, options as Table)\nAs above. Options: \"adjust\" (adds \"contrasts\"), \"by\", \"level\", \"print\".\001"
	}},
	{ "export_r",  {
		"export_r(model as Model, data as DataTable, folder as String [, options as Table])\nExports a model to R and returns the path of the folder. Options: comparison, reference_levels, analysis.\002",
		"export_r(models as List, data as DataTable, folder as String [, options as Table])\nExports several models to R.\001"
	}},
	{ "r_export_blocker",  {
		"r_export_blocker(model as Model)\nReturns an empty string if the model can be exported to R, and the reason otherwise."
	}},
	{ "dharma",  {
		"dharma(model as Model)\nReturns a Table with the simulation-based residual tests (KS, dispersion, outliers) and the scaled residuals.\002",
		"dharma(model as Model, options as Table)\nAs above. Options: \"nsim\", \"seed\", \"print\".\001"
	}},
	{ "evaluate",  {
		"evaluate(model as Model)\nEvaluates the model's Laplace objective at its converged parameters and returns\na Table with diagnostic quantities (log-likelihood components, random effects, ...).\002",
		"evaluate(model as Model, overrides as Table)\nEvaluates the model's objective with the given parameter overrides.\001"
	}},
	{ "polish",  {
		"polish(model as Model)\nRe-runs the Student-t outer optimization with tighter tolerances.\nReturns a Table with keys \"delta\", \"loglik\", \"ok\", \"message\". Only meaningful for Student-t models."
	}},
	{ "try_phase2",  {
		"try_phase2(model as Model)\nRe-fits the same Student-t model with Phase 2 (joint optimization) enabled.\nReturns a Table with keys \"ok\", \"delta\", \"loglik\", \"message\"."
	}},
	{ "predict",  {
		"predict(model as Model)\nComputes fitted values on the training data and returns them as a new Dataset.\002",
		"predict(model as Model, newdata as Dataset)\nComputes predictions for `newdata` and returns them as a new Dataset.\001\002",
		"predict(model as Model, newdata as Dataset, options as Table)\nComputes predictions for `newdata` with the given options.\001"
	}},
	{ "Prior",  {
		"Prior()\nCreates a PriorSpec with default priors, to be configured with `set_fixed`,\n`set_variance`, `set_residual`, etc., and passed to `fit` for Bayesian estimation."
	}},
	{ "set_fixed",  {
		"set_fixed(priors as PriorSpec, mean as Number, sd as Number)\nSets the Normal prior (mean, sd) for every slope; the intercept keeps its automatic prior unless it is set by name.\002",
		"set_fixed(priors as PriorSpec, name as String, mean as Number, sd as Number)\nSets the Normal prior (mean, sd) for the fixed-effect coefficient named `name`.\001"
	}},
	{ "set_variance",  {
		"set_variance(priors as PriorSpec, type as String, param1 as Number)\nSets the prior on variance components: `type` is \"pc\", \"half_cauchy\" or \"half_normal\".\002",
		"set_variance(priors as PriorSpec, type as String, param1 as Number, param2 as Number)\nSets the prior on variance components with two parameters.\001"
	}},
	{ "set_residual",  {
		"set_residual(priors as PriorSpec, type as String, param1 as Number)\nSets the prior on the residual standard deviation: `type` is \"pc\", \"half_cauchy\" or \"half_normal\".\002",
		"set_residual(priors as PriorSpec, type as String, param1 as Number, param2 as Number)\nSets the prior on the residual standard deviation with two parameters.\001"
	}},
	{ "set_negbin_theta",  {
		"set_negbin_theta(priors as PriorSpec, shape as Number, rate as Number)\nSets the Gamma prior (shape, rate) on the negative-binomial dispersion parameter."
	}},
	{ "set_beta_phi",  {
		"set_beta_phi(priors as PriorSpec, shape as Number, rate as Number)\nSets the Gamma prior (shape, rate) on the Beta precision parameter."
	}},
	{ "set_lkj",  {
		"set_lkj(priors as PriorSpec, eta as Number)\nSets the LKJ prior (with strictly positive shape `eta`) on random-effect correlation matrices."
	}},
	{ "set_student_nu",  {
		"set_student_nu(priors as PriorSpec, type as String, a as Number, b as Number)\nSets the prior on the degrees of freedom of the Student t: \"gamma\" with shape `a` and rate `b` (default Gamma(2, 0.1)), or \"uniform\" between `a` and `b` (within 2 and 1000)."
	}},

	// ── GUI convenience functions ───────────────────────────────
	{ "get_current_annotation",  {
		"get_current_annotation()\nReturn the Annotation object loaded in the current view, or `null`."
	}},
	{ "get_current_sound",  {
		"get_current_sound()\nReturn the Sound object loaded in the current view, or `null`."
	}},
	{ "get_window_duration",  {
		"get_window_duration()\nReturn the duration of the visible window in the current annotation or sound view."
	}},
	{ "get_selection_duration",  {
		"get_selection_duration()\nReturn the duration of the selection in the current view, or 0 if there is no selection."
	}},
	{ "get_visible_channels",  {
		"get_visible_channels()\nReturn a list of the visible channel indices in the current view (0 for the average of all channels)."
	}},

	// ── Dialogs ─────────────────────────────────────────────────
	{ "warning",  {
		"warning(message as String)\nDisplays a warning dialog.\002",
		"warning(message as String, title as String)\nDisplays a warning dialog with a custom title.\001"
	}},
	{ "alert",  {
		"alert(message as String)\nDisplays an error dialog.\002",
		"alert(message as String, title as String)\nDisplays an error dialog with a custom title.\001"
	}},
	{ "info",  {
		"info(message as String)\nDisplays an information dialog.\002",
		"info(message as String, title as String)\nDisplays an information dialog with a custom title.\001"
	}},
	{ "ask",  {
		"ask(message as String)\nAsks a Yes/No question to the user.\002",
		"ask(message as String, title as String)\nAsks a Yes/No question with a custom title.\001"
	}},
	{ "get_input",  {
		"get_input(label as String, title as String, text as String)\nDisplays an input dialog whose title is `title`, informative text is `label`, and initial value is `text`."
	}},
	{ "open_file_dialog",  {
		"open_file_dialog(message as String)\nDisplays a dialog that lets the user select a file."
	}},
	{ "open_files_dialog",  {
		"open_files_dialog(message as String)\nDisplays a dialog that lets the user select one or more files."
	}},
	{ "save_file_dialog",  {
		"save_file_dialog(message as String)\nDisplays a dialog that lets the user choose a path to save a file."
	}},
	{ "open_directory_dialog",  {
		"open_directory_dialog(message as String)\nDisplays a dialog that lets the user select a directory."
	}},
	{ "create_dialog",  {
		"create_dialog(spec as String)\nCreates a custom dialog from a JSON specification string.\002",
		"create_dialog(spec as Table)\nCreates a custom dialog from a specification table.\001"
	}},
	{ "view_text",  {
		"view_text(path as String, title as String)\nOpens the plain text file `path` in a new dialog with the given title."
	}},
	{ "create_progress_dialog",  {
		"create_progress_dialog(message as String, title as String, count as Integer)\nCreate a progress dialog with the provided message and title, set up for `count` elements."
	}},
	{ "update_progress_dialog",  {
		"update_progress_dialog(value as Integer)\nUpdate the progress dialog to the provided `value`."
	}},
	{ "launch_browser",  {
		"launch_browser(url as String)\nOpens the specified URL in the user's default web browser."
	}},
	{ "clear_console",  {
		"clear_console()\nClears the console."
	}},

	// ── Plugins ─────────────────────────────────────────────────
	{ "create_signal",  {
		"create_signal()\nCreates a new signal and returns its identifier."
	}},
	{ "connect",  {
		"connect(signal as String, f as Function)\nExecutes `f` whenever the signal is emitted."
	}},
	{ "disconnect",  {
		"disconnect(signal as String, f as Function)\nDisconnects a function from a signal."
	}},
	{ "emit",  {
		"emit(signal as String)\nExecutes the functions that are connected to the signal, and returns the list of their results.\002",
		"emit(signal as String, value as Object)\nAs above; the functions receive `value`.\001"
	}},
	{ "get_plugin_version",  {
		"get_plugin_version(name as String)\nReturns the version string of the installed plugin with the given name."
	}},
	{ "get_plugin_resource",  {
		"get_plugin_resource(plugin as String, resource as String)\nReturns the path to a resource file inside the specified plugin."
	}}
};
