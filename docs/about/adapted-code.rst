.. _adapted-code:

============
Adapted code
============

This page indicates the origin of the methods that Phonometrica takes from other programs. The first sections describe the routines
that were translated or adapted, and the methods that were reimplemented; the last one lists the
:ref:`programs used as references <reference-programs>`. The source files that contain adapted code carry the copyright notice of
the original. The notices that must accompany the program are reproduced in :doc:`notices`.

The works cited here are in the :doc:`references <../statistics/references>` of the Statistics pages, unless the reference is given in full.
The :ref:`Citation <cite-methods>` page indicates those to cite in a publication.

Acoustic analysis
-----------------

Several acoustic analyses are C++ adaptations of the source code of **Praat**, by Paul Boersma and David Weenink, distributed under
the GNU General Public License version 3 or later (Boersma, Paul & David Weenink, *Praat: doing phonetics by computer*,
https://www.praat.org):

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

The LPC analysis on which the formants are based is a C++ translation of ``__lpc`` in **librosa** (``librosa/core/audio.py``; ISC
License), which implements Burg's method as described by Marple (1980, *IEEE Transactions on Acoustics, Speech, and Signal
Processing* 28(4), 441–454). Its notice is in ``phon/speech/ISC-librosa.txt`` and in :doc:`notices`.

The automatic measurement of formants is a C++ reimplementation of the selection procedure of **Fast Track** (Barreda 2021,
*Linguistics Vanguard* 7(1), https://doi.org/10.1515/lingvan-2020-0051).

Mixed models and tests
----------------------

Gaussian mixed models reimplement the method of **lme4** (Bates et al. 2015). Phonometrica follows its formula syntax for random
effects, its convention for boundary (singular) fits and the two-stage strategy of ``glmer`` for the other families, but the code is
Phonometrica's own.

Satterthwaite's degrees of freedom are adapted from **lmerTest**, version 3.1-3, by Alexandra Kuznetsova, Per Bruun Brockhoff and Rune
Haubo Bojesen Christensen (GPL-2 or later):

- the degrees of freedom of a linear function of the coefficients follow the Satterthwaite branch of ``contest1D``;
- the Hessian of the deviance in the variance parameters, its inversion through the eigen-decomposition and the warnings about
  eigenvalues that are not clearly positive follow ``as_lmerModLT``;
- the denominator degrees of freedom of a test with several contrasts are adapted from ``contestMD`` and ``get_Fstat_ddf`` (the method
  of Fai & Cornelius 1996).

The coordinates and the finite differences (a two-step Richardson scheme, where lmerTest uses numDeriv) are Phonometrica's own.
The same method gives the degrees of freedom of conditional predictions, and those of the parametric terms of Gaussian GAMs fitted by
REML with a random term, for which the derivatives are calculated analytically. The results are validated against lmerTest 3.1-3, and
against version 3.2-0 for the tests with several contrasts.

Estimated marginal means, their contrasts and the tests of the terms reimplement the method and conventions of **emmeans** (Searle, Speed &
Milliken 1980; Lenth 2016), including ``joint_tests()``. For Gaussian mixed models, the choice of orthonormal contrasts between the
marginal means is Phonometrica's own.

The variance inflation factors are the generalized factors of Fox & Monette (1992), calculated from the covariance of the estimates as
``vif()`` in **car** does. Their calculation on the contrasts between marginal means is Phonometrica's own.

The pseudo-R² of mixed models implements the formulas of Nakagawa & Schielzeth (2013), with random slopes as in Johnson (2014) and the
observation-level variances of Nakagawa, Johnson & Schielzeth (2017).

Generalized additive models
---------------------------

Generalized additive models are a C++ reimplementation of parts of **mgcv**, by Simon N. Wood, distributed under the GNU General Public
License version 2 or later. They were written from Wood's publications (Wood 2003, 2004, 2006, 2011, 2013a, 2013b, 2017; Wood, Pya &
Säfken 2016), mgcv's documentation and its source code (version 1.9-3), from which some routines are translated or adapted. These parts
are included under the terms of the GNU GPL version 3 or later, as mgcv's license allows, and the source files concerned carry mgcv's
copyright notice (Copyright (C) Simon N. Wood). The results are validated against mgcv 1.9-3. In addition:

- the correction of the effective degrees of freedom in the AIC and BIC of REML and ML fits is adapted from ``gam.fit3.post.proc()``,
  ``Vb.corr()`` and ``logLik.gam()`` in mgcv 1.9-4;
