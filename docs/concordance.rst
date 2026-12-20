.. _concordance-view:

Concordances
============

When you run a query (see :ref:`queries`), the results are displayed in a **concordance view**. A concordance is
a structured table of matches extracted from your corpus, along with metadata and (for acoustic queries) measurement
data. Concordance views provide tools for browsing, playing, filtering, editing, and manipulating query results.

.. screenshot:: concordance
   :alt: A table of vowels with their context, duration and formants, and a summary of the current match in the inspector

   The formants of the vowels of eight speakers.

Concordances are saved as ``.phon-conc`` files in XML format. They are listed in the project tree under a
**Concordances** folder and can be reopened at any time.


Structure of the concordance view
---------------------------------

Toolbar
~~~~~~~

The toolbar at the top of the concordance view provides the following actions:

- |save| **Save**: save the concordance to disk.
- |csv| **Export to CSV**: export the concordance as a text file (CSV) for use in spreadsheet software or R. The export
  dialog lets you choose the field separator and whether to include column :ref:`units <units>` in the headers
  (``F1 [Hz]``, checked by default).
- |play| **Play** / |stop| **Stop**: play (or stop) the sound corresponding to the selected match. If the annotation is bound to a sound file, double-clicking on a row also plays the match.
- **Match** menu, after **Play** and **Stop**: the commands that act on the selected match.

  - |view| **Open in annotation**: open the annotation at the location of the selected match. Depending on the *Display settings* (see below), the annotation opens in a new tab or in a split view beside the concordance.
  - |bookmark| **Bookmark**: bookmark the selected match for later reference. A dialog opens where you can set the bookmark's title (pre-filled with the match value) and add free-form notes. The title appears as the bookmark's label in the file manager; hovering over the bookmark in the tree shows the match, surrounding context, and any notes. Bookmarks are accessible from the project tree under the **Bookmarks** folder.
- |edit| **Edit**: edit the text of the event where the match was found in the original annotation.
- |delete| **Delete rows**: remove the selected row(s) from the concordance.
- **Open in Praat**: if Praat is configured (see :ref:`praat-integration`), open the sound file and
  annotation in Praat at the location of the selected match. This is useful for inspecting a
  measurement or verifying a match using Praat's acoustic analysis tools.

Set operations
~~~~~~~~~~~~~~

Concordances support set operations, which allow you to combine results from different queries:

- |union| **Union** (A ∪ B): combine two concordances, keeping all matches from both.
- |intersect| **Intersection** (A ∩ B): keep only the matches that appear in both concordances.
- |complement| **Complement** (A ∖ B): keep only the matches from the first concordance that do *not* appear in the second.

Each of these operations opens a dialog where you select the other concordance. The result is a new concordance.

Merge
~~~~~

The |merge| **Merge** button performs a *horizontal merge*: it adds columns from another concordance or dataset to the current
concordance, matching rows by position. This is useful, for instance, to combine formant measurements with pitch data for
the same set of tokens. When both tables have a column with the same name but different values, Phonometrica offers to add
the other table's column with a ``(B)`` suffix, since two columns cannot share a name (see :ref:`column names <unique-column-names>`).

.. _import-columns:

Importing columns from a CSV file
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The |importcols| **Import columns** button adds columns from a CSV file (or any delimited text file) to the concordance.
Its menu offers three ways of deciding which line of the file goes with which row of the concordance:

- **Match by ID**: the concordance and the file both have a column of unique identifiers, and each row receives the
  values of the line that has the same ID. IDs must be unique in the concordance; lines of the file whose ID is not
  in the concordance are ignored.
- **Match by line**: the first data line of the file goes to the first row, the second to the second row, and so on.
  The file must have exactly one data line per match. This is useful to bring back data that was exported from the
  concordance and processed in another program.
- **Look up by key**: each row looks up its key in the file and receives the values of the matching line. Unlike an
  ID, the same key can occur on many rows. For instance, if the concordance has the words you searched for and you
  have a lexicon with the frequency, neighborhood density, etc. of each word, look up the match column in the
  lexicon's word column to add these properties to every occurrence of each word.

The dialog shows the first lines of the file. The separator (tab, comma, semicolon, vertical bar, or any other string)
is guessed from the first line and can be changed; fields may be enclosed in double quotes, in which case they can
contain the separator. If the first line does not contain column names, uncheck **First line contains column names**
and the columns are named *Column 1*, *Column 2*, etc.

