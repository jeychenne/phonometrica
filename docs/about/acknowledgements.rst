================
Acknowledgements
================

Libraries
---------

Phonometrica uses (parts of) the following open source libraries, sometimes with modifications. The list also contains the
programs from which it only adapts some routines or reimplements a method, such as Praat, mgcv and Fast Track: these are described in
:ref:`Adapted code <adapted-code>`.

.. list-table::
   :widths: 18 34 16 32
   :header-rows: 1

   * - Library
     - Authors
     - License
     - Website
   * - Boost
     - Boost contributors
     - BSL-1.0
     - `boost.org <https://www.boost.org>`_
   * - CLDR (rules that spell out numbers, from ICU's data; see :ref:`below <ack-unicode>`)
     - Unicode, Inc. and the CLDR and ICU contributors
     - Unicode-3.0
     - `cldr.unicode.org <https://cldr.unicode.org>`_
   * - cmark-gfm
     - John MacFarlane, GitHub and contributors
     - BSD-2-Clause
     - `github.com/github/cmark-gfm <https://github.com/github/cmark-gfm>`_
   * - ColorBrewer (the *Deep* and *Soft* palettes; see :ref:`Plots <adapted-plots>`)
     - Cynthia Brewer, Mark Harrower and The Pennsylvania State University
     - Apache-2.0
     - `colorbrewer2.org <https://colorbrewer2.org>`_
   * - CppAD
     - Brad Bell and contributors
     - EPL-2.0 / GPL-2+
     - `coin-or.github.io/CppAD <https://coin-or.github.io/CppAD/>`_
   * - DHARMa
     - Florian Hartig, with contributions by Lukas Lohse and Melina de Souza Leite
     - GPL-3+
     - `CRAN.R-project.org/package=DHARMa <https://CRAN.R-project.org/package=DHARMa>`_
   * - Eigen
     - Benoît Jacob, Gaël Guennebaud and contributors
     - MPL-2.0
     - `eigen.tuxfamily.org <http://eigen.tuxfamily.org>`_
   * - espeak-ng
     - Jonathan Duddington, Reece H. Dunn and contributors
     - GPL-3+
     - `github.com/espeak-ng/espeak-ng <https://github.com/espeak-ng/espeak-ng>`_
   * - fast_float
     - The fast_float authors
     - Apache-2.0
     - `github.com/fastfloat/fast_float <https://github.com/fastfloat/fast_float>`_
   * - Fast Track
     - Santiago Barreda
     - MIT
     - `github.com/santiagobarreda/FastTrack <https://github.com/santiagobarreda/FastTrack>`_
   * - Inter (font)
     - The Inter Project Authors
     - OFL-1.1
     - `rsms.me/inter <https://rsms.me/inter/>`_
   * - itsadug
     - Jacolien van Rij, Martijn Wieling and R. Harald Baayen (contributor: Hedderik van Rijn)
     - GPL-2+
     - `CRAN.R-project.org/package=itsadug <https://CRAN.R-project.org/package=itsadug>`_
   * - JetBrains Mono (font)
     - The JetBrains Mono Project Authors
     - OFL-1.1
     - `jetbrains.com/lp/mono <https://www.jetbrains.com/lp/mono/>`_
   * - LBFGS++
     - Yixuan Qiu, based on work by Naoaki Okazaki
     - MIT
     - `lbfgspp.statr.me <https://lbfgspp.statr.me/>`_
   * - librosa
     - Brian McFee and the librosa development team
     - ISC
     - `librosa.org <https://librosa.org>`_
   * - libsndfile
     - Erik de Castro Lopo and the libsndfile contributors
     - LGPL-2.1+
     - `libsndfile.github.io/libsndfile <https://libsndfile.github.io/libsndfile/>`_
   * - llamafile (matrix products of ggml's CPU backend)
     - Justine Tunney, Mozilla Foundation
     - MIT
     - `github.com/Mozilla-Ocho/llamafile <https://github.com/Mozilla-Ocho/llamafile>`_
   * - lmerTest
     - Alexandra Kuznetsova, Per Bruun Brockhoff and Rune Haubo Bojesen Christensen
     - GPL-2+
     - `CRAN.R-project.org/package=lmerTest <https://CRAN.R-project.org/package=lmerTest>`_
   * - loo
     - Aki Vehtari, Jonah Gabry, Måns Magnusson, Yuling Yao, Paul-Christian Bürkner, Topi Paananen and Andrew Gelman
     - GPL-3+
     - `CRAN.R-project.org/package=loo <https://CRAN.R-project.org/package=loo>`_
   * - Lucide icons
     - Lucide contributors
     - ISC
     - `lucide.dev <https://lucide.dev/>`_
   * - mgcv
     - Simon N. Wood
     - GPL-2+
     - `CRAN.R-project.org/package=mgcv <https://CRAN.R-project.org/package=mgcv>`_
   * - Noto Sans and Noto Sans Mono (fonts)
     - The Noto Project Authors and Google
     - OFL-1.1
     - `fonts.google.com/noto <https://fonts.google.com/noto>`_
   * - NumPy
     - NumPy Developers (``numpy.random``: Kevin Sheppard)
     - BSD-3-Clause
     - `numpy.org <https://numpy.org>`_
   * - PCRE2
     - Philip Hazel
     - BSD
     - `github.com/PCRE2Project/pcre2 <https://github.com/PCRE2Project/pcre2>`_
   * - pocketfft
     - Martin Reinecke
     - BSD-3-Clause
     - `gitlab.mpcdf.mpg.de/mtr/pocketfft <https://gitlab.mpcdf.mpg.de/mtr/pocketfft>`_
   * - Praat
     - Paul Boersma and David Weenink
     - GPL-3+
     - `praat.org <https://www.praat.org>`_
   * - pugixml
     - Arseny Kapoulkine
     - MIT
     - `pugixml.org <https://pugixml.org>`_
   * - QScintilla
     - Riverbank Computing
     - GPL-3
     - `riverbankcomputing.com <https://www.riverbankcomputing.com/software/qscintilla/>`_
   * - Qt 6
     - The Qt Company
     - LGPL-3 / GPL-2+
     - `qt.io <https://www.qt.io/>`_
   * - R
     - R Core Team (saddle-point code of nmath: Catherine Loader)
     - GPL-2 / GPL-3 (nmath: GPL-2+)
     - `r-project.org <https://www.r-project.org>`_
   * - r8brain-free-src
     - Aleksey Vaneev
     - MIT
     - `github.com/avaneev/r8brain-free-src <https://github.com/avaneev/r8brain-free-src>`_
   * - REAPER
     - David Talkin (Google Inc.)
     - Apache-2.0
     - `github.com/google/reaper <https://github.com/google/reaper>`_
   * - RtAudio
     - Gary P. Scavone
     - MIT
     - `github.com/thestk/rtaudio <https://github.com/thestk/rtaudio>`_
   * - sigslot
     - Pierre-Antoine Lacaze
     - MIT
     - `github.com/palacaze/sigslot <https://github.com/palacaze/sigslot>`_
   * - Silero VAD (speech detection model)
     - Silero Team
     - MIT
     - `github.com/snakers4/silero-vad <https://github.com/snakers4/silero-vad>`_
   * - Snack
     - Jonas Beskow and Kåre Sjölander
     - BSD
     - `speech.kth.se/snack <http://www.speech.kth.se/snack/>`_
   * - SPTK
     - Keiichi Tokuda, Keiichiro Oura, Takenori Yoshimura, Takato Fujimoto and contributors
     - Apache-2.0
     - `github.com/sp-nitech/SPTK <https://github.com/sp-nitech/SPTK>`_
   * - SWIPE
     - Kyle Gorman
     - MIT
     - `github.com/kylebgorman/swipe <https://github.com/kylebgorman/swipe>`_
   * - whisper.cpp and ggml
     - Georgi Gerganov and the ggml authors
     - MIT
     - `github.com/ggml-org/whisper.cpp <https://github.com/ggml-org/whisper.cpp>`_
   * - WORLD
     - Masanori Morise
     - BSD-3-Clause
     - `github.com/mmorise/World <https://github.com/mmorise/World>`_
   * - zip
     - Kuba Podgórski, based on miniz by Rich Geldreich
     - Public domain
     - `github.com/kuba--/zip <https://github.com/kuba--/zip>`_

.. _ack-unicode:

The rules that spell out numbers in transcriptions come from the Unicode Common Locale Data Repository (CLDR), as
included in ICU, under the Unicode License v3. Its notice is reproduced in :doc:`notices`.

Other programs
--------------

We are grateful to the authors of the programs whose code or methods were adapted in Phonometrica, and of those that served as
references for its results. They are listed in :ref:`Adapted code <adapted-code>`.

The plots owe much to `ggplot2 <https://ggplot2.tidyverse.org>`_ (Wickham 2016), by Hadley Wickham, Winston Chang, Lionel Henry, Thomas
Lin Pedersen, Kohske Takahashi, Claus Wilke, Kara Woo, Hiroaki Yutani, Dewey Dunnington and Teun van den Brand. Its features served as a
reference in the choice of those of Phonometrica, and several of its conventions were adopted (see :ref:`Plots <adapted-plots>`).

- Wickham, H. (2016). *ggplot2: Elegant Graphics for Data Analysis* (2nd ed.). New York: Springer.

This product includes color specifications and designs developed by Cynthia Brewer (https://colorbrewer.org/).

Corpora
-------

Phonometrica's models and methods were trained, tuned or evaluated on the following corpora. We are grateful to the
people who recorded, transcribed and annotated them.

- `Rhapsodie <https://universaldependencies.org/treebanks/fr_rhapsodie/>`_ and `ParisStories
  <https://universaldependencies.org/treebanks/fr_parisstories/>`_, two treebanks of spoken French from Universal
  Dependencies (CC BY-SA 4.0): the training data of the French part-of-speech tagger, and its test sets (see
  :ref:`tag-parts-of-speech`).
- `GSD <https://universaldependencies.org/treebanks/fr_gsd/>`_, a treebank of written French from Universal
  Dependencies (CC BY-SA 4.0): the lemmas that the tagger gives to words which do not occur in the spoken treebanks.
- `GUM <https://universaldependencies.org/treebanks/en_gum/>`_, the Georgetown University Multilayer corpus (Zeldes
  2017): its conversations, vlogs and court hearings are training data of the English part-of-speech tagger, and its
  test sets, with podcasts, were used to evaluate it. The conversations come from the Santa Barbara Corpus of Spoken
  American English.
- The `English Web Treebank <https://universaldependencies.org/treebanks/en_ewt/>`_ (Silveira et al. 2014; CC BY-SA
  4.0): training data of the English part-of-speech tagger.
- *Phonologie du français contemporain* (PFC; Durand, Laks & Lyche 2009, `projet-pfc.net
  <https://www.projet-pfc.net>`_): its conversations were used to choose the speaker model and the clustering method
  of speaker separation, and to measure how well it works (see :ref:`transcribe-speakers`), and to measure the effect
  of **Keep hesitations** on transcriptions in French (see :ref:`Keep hesitations <transcribe-hesitations>`).
- The `Buckeye Corpus <https://buckeyecorpus.osu.edu>`_ of conversational English (Pitt et al. 2007): the effect of
  **Keep hesitations** on transcriptions in English.

The recordings and annotations in the screenshots of this manual and of the website come from the `Seoul Corpus
<https://www.openslr.org/113/>`_ of spontaneous Korean (Yun et al. 2015; CC BY-NC 2.0).

The models that Phonometrica downloads on request were trained by others on their own data: the Whisper models by
OpenAI, the acoustic model of forced alignment by Meta on Common Voice, the speaker model by the WeSpeaker project on
VoxCeleb, CamemBERTv2, on which the French tagger is built, by the ALMAnaCH team (Inria) on French text, and BERT, on
which the English tagger is built, by Google on English text.

- Durand, J., Laks, B. & Lyche, C. (2009). Le projet PFC : une source de données primaires structurées. In J. Durand,
  B. Laks & C. Lyche (eds), *Phonologie, variation et accents du français*, 19–61. Paris: Hermès.
- Pitt, M.A., Dilley, L., Johnson, K., Kiesling, S., Raymond, W., Hume, E. & Fosler-Lussier, E. (2007). *Buckeye
  Corpus of Conversational Speech* (2nd release). Columbus, OH: Department of Psychology, Ohio State University.
- Silveira, N., Dozat, T., de Marneffe, M.-C., Bowman, S., Connor, M., Bauer, J. & Manning, C. D. (2014). A Gold
  Standard Dependency Corpus for English. *Proceedings of LREC 2014*.
- Yun, W., Yoon, K., Park, S., Lee, J., Cho, S., Kang, D., Byun, K., Hahn, H. & Kim, J. (2015). The Korean Corpus of
  Spontaneous Speech. *Phonetics and Speech Sciences* 7(2), 103–109.
- Zeldes, A. (2017). The GUM Corpus: Creating Multilayer Resources in the Classroom. *Language Resources and
  Evaluation* 51(3), 581–612.

Development
-----------

The implementation of Phonometrica's scripting engine was partly inspired by Robert Nystrom's excellent book
`Crafting Interpreters <https://craftinginterpreters.com/>`_.

Most of the statistical engine was implemented with the help of Claude (Anthropic), under the author's
direction. See :ref:`stat-development` for details.

This documentation was written with the help of Claude (Anthropic) and reviewed by the author, who remains solely
responsible for any errors. If you find a mistake or an unclear passage, please report it on
`GitHub <https://github.com/jeychenne/phonometrica/issues>`_.

We are grateful to JetBrains for providing us with a non-commercial license of their
`C++ editor <https://www.jetbrains.com/clion/>`_.

Phonometrica uses `GitHub <https://github.com>`_ to host its source code and models. The source code is available
`here <https://github.com/jeychenne/phonometrica>`_.