- the "normalized residuals" of AR(1) GAMs are those of mgcv's ``AR.resid`` (``std.rsd``).

The term "normalized residuals" follows **itsadug**, by Jacolien van Rij, Martijn Wieling and R. Harald Baayen, with Hedderik van Rijn as
contributor (GPL-2 or later, https://CRAN.R-project.org/package=itsadug). The ``resid_gam()`` of itsadug differs from them by a factor
:math:`\sqrt{1 - \rho^2}` and drops the first observation of each series. Wieling (2018) presents AR(1) GAMs for phonetic data.

The comparison of GAMs by their ML scores in ``compare()`` adapts the rule of itsadug's ``compareML`` (version 2.4.1, read in its
source), against which it is validated: a chi-squared test on twice the difference of the ML scores, with as many degrees of freedom as
the difference in the numbers of smoothing parameters, parametric coefficients and null-space dimensions of the smooths. No test is
given if these numbers are equal, or if the model with more degrees of freedom has the higher score. The refit by ML of models fitted by
REML or GCV and the refusals (models that are not nested, different AR(1) coefficients or different observations) are Phonometrica's own.

Scaled residuals
----------------

The simulation-based scaled residuals are adapted in part from **DHARMa**, version 0.4.7, by Florian Hartig, with contributions by Lukas
Lohse and Melina de Souza Leite (GPL-3 or later): the randomized PIT residual (``getQuantile``; see Dunn & Smyth 1996) and the
dispersion test (``testDispersion``, ``getP``). DHARMa's definition of outliers and its plot of the residuals against the ranked
predictions are followed as conventions. As in DHARMa 0.5.0 and later, the estimated random effects are kept by default.

The rest is Phonometrica's own:

- the simulation of the responses and of the random effects, for which DHARMa calls the ``simulate()`` method of each model;
- the uniformity and outlier tests, which are Monte Carlo tests over the simulated data sets (Davison & Hinkley 1997), whereas DHARMa refers its
  statistics to the Kolmogorov–Smirnov and binomial distributions;
- the correction of the dispersion test of Poisson GAMs and mixed models by the hat values.

For AR(1) GAMs, the observed and simulated responses are first decorrelated with the AR(1) transform of mgcv's ``bam.fit`` and
``AR.resid`` (adapted, see above).

Bayesian models
---------------

Bayesian estimation reimplements, from the publications, the integrated nested Laplace approximation of Rue, Martino & Chopin (2009), with
the simplified Laplace correction of Tierney & Kadane (1986). This is the method of **R-INLA**, but no R-INLA code is used.
Apart from the PC priors (Simpson et al. 2017) and the prior on the degrees of freedom of the Student *t* (see
:ref:`reference-programs`), the default priors are not those of R-INLA or brms.

Leave-one-out cross-validation by Pareto smoothed importance sampling (PSIS-LOO) is adapted from **loo**, version 2.8.0, by Aki Vehtari, Jonah
Gabry, Måns Magnusson, Yuling Yao, Paul-Christian Bürkner, Topi Paananen and Andrew Gelman (GPL-3 or later), against which it is
validated:

- the smoothing of the importance weights and the pointwise estimates (``do_psis_i``, ``psis_smooth_tail``, ``n_pareto``,
  ``pointwise_loo_calcs``);
- the fit of the generalized Pareto distribution by the method of Zhang & Stephens (2009), with loo's weak prior on its shape (``gpdfit``,
  ``lx``, ``adjust_k_wip``, ``qgpd``);
- the threshold of the Pareto *k* diagnostic (``ps_khat_threshold``).

WAIC follows Gelman, Hwang & Vehtari (2014). It is validated against loo, and the warning about the pointwise effective numbers of parameters
follows its convention, but the code is Phonometrica's own.

The posterior predictive check reimplements the method of Gelman, Meng & Stern (1996). Its three plots follow ``ppc_dens_overlay``,
``ppc_bars`` and ``ppc_rootogram`` of **bayesplot** (Jonah Gabry, Tristan Mahr and contributors; GPL-3 or later); no code of bayesplot is
used.

Numerical routines
------------------

