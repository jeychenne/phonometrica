.. _modules:

Modules
=======

If several scripts need the same functions, store them in a separate file, which is called a *module*, rather than copying them. Any script can be used as a module.

Creation and use
----------------

Create a script ``vowel_tools.phon`` with the following content:

.. code:: phon

    # vowel_tools.phon
    const VERSION = "0.1"

    function is_long(label as String)
        return ends_with(label, "ː")
    end

In another script in the same folder, load the module with ``import``, followed by the name of the file without its extension:

.. code-block:: phon
   

    import vowel_tools

    print(is_long("aː"))               # true
    print(vowel_tools.VERSION)         # 0.1

The functions of a module can be used directly, whereas its variables, constants and classes must be preceded by the name of the module, as in ``vowel_tools.VERSION``. For a class ``Vowel`` declared in the module, write ``vowel_tools.Vowel(...)`` to create an instance, and ``v as vowel_tools.Vowel`` for the type of a parameter or a field.

``import`` must appear at the top level of the script, outside any function or block. Modules are loaded before the script starts: a module that cannot be found stops the script before its first line, and cannot be caught with ``try``. The content of a module is executed before the script that imports it, even if ``import`` is not on the first line.

There are several variants:

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Instruction
     - Effect
   * - ``import vowel_tools as vt``
     - Gives a shorter name to the module: ``vt.VERSION``
   * - ``import vowel_tools for VERSION``
     - Makes a variable, a constant or a class directly available: ``VERSION``
   * - ``import vowel_tools for VERSION as V``
     - Makes it available under another name: ``V``
   * - ``import vowel_tools for *``
     - Makes all the variables, constants and classes directly available
   * - ``import vowel_tools, pfc_utils as pu``
     - Imports several modules on one line

The content of a module is executed once, when it is first imported, and its variables keep their value from one script to the next. If you modify the file, the new version is automatically used the next time you run a script, as well as the new version of the modules that import it. A module that is read again starts afresh: its variables get their initial value, and a function that you deleted no longer exists.

The variables of a module cannot be modified through its name: an assignment such as ``vowel_tools.count = 0`` is an error. A function of the module can modify them, and so can a script that imports a variable with ``for``, since the name then designates the variable of the module itself.

Private elements
----------------

All the functions, variables and classes of a module are public, unless they are declared with ``local``:

.. code:: phon

    local var cache = {}

    local function check_label(label as String)
        assert(not is_empty(label), "empty label")
    end

    local class Candidate
        field label = ""
    end

Public functions are available in all the scripts once the module is loaded. A function becomes a new :ref:`version <function-overloading>` of any function of the same name, defined in another module or in the script: if its parameters have different types, both versions coexist, but if they have the same types, the last one replaces the other. Declare as ``local`` everything that other scripts do not need.

Conversely, ``global var`` creates a variable that all the scripts share until Phonometrica is closed. It can only be declared at the top level of a script, outside any function. Use it only if there is no other solution.

Location of the modules
-----------------------

A module is first searched for in the folder of the script that imports it. In a :ref:`plugin <page-plugins>`, the modules are thus in the folder ``Scripts``, with the scripts that use them. Phonometrica then searches the folders listed in the environment variable ``PHON_MODULE_PATH``, separated by colons (semicolons on Windows), which makes it possible to share modules between projects.

Finally, it searches the folder ``Scripts`` of the plugins that are installed. Any script can thus use the modules of a plugin: if the plugin PFC contains the module ``pfc_utils.phon``, write ``import pfc_utils``. This also works if the script is executed from the command line with ``phonometrica -r``, although the plugins themselves are not loaded in this case. If several plugins have a module of the same name, the first one is used: the plugins that are supplied with Phonometrica come first, then those of the user, in the alphabetical order of their folders.

In each folder, ``import vowel_tools`` looks for a file ``vowel_tools.phon``, then for a folder ``vowel_tools`` that contains a file ``initialize.phon``. A module made of several files can thus be stored in a folder of its own.

Recommendations for shared scripts
----------------------------------

If you intend to share your scripts, we recommend the following conventions:

- Declare as ``local`` the functions and variables that are only used inside the file.
- Add a prefix that is specific to your project to public names, for example ``pfc_utils`` for a module and ``pfc_split_code`` for a function.
- Write names in lowercase with underscores, as in ``get_vowel_height``. Choose explicit names rather than short ones.
- Indicate the types of the parameters.
- Check the arguments, and write error messages that mention the file or the label that caused the problem (see :doc:`errors`).