When matching by ID or by key, choose the key column in the concordance and in the file. Keys are compared after
removing surrounding spaces, and **Ignore case** makes the comparison case-insensitive. A key may occur on several lines
of the file only if these lines have the same values in the columns you import; otherwise Phonometrica cannot tell which
line to use and reports the problem.

Check the columns you want to import. You can rename a new column by double-clicking its name: names must be unique
(see :ref:`column names <unique-column-names>`), so a column whose name is already used in the concordance is proposed
with a ``(CSV)`` suffix.

A value is *missing* when a row has no matching line in the file, or when the file's cell is empty or holds a
missing-value marker (``NA``, ``nan``). You can leave missing cells empty, insert ``nan``, insert a value of your choice,
or report an error, in which case nothing is imported. Before you import, the dialog tells you how many rows found a
line in the file and how many values are missing.

If a column name in the file ends with a :ref:`unit <units>` (``F1 [Hz]`` or ``F1::Hz``), the new column is named
``F1`` and gets the unit ``Hz``, which is shown after its name in the list. Right-click a name to set or change its
unit before importing.

A column whose values are all numbers (or missing) is imported as a numeric column; any other column is imported as
text. Note that a custom value for missing cells that is not a number (e.g. ``unknown``) makes the column a text column.
Importing columns can be undone with ``Ctrl+Z``.

Filtering
~~~~~~~~~

The |filter| **Filter** button shows or hides the **filter bar** below the toolbar. The filter bar lets you define
one or more filter rules to restrict which rows are displayed. Each rule consists of a column, an operator, and a value,
and the rules read like a sentence: *Where* [column] [operator] [value], *and* … Click **Add rule** to add one, and the
cross at the end of a rule to remove it. The available operators depend on the column type:

- For text columns: *equals*, *not equals*, *contains*, *does not contain*, *matches regex*, and *is one of* (select from the unique values in the column).
- For numeric columns: *=*, *≠*, *<*, *≤*, *>*, *≥*.
- For all columns: *is missing* and *is not missing*, which take no value.

A **missing value** is a cell without a value: an empty cell, or one that contains ``nan`` (what a measurement that could not be
made is shown as, for instance the pitch of an unvoiced sound), ``NaN``, ``NA`` or ``undefined``. The comparisons *<*, *≤*, *>* and
*≥* never match a missing value, so a rule such as *F0 > 100* also leaves out the rows where F0 is missing. Use *is not missing* to
keep only the rows that have a value in a column, and *is missing* to see those that do not (typing ``nan`` as the value of *=* or
*≠* does the same).

With two rules or more, **Show rows that match** chooses how they combine: **all rules** (the default: a row must
satisfy every rule to be displayed) or **any rule** (a row is displayed if it satisfies at least one of them). The word
before each rule follows the choice (*and* or *or*).

A rule stays on its column when the columns change. If the column is no longer shown, for instance because you switched
between the wide and the long format or deleted it, the rule is not applied: the filter bar names the column, and the
rule applies again once the column is back. **Clear** also removes these rules.

**Add as a column**, on the right of the filter bar, adds a column of 0s and 1s that marks the rows that match the
current filter, for instance to use it as a predictor in an analysis.
When a filter is active, the count label at the top of the table shows both the number of visible rows and the total
number of rows (``148 of 2,164 matches``). The |clearfilter| **Clear** button, shown once there are filter rules,
removes them all.

The |subset| **Subset** button (also shown once there are filter rules) creates a new concordance containing only the currently visible (filtered) rows. This is
useful for extracting a subset of your data based on specific criteria. In long format, a row is a measurement point: if
the filter hides some points of a match, the match keeps the others, and the missing points are empty (``nan``) in wide
format.

Metric columns
~~~~~~~~~~~~~~

The |sigma| **Metric column** button opens a dialog that lets you compute a distance metric on a numeric column,
optionally grouped by a categorical variable. The available metrics are:

- **z-score**: (x − mean) / standard deviation.
- **Modified z-score**: based on the median and median absolute deviation (MAD), more robust to outliers.
- **Absolute z-score** and **absolute modified z-score**: unsigned versions of the above.
- **Mahalanobis distance**: multivariate distance from the group centroid.

The computed metric is added as a new column. You can optionally create an automatic filter rule (e.g. keep only
rows where the absolute z-score is less than 3) to identify and exclude outliers.