Some routines are translated or adapted from **R** itself (R Core Team, https://www.r-project.org):

- ``stirlerr`` and ``bd0``, the terms of the saddle-point expansions of Loader (2000), are translated from the mathematical library nmath
  (``stirlerr.c``, ``bd0.c``; Copyright (C) 2000 The R Core Team; GPL-2 or later);
- the log-density of the negative binomial is adapted from ``dnbinom_mu`` and ``dbinom_raw``;
- the two-sided *p*-value of the binomial test of the outlier count, kept for comparison with DHARMa, is adapted from ``binom.test``
  (GPL-2 or GPL-3).

Generalized linear models use R's conventions (the starting values of ``binomial()`` and ``poisson()``, the convergence rule of ``glm.fit``,
the perfect-fit rule of ``summary.lm``) on Phonometrica's own algorithms (McCullagh & Nelder 1989). The plot of the autocorrelation of the
residuals uses the definition and defaults of R's ``acf()`` for a single series.

The Poisson sampler of the random numbers, in scripts and in the scaled residuals (the PTRS algorithm of Hörmann 1993, for means of 10 or more) and the log-gamma function of the
samplers are adapted from ``random_poisson_ptrs`` and ``random_loggam`` in **NumPy** (3-Clause BSD License). Its notices are in
``phon/engine/base/BSD-NumPy.txt`` and in :doc:`notices`.

.. _adapted-plots:

Plots
-----

The plots are drawn by Phonometrica's own code. Several of their conventions follow **ggplot2** (Wickham 2016), but no code of ggplot2 is
used:

- the regression line of a group covers the range of its own data;
- violins have the same maximum width (``scale = "width"`` in ggplot2);
- the panels of a variable are arranged in a grid that is as square as possible, and with panels for two variables, free axes are shared
  by the panels of a row or of a column;
- the legend of a plot with several panels is on their right.

Ridgelines are inspired by those of **ggridges**, by Claus O. Wilke; no code of ggridges is used either.

The LOESS curve reimplements local regression (Cleveland & Devlin 1988) with the definitions of R's ``loess()``, against which it is
validated. The density contours reimplement the product of normal kernels of Venables & Ripley (2002), with the bandwidths and the values of
``kde2d()`` and ``bandwidth.nrd()`` in **MASS**. The smooth curves through predictions use the monotone interpolation of Fritsch & Carlson
(1980).

The colors have the following origins:

- the *Deep* and *Soft* palettes are Dark2 and Set2 of **ColorBrewer**, by Cynthia Brewer, Mark Harrower and The Pennsylvania State
  University (Apache License 2.0); its notice is in :doc:`notices`;
- the *Default* palette is the Category10 scheme of `D3 <https://d3js.org>`_ (Mike Bostock; ISC License), with lighter colors in the dark
  theme;
- the *Color-blind safe* palette is that of Okabe & Ito (2008);
- the continuous scale approximates viridis, by Stéfan van der Walt and Nathaniel Smith, which was designed for matplotlib and
  released into the public domain (CC0).

- Cleveland, W.S. & Devlin, S.J. (1988). Locally weighted regression: an approach to regression analysis by local fitting. *Journal of the
  American Statistical Association*, 83(403), 596–610.
- Fritsch, F.N. & Carlson, R.E. (1980). Monotone piecewise cubic interpolation. *SIAM Journal on Numerical Analysis*, 17(2), 238–246.
- Okabe, M. & Ito, K. (2008). *Color Universal Design: How to make figures and presentations that are friendly to colorblind people*.
  https://jfly.uni-koeln.de/color/
- Wickham, H. (2016). *ggplot2: Elegant Graphics for Data Analysis* (2nd ed.). New York: Springer.

.. _reference-programs:

Reference programs
------------------

The following programs are **not included** in Phonometrica, in whole or in part, and none of their code is used. Phonometrica reimplements some
of their methods from the publications (with the documentation or the source of the program consulted for conventions and default
values), uses some of their documented default values or conventions, or compares its results with theirs. The versions are those of the
:ref:`validation <stat-validation>` suite.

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
   * - `ggplot2 <https://CRAN.R-project.org/package=ggplot2>`_ 4.0.2
     - Hadley Wickham, Winston Chang, Lionel Henry, Thomas Lin Pedersen, Kohske Takahashi, Claus Wilke, Kara Woo, Hiroaki
       Yutani, Dewey Dunnington and Teun van den Brand
     - MIT
     - Reference for the features of the plots; conventions (see :ref:`Plots <adapted-plots>`)
   * - `ggridges <https://CRAN.R-project.org/package=ggridges>`_ 0.5.7
     - Claus O. Wilke
     - GPL-2
     - Reference for the ridgelines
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
     - Validated against (negative binomial regression); definitions reimplemented (density in two dimensions, Venables & Ripley 2002);
       validated against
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
