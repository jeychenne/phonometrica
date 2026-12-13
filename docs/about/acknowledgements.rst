================
Acknowledgements
================

Libraries
---------

Phonometrica uses (parts of) the following open source libraries, sometimes with modifications. Fast Track and mgcv
are not included as code: Phonometrica reimplements some of their methods. See :ref:`ack-methods` below for the
parts adapted from Praat, Fast Track and mgcv.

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
   * - CppAD
     - Brad Bell and contributors
     - EPL-2.0 / GPL-2+
     - `coin-or.github.io/CppAD <https://coin-or.github.io/CppAD/>`_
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
   * - Lucide icons
     - Lucide contributors
     - ISC
     - `lucide.dev <https://lucide.dev/>`_
   * - mgcv
     - Simon N. Wood
     - GPL-2+
     - `CRAN.R-project.org/package=mgcv <https://CRAN.R-project.org/package=mgcv>`_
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
   * - zip
     - Kuba Podgórski, based on miniz by Rich Geldreich
     - Public domain
     - `github.com/kuba--/zip <https://github.com/kuba--/zip>`_

Notes
-----

.. _ack-methods:

Adapted code and reimplemented methods
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Phonometrica's default pitch tracker is adapted from Praat's raw autocorrelation method (Boersma 1993, *Proceedings
of the Institute of Phonetic Sciences* 17, 97–110): the extraction of pitch candidates from the autocorrelation, the
frame-intensity model and the Viterbi path finder are derived from Praat's ``Sound_to_Pitch.cpp`` and ``Pitch.cpp``.
The Gaussian analysis window, used by the "very accurate" pitch mode, is also adapted from Praat.

Phonometrica's Fast Track method for automatic formant measurement is a C++ reimplementation of the selection
procedure of Fast Track (Barreda 2021, *Linguistics Vanguard* 7(1), https://doi.org/10.1515/lingvan-2020-0051).

Phonometrica's generalized additive models are a C++ reimplementation of parts of mgcv, by Simon N. Wood, distributed
under the GNU General Public License version 2 or later. They were written from Wood's publications, mgcv's
documentation and its source code, which several routines follow closely. The parts reimplemented are:

- the cubic regression spline basis of ``s(x, bs = "cr")`` (``smooth.construct.cr.smooth.spec``), with mgcv's knot
  placement (``place.knots``) and linear extrapolation beyond the outer knots (as ``Predict.matrix.cr.smooth``), its
  sum-to-zero identifiability constraint and the penalty scaling of ``smoothCon`` (``scale.penalty``), so that smoothing parameters are on mgcv's
  scale (Wood 2017, §5.3);
- ``by`` variables as ``smoothCon`` builds them: one centred smooth per level of a factor; no smooth for the first
  level of an ordered factor, which Phonometrica's difference smooths reproduce; an uncentred smooth for a numeric
  variable (the varying-coefficient term);
- tensor product smooths ``te()`` and tensor product interactions ``ti()`` (``smooth.construct.tensor.smooth.spec``,
  ``tensor.prod.model.matrix``; Wood 2006; Wood 2017, §5.6);
- random-effect smooths ``s(g, bs = "re")`` and ``s(g, by = x, bs = "re")`` (``smooth.construct.re.smooth.spec``);
- the penalized iteratively re-weighted least squares fit with step halving of ``gam.fit3``, and smoothing-parameter
  selection by GCV or UBRE (``method = "GCV.Cp"``) and by REML, Laplace-approximate for non-Gaussian families
  (``method = "REML"``; Wood 2011), scored on the converged fit as mgcv's outer iteration;
- for the negative binomial, beta and Student *t* GAMs, the joint estimation of the family's extra parameter with the
  smoothing parameters by Laplace REML, and the covariance matrix and effective degrees of freedom computed from the
  expected weights at convergence, as mgcv's extended families ``nb()``, ``betar()`` and ``scat()`` do (Wood, Pya &
  Säfken 2016); the search itself is Phonometrica's own (a grid and coordinate search refined by Nelder–Mead, where
  mgcv uses Newton's method), validated against mgcv;
- the significance tests of smooth terms of ``summary.gam``: the test of a spline smooth of ``testStat`` (Wood 2013a)
  and the test of a random-effect smooth of ``reTest`` with ``recov`` (Wood 2013b), and the reference distribution of
  ``psum.chisq``, which Phonometrica evaluates by Imhof's method where mgcv uses Davies' algorithm;
- the AR(1) residual model of ``bam()``: the transform of ``bam.fit`` with ``AR.start``, the log-determinant correction
  of the REML score and of the AIC, and the normalized residuals of ``AR.resid``;
- the evaluation of the smooths at new data of ``predict.gam`` (``Predict.matrix``), and mgcv's labels of the terms.

No mgcv source code is copied: the routines named above were written with it as the reference, and three of them are
adapted from it step by step — the test of a spline smooth (``testStat``), the test of a random-effect smooth
(``reTest``) and the AR(1) transform (``bam.fit``, ``AR.resid``). mgcv's licence (GPL-2 or later) is compatible with
Phonometrica's (GPL-3 or later). The results are validated against mgcv 1.9-3 in Phonometrica's test suite. If you
report a GAM fitted with Phonometrica, please cite Wood (2017) or Wood (2011) alongside Phonometrica:

- Wood, S.N. (2011). Fast stable restricted maximum likelihood and marginal likelihood estimation of semiparametric
  generalized linear models. *Journal of the Royal Statistical Society, Series B*, 73(1), 3–36.
- Wood, S.N. (2017). *Generalized Additive Models: An Introduction with R* (2nd ed.). Chapman and Hall/CRC.

The other works named above are listed in the references of :doc:`../analysis` (Wood 2006, Wood 2013a, 2013b, Wood,
Pya & Säfken 2016).

The Residual ACF diagnostic plot uses the definition and defaults of R's ``acf()`` (R Core Team, GPL-2+, see
`r-project.org <https://www.r-project.org>`_). The "normalized residuals" of AR(1) GAMs follow the terminology of the
itsadug package, by Jacolien van Rij, Martijn Wieling, R. Harald Baayen and Hedderik van Rijn (GPL-2+), see
`CRAN.R-project.org/package=itsadug <https://CRAN.R-project.org/package=itsadug>`_; no itsadug code is used.

Development
~~~~~~~~~~~

The implementation of Phonometrica's scripting engine was partly inspired by Robert Nystrom's excellent book
`Crafting Interpreters <https://craftinginterpreters.com/>`_.

Portions of the statistical estimation logic — including negative binomial regression, mixed-effects models,
generalized additive models, DHARMa-style residual diagnostics, estimated marginal means, approximate Bayesian
inference (INLA-style), WAIC, and PSIS-LOO — were developed with the assistance of Claude Opus 4.6 and later versions
(Anthropic), based on published statistical literature and reference R implementations. All AI-assisted logic was
manually audited, refactored, and validated against reference R packages (glmmTMB, mgcv, emmeans, MuMIn, DHARMa, loo,
brms) to ensure mathematical accuracy and implementation integrity.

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
