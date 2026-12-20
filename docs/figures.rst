.. _figure-export:

Publication figures
===================

Sound and annotation views can be exported as figures for articles, theses and slides: waveforms, spectrograms, pitch
and intensity tracks, together with annotation layers whose anchors can be drawn across the signal. Figures are drawn
specially for print, at the size you choose, with labelled axes in black and white or in colour, and saved as PDF, SVG,
PNG or TIFF files. They do not depend on the colours of the interface.

.. figure:: img/figure_example.png
   :alt: A figure in black and white, with the signals above and the labels of three layers below
   :width: 100%

   A figure with a waveform, a spectrogram, pitch and intensity tracks and three annotation layers. The anchors of the
   first two layers are projected onto the signal panels.


Making a figure
---------------

In a sound or annotation view, choose ``Export figure...`` in the ``⋯`` menu of the toolbar (shortcut ``Ctrl+Shift+E``,
``Cmd+Shift+E`` on macOS), or find it in the :ref:`command palette <command-palette>`. A window opens with the settings
on the left and a preview of the figure on the right. The preview is the figure itself, scaled to fit the window: what
you see is what will be saved.

The figure starts with what the view shows: the same plots, channels and annotation layers, over the selection if
there is one, otherwise over the visible window. Formants and glottal pulses are included if they are visible in the
view. The window does not block the view: you can keep scrolling, zooming or selecting, and the figure follows (see
`Time range`_ below).

When the figure is ready, click ``Save as...`` and choose a file name: the extension decides the format. ``Copy`` puts
the figure on the clipboard, both as an image and as SVG, to paste it into a word processor, a slide or a graphics
editor.

.. screenshot:: figure-dialog
   :alt: The settings on the left and the figure on the right

   The Export figure window. The settings column on the left scrolls.


Time range
~~~~~~~~~~

``Show`` chooses the part of the file in the figure: the ``Visible window`` or the ``Selection`` of the view (which the
figure follows as they change), the ``Whole file``, or a ``Custom`` range typed in the ``From`` and ``To`` fields.

``Time labels`` chooses how the time axis is labelled: ``Regular ticks`` at round values, or ``Start and end only``, which
labels the first and last time of the range, to the millisecond. ``Start the time axis at 0`` shows times relative to the
start of the range instead of times in the file.


Signal panels
~~~~~~~~~~~~~

The list shows every plot that can be drawn: waveform, spectrogram, pitch and intensity (for each channel and for their
average when the sound has several channels). Tick the panels to show, and drag them to change their order.

