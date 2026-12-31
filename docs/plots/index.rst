.. title:: Plots and figures for phonetics
.. meta::
   :description: Vowel charts, pitch and formant trajectories, distributions, rates, model predictions and spectrograms: gallery of the plots of Phonometrica.

.. _plots:

Plots and figures
=================

Phonometrica draws the figures that are commonly needed in phonetics and corpus phonology: vowel charts, trajectories, distributions,
rates of variants, predictions of models, and spectrograms with their annotations. All of them can be saved for publication. In the
application, you can also click a point to open the token that it represents.

Click a picture to read the description of the plot. The page that opens also contains the script that draws it.

Vowel space
-----------

.. rst-class:: gallery

- .. image:: /img/plots/vowel-chart.webp
     :alt: Vowels of a speaker with means and ellipses

  :ref:`Vowel chart <stat-formant-charts>` with means and ellipses

- .. image:: /img/plots/speaker-means.webp
     :alt: Mean vowels of 40 speakers

  :ref:`Means of the speakers <stat-speaker-means>` by vowel and gender

- .. image:: /img/plots/contours.webp
     :alt: Nested regions for each vowel

  :ref:`Density contours <stat-density-contours>` of large datasets

- .. image:: /img/plots/diphthongs.webp
     :alt: Paths of diphthongs with arrows

  :ref:`Movement <stat-formant-paths>` of diphthongs, or change across generations

- .. image:: /img/plots/color-scale.webp
     :alt: Vowels colored by their duration

  :ref:`Color scale <stat-color-scale>` for a third measurement

- .. image:: /img/plots/three-dimensions.webp
     :alt: Vowels in a cube

  :ref:`Three dimensions <stat-three-dimensions>`: F1, F2 and F3

Pitch and formants over time
----------------------------

.. rst-class:: gallery

- .. image:: /img/plots/pitch-tracks.webp
     :alt: Pitch curves of men and women after three types of stops

  :ref:`Trajectories <stat-trajectories>` by group, with one line per speaker

- .. image:: /img/plots/formant-tracks.webp
     :alt: Three formants of two diphthongs

  :ref:`Several measurements <stat-several-measurements>` on the same axes or in separate panels

Distributions, means and rates
------------------------------

.. rst-class:: gallery

- .. image:: /img/plots/histogram.webp
     :alt: Density curves of duration

  :ref:`Histograms and density curves <stat-distributions>`

- .. image:: /img/plots/ridgelines.webp
     :alt: Density curves of F0, one row per speaker

  :ref:`Ridgelines <stat-ridgelines>` to compare many speakers

- .. image:: /img/plots/boxplot.webp
     :alt: Boxplots and violins of F1 by vowel

  :ref:`Boxplots and violins <stat-boxplots>`

- .. image:: /img/plots/means.webp
     :alt: Means with error bars and lines of the speakers

  :ref:`Means <stat-pooled-means>`, in which every speaker has the same weight

- .. image:: /img/plots/proportion.webp
     :alt: Proportions as a function of the speech rate

  :ref:`Rate of a variant <stat-rates>` along a numeric variable

- .. image:: /img/plots/bars.webp
     :alt: Stacked bars for three positions

  :ref:`Counts and shares <stat-counts>` of the variants

- .. image:: /img/plots/heatmap.webp
     :alt: Colored table of percentages

  :ref:`Heatmaps <stat-heatmaps>` of counts, percentages or means

- .. image:: /img/plots/scatter.webp
     :alt: Points with a line and a smooth curve

  :ref:`Relation between two measurements <stat-scatter-plots>`

- .. image:: /img/plots/panels.webp
     :alt: Vowel charts of four age groups

  :ref:`Panels <stat-panels>`, by one or two variables

Statistical models
------------------

.. rst-class:: gallery

- .. image:: /img/plots/effects.webp
     :alt: Predicted F1 of each vowel

  :ref:`Predictions of a model <stat-effects-plots>`

- .. image:: /img/plots/gam.webp
     :alt: Curves of a GAM with the means of the speakers

  :ref:`Predictions and data <stat-effects-data>`, here for a GAM

