.. title:: Vowel charts, formant movement and pitch trajectories
.. meta::
   :description: Draw vowel charts with means, ellipses and density contours, the movement of diphthongs, and the trajectories of pitch and formants.

.. _plots-vowels:

Vowel charts and trajectories
=============================

This page describes the plots of the vowel space and those of measurements over time, such as pitch and formant tracks. They are available in
the **Explore** tab of an :ref:`analysis <analysis-view>` and in :ref:`scripts <plotting>`. The variables that they have in common with the other
plots, such as the groups and the panels, are described in :ref:`stat-exploratory-plots`.

.. _stat-formant-charts:

Formant charts
--------------

Columns named *F1*, *F2* and *F3* are selected automatically. The **Chart** menu determines the formants that are displayed:
*F1 × F2*, *F2 × F3* (useful for front rounded vowels) or all three in a 3D chart, which you can rotate with the mouse. Double-click
the 3D chart to restore the initial view. The **Scale** menu converts the frequencies to Bark or ERB, which are closer to the
perception of vowels than hertz.

.. example-plot:: vowel-chart
   :alt: The vowels of a speaker by F1 and F2, with a mean and an ellipse for each vowel

   The vowels of a speaker of Korean, with means and ellipses that contain 68% of the distribution.

**Means** displays the mean of each vowel, and **Ellipses** an ellipse that is expected to contain a given proportion of the tokens
of this vowel (95% by default), provided that they are normally distributed. The proportion of the observed tokens that lie inside
the ellipse may therefore be slightly different. If a vowel has several allophones, or if two vowels are partly merged, its tokens are
probably not normally distributed: :ref:`Contours <stat-density-contours>` displays the shape of their distribution.

.. _stat-speaker-means:

Means of the speakers
~~~~~~~~~~~~~~~~~~~~~

.. example-plot:: speaker-means
   :alt: The mean vowels of 40 speakers, with circles for men and triangles for women

   The vowels of 40 speakers. Each small point is the mean of a speaker, and the markers represent their gender.

If the data contain many speakers, choose the speaker in **Pool by**: each point then represents the mean of a speaker for a vowel, and every speaker has the
same weight in the means and the ellipses. **Style** adds a second categorical variable, such as the gender or the dialect. It must be noted that
differences between the vocal tracts of the speakers remain visible in these charts. To reduce them, use
:ref:`vowel normalization <vowel-normalization>` first.

.. _stat-density-contours:

Density contours
~~~~~~~~~~~~~~~~

.. example-plot:: contours
   :alt: Two nested regions for each vowel, without the points

   The regions that contain 25% and 50% of the distribution of each vowel in 49,899 vowels.

**Contours** outlines the regions in which the points are most concentrated. The inner and outer lines enclose the smallest regions
that contain 50% and 95% of the estimated distribution of each group, or of all the points if there is no **Group**. Unlike an ellipse,
a contour does not assume that the points are normally distributed: it can be asymmetrical, or consist of several parts if a category
has several variants. **Smoothing** controls the level of detail. With a small value, however, the contours follow individual points
rather than the distribution. At least 20 points are necessary: a message below the plot indicates the groups that have fewer.

If there are thousands of points, uncheck **Points** in order to keep only the contours, the ellipses or the means. Contours are also available
in :ref:`scatter plots <stat-scatter-plots>`.

.. _stat-three-dimensions:

Three dimensions
~~~~~~~~~~~~~~~~

.. example-plot:: three-dimensions
   :alt: A cube that contains the vowels of 40 speakers and an ellipsoid for each vowel

   F1, F2 and F3 of the vowels of 40 speakers.

Choose *F1 × F2 × F3 (3D)* in the **Chart** menu to display the third formant as well, for example to separate rounded and unrounded vowels. Drag
the chart to rotate it. Since a chart in three dimensions is difficult to read on paper, consider using :ref:`a color scale <stat-color-scale>` for
F3 in a publication.

