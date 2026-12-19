.. _notes:

Research notes
==============

Phonometrica lets you create and edit **research notes** directly within your project. Notes are formatted documents
(headings, lists, bold, links...) stored in `Markdown <https://commonmark.org>`_, a plain-text format that any text
editor can open, in files with the ``.md`` extension. They appear in the **Notes** folder in the file manager,
alongside your corpus files, queries, data tables, and scripts. This makes it easy to keep methodological remarks,
coding decisions, preliminary observations, and any other free-form text together with the data they relate to.


Creating a note
---------------

There are several ways to create a new note:

- Choose ``File > New > New note`` from the menu bar.
- Right-click on the **Notes** folder (or any subfolder within it) in the file manager and choose ``New note``.

A new, untitled note will open in the viewer. You can start typing immediately. When you save for the first time
(``Ctrl+S`` on Windows/Linux, ``Cmd+S`` on macOS), Phonometrica will ask you to choose a file name and location.
Once saved, the note is registered with the project and appears in the file manager.

You can also add existing notes to the project by right-clicking on the Notes folder and choosing ``Add files...``:
Markdown files (``.md``), written with Phonometrica or with any other editor, and ``.phon-note`` files, the notes of
Phonometrica before version 1.0 (see :ref:`notes-markdown`).


Editing a note
--------------

The note is shown as a page: a column of text of a comfortable width, on the left of the view. The text uses the font
and the colours of the interface, in the light and the dark theme alike. The toolbar formats the text:

**Paragraph style**

- The drop-down menu switches the current paragraph (or the selected paragraphs) between normal text and three heading
  levels (Heading 1, Heading 2, Heading 3). Pressing ``Enter`` at the end of a heading starts a paragraph of normal
  text.

**Text style**

The buttons are highlighted when the text at the cursor has the style. They apply to the selection, or to what you
type next.

- **Bold** (``Ctrl+B``), **Italic** (``Ctrl+I``) and **Strikethrough** (``Ctrl+Shift+X``).
- **Code** (``Ctrl+E``): shows the text in the code font, for instance the name of a script, a column or a layer.

**Lists**

- **Bulleted list** (``Ctrl+Shift+8``), **Numbered list** (``Ctrl+Shift+7``) and **Checklist** (``Ctrl+Shift+9``)
  turn the current paragraph (or the selected paragraphs) into a list, or back into normal text if they already are
  in a list of that kind. In a list of another kind, the whole list changes kind.
- In a checklist, click the box of an item to tick it or untick it. New items are not ticked.

**Links**

- **Link** turns the selected text into a link: type the address (for instance a web page, or a file on your
  computer). Without a selection, the address is inserted as the text of the link. On a link, the same button changes
  its address; leave the address empty to remove the link.
- Hover over a link to see its address, and hold ``Ctrl`` (``Cmd`` on macOS) and click it to open it.

**Clear formatting** (``Ctrl+\``) removes the text styles of the selection (bold, italic, code...), but keeps its
links.

When you paste text copied from another application (a web page, a word processor...), its structure is kept
(headings, lists, bold, italic, links...), but not its font, its size and its colours: the pasted text looks like the
rest of the note. Underlining, superscripts, subscripts and small capitals are not kept either, because Markdown has
no way to store them.

All the formatting that the editor offers is preserved when the note is saved and reopened.


Finding text
------------

Press ``Ctrl+F`` to search the note, or ``Ctrl+H`` to search and replace. The search bar is the same as in script and
annotation views: type the text and press ``Enter`` (or click **Find**) to select the next match, from the cursor; the
search goes on from the top when it reaches the end. Check **Case** for a case-sensitive search and **Regex** to search
with a regular expression (in the replacement, ``$1``, ``$2``... or ``${n}`` insert the groups of the match, ``$0`` the
whole match and ``$$`` a dollar sign, as in the scripts' :func:`replace`). **Replace** replaces
the selected match and selects the next one; **Replace all** replaces every match in the note (one ``Ctrl+Z`` undoes
them all). ``Escape`` closes the search bar.


Saving a note
-------------

Press ``Ctrl+S`` (or ``Cmd+S`` on macOS), or click the **Save** button in the toolbar. The tab title shows
an asterisk (``*``) when the note has unsaved changes. When you close a modified note, Phonometrica will ask
whether you want to save or discard your changes.

The first time you save a new note, Phonometrica asks for a file name; the note is saved as a Markdown file
(``.md``). Fonts and colours are not stored in the file, so that a note always uses the font and the colours of the
interface.


.. _notes-markdown:

Notes in Markdown
-----------------

A note is a Markdown file: plain text in which the formatting is written with a few characters. For example, a heading
starts with ``#``, ``**bold**`` is bold, ``*italic*`` is italic, a bulleted list is a series of lines starting with
``-``, and an item of a checklist starts with ``- [ ]`` (``- [x]`` once it is ticked). You never need to type these
characters: the editor writes them when it saves the note, and shows the formatting when it opens it. But the file can
be read and edited in any text editor, shown on sites such as GitHub, and compared line by line with a version control
system. Phonometrica follows CommonMark, the standard version of Markdown, with GitHub's extensions for strikethrough
and checklists.

When Phonometrica saves a note, it always writes it in the same way, so that saving a note that has not changed does
not change the file. Characters that would otherwise be read as formatting are escaped with a backslash: if you type
``2*3`` in a note, the file holds ``2\*3``. Square brackets, such as those of a phonetic transcription (``[ʁ]``), are
left as they are. Empty paragraphs are not kept: Markdown separates paragraphs with a blank line, and has no way to
store an empty one.

**Metadata.** The properties and the description of a note (see :ref:`properties <properties>`) are stored at the top
of the note, as YAML front matter: a block between two lines of three dashes, which Pandoc, Quarto, Obsidian and many
other programs use for the same purpose (GitHub shows it as a table). For example::

    ---
    description: Outliers found in the second session
    Speaker: F03
    Age: 34
    ---

    # Outliers
    ...

The editor does not show this block: properties are edited in the inspector, as for any other file. Values that are
not quoted are read as numbers (``34``) or Booleans (``true``, ``false``) when they look like one, and as text
otherwise; a quoted value (``"34"``) is always text. A value whose type differs from the type of its category in the
project is not read as a property. Other entries of the front matter, such as lists of tags written by another program,
are not properties either, but they are kept when Phonometrica saves the note, and so is any entry whose value did not
change.

**Markdown written elsewhere.** Notes written with another editor can use a few things that the toolbar does not offer:
code blocks, block quotes, horizontal lines and headings of levels 4 to 6. They are shown and kept when the note is
saved. In a code block, ``Enter`` starts a new line of code, and ``Enter`` on an empty line ends the block. Some
other things cannot be kept by the editor: tables, images, HTML, footnotes, and list items that hold more than one
paragraph. A note that uses them opens read-only, with a bar that says what it holds, so that saving it cannot change
those parts by accident. Click **Edit anyway...** to edit it all the same: Phonometrica says which parts will be
simplified when you save the note (a table becomes lines of text, for instance).

**Notes from earlier versions.** Before version 1.0, notes were stored as HTML in ``.phon-note`` files. Phonometrica
still opens them, and saves them in Markdown the next time you save them, under the same name. The only formatting
that is lost is underlining. Note that a note saved in this way can no longer be opened with its formatting by
Phonometrica 0.9, which would show the Markdown text as it is.


Organizing notes
----------------

Notes live in the **Notes** folder of the file manager. Like other folders in the project, you can create
subfolders to organize your notes by topic, session, or any other criterion. Right-click on the Notes folder
(or a subfolder) and choose ``New folder`` to create a subfolder.
