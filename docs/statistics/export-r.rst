.. _stat-exporting-an-analysis-to-r:

Exporting an analysis to R
==========================

The models of an analysis can be exported to R all at once: click **Export to R…** in the
toolbar. Phonometrica writes a folder, by default next to the ``.phon-analysis`` file,
containing:

``data.csv``
   The data the models were fitted on: every row used by at least one model, and every
   column used by at least one model.

``fit.R``
   A commented R script with one block per model, which fits the model and prints its
   summary. Each block can be copied and run on its own after the script's "Data" section.

``phonometrica_estimates.csv``
   Phonometrica's estimates. After each model, ``fit.R`` prints the two sets of estimates
   side by side, and it ends with a summary for all the models. Untick **Include comparison
   with Phonometrica's estimates** if you only want the script.

``README.txt``
   What the files are, how to run the script, and how to read the comparison.

Open ``fit.R`` in RStudio and click **Source**, or run ``Rscript fit.R`` from the folder.
The script must run with the folder as its working directory.

The export has two uses. The first is **verification**: you can check *your own* analysis
against R, rather than relying on Phonometrica's test suite. The second is **handoff**: if
you prefer to do your statistics in R, you can keep Phonometrica for corpus management,
queries and acoustic measurements, and continue from a script that already works.

.. _stat-which-models-can-be-exported:

Which models can be exported
----------------------------

=============================  ================  ======================================
Phonometrica family            Random effects    R function
=============================  ================  ======================================
``gaussian``                   none              ``lm()``
``gaussian``                   yes               ``glmmTMB(family = gaussian())``
``binomial``                   none              ``glm(family = binomial)``
``binomial``                   yes               ``glmmTMB(family = binomial)``
``poisson``                    none              ``glm(family = poisson)``
``poisson``                    yes               ``glmmTMB(family = poisson)``
``negbin``                     either            ``glmmTMB(family = nbinom2)``
``beta``                       either            ``glmmTMB(family = beta_family)``
``student``                    either            ``glmmTMB(family = t_family)``
any, with smooth terms         none, ``bs=re``   ``mgcv::gam()``
=============================  ================  ======================================

``glmmTMB`` is used for the negative binomial, beta and Student-t families even without
random effects, because Phonometrica fits every family with a dispersion parameter by the
same method as its mixed models. For the estimates and the log-likelihood of these families
without random effects, ``glmmTMB``, ``MASS::glm.nb`` and ``betareg`` give the same
maximum-likelihood fit. Their standard errors differ by convention: Phonometrica's are those of
``glm.nb`` (negative binomial: the expected information given :math:`\theta`) and ``betareg``
(beta: the joint expected information), and for Student *t* the observed information given
:math:`\sigma` and :math:`\nu`, while glmmTMB's come from the joint observed information, and
differ from them by up to about 1 % (more in small samples, see the table under :ref:`Models without
random effects <stat-models-without-random-effects>`). For mixed models of these families, and for binomial and Poisson mixed models,
glmmTMB is the like-for-like comparison of the standard errors too (both take them from the
Hessian of the Laplace log-likelihood in all the parameters), and, for negative binomial mixed
models, of the criterion itself: both use the observed curvature of the log-likelihood in the
Laplace approximation, whereas ``lme4::glmer.nb`` uses the expected one (its estimates differ
noticeably when there are few observations per group and θ is small). The scripts need ``glmmTMB`` 1.1.8 or later.
Mixed models are always fitted with the method Phonometrica used (ML or REML), whatever R's
default. For a Gaussian mixed model the script also fits the model with ``lmerTest::lmer()``
(if lmerTest is installed), prints its coefficient table, whose *t* tests use Satterthwaite's
degrees of freedom as Phonometrica's do, and compares those degrees of freedom with
Phonometrica's (``df`` in the comparison table): glmmTMB's own summary uses *z* tests.

Models with smooth terms (GAMs) are fitted with ``mgcv::gam()`` (``mgcv`` 1.9 or later, which
comes with R), with the families ``gaussian()``, ``poisson()``, ``binomial()``, ``nb()``,
``betar()`` and ``scat()``. Each smooth is written with its basis spelled out
(``s(duration, bs = "cr", k = 8)``, ``s(speaker, bs = "re")``), so that both programs build
the same basis, constraint and penalty. The script selects the smoothing parameters as
Phonometrica did: ``method = "GCV.Cp"`` (GCV for Gaussian models, UBRE for Poisson and
binomial) by default, and ``method = "REML"`` for a model fitted with REML and always for the
negative binomial, beta and Student-t families, whose extra parameter both programs estimate
jointly with the smoothing parameters.

