.. meta::
   :description: Manual of Phonometrica, a free application to annotate speech corpora, search them, take acoustic measurements and fit statistical models.

Phonometrica documentation
==========================

Phonometrica is a free, open-source platform for the annotation and analysis of speech corpora. This manual explains
how to organize a corpus, annotate it, search it, measure it and analyze the results.

It is also installed with the application: open it from the **Help** menu, or with the help button of each view.

.. rst-class:: cards

- :doc:`Installation <intro/install>` Windows, macOS and Linux.
- :doc:`Getting started <intro/start>` The main window and a first analysis.
- :doc:`Projects and metadata <intro/projects>` Files, properties and missing files.
- :doc:`Sound views <sound>` Playback, spectrograms, pitch, formants and intensity.
- :doc:`Acoustic measurements <measurements>` Formants, pitch, spectral shape and voice reports.
- :doc:`Annotation <annotation>` Layers, intervals, instants and labels.
- :doc:`Speech tools <speech/index>` Transcribe, phonetize, align and anonymize recordings.
- :doc:`Queries <query>` Search annotations and take acoustic measurements.
- :doc:`Plots and figures <plots/index>` Vowel charts, trajectories, distributions, model predictions and spectrograms.
- :doc:`Statistics <statistics/index>` Regression, mixed models and GAMs, with post-hoc tests and diagnostics.
- :doc:`Scripting <scripting/index>` Automate your work and write plugins.
- :doc:`Benchmarks <about/benchmarks>` Comparison of the results with Praat and R.

If you have questions or problems, write to julien.eychenne@usherbrooke.ca or open an issue on
`GitHub <https://github.com/jeychenne/phonometrica/issues>`_. If you use Phonometrica in your work,
please :ref:`cite it <how-to-cite>`.


.. toctree::
   :caption: Start here
   :hidden:

   intro/install
   intro/start
   intro/projects
   inspector
   command_palette

.. toctree::
   :caption: Sound and annotation
   :hidden:

   sound
   measurements
   annotation
   file_operations
   intro/praat

.. toctree::
   :caption: Speech tools
   :hidden:

   speech/index
   speech/processing
   speech/pauses
   speech/transcription
   speech/phonetization
   speech/alignment
   speech/tagging
   speech/anonymization
   speech/resources

.. toctree::
   :caption: Queries and data
   :hidden:

   query
   acoustic_queries
   protocols
   concordance
   dataset
   tables
   transform
   vowel_normalization
   units

.. toctree::
   :caption: Plots and figures
   :hidden:

   Overview of the plots <plots/index>
   statistics/explore
   plots/vowels
   plots/distributions
   plots/appearance
   figures
   plots/export

.. toctree::
   :caption: Statistics
   :hidden:

   statistics/index
   statistics/formulas
   statistics/models
   statistics/summary
   statistics/posthoc
   statistics/comparison
   statistics/effects
   statistics/diagnostics
   statistics/gam
   statistics/bayesian
   statistics/export-r
   statistics/technical
   statistics/validation
   statistics/references

.. toctree::
   :caption: Extensibility
   :hidden:

   scripting/index
   scripting/plugins

.. toctree::
   :caption: Reference
   :hidden:

   intro/preferences
   intro/shortcuts
   notes
   about/benchmarks
   about/release-notes
   about/citation
   about/license
   about/acknowledgements
   about/adapted-code
   about/notices