.. _stat-formant-paths:

Movement in the vowel space
---------------------------

.. example-plot:: diphthongs
   :alt: The path of five diphthongs in the vowel space, with an arrow at the end of each path

   The diphthongs of Korean longer than 120 ms, as the mean paths of 40 speakers. The glides /j/ and /w/ start from the front and the back of the vowel space. The last
   30% of the duration are left out, since they are a transition towards the next sound.

Diphthongs and sound changes are movements rather than positions. In order to display them in a formant chart (*F1 × F2* or *F2 × F3*),
choose a variable in **Path by**. The points are then replaced with one path per group, which connects the successive mean positions
of the group and ends with an arrow. There are two kinds of paths:

- If the variable is *numeric*, typically the time of the measurements, the path goes from the onset to the offset of the vowel. There
  must be one row per time point, as in the *long format* of a concordance with several :ref:`measurement points <measurement-points>`.
- If the variable is *categorical*, such as the age group or the decade of birth, the path goes through its levels. Use **Order…** to
  put them in the right order; the first and the last levels are indicated at the top of the plot.

The options of trajectories are also available for paths. In a dataset, choose the column that identifies each token in **Series**, so
that every token has the same weight. By default, **Align** is set to *Normalized*, which means that tokens of different durations are
compared at the same proportions of their duration (see :ref:`Align <stat-trajectories>`). **Tracks** displays the path of each token, or of each speaker if you use
**Pool by**. If you set **Bins** to 2, each path is a simple arrow, from the mean of the first half of the vowel to that of the second
half. **Ellipses** represent the dispersion of all the measurements of a group, whatever their position on the path.

The summary table contains the mean formants at each point and the length of the path up to this point, in the unit of the chart. The
length of the whole path is a measure of the amount of movement, but it must be interpreted with caution: it is that of the mean
path, not the mean length of the paths of the tokens, and it increases with the number of points, since measurement error makes the
path less regular.

.. _stat-trajectories:

Trajectories
------------

.. example-plot:: pitch-tracks
   :alt: Three pitch curves for men and three for women, highest after aspirated stops and lowest after lenis stops

   The pitch of vowels after utterance-initial stops in Seoul Korean, in semitones relative to the median of each speaker. It is highest after aspirated
   stops and lowest after lenis stops, for both men and women. Vowels that are partly voiceless or have pitch jumps are excluded.

A trajectory plot displays the evolution of a measurement over time. Each token is represented by a thin line (a *track*), and each
group by a thick line with a 95% confidence band. In a concordance in long layout, each match is a track. For other data, choose the
column that identifies each token in **Series**.

- **Align** allows you to compare tokens of different durations: *From onset* aligns their beginnings, and *Normalized* also
  aligns their ends. If some tokens lack time points, or were measured at other proportions of their duration, the central line has the
  time points of most of the data. The values of the other tokens are interpolated there, whereas their tracks are not modified.
- **Line** determines the central line of each group. The *median* is less affected by tracking errors than the *mean*, such as
  octave jumps in pitch. *None* only displays the tracks.
- **Bins** sets the number of time points at which the central line is calculated.
- **Tracks** displays the individual tokens, and **Smooth** draws curves instead of straight segments between the measured
  points.

If you choose the speaker in **Pool by**, the thin lines represent the mean track of each speaker, and the central line and its
band are calculated from these tracks, so that every speaker has the same weight.

In order to compare the pitch of several speakers, convert it to :ref:`semitones <semitones>` relative to the median of each speaker, or to a
reference for each gender. The differences between voices then no longer hide those between categories.

Since the axes include all the values, a few tracking errors may compress the rest of the plot. In this case, set the range of the
Y axis in the **Customize…** dialog, or uncheck **Tracks**.

Several measurements, such as the first three formants, can be displayed in the same plot (see :ref:`stat-several-measurements`).