Gaussian GAMs with AR(1) residuals are fitted with ``mgcv::bam(..., rho, AR.start,
discrete = FALSE)``, which gives the same fit as ``gam()`` on the transformed data, with
Phonometrica's ρ (also when Phonometrica estimated it). The series columns are exported with
the model; the script sorts the rows by series and time when the model was fitted that way,
rebuilds ``AR.start`` from the series column (or, for one series per concordance match, from
the rows where each match starts), and checks that it finds the same number of series.

Models that cannot be exported are left out, and the export dialog lists them, with the
reason, before anything is written; so do ``fit.R`` and the README. (If none of the models
can be exported, the button is greyed out and its tooltip says why.) A model is left out
in the following cases:

* **Bayesian fits.** No R package fits the same approximation with the same priors, so any
  script would agree on some quantities and not on others. That partial disagreement would
  be easy to misread as an error.

.. _stat-what-the-script-does-to-match-phonometrica:

What the script does to match Phonometrica
------------------------------------------

Most apparent disagreements between two statistics programs come from the data and the
model specification, not from the estimation. ``fit.R`` rules these out explicitly:

* It fits each model on exactly the rows Phonometrica used. Models need not use the same
  rows: a row with a missing value in one of a model's columns is left out of that model
  only. Each block of ``fit.R`` therefore selects its model's rows the same way (the rows
  with no missing value in its columns), checks that it finds as many as Phonometrica used,
  and drops factor levels that do not occur in them. Note that Phonometrica fits models on
  the whole table, ignoring any filter applied in the table view; to analyse part of a
  dataset, create a new one with **Subset**.
* It gives every categorical variable its levels explicitly, with the reference level you
  chose first, so that coefficients mean the same thing in both programs.
* It reads categorical columns as text, so that codes such as ``01`` or ``308`` are not
  turned into numbers.
* It resets R's contrasts to treatment contrasts, in case your ``.Rprofile`` changes them.
  Phonometrica codes factors as R's ``model.matrix`` does (see :ref:`How a formula is read <how-a-formula-is-read>`), so
  a formula without an intercept or without its lower-order terms, such as ``y ~ 0 + vowel``
  or ``y ~ vowel + vowel:duration``, has the same coefficients in both programs and is
  exported like any other.
* It prints with ``print()``, so that output appears whether the script is run with
  ``Rscript``, ``source()`` or RStudio's **Source** button.
* It keeps column names that are not valid R names (e.g. ``F1 (Hz)``), writing them between
  backticks in the formula. ``glmmTMB`` cannot use such a name for a random slope, and
  ``mgcv`` cannot use one anywhere in a formula with smooth terms, so in those cases the
  script uses a copy of that column under a valid name and says why.
* For the Student-t family, it fits the model to a standardized response and transforms the
  estimates back, because ``glmmTMB`` does not converge on a response in Hz (see the note
  on cross-checking a Student-t model in R, under :ref:`Model families <stat-model-families>`). This
  transformation is exact.

.. _stat-reading-the-comparison:

Reading the comparison
----------------------

For each model, the comparison lists each quantity, with Phonometrica's value, R's value, their difference,
and the difference relative to the larger of 1 and R's value. For a coefficient, it also gives
the difference in units of R's standard error (``diff.in.se``), which is the scale on which a
difference matters for inference. The **status** column reads ``ok`` when the two agree within
the tolerance expected for this kind of model, and ``CHECK`` when they do not (GAMs add
``flat``, see below). A coefficient
always counts as agreeing when the two estimates are within 0.02 standard errors of each other:
for a coefficient close to zero this can be a large *relative* difference, but it changes
nothing about the conclusions.

* Fixed-effects linear and generalized linear models (``lm``, ``glm``) should agree to many
  digits.
* Mixed models, and the negative binomial, beta and Student-t families, are fitted by
  numerical optimization in both programs, so small differences are normal. Coefficients
  and standard errors should agree to three or four significant digits (the standard errors
  of non-Gaussian mixed models come from a finite-difference Hessian in both programs), except
  the standard errors of the negative binomial, beta and Student-t families without random
  effects, which glmmTMB computes from another information matrix (they differ by up to about
  1 %; see above).
  Log-likelihoods for non-Gaussian mixed models agree to about :math:`10^{-4}`. Random-effect standard
  deviations are the most sensitive quantity.
