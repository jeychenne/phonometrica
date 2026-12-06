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

   * **Project management**: organize files into projects with extensible metadata (properties).
   * **Sound visualization and analysis**: visualize waveforms, spectrograms, pitch tracks, glottal pulses, formant tracks, intensity curves, spectral slices.
   * **Sound annotation**: create and edit multi-layer time-aligned annotations; import and export Praat TextGrids.
   * **Speech processing**: detect pauses with a neural speech detector or an intensity threshold to pre-segment recordings, and fill the resulting intervals from a text file; automatic speech recognition via whisper.cpp, split at pauses (runs locally on CPU, requires a model file).
   * **Text and acoustic queries**: search for text patterns across annotation layers using simple or complex multi-constraint queries; extract duration, formant, pitch, voice quality, intensity, and spectral moment measurements.
   * **Concordance and dataset views**: browse, filter, recode, transform, and merge query results; vowel normalization (Lobanov, Nearey, Watt & Fabricius); toggle between wide and long formats; perform set operations on concordances.
   * **Statistical analysis**: frequentist and Bayesian linear, logistic, Poisson, negative binomial, beta, and robust Student *t* regression models, including mixed-effects models and support for generalized additive models (GAMs); post-hoc and diagnostic tests; exploratory visualizations. The frequentist models are validated continuously against reference implementations in R, including GAMs, which cover a subset of mgcv's smooth types. Bayesian estimation uses fast deterministic approximations (Laplace/INLA) rather than MCMC sampling. See :ref:`analysis-view` for details and for exporting an analysis to R.
   * **Scripting engine**: Phonometrica can be configured and extended with a powerful and easy-to-use scripting language, JSON-based plugins, and coding protocols.
   * **Research notes**: keep free-form rich-text notes alongside your data, organized within the project.
   * **Standard-based**: Phonometrica files are encoded in XML and Unicode.
   * **Interaction with Praat**: Phonometrica can read and write TextGrid files and open files directly in Praat from the file manager and concordance views.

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
   `setup\_phonometrica.exe <https://github.com/jeychenne/phonometrica/releases/download/v0.9.12/setup_phonometrica.exe>`__
-  macOS (ARM):
   `Phonometrica-0.9.12.dmg <https://github.com/jeychenne/phonometrica/releases/download/v0.9.12/Phonometrica-0.9.12.dmg>`__
-  macOS (Intel):
   `Phonometrica-0.9.12-intel.dmg <https://github.com/jeychenne/phonometrica/releases/download/v0.9.12/Phonometrica-0.9.12-intel.dmg>`__
-  Linux (Debian/Ubuntu):
   `phonometrica-0.9.12.deb <https://github.com/jeychenne/phonometrica/releases/download/v0.9.12/phonometrica_0.9.12_amd64.deb>`__
-  source code: `phonometrica-0.9.12.zip <https://github.com/jeychenne/phonometrica/archive/v0.9.12.zip>`__ | `phonometrica-0.9.12.tar.gz <https://github.com/jeychenne/phonometrica/archive/v0.9.12.tar.gz>`__


Documentation
-------------

Phonometrica's documentation is available from its `website <https://www.phonometrica-ling.org>`_ file.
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
   about/release-notes


.. _how-to-cite:

How to cite
===========

To cite Phonometrica, please use the following reference [EYC2025]_:

.. [EYC2025] Eychenne, Julien & Léa Courdès-Murphy (2025). Annotation et analyse de données sociophonologiques sur grands corpus : présentation de la plateforme Phonometrica. In Wim Remysen & Hélène Blondeau (eds.) *(Re)donner la parole aux corpus montréalais : Regards rétrospectifs et prospectifs*. Montreal: Presses Universitaires de Montréal, pp. 255–270.

You may also cite the earlier conference paper [EYC2019]_:

.. [EYC2019] Eychenne, Julien & Léa Courdès-Murphy (2019). Phonometrica: an open platform for the analysis of speech corpora. *Proceedings of the Seoul International Conference on Speech Sciences 2019*, Seoul National University, pp. 107–108.
