.. title:: Export of statistical models to R
.. meta::
   :description: Export the models of an analysis to a commented R script with its data, to verify the results or to continue the work in R.

.. _stat-exporting-an-analysis-to-r:

Export to R
===========

The models of an analysis can be exported to R. This allows you to check your results with another program, or to
continue your work in R from a script that already reads the data and fits the models.

Creation of the script
----------------------

Click **Export to R…** in the toolbar and choose a name for the folder. It contains the following files:

- ``fit.R``: a commented script, with one section per model;
- ``data.csv``: the rows and columns used by the models;
- ``phonometrica_estimates.csv``: the estimates obtained in Phonometrica;
- ``README.txt``: instructions.

Bayesian models are refitted with Stan by a separate script, ``fit_bayes.R``, which has its own files. It is described in
:ref:`stat-verification-with-stan`; the rest of this page is about frequentist models. If all the models of an analysis are Bayesian,
the folder contains neither ``fit.R`` nor ``phonometrica_estimates.csv``.

Open ``fit.R`` in RStudio and click **Source**, or run ``Rscript fit.R`` from the folder. If you only need a script, uncheck
**Include comparison with Phonometrica's estimates** in the dialog.

.. _stat-which-models-can-be-exported:

Supported models
----------------

.. list-table::
   :header-rows: 1
   :widths: 62 38

   * - Model
     - R function
   * - Linear regression
     - ``lm``
   * - Binomial and Poisson regression
     - ``glm``
   * - Mixed models, and all negative binomial, beta and Student *t* models
     - ``glmmTMB``
   * - Models with smooth terms
     - ``mgcv::gam`` or ``mgcv::bam``
   * - Bayesian models
     - ``rstan::sampling`` (Stan)

The script ``fit.R`` requires ``glmmTMB`` 1.1.8 and ``mgcv`` 1.9 or later. If ``lmerTest`` is installed, it is also used for Gaussian
mixed models, in order to compare the *t* tests.

If some models cannot be exported, the dialog lists them, with the reason. This is the case of mixed models fitted by
:ref:`adaptive quadrature <adaptive-quadrature>`, which ``glmmTMB`` does not offer.

.. _stat-reading-the-comparison:

Comparison of the estimates
---------------------------

For each frequentist model, the script prints the estimates of Phonometrica and those of R side by side, followed by a summary of
all the models. The **status** column contains one of the following values:

- ``ok``: the two values agree, given the precision expected for this type of model;
- ``CHECK``: the two values differ;
- ``flat``: the smoothing parameter of a GAM has no effect on the fit (e.g. because the smooth is a straight line), so that its
  value is arbitrary.

The column ``diff.in.se`` expresses the difference between two coefficients in standard errors. It is the most relevant value, since
a difference of 0.02 standard errors does not affect the conclusions, even if it is large relative to a coefficient
that is close to zero.

Small differences are normal. Linear and logistic regressions should be identical to many digits, whereas mixed models
usually agree to three or four significant digits. The standard deviations of the random effects are the most sensitive values. If
you find a ``CHECK``, consider the following causes:

- **Lack of convergence in R.** The script indicates whether R reported a convergence problem. This is common if the standard
  deviation of a random effect is close to zero.
- **Poorly determined smooth.** In a GAM, several values of a smoothing parameter may fit the data equally well, and the two programs may
  choose different ones. Compare the plots of the smooths, which are usually very similar.

If you cannot explain a difference, please report it and attach the exported folder, which contains everything that is necessary to
reproduce it.

.. _stat-what-the-script-does-to-match-phonometrica:

Equivalence of the models
-------------------------

When two programs disagree, the cause is often a difference in the data or in the specification of the model. The script therefore
makes sure that the observations, the reference levels, the coding of the factors, the estimation method (ML or REML) and the bases of
the smooths are the same as in Phonometrica. For a factor with :ref:`sum contrasts <stat-coding-of-factors>`, it writes the contrast matrix
explicitly, because the level whose coefficient is implied is the last one in R (``contr.sum``) and the reference level in
Phonometrica.

Keep in mind that the models are fitted to the whole data table, even if a filter is applied in its view. To analyze a part of
the data, create a new dataset with **Subset**.

.. _student-t-in-r:

Student *t* models in R
-----------------------

The exported script takes care of the following points. They are only relevant if you write the R code yourself.

- Use ``glmmTMB`` with ``family = t_family()``, since ``lme4`` does not support this family.
- ``sigma(m)`` returns the scale :math:`\sigma`, which is not the standard deviation of the residuals, and
  ``glmmTMB::family_params(m)`` returns :math:`\nu`.
- If the response is in hertz or milliseconds, ``glmmTMB`` often fails to converge. Standardize the response
  (:math:`z = (y - m)/s`), then multiply the coefficients, the standard errors, :math:`\sigma` and the standard deviations of the
  random effects by :math:`s`, and add :math:`m` to the intercept. :math:`\nu` is unchanged. If the formula has no intercept,
  divide the response by :math:`s` without subtracting the mean. An offset must be divided by :math:`s` as well. Finally,
  subtract :math:`n \log(s)` from the log-likelihood (and add :math:`2n \log(s)` to AIC and BIC) before comparing them with those
  of Phonometrica.

.. code:: r

   m <- mean(d$F1); s <- sd(d$F1)
   d$F1_z <- (d$F1 - m) / s
   fit <- glmmTMB(F1_z ~ Vowel + (1 | Speaker), data = d, family = t_family(), REML = FALSE)

In a script, use the function :func:`export_r` to export an analysis.