* For a GAM, the comparison covers the parametric coefficients and their standard errors,
  the effective degrees of freedom (EDF) and log10(smoothing parameter) of each smooth (one
  per level of a by-factor smooth), the log-likelihood and the family's extra parameters
  (σ, θ, φ, or σ and ν). The coefficients of the smooths' bases are not compared one by one:
  the EDF and smoothing parameter summarize them, and the two programs name them differently
  (``s(duration):a.1`` in Phonometrica, ``s(duration):vowela.1`` in ``mgcv``). AIC and BIC
  are compared for GCV/UBRE fits only, because for a REML fit ``mgcv`` counts an EDF
  corrected for smoothing-parameter uncertainty, which Phonometrica does not compute.
  *p*-values and degrees of freedom of the parametric terms are not compared: for a Gaussian
  REML fit with a random term, Phonometrica's use Satterthwaite's degrees of freedom and
  ``mgcv``'s :math:`n -` EDF (the script says so in a comment).

  A smoothing parameter is marked ``flat`` rather than ``ok`` or ``CHECK`` when it is not
  identified: the smooth is a straight line (or, for ``bs=re``, has zero variance), and any
  large value gives the same fit; its EDF is still compared. More generally, when the
  selection criterion is nearly flat over a range of values, the two programs can stop at
  different smoothing parameters. This happens most often for one level of a by-factor
  smooth, which has its own smoothing parameter: the EDF and smoothing parameter of that
  level then differ although both fits are valid, and the other smooths still agree. To see
  which solution is better, refit in R with Phonometrica's smoothing parameters (``sp =``
  in ``gam()``) and compare the criterion, ``m$gcv.ubre``.
* If R reports that its own fit did not converge, the script says so for that model: the differences then
  reflect R's fit, not Phonometrica's. This typically happens when a random-effect standard
  deviation is at or near zero. If Phonometrica itself flagged the model as weakly identified,
  the script repeats that warning.

The final summary gives, for each model, the number of values that agree and whether R's fit
converged. All comparisons are kept in the R data frame ``cmp``, with one row per value and a
``model`` column. If you find a ``CHECK`` you cannot
explain, please report it with the exported folder, which contains everything needed to
reproduce it.

From a script, use :func:`export_r` (see the scripting documentation).

.. _student-t-in-r:

Student t models in R
---------------------

**Export to R…** takes care of everything described here. If you write the R code yourself, use `glmmTMB
<https://CRAN.R-project.org/package=glmmTMB>`_ with ``family = t_family()``: ``lme4`` does not offer a Student *t* response.

**Where the parameters are.** ``sigma(m)`` is the scale :math:`\sigma`, directly comparable to Phonometrica's. It is *not* the
standard deviation of the residuals, which would be :math:`\sigma\sqrt{\nu/(\nu-2)}`. The degrees of freedom :math:`\nu` are
an extra family parameter:

.. code:: r

   m <- glmmTMB(f1 ~ vowel + (1 | speaker), data = d, family = t_family(), REML = FALSE)
   sigma(m)                              # sigma
   unname(glmmTMB::family_params(m))[1]  # nu

**A response in hertz or milliseconds.** When the standard deviation of the response is in the tens or hundreds, ``glmmTMB``
typically reports ``false convergence (8)``, an ``NA`` log-likelihood and a huge :math:`\nu`. Fit the model on a standardized
response :math:`z = (y - m)/s` and transform the results back, which is exact:

.. code:: r

   .m <- mean(d$f1); .s <- sd(d$f1)
   d$.f1_z <- (d$f1 - .m) / .s
   m <- glmmTMB(.f1_z ~ vowel + (1 | speaker), data = d,
                family = t_family(), REML = FALSE)

================================  ==========================================
Quantity                          On the scale of the response
================================  ==========================================
slopes :math:`\beta`              :math:`\beta \cdot s`
intercept                         :math:`\beta \cdot s + m`
standard errors                   :math:`\mathrm{SE} \cdot s`
scale :math:`\sigma`              :math:`\sigma \cdot s`
random-effect SDs                 :math:`\mathrm{sd} \cdot s`
:math:`\nu`                       unchanged
log-likelihood                    :math:`\log L - n \log s`
================================  ==========================================
