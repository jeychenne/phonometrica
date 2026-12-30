.. title:: Coding protocols for linguistic variables
.. meta::
   :description: Describe the coding scheme of a linguistic variable, search the coded data, validate the labels and measure the agreement between two coders.

.. _applying-coding-protocols:

Coding protocols
================

In many corpora, linguistic variables are coded with compact symbols. In the PFC project, for example, the code ``0412`` summarizes the realization of a schwa, its
position in the word and its left and right contexts. A **coding protocol** describes such a coding scheme. Once Phonometrica knows the protocol, you can:

- search the corpus by ticking the values that you are looking for, instead of writing a regular expression;
- split the codes of a concordance into one column per variable, with readable labels;
- check that all the labels of a layer are valid codes (see :ref:`validate-labels`);
- measure the agreement between two people who coded the same recording, for the whole code and for each variable (see :ref:`compare-layers`).

A protocol is a file with the extension ``.phon-protocol``. The protocols of a project are in the folder **Queries** of the file manager. Others may be provided by
:ref:`plugins <page-plugins>`.

.. _protocol-queries:

Search with a protocol
----------------------

Double-click a protocol in the file manager, or choose it in ``Analysis > Find with coding protocol``. Then tick the values that you are looking for in each field.
If no value is ticked in a field, all its values are accepted. The other settings are those of a :ref:`text query <text-queries>`.

If **Split result into one column per field** is ticked, the concordance contains one column per variable.

A query that was made with a protocol can be saved and modified like any other query. If the protocol is missing, for example because its plugin is not installed on another
computer, the query is displayed as the corresponding regular expression.

Application to a concordance
----------------------------

To split the codes of an existing concordance, right-click the header of the column that contains them and choose **Apply coding protocol...**. Each field of the protocol becomes
a new column, in which the codes are replaced with their labels.

If some codes do not match the protocol, a message indicates their number. Their cells are left empty. If a code has the right form but contains a value that the
protocol does not define, this value is kept as it is.

The names of the fields must differ from those of the existing columns. For example, a field called *Left context* cannot be added to a concordance that already
displays the left context.

Creation of a protocol
----------------------

Choose ``Tools > Build coding protocol...``. If you already have a concordance, you can instead right-click the column that contains the codes and choose **Build coding protocol...**:
its first values are then used as examples. To modify a protocol, right-click it in the file manager and choose **Edit protocol...**.

.. screenshot:: protocol-builder
   :alt: The fields of a protocol, the labels of the values of one field, and sample codes with their translation

   A protocol for schwas. The last example does not match it.

1. Enter the **name** of the protocol and, if necessary, the **layer** that contains the codes. If it is empty, all the layers are searched.
2. Enter the **separator** of the fields, or leave it empty if the values follow each other directly, as in ``0412``. Tick **Case-sensitive** if uppercase and
   lowercase letters have different meanings in the codes.
3. Add the **fields** in the order in which they appear in the code. For each of them, **Matches all** is a :doc:`regular expression </scripting/api/regex>` that
   matches all its possible values, such as ``[0-2]``.
4. Enter the **values** of each field, with the label that you want to display for each of them.
5. Type or paste some codes in **Sample input**. The preview indicates whether each of them is fully translated (✓), contains an undefined value (⚠) or does not match
   the protocol (✗).
6. Click **Save...**. The protocol is added to the project.

**Search...** lets you try the protocol in a query before you save it. **Apply...** splits the codes of the concordance directly, and is only available if you opened the window from the
header of a column. **Load...** starts from an existing protocol. The format of the files is described in the page on :ref:`plugins <page-plugins>`.