To choose a threshold for the Mahalanobis distance, count the columns used in the computation. These values leave out the most
distant 5 % or 1 % of the tokens of a normal distribution:

=====================  =======  =======
Columns                95 %     99 %
=====================  =======  =======
2 (F1 × F2)            2.45     3.03
3 (F1 × F2 × F3)       2.80     3.37
=====================  =======  =======

The 95 % threshold suits most phonetic data. Prefer 99 % when a category has peripheral tokens that you want to keep.

Vowel normalization
~~~~~~~~~~~~~~~~~~~

The |normvowel| **Normalize vowels** button opens a dialog for applying speaker-intrinsic vowel normalization
to formant columns. Four methods are available: Lobanov, Nearey 1 (per-formant), Nearey 2 (uniform), and
Watt & Fabricius. See :ref:`vowel-normalization` for a detailed description of each method and usage
instructions.

Analyze
~~~~~~~

The |stats| **Analyze** button opens an :ref:`analysis view <analysis-view>` for the concordance, where you can fit
statistical models to your data.


Display settings
~~~~~~~~~~~~~~~~

The |display| **Display settings** menu controls which column groups are visible:

- **Match info**: file name, layer index, start time, and end time.
- **Context**: left and right context (for text concordances using the KWIC model).
- **Metadata**: file description and properties. A property only has a column if at least one of the files
  behind the concordance's matches has a value for it: properties that are defined in the project but unused by
  these files are left out. The property columns are updated when you edit a file's properties or remove matches,
  and the same columns are used when the concordance is exported or accessed from a script.
- **Long format** (acoustic queries with n-point data): toggle between wide format (one row per match, with
  a group of columns for each measurement point) and long format (one row per measurement point, which is
  often more convenient for statistical analysis). This option is only available for queries measured at n points.
  Queries measured at a fixed step (*Every (ms)*) are always in long format, since their matches have different
  numbers of points (see :ref:`measurement-points`). In long format, **Delete row(s)** removes the whole match that
  the selected rows belong to. The values that are the same for every point of a match (file, times, context,
  targets...) are shown on its first row only, and a line separates the matches; they are still there for
  filtering, sorting and export. A column that you add in long format has one value per point. In wide format, it is
  shown as one column per point if its values differ within a match, and as a single column otherwise.
- **Open matches in split view**: when checked, clicking *Open in annotation* opens the annotation beside the
  concordance; otherwise it opens in a new tab.
- **Highlight targets**: show the target column(s) in bold red to make them easier to identify.

Scales menu
~~~~~~~~~~~

For acoustic concordances (formant, pitch, or intensity queries), a |scales| **Scales** menu appears in the toolbar.
It lets you toggle the display of values in alternative perceptual scales:

- **Formant concordances**: toggle ERB (equivalent rectangular bandwidth) and/or Bark columns, computed on the fly from the raw Hertz values.
- **Pitch concordances**: toggle semitone and/or ERB-rate columns.
- **Merged columns**: if you have added acoustic columns from another concordance via Merge, separate scale toggles appear for the merged data.


Table features
--------------

Each column header shows the column's type, **#** for a numeric column or **Aa** for a text column, before its name
and its unit. Numbers are aligned on the right. The text of the matches (targets and contexts) is in the font of the
annotations, which covers the IPA; the targets are in bold when *Highlight targets* is on. The left context is
aligned on the right and cut off on its left, so that the words next to the target stay visible; hover over a
context to read it in full, or widen its column. Measurements and times are shown as the query wrote them (with the
precision set in the :ref:`preferences <preferences>`); in other columns, such as imported ones, numbers written with
many decimals are shown rounded, and the full value appears when you hover over them (editing, filtering, sorting and
copying use the full value).

The Selection tab of the :ref:`inspector <inspector>` shows the match of the current row (its target in context, its
file and times, its measurements, with buttons to play it, open it in its annotation and bookmark it), then a summary
of the column of the current cell: statistics and a histogram for a numeric column, the frequency of each level for a
text column.

The concordance table supports the following interactions:

- **Double-click** on a row to play the match (if a sound file is bound).
- **Double-click** on a base cell (match text or auxiliary column) to edit it in place. Edits are added to the undo/redo stack and can be reverted with ``Ctrl+Z``.
- **Right-click** on a row to open a context menu with *Play match*, *View in annotation*, *Open in Praat* (if configured), *Bookmark*, *Edit event text*, and *Delete row(s)*.
- **Right-click on a column header** to access column-level operations: *Sort ascending*, *Sort descending*, *Rename column*, *Set unit*, *Recode* (for text columns), and *Transform* (for numeric columns).

