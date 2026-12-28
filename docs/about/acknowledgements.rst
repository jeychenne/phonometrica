================
Acknowledgements
================

Libraries
---------

Phonometrica uses (parts of) the following open source libraries, sometimes with modifications. Fast Track is not
included as code: Phonometrica reimplements its method. librosa, mgcv, itsadug, lmerTest, DHARMa, loo, R and NumPy are
not included as libraries either: some of their routines are translated or adapted in Phonometrica's own source files,
which carry their copyright notices, and some of their methods are reimplemented. See :ref:`ack-methods` below for the
parts adapted from Praat, librosa, Fast Track, mgcv, itsadug, lmerTest, DHARMa, loo, R and NumPy, and
:ref:`ack-references` for the
programs that Phonometrica follows as references without including any of their code.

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

.. _ack-references:

Reference implementations
-------------------------

The following programs are **not included** in Phonometrica, in whole or in part. Phonometrica reimplements some of
their methods from the publications (with the program's documentation or source consulted for conventions and
default values), uses some of their documented default values or conventions, or compares its results with theirs in
its validation suite. No code of theirs is used, except for the rule of ``compareML`` in itsadug, which is adapted (see
:ref:`ack-methods`). The versions are those of the validation suite.

.. list-table::
   :widths: 16 30 14 40
   :header-rows: 1

   * - Program
     - Authors
     - License
     - Role
   * - `brms <https://CRAN.R-project.org/package=brms>`_ 2.22.0
     - Paul-Christian Bürkner
     - GPL-2
     - Validated against (Bayesian models); documented default value: the Gamma(2, 0.1) prior on the degrees of
       freedom of the Student *t* (Juárez & Steel 2010)
   * - `car <https://CRAN.R-project.org/package=car>`_ 3.1-5
     - John Fox and Sanford Weisberg
     - GPL-2 or later
     - Method reimplemented (generalized variance inflation factors; Fox & Monette 1992); validated against
   * - `emmeans <https://CRAN.R-project.org/package=emmeans>`_ 1.10.7 (2.0.1 for the tests of the terms)
     - Russell V. Lenth
     - GPL-2 / GPL-3
     - Method and conventions reimplemented (estimated marginal means, contrasts; Searle, Speed & Milliken 1980; Lenth
       2016); validated against
   * - `glmmTMB <https://CRAN.R-project.org/package=glmmTMB>`_ 1.1.13
     - Mollie Brooks, Ben Bolker, Kasper Kristensen, Martin Maechler, Arni Magnusson, Hans Skaug, Anders Nielsen,
       Casper Berg and Koen van Bentham
     - AGPL-3
     - Validated against (mixed models of the non-Gaussian families and of the Student *t*), with its documented
       parameterizations of the families
   * - `INLA <https://www.r-inla.org>`_ 25.10.19
     - Håvard Rue, Finn Lindgren and Elias Teixeira Krainski
     - MIT
     - Method reimplemented from the publications (Rue, Martino & Chopin 2009; PC priors, Simpson et al. 2017);
       validated against
   * - `itsadug <https://CRAN.R-project.org/package=itsadug>`_ 2.4.1
     - Jacolien van Rij, Martijn Wieling and R. Harald Baayen (contributor: Hedderik van Rijn)
     - GPL-2+
     - Terminology ("normalized residuals"); the rule of ``compareML`` is adapted (see :ref:`ack-methods`), and
       ``compare()`` between GAMs is validated against it
   * - `Kaldi <https://kaldi-asr.org>`_, through torchaudio 2.11 (``torchaudio.compliance.kaldi``)
     - Daniel Povey and the Kaldi contributors; the PyTorch contributors
     - Apache-2.0 / BSD-2-Clause
     - Method reimplemented (the log mel filterbank that the speaker model takes as input); validated against
   * - `lme4 <https://CRAN.R-project.org/package=lme4>`_ 1.1-38
     - Douglas Bates, Martin Mächler, Ben Bolker and Steven Walker
     - GPL-2+
     - Method reimplemented (Gaussian mixed models, Bates et al. 2015); conventions (formula syntax of random
       effects, singular fits, two-stage fit of non-Gaussian mixed models); validated against
   * - `MASS <https://CRAN.R-project.org/package=MASS>`_ 7.3-65
     - Brian Ripley and Bill Venables
     - GPL-2 / GPL-3
     - Validated against (negative binomial regression)
   * - `Stan Reference Manual <https://mc-stan.org/docs/reference-manual/>`_
     - Stan Development Team
     - CC BY (manual)
     - Documented transform and density reimplemented (the stick-breaking transform of the Cholesky factor of a
       correlation matrix, the LKJ density)
   * - `TMB <https://CRAN.R-project.org/package=TMB>`_ 1.9.18
     - Kasper Kristensen
     - GPL-2
     - Validated against, through glmmTMB
   * - `WeSpeaker <https://github.com/wenet-e2e/wespeaker>`_ (ResNet34 model trained on VoxCeleb)
     - Hongji Wang, Chengdong Liang, Shuai Wang, Zhengyang Chen, Binbin Zhang and the WeSpeaker contributors
     - Apache-2.0
     - Network reimplemented (speaker separation in transcriptions); the trained model is downloaded by Phonometrica
       on request, converted to GGUF, with its license; validated against its ONNX export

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

