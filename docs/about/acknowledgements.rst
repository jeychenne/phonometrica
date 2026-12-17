================
Acknowledgements
================

Libraries
---------

Phonometrica uses (parts of) the following open source libraries, sometimes with modifications. Fast Track is not
included as code: Phonometrica reimplements its method. librosa, mgcv, lmerTest, DHARMa, loo, R and NumPy are not
included as libraries either: some of their routines are translated or adapted in Phonometrica's own source files, which
carry their copyright notices, and some of their methods are reimplemented. See :ref:`ack-methods` below for the parts
adapted from Praat, librosa, Fast Track, mgcv, lmerTest, DHARMa, loo, R and NumPy, and :ref:`ack-references` for the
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
   * - CLDR (rules that spell out numbers, from ICU's data; see :ref:`ack-unicode`)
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
   * - fast_float
     - The fast_float authors
     - Apache-2.0
     - `github.com/fastfloat/fast_float <https://github.com/fastfloat/fast_float>`_
   * - Fast Track
     - Santiago Barreda
     - MIT
     - `github.com/santiagobarreda/FastTrack <https://github.com/santiagobarreda/FastTrack>`_
   * - FIR filter class
     - Mike Perkins
     - BSD-3-Clause
     - `cardinalpeak.com <https://www.cardinalpeak.com/blog/a-c-class-to-implement-low-pass-high-pass-and-band-pass-filters>`_
   * - LBFGS++
     - Yixuan Qiu, based on work by Naoaki Okazaki
     - MIT
     - `lbfgspp.statr.me <https://lbfgspp.statr.me/>`_
   * - librosa
     - Brian McFee and the librosa development team
     - ISC
     - `librosa.org <https://librosa.org>`_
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
     - `music.mcgill.ca/~gary/rtaudio <http://www.music.mcgill.ca/~gary/rtaudio/>`_
   * - sigslot
     - Pierre-Antoine Lacaze
     - MIT
     - `github.com/palacaze/sigslot <https://github.com/palacaze/sigslot>`_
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
   * - zip
     - Kuba Podgórski, based on miniz by Rich Geldreich
     - Public domain
     - `github.com/kuba--/zip <https://github.com/kuba--/zip>`_

.. _ack-unicode:

The rules that spell out numbers in transcriptions come from the Unicode Common Locale Data Repository (CLDR), as
included in ICU, under the following license:

.. code-block:: none

    UNICODE LICENSE V3

    COPYRIGHT AND PERMISSION NOTICE

    Copyright © 1991-2026 Unicode, Inc.

    NOTICE TO USER: Carefully read the following legal agreement. BY
    DOWNLOADING, INSTALLING, COPYING OR OTHERWISE USING DATA FILES, AND/OR
    SOFTWARE, YOU UNEQUIVOCALLY ACCEPT, AND AGREE TO BE BOUND BY, ALL OF THE
    TERMS AND CONDITIONS OF THIS AGREEMENT. IF YOU DO NOT AGREE, DO NOT
    DOWNLOAD, INSTALL, COPY, DISTRIBUTE OR USE THE DATA FILES OR SOFTWARE.

    Permission is hereby granted, free of charge, to any person obtaining a
    copy of data files and any associated documentation (the "Data Files") or
    software and any associated documentation (the "Software") to deal in the
    Data Files or Software without restriction, including without limitation
    the rights to use, copy, modify, merge, publish, distribute, and/or sell
    copies of the Data Files or Software, and to permit persons to whom the
    Data Files or Software are furnished to do so, provided that either (a)
    this copyright and permission notice appear with all copies of the Data
    Files or Software, or (b) this copyright and permission notice appear in
    associated Documentation.

    THE DATA FILES AND SOFTWARE ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
    KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
    MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF
    THIRD PARTY RIGHTS.

    IN NO EVENT SHALL THE COPYRIGHT HOLDER OR HOLDERS INCLUDED IN THIS NOTICE
    BE LIABLE FOR ANY CLAIM, OR ANY SPECIAL INDIRECT OR CONSEQUENTIAL DAMAGES,
    OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
    WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
    ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THE DATA
    FILES OR SOFTWARE.

    Except as contained in this notice, the name of a copyright holder shall
    not be used in advertising or otherwise to promote the sale, use or other
    dealings in these Data Files or Software without prior written
    authorization of the copyright holder.

.. _ack-references:

Reference implementations
-------------------------

The following programs are **not included** in Phonometrica, in whole or in part. Phonometrica reimplements some of
their methods from the publications (with the program's documentation or source consulted for conventions and
default values), uses some of their documented default values or conventions, or compares its results with theirs in
its validation suite. No code of theirs is used. The versions are those of the validation suite.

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
   * - `emmeans <https://CRAN.R-project.org/package=emmeans>`_ 1.10.7
     - Russell V. Lenth
     - GPL-2 / GPL-3
     - Method and conventions reimplemented (estimated marginal means, contrasts; Searle, Speed & Milliken 1980; Lenth
       2016); validated against
   * - `glmmTMB <https://CRAN.R-project.org/package=glmmTMB>`_ 1.1.13
     - Mollie Brooks, Ben Bolker, Kasper Kristensen, Martin Maechler, Arni Magnusson, Hans Skaug, Anders Nielsen,
       Casper Berg and Koen van Bentham
     - AGPL-3
     - Validated against (mixed models of the non-Gaussian families and of the Student *t*), with its documented
       parameterisations of the families
   * - `INLA <https://www.r-inla.org>`_ 25.10.19
     - Håvard Rue, Finn Lindgren and Elias Teixeira Krainski
     - MIT
     - Method reimplemented from the publications (Rue, Martino & Chopin 2009; PC priors, Simpson et al. 2017);
       validated against
   * - `itsadug <https://CRAN.R-project.org/package=itsadug>`_ 2.4.1
     - Jacolien van Rij, Martijn Wieling and R. Harald Baayen (contributor: Hedderik van Rijn)
     - GPL-2+
     - Terminology ("normalized residuals")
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

Notes
-----

.. _ack-methods:

Adapted code and reimplemented methods
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Several of Phonometrica's acoustic analyses are C++ adaptations of Praat's source code, by Paul Boersma, distributed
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
Acoustics, Speech, and Signal Processing* 28(4), 441–454). librosa is distributed under the ISC License. Its notice,
which the licence requires to be kept, is reproduced in ``phon/analysis/ISC-librosa.txt`` and here:

.. code-block:: text

    Copyright (c) 2013--2026, librosa development team.

    Permission to use, copy, modify, and/or distribute this software for any
    purpose with or without fee is hereby granted, provided that the above
    copyright notice and this permission notice appear in all copies.

    THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
    WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
    MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
    ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
    WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
    ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
    OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

Phonometrica's Fast Track method for automatic formant measurement is a C++ reimplementation of the selection
procedure of Fast Track (Barreda 2021, *Linguistics Vanguard* 7(1), https://doi.org/10.1515/lingvan-2020-0051).

Phonometrica's generalized additive models are a C++ reimplementation of parts of mgcv, by Simon N. Wood, distributed
under the GNU General Public License version 2 or later. They were written from Wood's publications, mgcv's
documentation and its source code (version 1.9-3); some routines are translated or adapted from that source (see
below). The parts reimplemented are:

- the cubic regression spline basis of ``s(x, bs = "cr")`` (``smooth.construct.cr.smooth.spec``), with its default
  knots at quantiles of the unique covariate values (the same knots as ``place.knots``) and linear extrapolation
  beyond the outer knots (as mgcv's C routine ``crspl``), its sum-to-zero identifiability constraint and the penalty
  scaling of ``smoothCon`` (``scale.penalty``), so that smoothing parameters are on mgcv's scale (Wood 2017, §5.3);
- ``by`` variables as ``smoothCon`` builds them: one centred smooth per level of a factor; no smooth for the first
  level of an ordered factor, which Phonometrica's difference smooths reproduce; an uncentred smooth for a numeric
  variable (the varying-coefficient term);
- tensor product smooths ``te()`` and tensor product interactions ``ti()`` (``smooth.construct.tensor.smooth.spec``,
  ``tensor.prod.model.matrix``; Wood 2006; Wood 2017, §5.6);
- random-effect smooths ``s(g, bs = "re")`` and ``s(g, by = x, bs = "re")`` (``smooth.construct.re.smooth.spec``);
- random smooths, the factor-smooth interaction ``s(x, g, bs = "fs", xt = "cr")`` and ``s(x, g, bs = "fs", m = 1)``
  (``smooth.construct.fs.smooth.spec`` with ``nat.param``, and ``Predict.matrix.fs.interaction``): a curve per level
  of a factor, in the parameterisation where its penalties are diagonal;
- the one-dimensional thin plate regression spline basis of ``s(x, bs = "tp", m = 1)`` (Wood 2003;
  ``smooth.construct.tp.smooth.spec``), on which ``s(x, g, bs = "fs", m = 1)`` is built: the same shift of the
  covariate by its mean, knots at its distinct values (at most 2,000; with more, Phonometrica chooses them by a rule
  of its own, where mgcv draws them at random, and Export to R passes them to mgcv as knots), the same truncated
  eigen-decomposition and null space. mgcv's C routines for this basis (``construct_tprs``, ``predict_tprs``) were not
  read: the construction follows the publication and was checked on mgcv's model matrices;
- a penalized iteratively re-weighted least squares fit with step halving as in ``gam.fit3`` (with Phonometrica's own
  weights, convergence rule and thresholds), and smoothing-parameter selection by GCV or UBRE (``method =
  "GCV.Cp"``) and by REML, Laplace-approximate for non-Gaussian families
  (``method = "REML"``; Wood 2011), scored on the converged fit as mgcv's outer iteration;
- for the negative binomial, beta and Student *t* GAMs, the joint estimation of the family's extra parameter with the
  smoothing parameters by Laplace REML, and the covariance matrix and effective degrees of freedom computed from the
  expected weights at convergence, as mgcv's extended families ``nb()``, ``betar()`` and ``scat()`` do (Wood, Pya &
  Säfken 2016); the search itself is Phonometrica's own (see the next item), validated against mgcv;
- the selection of the smoothing parameters by Newton's method on the derivatives of the criterion with respect to
  the log smoothing parameters, as mgcv's outer iteration does: for the Gaussian family the exact gradient and
  Hessian of the REML and GCV criteria from one QR factorisation, with the stable derivatives of
  :math:`\log|S_\lambda|_+` (Wood 2004; Wood 2011, §3 and Appendix B), and for the other families the exact gradient
  of the Laplace REML and UBRE criteria with an approximate Hessian. Phonometrica's Newton iteration (the step
  control, the bounds, the treatment of directions where the criterion is flat), the global search around it
  (coordinate sweeps over the whole range of each smoothing parameter, moves within a term), the factorisation by
  the block structure of random smooths, and the fallback, the earlier grid and coordinate search refined by
  Nelder–Mead, are its own; no code of mgcv's ``gam.outer``, ``newton``, ``gam.fit3`` or ``bam`` was translated;