Sorting
~~~~~~~

You can sort the concordance by any column by right-clicking on the column header and choosing *Sort ascending*
or *Sort descending*.

Numbers are sorted by value and text alphabetically, ignoring case; in a column that mixes them, numbers come before
text in ascending order. Missing values (empty cells and ``nan``) are always placed at the end, whether the column is
sorted in ascending or in descending order, so that the highest and the lowest values are both easy to find.

Renaming columns
~~~~~~~~~~~~~~~~

Double-click on a column header (or right-click and choose *Rename*) to give it a custom alias. This is useful
for giving short, descriptive names to acoustic measurement columns (e.g. renaming ``F1`` to ``F1_Hz``).

.. _unique-column-names:

Column names must be **unique**. Phonometrica refuses any operation that would give two columns the same name and
shows an error instead, leaving the concordance unchanged: renaming a column, adding a column (recoding,
transforming, normalizing vowels, applying a coding protocol, or from a script), and merging. A name is taken if it is
the current name of a column, the original name of a renamed column, or the name of a measurement column that only
appears in the other layout (wide or long) of an acoustic concordance. For instance, a coding protocol with a field
called ``Left context`` cannot be applied to a concordance that shows the left context; rename the field in the
protocol first.

Units
~~~~~

Columns can have a :ref:`unit <units>`, shown after their name in the header. The measurement columns of acoustic
concordances get theirs automatically (F1 in Hz, intensity in dB, durations in ms or s...). Right-click a header and
choose **Set unit...** to give a column a unit or change it, and **Reset unit** to go back to the unit of an acoustic
measurement.

Recoding columns
~~~~~~~~~~~~~~~~

Right-click on a text column header and choose **Recode values...** to open the recode dialog. This creates a new column
where values have been remapped according to a mapping table. For example, you could recode detailed phonetic
transcriptions into broader phonological categories.

Transforming columns
~~~~~~~~~~~~~~~~~~~~

Right-click on a numeric column header and choose **Transform...** to open the transform dialog. This creates a
new column by applying a mathematical formula to each value. For instance, you can convert Hertz values to Bark
using ``bark(x)`` or log-transform durations using ``log(x)``. See :ref:`transform` for the full list of available
functions.

.. _applying-coding-protocols:

Applying coding protocols
~~~~~~~~~~~~~~~~~~~~~~~~~

A **coding protocol** is a description of a coding scheme (such as the numeric schwa coding used in the PFC project)
which tells Phonometrica how to split each coded value into its constituent fields and, optionally, how to replace
raw codes with human-readable labels. Protocols are JSON documents stored in ``.phon-protocol`` files (plugins may also
use ``.json`` files). See :ref:`page-plugins` for the full specification of the protocol format, and
:ref:`protocol-queries` to search the corpus with a protocol.

There are two ways to attach a protocol to a concordance column. Both are available on the right-click menu of any
text column header:

- **Apply coding protocol...** opens a file picker; pick an existing protocol and Phonometrica creates one
  new column per field in the protocol, to the right of the existing columns. Raw codes are replaced with the labels
  defined in the protocol; values that do not match any label are kept as-is so that no information is lost.

- **Build coding protocol...** opens the protocol builder (see below). The clicked column supplies sample input for
  the live preview, and the protocol can be applied directly from the dialog when you're happy with it. This is the
  recommended entry point when you don't already have a protocol for your coding scheme.

Each field becomes a column named after the field, so field names must differ from each other and from the
concordance's existing columns: otherwise the protocol is not applied and no column is added (see
:ref:`column names <unique-column-names>`).

If some rows do not match the protocol, or contain field values that aren't defined in the protocol, Phonometrica
will display a warning summarising how many rows are affected. Non-matching rows are left blank across all new
columns; rows with undefined field values keep the raw code in the affected columns.

.. note::

    A coding protocol can also be used upstream, as a controlled vocabulary, to check the labels of an annotation
    layer and find those that are not valid codes before you query them: see :ref:`validate-labels`.


Building a coding protocol
~~~~~~~~~~~~~~~~~~~~~~~~~~

The protocol builder is an interactive dialog for creating or editing a coding protocol without writing JSON by hand.
It can be launched in three ways:

