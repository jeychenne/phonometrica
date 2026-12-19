.. Phonometrica documentation master file, created by
   sphinx-quickstart on Sun Apr  8 05:51:44 2018.
   You can adapt this file completely to your liking, but it should at least
   contain the root `toctree` directive.


   
============
Phonometrica
============


Overview
========

Phonometrica is a free, open-source software platform for the annotation and analysis of speech corpora.
It offers a user-friendly interface to manage, annotate, analyze and query language corpora.
It is particularly well suited for dealing with time-aligned data, and integrates corpus management,
acoustic analysis, and statistical modeling into a single workflow. The main features it offers are:

   * **Everything in one project**: keep sounds, annotations, queries, data tables, statistical analyses, scripts and
     research notes together, and describe your files with metadata (speaker, task, session...) that you can use to
     filter queries.
   * **Sound visualization and analysis**: waveforms, spectrograms, pitch, formant and intensity tracks, glottal pulses
     and spectral slices, with live measurements of the current selection and a voice report. Recordings can be
     resampled, filtered and converted, one at a time or in batches.
   * **Annotation**: multi-layer, time-aligned annotation, with import and export of Praat TextGrids and ELAN files.
   * **Speech tools**: go from a recording to an aligned annotation with automatic tools. Detect pauses, transcribe
     speech (with a layer for each speaker in conversations), convert transcriptions to IPA, align words and phones
     with the signal, tag parts of speech (French), and anonymize recordings before sharing them. All processing runs
     on your own computer.
   * **Queries and measurements**: search your annotations with simple or multi-constraint queries, and extract
     durations, formants, pitch, intensity, voice quality and spectral shape for every match.
   * **Data tables**: browse, filter, recode and transform your results, normalize vowels, and combine datasets, with
     units carried through to your analyses.
   * **Statistics built in**: linear, logistic, count, beta and robust regression, mixed-effects models and generalized
     additive models (GAMs), estimated by maximum likelihood (or REML) or by approximate Bayesian inference (INLA-style,
     without MCMC), with exploratory plots, post-hoc tests, model comparison, diagnostics and effect plots. Models are
     validated against R and Stan, and frequentist analyses can be exported to R. See :ref:`analysis-view`.
   * **Publication-quality figures**: export waveforms, spectrograms, pitch and intensity tracks with their annotations,
     at print size, as PDF, SVG, PNG or TIFF, along with the plots of your analyses.
   * **A modern interface**: light and dark themes, an inspector that shows the details and measurements of what you
     select, a command palette (``Ctrl+K``) to reach any command or file in a few keystrokes, and keyboard shortcuts
     throughout.
   * **Extensibility**: automate your work and add your own tools with an easy-to-learn scripting language, plugins
     and coding protocols.

Phonometrica runs on all major platforms (Windows, macOS and GNU/Linux) and is freely available under the terms of the
GNU General Public License (version 3). The latest version can be downloaded from https://www.phonometrica-ling.org.
The source code is available at https://github.com/jeychenne/phonometrica.
If you have questions, problems, or would like to report a bug, please contact us at julien.eychenne@usherbrooke.ca.


.. figure:: img/main_window.png




Download
========

Phonometrica |release|
----------------------

-  Windows:
   `setup\_phonometrica.exe <https://github.com/jeychenne/phonometrica/releases/download/v1.0.0/setup_phonometrica.exe>`__
-  macOS (ARM):
   `Phonometrica-1.0.0.dmg <https://github.com/jeychenne/phonometrica/releases/download/v1.0.0/Phonometrica-1.0.0.dmg>`__
-  macOS (Intel):
   `Phonometrica-1.0.0-intel.dmg <https://github.com/jeychenne/phonometrica/releases/download/v1.0.0/Phonometrica-1.0.0-intel.dmg>`__
-  Linux (Ubuntu 26.04/Mint 27):
   `phonometrica-1.0.0.deb <https://github.com/jeychenne/phonometrica/releases/download/v1.0.0/phonometrica_1.0.0_amd64.deb>`__
-  source code: `phonometrica-1.0.0.zip <https://github.com/jeychenne/phonometrica/archive/v1.0.0.zip>`__ | `phonometrica-1.0.0.tar.gz <https://github.com/jeychenne/phonometrica/archive/v1.0.0.tar.gz>`__


Documentation
-------------

Phonometrica's documentation is available from its `website <https://www.phonometrica-ling.org>`_.
It is also accessible from within the application via the **Help** menu and help buttons available in each view.


Topics
======

.. toctree::
   :maxdepth: 1
	
   intro/install
   intro/start
   intro/preferences
   inspector
   command_palette
   sound
   annotation
   figures
   speech
   query
   concordance
   dataset
   vowel_normalization
   analysis
   transform
   units
   notes
   intro/praat
   intro/shortcuts
   scripting/index
   scripting/plugins
   License <about/license>
   about/acknowledgements
   about/notices
   about/release-notes


.. _how-to-cite:

How to cite
===========

To cite Phonometrica, please use the following reference [EYC2025]_:

.. [EYC2025] Eychenne, Julien & Léa Courdès-Murphy (2025). Annotation et analyse de données sociophonologiques sur grands corpus : présentation de la plateforme Phonometrica. In Wim Remysen & Hélène Blondeau (eds.) *(Re)donner la parole aux corpus montréalais : Regards rétrospectifs et prospectifs*. Montreal: Presses Universitaires de Montréal, pp. 255–270.

You may also cite the earlier conference paper [EYC2019]_:

.. [EYC2019] Eychenne, Julien & Léa Courdès-Murphy (2019). Phonometrica: an open platform for the analysis of speech corpora. *Proceedings of the Seoul International Conference on Speech Sciences 2019*, Seoul National University, pp. 107–108.
