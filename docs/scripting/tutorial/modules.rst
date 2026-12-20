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

The functions and the classes of a module can be used directly, whereas its variables and constants must be preceded by the name of the module.

There are several variants:

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Instruction
     - Effect
   * - ``import vowel_tools as vt``
     - Gives a shorter name to the module: ``vt.VERSION``
   * - ``import vowel_tools for VERSION``
     - Makes a variable directly available: ``VERSION``
   * - ``import vowel_tools for *``
     - Makes all the variables directly available

The content of a module is executed once, when it is first imported. If you modify the file, the new version is automatically used the next time you run a script.

Private elements
----------------

All the functions and variables of a module are public, unless they are declared with ``local``:

.. code:: phon

    local var cache = {}

    local function check_label(label as String)
        assert(not is_empty(label), "empty label")
    end

Public functions are available in all the scripts once the module is loaded, so a function may replace another one that has the same name and the same types of parameters. Declare as ``local`` everything that other scripts do not need.

Conversely, ``global var`` creates a variable that all the scripts share until Phonometrica is closed. Use it only if there is no other solution.

Location of the modules
-----------------------

A module is first searched for in the folder of the script that imports it. In a :ref:`plugin <page-plugins>`, the modules are thus in the folder ``Scripts``, with the scripts that use them.

Recommendations for shared scripts
----------------------------------

If you intend to share your scripts, we recommend the following conventions:

- Declare as ``local`` the functions and variables that are only used inside the file.
- Add a prefix that is specific to your project to public names, for example ``pfc_utils`` for a module and ``pfc_split_code`` for a function.
- Write names in lowercase with underscores, as in ``get_vowel_height``. Choose explicit names rather than short ones.
- Indicate the types of the parameters.
- Check the arguments, and write error messages that mention the file or the label that caused the problem (see :doc:`errors`).