- From **Tools > Build coding protocol...** (standalone mode). The sample area starts empty; type or paste coded
  values directly into it to test the protocol as you build it. In this mode the dialog does not block the main window,
  so that you can look at your data while you build the protocol.

- From the right-click menu of a protocol in the ``Queries`` folder of the file manager, via **Edit protocol...**,
  which opens the builder (in standalone mode) with that protocol.

- From a concordance column's right-click menu, via **Build coding protocol...** The first ten values of the column
  are copied into the sample area automatically, and the dialog's **Apply** button becomes available to apply the
  protocol directly to that column.

The dialog is divided into three panes. The **field list** on the left lets you add, remove, and reorder fields.
The **field editor** in the middle configures the selected field: its name, the ``match_all`` regular expression
(which must match every possible value of that field), and a table of ``match`` / ``label`` pairs that translate raw
codes into human-readable labels. The **preview** on the right shows the sample text split into columns according
to the current protocol. Each row is marked ✓ (fully translated), ⚠ (matched the protocol but contains one or more
values not defined in the label table), or ✗ (did not match the protocol at all).

Above the panes you can set the protocol's name, the **layer** to search when the protocol is used in a query (a
regular expression matching the layer's name; leave empty to search every layer), the **separator** that appears
between fields in a coded value (leave empty when fields are concatenated directly, as in ``1412``), and whether the
protocol is **case-sensitive**.

.. screenshot:: protocol-builder
   :alt: The fields of a protocol, the labels of the values of one field, and sample codes with their translation

   A protocol for coding schwas. The last sample code does not match it.

At the bottom of the dialog, **Load...** reads an existing protocol into the builder; the menu lists the protocols of
the project and those of the plugins, plus a **Browse file system...** entry for arbitrary paths. **Save...** writes
the current protocol to a ``.phon-protocol`` file via a file dialog, and adds it to the ``Queries`` folder of the
project (unless you saved it in a plugin). In standalone mode, **Search...** opens the query form of the protocol as it
stands, without saving it, so that you can try it on your corpus. **Apply...** is enabled only when the dialog was
launched from a concordance column and applies the current protocol to that column.


Keyboard shortcuts
------------------

Playback, stop, and row deletion in concordance views are available via the toolbar, the right-click
context menu, and double-click (which plays the match when a sound file is bound). No dedicated key
bindings are currently registered for these actions.


.. |save| image:: ../icons/save.svg
    :height: 16px
    :width: 16px

.. |csv| image:: ../icons/file-spreadsheet.svg
    :height: 16px
    :width: 16px

.. |play| image:: ../icons/play.svg
    :height: 16px
    :width: 16px

.. |stop| image:: ../icons/square.svg
    :height: 16px
    :width: 16px

.. |view| image:: ../icons/file-search-corner.svg
    :height: 16px
    :width: 16px

.. |bookmark| image:: ../icons/book-marked.svg
    :height: 16px
    :width: 16px

.. |edit| image:: ../icons/pencil-line.svg
    :height: 16px
    :width: 16px

.. |delete| image:: ../icons/grid-2x2-x.svg
    :height: 16px
    :width: 16px

.. |union| image:: ../icons/set-union.svg
    :height: 16px
    :width: 16px

.. |intersect| image:: ../icons/set-intersection.svg
    :height: 16px
    :width: 16px

.. |complement| image:: ../icons/set-complement.svg
    :height: 16px
    :width: 16px

.. |merge| image:: ../icons/merge-tables.svg
    :height: 16px
    :width: 16px

.. |importcols| image:: ../icons/import-columns.svg
    :height: 16px
    :width: 16px

.. |filter| image:: ../icons/filter.svg
    :height: 16px
    :width: 16px

.. |clearfilter| image:: ../icons/filter-x.svg
    :height: 16px
    :width: 16px

.. |subset| image:: ../icons/scissors.svg
    :height: 16px
    :width: 16px

.. |sigma| image:: ../icons/sigma.svg
    :height: 16px
    :width: 16px

.. |stats| image:: ../icons/statistics.svg
    :height: 16px
    :width: 16px

.. |display| image:: ../icons/display.svg
    :height: 16px
    :width: 16px

.. |scales| image:: ../icons/ruler.svg
    :height: 16px
    :width: 16px

.. |normvowel| image:: ../icons/vowel-space.svg
    :height: 16px
    :width: 16px
