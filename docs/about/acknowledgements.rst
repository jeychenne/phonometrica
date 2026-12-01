================
Acknowledgements
================

Phonometrica uses (parts of) the following open source libraries, sometimes with modifications:

* Boost (Boost license), see `boost.org <https://www.boost.org>`_
* CppAD, by Brad Bell and contributors (EPL-2.0 / GPL-2+), see `coin-or.github.io/CppAD <https://coin-or.github.io/CppAD/>`_
* Eigen, by Benoît Jacob, Gaël Guennebaud and contributors (MPL-2), see `eigen.tuxfamily.org <http://eigen.tuxfamily.org>`_
* fast_float, by the fast_float authors (Apache-2.0), see `github.com/fastfloat/fast_float <https://github.com/fastfloat/fast_float>`
* Fast Track, by Santiago Barreda (MIT), see `github.com/santiagobarreda/FastTrack <https://github.com/santiagobarreda/FastTrack>`_. Phonometrica's Fast Track method for automatic formant measurement is a C++ reimplementation of its selection procedure (Barreda 2021, *Linguistics Vanguard* 7(1), https://doi.org/10.1515/lingvan-2020-0051).
* FIR filter class, by Mike Perkins (BSD-3-Clause), see `cardinalpeak.com <https://www.cardinalpeak.com/blog/a-c-class-to-implement-low-pass-high-pass-and-band-pass-filters>`_
* LBFGS++, by Yixuan Qiu, based on work by Naoaki Okazaki (MIT), see `lbfgspp.statr.me <https://lbfgspp.statr.me/>`_
* Lucide icons, by Lucide icons and contributors (ISC License), see `lucide.dev <https://lucide.dev/>`_
* mgcv, by Simon N. Wood (GPL-2+), see `CRAN.R-project.org/package=mgcv <https://CRAN.R-project.org/package=mgcv>`_. Phonometrica's generalized additive models are a C++ reimplementation of parts of mgcv: the cubic regression spline basis, its identifiability constraint and penalty scaling (``smoothCon``, ``scale.penalty``), random-effect smooths, smoothing-parameter selection by GCV/UBRE and REML, the smooth-term significance tests of ``summary.gam`` (``testStat``, ``reTest``, ``psum.chisq``; Wood 2013a, 2013b), and the AR(1) residual model of ``bam()`` (the transform of ``bam.fit`` and ``AR.resid``, and the log-determinant correction of the REML score and AIC). No mgcv code is included; the results are validated against mgcv.
* PCRE2, by Philip Hazel (BSD), see `github.com/PCRE2Project/pcre2 <https://github.com/PCRE2Project/pcre2>`_
* pocketfft, by Martin Reinecke (BSD-3-Clause), see `gitlab.mpcdf.mpg.de/mtr/pocketfft <https://gitlab.mpcdf.mpg.de/mtr/pocketfft>`_
* pugixml, by Arseny Kapoulkine (MIT), see `pugixml.org <https://pugixml.org>`_
* QScintilla, by Riverbank Computing (GPL-3), see `riverbankcomputing.com <https://www.riverbankcomputing.com/software/qscintilla/>`_
* Qt 6, by The Qt Company (LGPL-3 / GPL-2+), see `www.qt.io <https://www.qt.io/>`_
* r8brain-free-src, by Aleksey Vaneev (MIT), see `github.com/avaneev/r8brain-free-src <https://github.com/avaneev/r8brain-free-src>`_
* REAPER, by David Talkin at Google Inc. (Apache-2.0), see `github.com/google/reaper <https://github.com/google/reaper>`_
* RTAudio, by Gary P. Scavone (MIT), see `www.music.mcgill.ca/~gary/rtaudio <http://www.music.mcgill.ca/~gary/rtaudio/>`_
* sigslot, by Pierre-Antoine Lacaze (MIT) `github.com/palacaze/sigslot <https://github.com/palacaze/sigslot>`_
* Snack, by Jonas Beskow and Kåre Sjölander (BSD), see `www.speech.kth.se/snack/ <http://www.speech.kth.se/snack/>`_
* SPTK, by Keiichi Tokuda, Keiichiro Oura, Takenori Yoshimura, Takato Fujimoto and contributors (Apache License 2.0), see `github.com/sp-nitech/SPTK <https://github.com/sp-nitech/SPTK>`_
* SWIPE, by Kyle Gorman (MIT), see `github.com/kylebgorman/swipe <https://github.com/kylebgorman/swipe>`_
* zip, by Kuba Podgórski, based on miniz, by Rich Geldreich (public domain), see `github.com/kuba--/zip <https://github.com/kuba--/zip>`_

Phonometrica uses `GitHub <https://github.com>`_ to host its source code. The source code is available `here <https://github.com/jeychenne/phonometrica>`_.

The implementation of Phonometrica's scripting engine was partly inspired by Robert Nystrom's excellent book `Crafting Interpreters <https://craftinginterpreters.com/>`_.

Portions of the statistical estimation logic — including negative binomial regression, mixed-effects models,
generalized additive models, DHARMa-style residual diagnostics, estimated marginal means, approximate
Bayesian inference (INLA-style), WAIC, and PSIS-LOO — were developed with the
assistance of Claude Opus 4.6 (Anthropic), based on published statistical literature and reference R
implementations. All AI-assisted logic was manually audited, refactored, and validated against reference R
packages (glmmTMB, mgcv, emmeans, MuMIn, DHARMa, loo, brms) to ensure mathematical accuracy and
implementation integrity.

The Residual ACF diagnostic plot uses the definition and defaults of R's ``acf()`` (R Core Team, GPL-2+, see `r-project.org <https://www.r-project.org>`_). The "normalized residuals" of AR(1) GAMs follow the terminology of the itsadug package, by Jacolien van Rij, Martijn Wieling, R. Harald Baayen and Hedderik van Rijn (GPL-2+), see `CRAN.R-project.org/package=itsadug <https://CRAN.R-project.org/package=itsadug>`_; no itsadug code is used.

We are also grateful to JetBrains for providing us with a non-commercial license of their `C++ editor <https://www.jetbrains.com/clion/>`_.

The development of coding protocols was originally developed as part of the following research project: *A corpus-based longitudinal study of the interphonological features of Japanese learners of French*. PI: Sylvain DETEY (Waseda University). This project was supported by the Japanese Society for the Promotion of Science (JSPS), Grant-in-Aid for Scientific Research (B) n°23320121 (2011-2014).