- .. image:: /img/plots/diagnostics.webp
     :alt: Quantiles of the residuals along a diagonal

  :ref:`Residual plots <stat-diagnostics>` and other diagnostics

Sounds, annotations and pages
-----------------------------

.. rst-class:: gallery

- .. image:: /img/figure_example.png
     :alt: Waveform, spectrogram, pitch and intensity of a word above its phonemes

  :ref:`Spectrograms and annotations <figure-export>`

- .. image:: /img/plots/page.webp
     :alt: Spectrogram, vowel chart and pitch curves with letters

  :ref:`Several figures on a page <figure-letters>`, with letters

Choice of a plot
----------------

.. list-table::
   :header-rows: 1
   :widths: 48 52

   * - Goal
     - Plot
   * - Compare the vowels of a speaker or of a language
     - :ref:`Vowel chart <stat-formant-charts>`, with ellipses or :ref:`contours <stat-density-contours>`
   * - Show a vowel shift across generations
     - :ref:`Paths by age group <stat-formant-paths>`, or one :ref:`panel <stat-panels>` per group
   * - Show the movement of diphthongs
     - :ref:`Paths over time <stat-formant-paths>`, or :ref:`trajectories <stat-trajectories>` of F1 and F2
   * - Compare tones or intonation contours
     - :ref:`Trajectories <stat-trajectories>` of F0, in :ref:`semitones <stat-axis-scales>`
   * - Compare the pitch or the VOT of many speakers
     - :ref:`Ridgelines <stat-ridgelines>` or :ref:`boxplots <stat-boxplots>`
   * - Compare conditions while taking the speakers into account
     - :ref:`Means <stat-pooled-means>` with **Pool by** and **Tracks**
   * - Show the rate of a variant by context or by speaker
     - :ref:`Proportions <stat-pooled-means>` or :ref:`stacked bars <stat-counts>`
   * - Show an identification curve, or a rate as a function of speech rate or age
     - :ref:`Proportions with a logistic curve <stat-rates>`
   * - Show a confusion matrix
     - :ref:`Heatmap <stat-heatmaps>` with the percentages of the rows
   * - Examine the relation between two measurements
     - :ref:`Scatter plot <stat-scatter-plots>` with a regression line or a LOESS curve
   * - Present the results of a model
     - :ref:`Effects plot <stat-effects-plots>`, with the data if possible
   * - Check the assumptions of a model
     - :ref:`Diagnostics <stat-diagnostics>`
   * - Illustrate the pronunciation of a word
     - :ref:`Figure of a sound <figure-export>` with its annotation

Creation of a plot
------------------

There are three ways to create a figure:

- **From the data.** Open a concordance or a dataset, click **Analyze** and choose the plot in the **Explore** tab (see
  :doc:`../statistics/explore`). The plots of a model are in the **Effects** and **Diagnostics** tabs of the same view.
- **From a sound or an annotation.** Press ``Ctrl+Shift+E`` in the view (see :doc:`../figures`).
- **From a script.** The functions :func:`plot` and :func:`export_figure` draw all these figures (see :ref:`plotting`). They are
  useful to create many figures, or to draw them again when the data change. **Copy as script** gives the script of a plot that you
  have made in the interface.

The colors, the order of the categories, the text and the axes can be modified in each case (see :doc:`appearance`). :doc:`export` describes the file
formats, the size of the figures and the pages with several figures.

.. _plots-data:

Data of the examples
--------------------

The plots of this section represent the Seoul Corpus (Yun et al., 2015), a corpus of spontaneous Korean. The scripts below the pictures
use the following variables: ``vowels`` contains the formants of 49,899 monophthongs produced by 40 speakers, and ``speaker`` those of
one speaker. ``durations`` contains the duration of the vowels and their position. ``diphthongs`` and ``pitch`` contain several time points per
vowel, and ``h`` the words in which /h/ can be deleted. In your own scripts, replace them with
the :ref:`concordance <concordance-view>` or the :ref:`dataset <data-tables>` that contains your data.

.. note::

   These examples illustrate the plots. They do not control for all the variables that affect the measurements, and should not be interpreted as results.
