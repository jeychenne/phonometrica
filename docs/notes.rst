.. _notes:

Research notes
==============

Phonometrica lets you create and edit **research notes** directly within your project. Notes are rich-text documents
stored as HTML files with the ``.phon-note`` extension. They appear in the **Notes** folder in the file manager,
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

You can also import existing ``.phon-note`` files into the project by right-clicking on the Notes folder
and choosing ``Add files...``.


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

- **Bold** (``Ctrl+B``), **Italic** (``Ctrl+I``), **Underline** (``Ctrl+U``) and **Strikethrough**
  (``Ctrl+Shift+X``).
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
rest of the note.

All formatting is preserved when the note is saved and reopened.


Finding text
------------

Press ``Ctrl+F`` to search the note, or ``Ctrl+H`` to search and replace. The search bar is the same as in script and
annotation views: type the text and press ``Enter`` (or click **Find**) to select the next match, from the cursor; the
search goes on from the top when it reaches the end. Check **Case** for a case-sensitive search and **Regex** to search
with a regular expression (in the replacement, ``\1``, ``\2``... insert the groups of the match). **Replace** replaces
the selected match and selects the next one; **Replace all** replaces every match in the note (one ``Ctrl+Z`` undoes
them all). ``Escape`` closes the search bar.


Saving a note
-------------

Press ``Ctrl+S`` (or ``Cmd+S`` on macOS), or click the **Save** button in the toolbar. The tab title shows
an asterisk (``*``) when the note has unsaved changes. When you close a modified note, Phonometrica will ask
whether you want to save or discard your changes.

Notes are stored as HTML files on disk. They can be opened in any web browser or text editor outside of
Phonometrica if needed. The font of the text is not stored in the file, so that a note always uses the font of the
interface. (Notes saved by earlier versions stored the font they were written in: it is ignored.)


Organizing notes
----------------

Notes live in the **Notes** folder of the file manager. Like other folders in the project, you can create
subfolders to organize your notes by topic, session, or any other criterion. Right-click on the Notes folder
(or a subfolder) and choose ``New folder`` to create a subfolder.