- the significance tests of smooth terms of ``summary.gam``: the test of a spline smooth of ``testStat`` (Wood 2013a)
  and the test of a random-effect smooth of ``reTest`` with ``recov`` (Wood 2013b), and the reference distribution of
  ``psum.chisq``, which Phonometrica evaluates by Imhof's method where mgcv uses Davies' algorithm;
- the AR(1) residual model of ``bam()``: the transform of ``bam.fit`` with ``AR.start``, the log-determinant correction
  of the REML score and of the AIC, and the normalized residuals of ``AR.resid``;
- the evaluation of the smooths at new data of ``predict.gam`` (``Predict.matrix``), and mgcv's labels of the terms.

How the code relates to mgcv's source: the test of a spline smooth (``wood_test_stat``) is a line-by-line C++
translation of mgcv's ``testStat``; the test of a random-effect smooth (``reTest``, ``recov``), the loop of smooth
tests (``summary.gam``), the tensor-product constructor (``smooth.construct.tensor.smooth.spec``) and the AR(1)
transform (``bam.fit``, ``AR.resid``) and the random-smooth constructor (``smooth.construct.fs.smooth.spec``,
``nat.param``, ``Predict.matrix.fs.interaction``, for both bases) are adapted from mgcv's source; the thin plate
regression spline basis reimplements the method of ``smooth.construct.tp.smooth.spec`` (its R code was read, its C
code was not); the penalty scaling (``scale.penalty``) and the
test of a constant numeric by-variable are taken from ``smoothCon``; the other routines were written with the source
as the reference. These parts are included under the terms of the GNU GPL version 3 or later, which mgcv's licence
(GPL-2 or later) allows, and the source files concerned carry mgcv's copyright notice (Copyright (C) Simon N. Wood).
The results are validated against mgcv 1.9-3 in Phonometrica's test suite. If you report a GAM fitted with
Phonometrica, please cite Wood (2017) or Wood (2011) alongside Phonometrica:

- Wood, S.N. (2011). Fast stable restricted maximum likelihood and marginal likelihood estimation of semiparametric
  generalized linear models. *Journal of the Royal Statistical Society, Series B*, 73(1), 3–36.
- Wood, S.N. (2017). *Generalized Additive Models: An Introduction with R* (2nd ed.). Chapman and Hall/CRC.

The other works named above are listed in the references of :doc:`../analysis` (Wood 2003, Wood 2004, Wood 2006,
Wood 2013a, 2013b, Wood, Pya & Säfken 2016).

The "normalized residuals" of AR(1) GAMs are those of mgcv's ``AR.resid`` (``std.rsd``); the term follows the itsadug
package, by Jacolien van Rij, Martijn Wieling and R. Harald Baayen, with Hedderik van Rijn as contributor (GPL-2+),
see `CRAN.R-project.org/package=itsadug <https://CRAN.R-project.org/package=itsadug>`_. itsadug's ``resid_gam()``
differs from them by a factor :math:`\sqrt{1 - \rho^2}` and drops the first observation of each series; no itsadug
code is used. Wieling (2018) presents AR(1) GAMs for phonetic data.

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

The simulation-based scaled residuals are adapted in part from the R package DHARMa, version 0.4.7, by Florian Hartig,
with contributions by Lukas Lohse and Melina de Souza Leite (GPL-3 or later): the randomized PIT residual
(``getQuantile``) and the dispersion test (``testDispersion``, ``getP``). DHARMa's definition of outliers and its plot
of the residuals against the ranked predictions are followed as conventions. The rest is Phonometrica's own: DHARMa
has no samplers of its own (it calls the ``simulate()`` method of each model), whereas Phonometrica simulates the
responses and the random effects itself; its uniformity and outlier tests are Monte Carlo tests over the simulated
data sets (Davison & Hinkley 1997), where DHARMa refers its statistics to the Kolmogorov–Smirnov and binomial
distributions. For AR(1) GAMs, the observed and simulated responses are decorrelated with the AR(1) transform of
mgcv's ``bam.fit`` and ``AR.resid`` (adapted, see above) before they are compared; the correction of the dispersion
test of Poisson GAMs by the penalised hat values is Phonometrica's own. If you report scaled residuals computed by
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
the Residual ACF diagnostic plot uses the definition and defaults of R's ``acf()``. The saddle-point method is that of
Loader (2000); please cite it if you report how the negative binomial log-likelihood is computed:

- Loader, C. (2000). Fast and accurate computation of binomial probabilities. Technical report, Bell Laboratories.

The Poisson sampler of the scaled residuals (the PTRS algorithm of Hörmann 1993, for means of 10 or more) and the
log-gamma function of the samplers are adapted from NumPy's ``random_poisson_ptrs`` and ``random_loggam``, which are
distributed under the 3-Clause BSD License. NumPy's notices, which its licence requires to be kept, are reproduced in
``phon/analysis/BSD-NumPy.txt`` and here:

.. code-block:: text

    NumPy: Copyright (c) 2005-2025, NumPy Developers. All rights reserved.
    numpy.random: Copyright (c) 2019 Kevin Sheppard. All rights reserved.

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions are met:

    1. Redistributions of source code must retain the above copyright notice,
       this list of conditions and the following disclaimer.

    2. Redistributions in binary form must reproduce the above copyright notice,
       this list of conditions and the following disclaimer in the documentation
       and/or other materials provided with the distribution.

    3. Neither the name of the copyright holder nor the names of its contributors
       may be used to endorse or promote products derived from this software
       without specific prior written permission.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
    AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
    ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
    CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
    SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
    INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
    CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
    ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
    THE POSSIBILITY OF SUCH DAMAGE.

The code translated or adapted from mgcv, lmerTest and R (GPL-2 or later, or GPL-2 or GPL-3) and from DHARMa and loo
(GPL-3 or later) is included under the terms of the GNU GPL version 3 or later, which their licences allow; NumPy's 3-Clause
BSD License allows its inclusion provided that its notice is kept.