``Y-axis labels`` applies to all the panels: ``Regular ticks`` at round values, or ``Ends of the axis only`` (as in
Praat's figures), which labels the bottom and top of each axis, and zero for waveforms. A panel too short for two round
ticks gets its ends labelled anyway.

The settings under ``Selected panel`` apply to the panel highlighted in the list:

* ``Relative height``: the height of the panel compared to the others. Spectrograms start at 1.5, the other panels at 1.
* ``Automatic range``: the y axis spans the peak amplitude of the waveform in the range, 0 Hz to the spectrogram's
  maximum frequency, or the pitch and intensity ranges of the analysis settings. Untick it to type a ``Minimum`` and a
  ``Maximum``. For a spectrogram, the maximum also sets the highest frequency analysed.
* ``Glottal pulses`` (waveform): the pulses that the voice report uses (see :ref:`voice-report`), as thin vertical
  lines.
* ``Formants`` (spectrogram): the formant tracks, as dots.
* ``Pitch contour (axis on the right)`` (spectrogram): the pitch curve over the spectrogram, with its own axis on the
  right of the panel, as is common in prosodic studies.
* ``Pitch scale`` (pitch panels and pitch contours): ``Linear (Hz)``, ``Logarithmic (Hz)``, or ``Semitones re 100 Hz``.
* ``Draw pitch as dots``: one dot per analysis frame instead of a line.

Curves and dots drawn over a spectrogram have a thin white outline, so that they remain visible on its dark areas.

Pitch, intensity, spectrogram and formants are computed with your current analysis settings (see :ref:`inspector`),
at the resolution of the figure rather than that of the screen. When you change the settings, the figure is updated.


Annotation layers
~~~~~~~~~~~~~~~~~

In an annotation view, the layer list shows every layer of the annotation, ticked if it is visible in the view. Tick the
layers to show and drag them to change their order; ``Show all`` and ``Hide all`` tick or untick them all at once.
Interval layers are drawn as boxes with their labels centred in each interval; labels that do not fit are shortened with
an ellipsis (…). Instant layers are drawn with a short tick at each instant and the label centred on it.

``Project anchors onto the signal panels`` draws the anchors of the layers ticked in the ``Project`` column across the
waveform, spectrogram and other panels, so that the events can be seen in the signal. The ``Project`` box of a hidden
layer is greyed out. ``Anchor lines`` and ``Line width`` set the style of these lines (dashed, dotted or solid). With
``Continuous lines down to the layer``, each anchor is one line running from the top of the figure down to its layer,
across the layers in between, instead of one line in each signal panel.

``Layer height`` is the height of a layer compared to a signal panel of relative height 1, and ``Show layer names``
writes the name of each layer in the margin on its left.

When there are many layers, the signal panels keep at least half of the height of the figure; the layers share the rest,
and their labels are set in a smaller font if they need to be. If the figure gets crowded, make it taller.


Size and style
~~~~~~~~~~~~~~

* ``Preset`` sets common sizes: a single journal column (8.5 cm wide), one and a half columns (12 cm), a double column
  (17.5 cm), or a 16:9 slide.
* ``Size`` is the width and height of the figure, in centimetres or inches. Fonts and lines keep their size in points,
  so a figure made at the size it will be printed needs no scaling, and its text matches the size of the text around it.
* ``Font`` and ``Font size``: the default is Noto Sans, which comes with Phonometrica and covers the IPA. For a journal
  that requires a particular typeface, choose it here; make sure that it has the characters your labels use.
* ``Resolution`` is that of PNG and TIFF files (300 dpi by default, which most journals accept for photographs; 600 dpi
  or more for line art), and of the spectrogram in PDF and SVG files.
* ``Colour``: figures are in greyscale by default, which prints well everywhere. In colour, the spectrogram uses a
  perceptually uniform colour map, and pitch, intensity, formants and anchors are drawn in distinct colours.
* ``Title`` adds a title above the figure.

The size, font, resolution, colour, layer and anchor settings are remembered for the next figure when you save or copy
one.


File formats
------------

==========  ===========================================================================================================
Format      Use
==========  ===========================================================================================================
PDF         Vector graphics, for LaTeX and most journals. Text stays text and the font is embedded.
SVG         Vector graphics, to edit the figure in Inkscape, Illustrator or another editor: labels remain editable text.
PNG         Raster image at the chosen resolution, for word processors, slides and the web.
TIFF        Raster image at the chosen resolution, compressed without loss, for journals that ask for TIFF files. It is
            only offered if your installation of Qt can write TIFF files.
==========  ===========================================================================================================

In PDF and SVG files, lines, curves and text are vectors, so they stay sharp at any zoom level. The spectrogram is an
image embedded in the file, computed at the chosen resolution.


Figures from scripts
--------------------

The :func:`export_figure` function makes the same figures from a script, which is convenient to produce the figures of
a whole corpus with the same settings. For example, the following script saves a figure of every annotation in the
project:

.. code:: phon

    for a in get_annotations() do
        var name = strip_extension(get_base_name(a.path))
        export_figure(a, "/home/me/figures/" & name & ".pdf", { "panels": ["waveform", "spectrogram"], "formants": true })
    end

See :func:`export_figure` for all the options.