Notes
-----

.. _ack-methods:

Adapted code and reimplemented methods
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Several of Phonometrica's acoustic analyses are C++ adaptations of Praat's source code, by Paul Boersma and David Weenink, distributed
under the GNU General Public License version 3 or later (Boersma, Paul & David Weenink, *Praat: doing phonetics by
computer*, https://www.praat.org):

- the default pitch tracker, adapted from Praat's raw autocorrelation method (Boersma 1993, *Proceedings of the
  Institute of Phonetic Sciences* 17, 97–110): the extraction of pitch candidates from the autocorrelation, their
  refinement by sinc interpolation (``NUMinterpol.cpp``), the frame-intensity model and the Viterbi path finder
  (``Sound_to_Pitch.cpp``, ``Pitch.cpp``), and the rule for reading a value between two frames (``Sampled.cpp``);
- the glottal pulses (``To PointProcess (cc)``, in ``Pitch_to_PointProcess.cpp``), the jitter and shimmer measures of the
  voice report (``PointProcess.cpp``, ``VoiceAnalysis.cpp``, ``AmplitudeTier.cpp``), and the averaging of its mean F0
  and HNR (``Sampled.cpp``);
- the intensity analysis (``Sound_to_Intensity.cpp``);
- for formants, the resampling of the sound before the LPC analysis (``Sound_resample`` in ``Sound.cpp``,
  ``NUM_interpolate_sinc`` in ``NUMinterpol.cpp``) and the placement and windowing of the analysis frames
  (``Sound_to_Formant.cpp``);
- the Gaussian analysis window, used for formants and by the "very accurate" pitch mode.

The LPC analysis on which the formants are based is a C++ translation of librosa's ``__lpc``
(``librosa/core/audio.py``), which implements Burg's method as described by Marple (1980, *IEEE Transactions on
Acoustics, Speech, and Signal Processing* 28(4), 441–454). librosa is distributed under the ISC License; its notice
is in ``phon/analysis/ISC-librosa.txt`` and in :doc:`notices`.

