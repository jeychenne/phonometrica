.. title:: Export of plots and figures with several panels
.. meta::
   :description: Save plots as PDF, SVG, PNG or TIFF files, choose their size and resolution, and combine several figures on a page with letters.

.. _plots-export:

Export and pages
================

Every plot can be saved from the interface or by a script. The result is a file that you can insert into an article, a thesis or a presentation.

.. _figure-save:

Export from the interface
-------------------------

**Save as**, above a plot, exports it as a PDF, SVG, PNG or TIFF file. In the **Explore** tab, the same menu saves the
:ref:`summary table <stat-summary-table>`. **Copy as script** copies a script that draws the same plot, which you can adapt, for example to create one
figure per speaker (see :ref:`plotting`). **Detach** displays the plot in a separate window.

The figures of a sound or of an annotation have a :ref:`window of their own <figure-export>`, in which you can choose their content and their size.

.. _figure-formats:

File formats
------------

The figures of a signal, the plots, the spectra and the tables of results can all be saved in these formats:

.. list-table::
   :header-rows: 1
   :widths: 15 85

   * - Format
     - Use
   * - PDF
     - Journals and LaTeX documents. Lines and text remain sharp at any size.
   * - SVG
     - Figures that you want to modify in a program such as Inkscape or Illustrator.
   * - PNG
     - Word processors, slides and websites.
   * - TIFF
     - Journals that require this format.


.. _figure-size:

Size and resolution
-------------------

Journals usually specify the width of figures, for example 8.5 cm for a single column. A script can draw a plot at this size with the function
:func:`export_figure`. The size of the text is then exact, whereas the text of a figure that is reduced in a document becomes smaller:

.. code:: phon

   var p = plot("F1 ~ F2", data, "formant", group = "Vowel", ellipses = true)
   export_figure(p, "/home/ana/vowels.pdf", width = 8.5, height = 7, font_size = 8)

To write this script, click **Copy as script**, and then add the size. A figure of a signal has the same settings in its window.

The **resolution** applies to PNG and TIFF files, and to the spectrogram in the other formats. The default value (300 dpi) is suitable for most purposes, but some
journals require 600 dpi.

You can choose it for figures of a signal and for the figures created by a script; plots, spectra and tables that are
saved from the interface have 300 dpi.

Saved figures have a light background, even if you use the dark theme.

.. _figure-letters:

Several figures on a page
-------------------------

.. example-plot:: page
   :alt: A spectrogram, a vowel chart and pitch curves side by side, with the letters a, b and c
   :width: 100%

   A page made by a script, with a spectrogram and two plots.

The function :func:`export_figure` also accepts a list of figures, which it puts :ref:`on the same page <figure-page>`. The list can contain plots of data, plots
of models, sounds and annotations. The options determine the number of columns, the proportions of the rows and columns, the size of the page and that of the
text. With ``letters = true``, the figures are labeled (a), (b), (c), and so on.
