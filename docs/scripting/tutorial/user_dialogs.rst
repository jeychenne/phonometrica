.. _page-user-dialogs:

Dialogs
=======

A script can ask its user for information, for example the files to process or the name of a layer. Simple questions only require one function; for several questions, you can create your own dialog.

Simple questions
----------------

.. code:: phon

    info("The script is finished")                          # displays a message

    if ask("Do you want to continue?") then                 # true if the answer is yes
        var name = get_input("Layer:", "Name of the layer", "phones")
        var path = save_file_dialog("Save the results")
    end

All these functions are described in the :doc:`reference </scripting/api/user_interaction>`.

Custom dialogs
--------------

The function ``create_dialog`` displays a dialog that is described by a table. Its key ``items`` contains the elements, from top to bottom:

.. code:: phon

    var answer = create_dialog({
        "title": "Vowel durations",
        "width": 350,
        "items": [
            { "type": "label", "text": "Layer that contains the vowels:" },
            { "type": "field", "name": "layer", "default": "phones" },
            { "type": "check_box", "name": "stressed", "text": "Stressed vowels only", "default": true }
        ]
    })

    if answer then
        print("Layer: {answer["layer"]}")
        print("Stressed only: {answer["stressed"]}")
    end

If the user clicks **OK**, the result is a table that contains the value of each element, under the key that corresponds to its ``name``. If they click **Cancel**, the result is ``null``, and nothing must be done.

The dialog itself has the following keys:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``title``
     - Title of the window
   * - ``items``
     - List of the elements
   * - ``width``, ``height``
     - Initial size, in pixels (optional)
   * - ``yes_no``
     - ``true`` to display **Yes** and **No** instead of **OK** and **Cancel**

.. screenshot:: dialog-basic
   :alt: A dialog with a line of text and the buttons Yes and No

Elements
--------

Each element is a table, whose key ``type`` indicates its nature. Those that contain a value must have a ``name``, and the key ``default`` determines their initial value (except for a ``check_list``, in which nothing is ticked at first).

Text
~~~~

A ``label`` displays a text:

.. code:: phon

    { "type": "label", "text": "This is a label" }

.. screenshot:: dialog-label
   :alt: A dialog with a label

Text field
~~~~~~~~~~

A ``field`` contains one line of text. Its value is a ``String``:

.. code:: phon

    { "type": "field", "name": "layer", "default": "some default text" }

.. screenshot:: dialog-field
   :alt: A field with the default text

File
~~~~

A ``file_selector`` contains the path of a file, with a button to select it. Its ``title`` is that of the window for the selection, and ``filter`` indicates the accepted files. Add ``"save": true`` to choose a file that will be created:

.. code:: phon

    {
        "type": "file_selector", "name": "path", "title": "Select text file...",
        "default": "output.txt", "filter": "CSV (*.txt *.csv *.tsv)", "save": true
    }

.. screenshot:: dialog-file-selector
   :alt: A field with the path output.txt, followed by a Browse button

Check box
~~~~~~~~~

The value of a ``check_box`` is ``true`` if it is ticked, and ``false`` otherwise:

.. code:: phon

    { "type": "check_box", "name": "overwrite", "text": "Overwrite file if it exists", "default": true }

.. screenshot:: dialog-check-box
   :alt: A checked box followed by its text

Single choice
~~~~~~~~~~~~~

``radio_buttons`` and ``combo_box`` offer a choice between several ``values``. The former displays them all, and can have a ``title``; the latter is a drop-down list, which is preferable for long lists. The result is the **position** of the selected value,
starting from 1, and not the value itself:

.. code:: phon

    {
        "type": "radio_buttons", "name": "tough_choice", "title": "Tough choice",
        "values": ["blue pill", "red pill"], "default": 1
    }

.. screenshot:: dialog-radio-buttons
   :alt: A group with two options, the first one selected

.. code:: phon

    { "type": "combo_box", "name": "choice", "values": ["blue pill", "red pill"], "default": 2 }

.. screenshot:: dialog-combo-box
   :alt: A drop-down list showing its current choice

Multiple choice
~~~~~~~~~~~~~~~

A ``check_list`` displays a list of values that can be ticked. The result is the list of the ticked values. The optional key ``labels`` provides a shorter text for each value, for example the name of a file instead of its path:

.. code:: phon

    {
        "type": "check_list", "name": "annotations",
        "labels": ["s03m15m1.TextGrid", "s06f18m1.TextGrid"],
        "values": ["/home/ana/Corpus/s03m15m1.TextGrid", "/home/ana/Corpus/s06f18m1.TextGrid"]
    }

.. screenshot:: dialog-check-list
   :alt: A list of annotations, each with a check box

Button
~~~~~~

A ``button`` executes the code in its key ``action``. Its ``position`` can be ``left``, ``center`` or ``right``; otherwise, the button occupies the whole width:

.. code:: phon

    { "type": "button", "label": "test", "action": "print('button clicked!')", "position": "left" }

.. screenshot:: dialog-button
   :alt: A dialog with a small button on the left

Layout
~~~~~~

Elements are placed below each other. To place some of them side by side, gather them in a ``container``. Its key ``orientation`` can be ``horizontal`` (the default) or ``vertical``:

.. code:: phon

    { "type": "container", "items": [
        { "type": "button", "label": "button 1", "action": "info('First button')" },
        { "type": "button", "label": "button 2", "action": "info('Second button')" }
    ]}

.. screenshot:: dialog-container
   :alt: Two buttons side by side, which fill the width of the dialog

Two elements adjust the space in a container. ``{ "type": "spacing", "size": 20 }`` adds an empty space, in pixels, and ``{ "type": "stretch" }`` fills the remaining space. In the following dialog, for example, there is a spacing between the buttons and
a stretch after them:

.. screenshot:: dialog-spacing
   :alt: Two buttons on the left, separated by a space

Complete example
----------------

The following script asks which annotations must be exported, and how. The list of the annotations is calculated before the dialog is created:

.. code:: phon

    var labels = []
    var paths = []

    for annot in get_annotations() do
        append(labels, get_base_name(annot.path))
        append(paths, annot.path)
    end

    var answer = create_dialog({
        "title": "Transphon",
        "width": 300,
        "items": [
            { "type": "label", "text": "Choose output file:" },
            { "type": "file_selector", "name": "path", "title": "Select text file...", "save": true },
            { "type": "label", "text": "Select layers separated by a comma, or leave empty to process all layers:" },
            { "type": "field", "name": "layers", "default": "1" },
            { "type": "label", "text": "Choose annotations:" },
            { "type": "check_list", "name": "annotations", "labels": labels, "values": paths },
            { "type": "label", "text": "Choose event separator:" },
            { "type": "radio_buttons", "name": "separator", "values": ["space", "new line", "none"] }
        ]
    })

    if answer then
        var separators = [" ", "\n", ""]
        var separator = separators[answer["separator"]]

        for path in answer["annotations"] do
            print("Exporting {path} to {answer["path"]}")
        end
    end

.. screenshot:: dialog-transphon
   :alt: A dialog with an output file, the layers, the annotations and the event separator

To make such a script available in the menu **Tools**, add it to a :ref:`plugin <page-plugins>`.