Phonometrica's Fast Track method for automatic formant measurement is a C++ reimplementation of the selection
procedure of Fast Track (Barreda 2021, *Linguistics Vanguard* 7(1), https://doi.org/10.1515/lingvan-2020-0051).

Phonometrica's generalized additive models are a C++ reimplementation of parts of mgcv, by Simon N. Wood, distributed
under the GNU General Public License version 2 or later. They were written from Wood's publications, mgcv's
documentation and its source code (version 1.9-3); some routines are translated or adapted from that source (see
below). These parts are included under the terms of the GNU GPL version 3 or later, which mgcv's licence
(GPL-2 or later) allows, and the source files concerned carry mgcv's copyright notice (Copyright (C) Simon N. Wood).
The results are validated against mgcv 1.9-3 in Phonometrica's test suite. If you report a GAM fitted with
Phonometrica, please cite Wood (2017) or Wood (2011) alongside Phonometrica:

- Wood, S.N. (2011). Fast stable restricted maximum likelihood and marginal likelihood estimation of semiparametric
  generalized linear models. *Journal of the Royal Statistical Society, Series B*, 73(1), 3–36.
- Wood, S.N. (2017). *Generalized Additive Models: An Introduction with R* (2nd ed.). Chapman and Hall/CRC.

The other works named above are listed in the :doc:`references <../statistics/references>` of the Statistics pages (Wood 2003, Wood 2004, Wood 2006,
Wood 2013a, 2013b, Wood, Pya & Säfken 2016).

The correction of the effective degrees of freedom in the AIC and BIC of REML and ML fits is adapted from
``gam.fit3.post.proc()``, ``Vb.corr()`` and ``logLik.gam()`` in mgcv 1.9-4.

The "normalized residuals" of AR(1) GAMs are those of mgcv's ``AR.resid`` (``std.rsd``); the term follows the itsadug
package, by Jacolien van Rij, Martijn Wieling and R. Harald Baayen, with Hedderik van Rijn as contributor (GPL-2+),
see `CRAN.R-project.org/package=itsadug <https://CRAN.R-project.org/package=itsadug>`_. itsadug's ``resid_gam()``
differs from them by a factor :math:`\sqrt{1 - \rho^2}` and drops the first observation of each series. Wieling (2018)
presents AR(1) GAMs for phonetic data.

The comparison of GAMs by their ML scores in ``compare()`` adapts the rule of itsadug's ``compareML`` (version 2.4.1,
read in its source; GPL-2 or later): the chi-squared test on twice the difference of the ML scores of two models, with
as many degrees of freedom as the difference in their numbers of smoothing parameters, parametric coefficients and
null-space dimensions of the smooths, given when the model with more degrees of freedom has the lower score, and no
test when the counts are equal or that model has the higher score. The refit by ML of models fitted by REML or GCV and
the refusals (models not nested, different AR(1) coefficients, different observations) are Phonometrica's own. The
results are validated against itsadug 2.4.1. If you report such a test, please cite:

- van Rij, J., Wieling, M., Baayen, R.H. & van Rijn, H. (2022). itsadug: Interpreting time series and autocorrelated
  data using GAMMs. R package version 2.4.1. https://CRAN.R-project.org/package=itsadug