Gaussian mixed models reimplement the method of lme4 (Douglas Bates, Martin Mächler, Ben Bolker and Steven Walker;
GPL-2 or later): the likelihood is evaluated in the form of Bates, Mächler, Bolker & Walker (2015), with the absolute
Cholesky factor of each covariance matrix and the residual variance not profiled out. Phonometrica also follows lme4's
formula syntax for random effects, its convention for boundary (singular) fits and the two-stage strategy of
``glmer`` for the other families, and is validated against lme4 1.1-38; the code is Phonometrica's own. Estimated
marginal means and their contrasts reimplement the method and conventions of emmeans (Russell V. Lenth; GPL-2 or
GPL-3), validated against emmeans 1.10.7. The pseudo-R² of mixed models implements the formulas of Nakagawa &
Schielzeth (2013), with random slopes as in Johnson (2014) and the observation-level variances of Nakagawa, Johnson &
Schielzeth (2017). If you report these results, please cite Bates et al. (2015) for mixed models, Searle, Speed &
Milliken (1980) or Lenth (2016) for marginal means, and Nakagawa & Schielzeth (2013) for the pseudo-R².

Bayesian estimation reimplements, from the publications, the integrated nested Laplace approximation of Rue, Martino &
Chopin (2009), with the simplified Laplace correction of Tierney & Kadane (1986): this is the method of R-INLA (Håvard
Rue, Finn Lindgren and Elias Teixeira Krainski; MIT), against which it is validated, but no R-INLA code is used. The
integration over the hyperparameters of mixed models takes INLA's "grid" strategy, with a finer lattice, for one or two
hyperparameters and, for three or more, importance sampling with truncated weights (Ionides 2008). The
default priors on standard deviations are penalized complexity priors (Simpson et al. 2017); the prior on correlation
matrices is the LKJ distribution (Lewandowski, Kurowicka & Joe 2009), computed on the Cholesky factor with the
stick-breaking transform as the Stan Reference Manual documents them (Stan Development Team); the Gamma(2, 0.1) prior
on the degrees of freedom of the Student *t* is the documented default of brms (Juárez & Steel 2010). Phonometrica's
other default priors are its own, not those of brms. If you report a Bayesian model fitted with Phonometrica, please
cite Rue, Martino & Chopin (2009) and, for the default priors, Simpson et al. (2017).

WAIC follows Gelman, Hwang & Vehtari (2014) and is validated against the R package loo; the code is Phonometrica's own.
PSIS-LOO is adapted from loo, see above.

The posterior predictive check reimplements the method of Gelman, Meng & Stern (1996). Its three plots follow
``ppc_dens_overlay``, ``ppc_bars`` and ``ppc_rootogram`` of the R package bayesplot (Jonah Gabry, Tristan Mahr and
contributors; GPL-3 or later); no code of bayesplot is used.

glmmTMB (Brooks et al. 2017), TMB (Kristensen et al. 2016) and brms (Bürkner 2017) served only as references for
results: Phonometrica's mixed models of the non-Gaussian families and of the Student *t*, and its Bayesian models, are
validated against them, and Phonometrica uses their documented parameterisations and, for brms, one documented default
value; no code of glmmTMB, TMB or brms is used. The negative binomial is also validated against MASS (Venables &
Ripley 2002).

The works named in this section are listed in the references of :doc:`../analysis`.

Development
~~~~~~~~~~~

The implementation of Phonometrica's scripting engine was partly inspired by Robert Nystrom's excellent book
`Crafting Interpreters <https://craftinginterpreters.com/>`_.

Portions of the statistical estimation logic — including negative binomial regression, mixed-effects models,
generalized additive models, DHARMa-style residual diagnostics, estimated marginal means, approximate Bayesian
inference (INLA-style), WAIC, and PSIS-LOO — were developed with the assistance of Claude Opus 4.6 and later versions
(Anthropic), based on published statistical literature and reference R implementations. All AI-assisted logic was
manually audited, refactored, and validated against reference R packages (lme4, lmerTest, glmmTMB, mgcv, emmeans,
DHARMa, loo, MASS, INLA, brms) to ensure mathematical accuracy and implementation integrity.

We are grateful to JetBrains for providing us with a non-commercial license of their
`C++ editor <https://www.jetbrains.com/clion/>`_.

Phonometrica uses `GitHub <https://github.com>`_ to host its source code. The source code is available
`here <https://github.com/jeychenne/phonometrica>`_.

Support
~~~~~~~

Coding protocols were originally developed as part of the following research project: *A corpus-based longitudinal
study of the interphonological features of Japanese learners of French*. PI: Sylvain DETEY (Waseda University). This
project was supported by the Japanese Society for the Promotion of Science (JSPS), Grant-in-Aid for Scientific
Research (B) n°23320121 (2011-2014).
