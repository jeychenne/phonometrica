.. title:: Figures of spectrograms and annotations
.. meta::
   :description: Export waveforms, spectrograms, pitch and annotations as figures for articles, presentations and theses, at the size that you choose.

.. _figure-export:

Figures
=======

Sound and annotation views can be exported as figures for articles, presentations and theses. A figure can contain the waveform, the
spectrogram, the pitch, the intensity and the layers of the annotation. It is drawn specially for publication, at the size that you choose, and does
not depend on the appearance of the interface.

.. figure:: img/figure_example.png
   :alt: The waveform, the spectrogram, the pitch and the intensity of a word, with its phonemes and its spelling below
   :width: 100%

   The Korean word 서울에서 'in Seoul', from the Seoul Corpus. The anchors of the phonemes are drawn across the plots, and the dots on the
   spectrogram are the formants.

Creation of a figure
--------------------

1. Display the part of the signal that you want to show, or select it.
2. Press ``Ctrl+Shift+E``, or choose **Export figure...** in the ``⋯`` menu of the toolbar.
3. Choose the size of the figure in the list **Preset**: for instance, a single column for a journal article.
4. Adjust the other settings on the left, if necessary. The preview on the right is the figure itself.
5. Click **Save as...** and choose the format, or **Copy** to paste the figure into another program.

.. screenshot:: figure-dialog
   :alt: The settings on the left and the figure on the right

   The Export figure window.

The figure initially contains the plots and the layers that are visible in the view. You can still use the view while the window is open: if you move or
change the selection, the figure is updated.

Settings
--------

Time range
~~~~~~~~~~

The figure can show the visible part of the signal, the selection, the whole file or a range that you enter. **Start the time axis at 0** displays the
times relative to the start of the figure. With **Start and end only**, the time axis only has two labels.

Signal panels
~~~~~~~~~~~~~

Tick the panels that you want to include, and drag them to change their order. The settings below the list apply to the selected panel:

- **Relative height** makes a panel higher or lower than the others.
- **Automatic range** determines the range of the vertical axis. Untick it to enter your own values, for example to use the same pitch range in
  several figures.
- **Glottal pulses** adds the pulses to the waveform.
- **Formants** and **Pitch contour** add the corresponding curves to the spectrogram. The pitch axis is on the right.
- **Pitch scale** displays the pitch in Hz, on a linear or logarithmic scale, or in semitones. Semitones are preferable to compare the intonation of
  speakers whose voices have different registers.

The signal is analyzed with the settings of the **Signal** tab of the :ref:`inspector <inspector>`.

Annotation layers
~~~~~~~~~~~~~~~~~

Tick the layers that you want to include, and drag them to change their order. The column **Project** determines the layers whose anchors are drawn across the
plots, which shows the correspondence between the labels and the signal. You can choose the style of these lines.

Labels that are too long for their interval are shortened. If this happens, show a shorter part of the signal or choose a larger figure.

Size and style
~~~~~~~~~~~~~~

The size of the text is given in points and does not depend on the size of the figure. We therefore recommend that you export the figure at the size at which
it will be printed, so that the text has the expected size.

The default font, Noto Sans, contains the symbols of the IPA. If you choose another font, make sure that it does too. Figures are in black and white by
default.

When you save or copy a figure, the settings of the size, the style and the layers are kept for the next one.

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

The **resolution** applies to PNG and TIFF files, and to the spectrogram in the other formats. The default value (300 dpi) is suitable for most purposes, but some
journals require 600 dpi. You can choose it for figures of a signal and for the figures created by a script; plots, spectra and tables are saved at 300 dpi.

Saved figures have a light background, even if you use the dark theme.

Figures from a script
---------------------

To create many figures with the same settings, use the function :func:`export_figure` in a script. The following example saves a figure of
every annotation in the project:

.. code:: phon

    for a in get_annotations() do
        var name = strip_extension(get_base_name(a.path))
        export_figure(a, "/home/me/figures/" & name & ".pdf", panels = ["waveform", "spectrogram"], formants = true)
    end

A script can also put several figures on :ref:`the same page <figure-page>`, for example a spectrogram and a plot, with the letters (a), (b)
and (c).