Satterthwaite's degrees of freedom for the tests of Gaussian mixed models are adapted from the R package lmerTest,
version 3.1-3, by Alexandra Kuznetsova, Per Bruun Brockhoff and Rune Haubo Bojesen Christensen (GPL-2 or later): the
degrees of freedom of a linear function of the coefficients follow the Satterthwaite branch of ``contest1D``, and the
Hessian of the deviance in the variance parameters, its inversion through the eigen-decomposition and the warnings
about eigenvalues that are not clearly positive follow ``as_lmerModLT``. The coordinates, the finite differences
(Phonometrica's own two-step Richardson scheme, where lmerTest uses numDeriv) and the wording of the warnings are
Phonometrica's own, and the same method gives the degrees of freedom of conditional predictions. Gaussian GAMs fitted
by REML with a random term use the same method for their parametric terms, with the Hessian of the REML criterion and
the derivatives of the covariance computed analytically (from the derivatives of the smoothing-parameter search) rather
than by finite differences; the inversion of the Hessian through its positive eigenvalues and its warning follow
``as_lmerModLT`` there too. The results are validated against lmerTest 3.1-3. If you report Satterthwaite tests
computed by Phonometrica, please cite:

- Kuznetsova, A., Brockhoff, P.B. & Christensen, R.H.B. (2017). lmerTest package: tests in linear mixed effects
  models. *Journal of Statistical Software*, 82(13), 1–26.

The tests of the terms of a model follow the method of ``joint_tests()`` in emmeans (validated against emmeans 2.0.1).
For Gaussian mixed models, the denominator degrees of freedom of a test with several contrasts are adapted from
``contestMD`` and ``get_Fstat_ddf`` in lmerTest (the method of Fai & Cornelius, 1996), and validated against lmerTest
3.2-0; the choice of orthonormal contrasts between the marginal means is Phonometrica's own.

The variance inflation factors are the generalized factors of Fox & Monette (1992), calculated from the covariance of the
estimates as ``vif()`` in the R package car does, and validated against car 3.1-5. Their calculation on the contrasts between
marginal means is Phonometrica's own. If you report them, please cite:

- Fox, J. & Monette, G. (1992). Generalized collinearity diagnostics. *Journal of the American Statistical
  Association*, 87(417), 178–183.

The simulation-based scaled residuals are adapted in part from the R package DHARMa, version 0.4.7, by Florian Hartig,
with contributions by Lukas Lohse and Melina de Souza Leite (GPL-3 or later): the randomized PIT residual
(``getQuantile``) and the dispersion test (``testDispersion``, ``getP``). DHARMa's definition of outliers and its plot
of the residuals against the ranked predictions are followed as conventions. The rest is Phonometrica's own: DHARMa
has no samplers of its own (it calls the ``simulate()`` method of each model), whereas Phonometrica simulates the
responses and the random effects itself. As in DHARMa 0.5.0 and later, the estimated random effects are kept by default;
its uniformity and outlier tests are Monte Carlo tests over the simulated
data sets (Davison & Hinkley 1997), where DHARMa refers its statistics to the Kolmogorov–Smirnov and binomial
distributions. For AR(1) GAMs, the observed and simulated responses are decorrelated with the AR(1) transform of
mgcv's ``bam.fit`` and ``AR.resid`` (adapted, see above) before they are compared; the correction of the dispersion
test of Poisson GAMs and mixed models by the hat values is Phonometrica's own. If you report scaled residuals computed by
Phonometrica, please cite:

- Dunn, P.K. & Smyth, G.K. (1996). Randomized quantile residuals. *Journal of Computational and Graphical
  Statistics*, 5(3), 236–244.
- Hartig, F. (2024). DHARMa: Residual diagnostics for hierarchical (multi-level / mixed) regression models. R package
  version 0.4.7. https://CRAN.R-project.org/package=DHARMa

Leave-one-out cross-validation by Pareto smoothed importance sampling (PSIS-LOO) is adapted from the R package loo,
version 2.8.0, by Aki Vehtari, Jonah Gabry, Måns Magnusson, Yuling Yao, Paul-Christian Bürkner, Topi Paananen and Andrew
Gelman (GPL-3 or later): the smoothing of the importance weights and the pointwise estimates (``do_psis_i``,
``psis_smooth_tail``, ``n_pareto``, ``pointwise_loo_calcs``), the fit of the generalized Pareto distribution by the method
of Zhang & Stephens (2009) with loo's weak prior on its shape (``gpdfit``, ``lx``, ``adjust_k_wip``, ``qgpd``) and the
threshold of the Pareto *k* diagnostic (``ps_khat_threshold``). The warning about the pointwise effective numbers of
parameters of WAIC follows loo's convention. The results are validated against loo 2.8.0. If you report LOO or WAIC
computed by Phonometrica, please cite:

- Vehtari, A., Gelman, A. & Gabry, J. (2017). Practical Bayesian model evaluation using leave-one-out cross-validation
  and WAIC. *Statistics and Computing*, 27(5), 1413–1432.
- Vehtari, A., Simpson, D., Gelman, A., Yao, Y. & Gabry, J. (2024). Pareto smoothed importance sampling. *Journal of
  Machine Learning Research*, 25(72), 1–58.

Some routines are translated or adapted from R itself (R Core Team, see `r-project.org <https://www.r-project.org>`_):
``stirlerr`` and ``bd0``, the terms of Catherine Loader's saddle-point expansions, are translated from R's
mathematical library nmath (``stirlerr.c``, ``bd0.c``; Copyright (C) 2000 The R Core Team; GPL-2 or later), and the
log-density of the negative binomial is adapted from R's ``dnbinom_mu`` and ``dbinom_raw``; the two-sided *p*-value of
the binomial test of the outlier count, kept for comparison with DHARMa, is adapted from R's ``binom.test`` (GPL-2 or
GPL-3). The GLM fit uses R's conventions (the starting values of ``binomial()`` and ``poisson()``, the convergence rule
of ``glm.fit``, the perfect-fit rule of ``summary.lm``) on Phonometrica's own algorithms (McCullagh & Nelder 1989), and
the Residual ACF diagnostic plot uses the definition and defaults of R's ``acf()`` for a single series. The saddle-point method is that of
Loader (2000); please cite it if you report how the negative binomial log-likelihood is computed:

- Loader, C. (2000). Fast and accurate computation of binomial probabilities. Technical report, Bell Laboratories.

The Poisson sampler of the scaled residuals (the PTRS algorithm of Hörmann 1993, for means of 10 or more) and the
log-gamma function of the samplers are adapted from NumPy's ``random_poisson_ptrs`` and ``random_loggam``, which are
distributed under the 3-Clause BSD License. NumPy's notices are in ``phon/analysis/BSD-NumPy.txt`` and in
:doc:`notices`.

Gaussian mixed models reimplement the method of lme4 (Douglas Bates, Martin Mächler, Ben Bolker and Steven Walker;
GPL-2 or later). Phonometrica follows lme4's formula syntax for random effects, its convention for boundary (singular) fits and the two-stage strategy of
``glmer`` for the other families, and is validated against lme4 1.1-38; the code is Phonometrica's own. Estimated
marginal means and their contrasts reimplement the method and conventions of emmeans (Russell V. Lenth; GPL-2 or
GPL-3), validated against emmeans 1.10.7. The pseudo-R² of mixed models implements the formulas of Nakagawa &
Schielzeth (2013), with random slopes as in Johnson (2014) and the observation-level variances of Nakagawa, Johnson &
Schielzeth (2017). If you report these results, please cite Bates et al. (2015) for mixed models, Searle, Speed &
Milliken (1980) or Lenth (2016) for marginal means, and Nakagawa & Schielzeth (2013) for the pseudo-R².

Bayesian estimation reimplements, from the publications, the integrated nested Laplace approximation of Rue, Martino &
Chopin (2009), with the simplified Laplace correction of Tierney & Kadane (1986): this is the method of R-INLA (Håvard
Rue, Finn Lindgren and Elias Teixeira Krainski; MIT), against which it is validated, but no R-INLA code is used. Phonometrica's
other default priors are its own, not those of R-INLA or brms. If you report a Bayesian model fitted with Phonometrica, please
cite Rue, Martino & Chopin (2009) and, for the default priors, Simpson et al. (2017).

WAIC follows Gelman, Hwang & Vehtari (2014) and is validated against the R package loo; the code is Phonometrica's own.
PSIS-LOO is adapted from loo.

The posterior predictive check reimplements the method of Gelman, Meng & Stern (1996). Its three plots follow
``ppc_dens_overlay``, ``ppc_bars`` and ``ppc_rootogram`` of the R package bayesplot (Jonah Gabry, Tristan Mahr and
contributors; GPL-3 or later); no code of bayesplot is used.

glmmTMB (Brooks et al. 2017), TMB (Kristensen et al. 2016) and brms (Bürkner 2017) served only as references for
results: Phonometrica's mixed models of the non-Gaussian families and of the Student *t*, and its Bayesian models, are
validated against them, and Phonometrica uses their documented parameterizations and, for brms, one documented default
value; no code of glmmTMB, TMB or brms is used. The negative binomial is also validated against MASS (Venables &
Ripley 2002).

The works named in this section are listed in the :doc:`references <../statistics/references>` of the Statistics pages.

Development
~~~~~~~~~~~

The implementation of Phonometrica's scripting engine was partly inspired by Robert Nystrom's excellent book
`Crafting Interpreters <https://craftinginterpreters.com/>`_.

Portions of the statistical estimation logic — including negative binomial regression, mixed-effects models,
generalized additive models, DHARMa-style residual diagnostics, estimated marginal means, approximate Bayesian
inference (INLA-style), WAIC, and PSIS-LOO — were written largely by Claude Opus 4.6 and later versions (Anthropic) under
the author's direction, based on published statistical literature and reference R implementations. This code was audited
module by module with Claude Fable 5.2 following a written protocol, and validated against reference R packages (lme4,
lmerTest, glmmTMB, mgcv, emmeans, DHARMa, loo, MASS, INLA, brms).

We are grateful to JetBrains for providing us with a non-commercial license of their
`C++ editor <https://www.jetbrains.com/clion/>`_.

Phonometrica uses `GitHub <https://github.com>`_ to host its source code. The source code is available
`here <https://github.com/jeychenne/phonometrica>`_.

