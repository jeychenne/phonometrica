.. title:: Bayesian mixed models
.. meta::
   :description: Fit Bayesian regression models, mixed models and GAMs in Phonometrica, with the same formulas as frequentist models, and check them with Stan.

.. _stat-bayesian-models:

Bayesian models
===============

All the types of models available in Phonometrica can be estimated in a Bayesian framework. The result is then a *posterior
distribution* for each parameter, which combines the data with prior knowledge and describes the plausible values of the parameter.
To fit a Bayesian model, set **Estimation** to **Bayesian** and click **Fit**. The formulas are the same as for frequentist models.

.. screenshot:: stat-bayesian
   :alt: The headline numbers and the fixed effects of a Bayesian mixed model

   The report of a Bayesian mixed model.

.. _stat-when-to-use-bayesian-estimation:

Uses of Bayesian estimation
---------------------------

With a reasonable amount of data and the default priors, the Bayesian and the frequentist estimates are usually very close. Bayesian
estimation is particularly useful in the following situations:

- you want to make direct statements about the parameters, such as "the probability that the effect is positive is 0.99";
- there are few speakers, few observations, or :ref:`separation <separation>`, in which case the priors stabilize the estimates;
- you have prior knowledge, for instance from an earlier study, that you want to include in the model.

.. _bayesian-mcmc-and-inla:

Estimation method
-----------------

The posterior distribution of a model can rarely be calculated with a formula. Consider the model ``F1 ~ Vowel + (1 | Speaker)``, with two
vowels and 30 speakers. It has 34 unknown quantities: the intercept, the difference between the vowels, the deviation of each speaker, the
standard deviation of the speakers and that of the residuals. The posterior distribution assigns a probability density to each
combination of these 34 values. In order to obtain the distribution of a single parameter, such as the difference between the vowels,
all the possible values of the others must be taken into account. There are two main solutions to this problem: simulation, which is the
method of Stan and ``brms``, and approximation, which is that of Phonometrica.

Simulation: MCMC
~~~~~~~~~~~~~~~~

*Markov chain Monte Carlo* (MCMC) describes the posterior distribution with a large sample of values drawn from it, in the same way as
the F1 of a vowel can be described with a sample of tokens. The mean of the sampled values estimates the mean of the posterior
distribution, their 2.5% and 97.5% quantiles give a 95% credible interval, and the proportion of positive values is the probability that
the effect is positive. "Monte Carlo" refers to the use of random numbers.

Since it is usually impossible to draw values directly from the posterior distribution, the program builds a *chain*: it starts from
arbitrary values of all the parameters, and repeatedly moves to new values that depend on the current ones. The moves are designed so that,
in the long run, the chain visits each region in proportion to its posterior probability. This has several consequences:

- the first iterations, called *warmup*, still depend on the starting values and are used to tune the algorithm. They are discarded;
- successive values resemble each other, so that 1,000 iterations often contain less information than 1,000 independent values. The
  *effective sample size* (ESS) measures this information;
- nothing guarantees that a chain has explored the whole distribution. Several chains are therefore run from different starting values, and
  compared with a statistic called *R-hat*, which is close to 1 if they agree.

MCMC is very general, and its results can be made as accurate as necessary if the chains work properly: the error decreases as the number of
iterations increases. On the other hand, it is slow, since the model must be evaluated many thousands of times, and the chains must be
checked before the results are interpreted. McElreath (2020) provides an accessible introduction.

Approximation: INLA
~~~~~~~~~~~~~~~~~~~

*Integrated nested Laplace approximation* (INLA; Rue, Martino & Chopin, 2009) does not build any chain. It takes advantage of a property that
most regression models share: their parameters can be divided into two groups.

- The **coefficients** (fixed effects, deviations of the speakers, coefficients of the smooths) may be very numerous, but their distribution
  is simple. If the standard deviations were known, it would be a normal distribution in a Gaussian model, and close to one in most other
  models. A normal distribution can be calculated directly, without any simulation.
- The **hyperparameters** (standard deviations and correlations of the random effects, residual standard deviation, etc.) do not have such a
  simple distribution, but there are only a few of them.

In the example above, there are 32 coefficients and only two hyperparameters: the standard deviation of the speakers and that of the
residuals. The estimation can thus be summarized in three steps:

1. Calculate how plausible different values of the two standard deviations are, given the data and the priors.
2. For each pair of values, calculate the normal distribution of the coefficients.
3. Average these distributions, giving more weight to the most plausible pairs.

The third step matters because the standard deviations are not known exactly: the credible intervals of the coefficients take this uncertainty
into account.

The name of the method follows from these steps. A *Laplace approximation* replaces a distribution with a normal distribution that has the
same peak and the same curvature at the peak. The approximations are *nested*, because those of the coefficients are calculated within
that of the hyperparameters, and the results are *integrated*, i.e. averaged, over the hyperparameters. Gómez-Rubio (2020) presents the
method in detail.

The reference implementation of this method is `R-INLA <https://www.r-inla.org>`_, a package for R developed by the authors of INLA and their
collaborators. It offers a wide range of models, including spatial and spatio-temporal models, and is used in many fields, such as
epidemiology and ecology.

The Bayesian engine of Phonometrica is inspired by R-INLA, but it is an independent implementation, based on the publications that describe the
method. It differs from R-INLA in its default priors, in the choice of the values over which the results are averaged, and in several
corrections for the cases in which the normal approximation is not accurate enough. The results of the two programs are therefore similar, but
not identical. The full procedure is described in :ref:`stat-bayesian-estimation-method`.

Comparison of the two methods
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Both methods estimate the same posterior distribution: with the same model, the same data and the same priors, their results should agree.
They differ in the following respects:

.. list-table::
   :header-rows: 1
   :widths: 18 41 41

   * - Property
     - MCMC (Stan, ``brms``)
     - Phonometrica
   * - Principle
     - Sample of values from the posterior distribution of all the parameters
     - Normal distributions of the coefficients, averaged over the hyperparameters
   * - Main source of error
     - Finite number of samples: the error decreases with more iterations
     - Normal approximation, in non-Gaussian models: the error depends on the model and the data, and a longer computation would not
       remove it
   * - Verification
     - R-hat, effective sample size, warnings of the sampler
     - Warnings in the summary, :ref:`type of model <bayesian-range>`, :ref:`comparison with Stan <stat-verification-with-stan>`
   * - Duration
     - Minutes to hours for many models
     - A few seconds for most models
   * - Range of models
     - Very wide
     - Models available in Phonometrica, within the limits described in the :ref:`next section <bayesian-range>`

The second row is the most important one in practice. In a Gaussian model, the distribution of the coefficients in the second step is exact,
and only a small numerical error remains. In the other families, the normal approximation is accurate if the data provide enough information
about each coefficient. It is less so if, for example, the response is binary and there are only two or three observations per speaker. For
this reason, the next section classifies the models according to the reliability of their results.

It must be noted that Phonometrica also uses random numbers in some models, in order to choose the values of the hyperparameters or to correct
the normal approximation. This is not MCMC: the values are drawn from distributions that are easy to sample, and then weighted according to
the posterior density (*importance sampling*). There is thus no chain, no warmup and no R-hat to check. The effective sample size displayed below the hyperparameters indicates how many
equally weighted values would provide the same information, and a warning is displayed if it is too low. The random numbers have a fixed seed:
fitting the same model twice gives the same results.

.. _bayesian-range:

Reliability of the approximation
--------------------------------

Since Phonometrica approximates the posterior distribution (see :ref:`bayesian-mcmc-and-inla`), the accuracy of the results depends on the
model. The following table indicates the types of models that can be reported as they are, and those that require more caution.

.. list-table::
   :header-rows: 1
   :widths: 24 76

   * - Recommendation
     - Models
   * - **Can be reported as they are**
     - Models without random effects; models with one random term and up to three correlated effects, or with crossed terms up to
       ``(1 + x | Speaker) + (1 | Word)``; GAMs with random intercepts. In the negative binomial, beta and Student *t* families,
       up to two correlated effects per term. Gaussian models with up to nine correlated effects per speaker, binomial models with up
       to six, and Poisson models with up to five
   * - **Confirm important results**
     - Models with a more complex random structure; GAMs with random smooths or difference smooths; Student *t* models with
       :math:`\nu` close to 2; separated data; standard deviations of crossed random effects in beta and Student *t* models;
       comparisons of beta and Student *t* models with crossed random effects
   * - **Use another program**
     - Negative binomial, beta and Student *t* models with many correlated random effects per speaker (more than four or so), and
       models of the other families with more than ten or so

For the models in the first group, the estimates were compared with exact results or with Stan: the posterior means differ by a small
fraction of a posterior standard deviation, and the standard deviations by a few percent at most (see :ref:`stat-validation`).
One exception should be noted: if the response is binary and there are only two or three observations per speaker, the intervals of the
coefficients are slightly too narrow. Writing the random intercept as ``s(Speaker, bs=re)`` reduces this problem, provided that the speakers
do not differ too much from each other. If most speakers give the same response in all their observations, keep ``(1 | Speaker)``: the
intervals of the GAM are then the less accurate ones.

If an important conclusion depends on a model of the second group, confirm it with Stan: Phonometrica can export the model along with a
script that refits it and compares the two results (see :ref:`stat-verification-with-stan`). If you prefer to fit a model with smooth
terms with ``brm()``, the results will not be identical, since ``brms`` defines the standard deviations of the smooths, and thus their
priors, on a different scale.

Always read the warnings in the summary. They indicate, among other things, that the data are separated, that the random structure is
too complex, or that the numerical integration is imprecise. If a non-Gaussian mixed model is likely to take more than two minutes, a message is
displayed before the fit and you can cancel it. Simplifying the random effects is usually the best solution.

.. _stat-summary-of-a-bayesian-model:

Summary of a Bayesian model
---------------------------

The table of fixed effects contains the following columns:

- **Median** is the estimate. The text format gives the mean, the mode and the median of the posterior distribution (*Post.Mean*,
  *Post.Mode* and *Post.Median*). They are almost identical unless the distribution is skewed.
- **95% CrI** is the *credible interval*. Given the data and the priors, there is a 95% probability that the parameter lies in this
  interval.
- **SD** is the standard deviation of the posterior distribution. It plays the same role as the standard error.
- **pd** is the *probability of direction*, i.e. the probability that the effect has the same sign as the estimate. It ranges from
  50% to 100%. If it is above 97.5%, the credible interval does not include 0.

Note that pd is not a *p*-value. In particular, a low value does not mean that there is no effect, but that its direction is uncertain.

The **hyperparameters** are the standard deviations and the correlations of the random effects, the residual standard deviation, and the
other parameters of the family, such as :math:`\nu`. They have credible intervals too, which is an advantage over frequentist
models. The **priors** used in the model are listed at the end of the report and should be mentioned in a publication.

.. _stat-priors:

Priors
------

A prior describes the plausible values of a parameter before the data are taken into account. By default, Phonometrica uses *weakly
informative* priors, which are calculated from the scale of the data. They exclude absurd values, such as an effect of 10,000 Hz on F1,
but have little influence on the results if there are enough data. The results do not depend on the unit of the variables.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Parameter
     - Default prior
   * - Intercept, at the mean of the predictors
     - Normal, centered on the mean of the response (on the scale of the link), with a standard deviation of :math:`s`
   * - Slopes and differences between levels
     - Normal, centered on 0, with a standard deviation of :math:`s` (:math:`s/d` for a numeric predictor)
   * - Standard deviations (random effects, smooths, residual)
     - :math:`\mathrm{PC}(s, 0.05)` (:math:`s/d` for a random slope)
   * - Correlations between random effects
     - LKJ(1), i.e. all the correlation matrices are equally likely (Lewandowski et al., 2009)
   * - :math:`\theta` (negative binomial) and :math:`\varphi` (beta)
     - Gamma, with a shape of 1 and a rate of 0.01
   * - :math:`\nu` (Student *t*)
     - Gamma, with a shape of 2 and a rate of 0.1, between 2 and 1000

In this table, :math:`s` is 2.5 times the standard deviation of the response, and :math:`d` is the standard deviation of the predictor.
For models with a logit or log link, :math:`s` is calculated on the scale of the link and is at least 2.5, and the prior of the
intercept is centered on the link of the mean response: with 20% of successes, for example, its center is the logit of 0.2,
i.e. −1.39. In a binomial GAM, the prior of the smooths is always :math:`\mathrm{PC}(2.5, 0.05)` (see :ref:`binomial-gam-priors`).
In a Student *t* model, the residual parameter is the scale :math:`\sigma`, which is smaller than the standard deviation of the
residuals.

The prior of the differences between levels applies to the coefficients of the model. With :ref:`sum contrasts <stat-coding-of-factors>`, it
therefore concerns the deviations from the mean of the levels, with the same standard deviation, so that the results are very
close to those of the model with treatment contrasts, but not identical.

The default priors of a random term with numeric slopes apply to the effects at the mean of the predictors. If you set the priors of the
random effects yourself, they apply to the effects at zero. For a predictor whose values are far from zero, such as a year of birth, the
intercept of a speaker is then the value in the year 0: its standard deviation is usually very large, and it is almost perfectly
correlated with the slope. Priors on the effects at zero make such values unlikely, and pull the standard deviation of the slope toward
zero. This holds even for a wide prior on the standard deviations, or a uniform prior on the correlations. In this case, center the
predictor. Phonometrica displays a warning if the mean of such a predictor is greater than its standard deviation.

Choice of other priors
~~~~~~~~~~~~~~~~~~~~~~

Click **Priors**, below the formula, to display the settings. To change a prior, uncheck **Auto** and enter the new values:

- **Slopes**: the mean and the standard deviation of the normal prior, which applies to all the slopes;
- **Variance components**: the type and the scale of the prior for the standard deviations of the random effects and of the smooths;
- **Residual SD**: the type and the scale of the prior for the residual standard deviation.

There are three types of priors for standard deviations. They differ in the probability that they assign to large values, as shown in
the figure below:

- **PC** (*penalized complexity*, the default) is an exponential distribution, defined by a statement such as "the
  probability that the standard deviation exceeds 100 is 0.05" (Simpson et al., 2017). It favors simple models.
- **Half-Cauchy** allows very large values (Gelman, 2006). It is appropriate if there are many groups, about 15 or more, but may lead
  to implausibly large estimates if there are few.
- **Half-Normal** practically excludes values that are much larger than its scale. Use it only if you can justify this limit.

.. figure:: ../img/prior_comparison.png
   :alt: The densities of the priors compared
   :align: center
   :width: 85%

   Half-Normal, Half-Cauchy and PC priors for a standard deviation, with the same median.

If you are unsure about a prior, fit the model with a different one. If the conclusions change, the data do not contain enough
information, and this should be reported. Scripts provide access to the priors of individual coefficients, of the correlations and of
the other parameters (see :func:`set_fixed`).

.. _prior-scale-mismatch:

Priors on the wrong scale
~~~~~~~~~~~~~~~~~~~~~~~~~

In a Gaussian or Student *t* model, the priors are expressed in the unit of the response. A normal prior with a standard deviation
of 10, which is reasonable for standardized data, is much too narrow for formants in hertz: it draws the coefficients toward
zero, and the estimates reflect the prior rather than the data. A warning is displayed if the estimates suggest that this is
the case. The solution is generally to restore the default priors with **Reset to defaults**.

.. _prior-correlated-predictors:

Polynomials and correlated predictors
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The default priors of the slopes are weak as long as the predictors are not strongly correlated. The powers of a variable that is not
centered, such as *t*, *t*\ ² and *t*\ ³ with a normalized time between 0 and 1, are almost collinear: their coefficients can be very
large and compensate each other. The default priors consider such values as implausible and pull them toward zero, which flattens the
curve. In this case, a warning indicates the coefficients concerned and the size of the shift, in standard errors. There are three
solutions:

- center the variable *before* you calculate its powers, for example with *t* − 0.5. The model describes the same curves, but the default
  priors are suitable, and the coefficients are easier to interpret;
- replace the polynomial with a :ref:`smooth term <stat-generalized-additive-models>`;
- set wider priors for the slopes, if the predictors are correlated for another reason.

The warning does not concern the priors that you have set yourself.

.. _stat-post-hoc-tests-of-a-bayesian-model:

Post-hoc tests
--------------

The **Post-hoc** tab displays the same :ref:`means, contrasts and slopes <stat-post-hoc-tests>` as for a frequentist model, with credible
intervals and the probability of direction. In a logistic or Poisson model, the means are the posterior means of the probabilities or
counts (see :ref:`technical-marginal-means`). A contrast is considered credible if its pd is at least 97.5%. There is no adjustment for
multiple comparisons, since pd is not a *p*-value. If you make many comparisons, however, some of them may appear credible by chance.

.. _stat-diagnostics-of-a-bayesian-model:

Diagnostics
-----------

The :ref:`residual plots and tests <stat-diagnostics>` are also available for Bayesian models and are interpreted in the same way. The
**Diagnostics** tab provides two additional plots.

.. _stat-posterior-predictive-check:

Posterior predictive check
~~~~~~~~~~~~~~~~~~~~~~~~~~

If a model is adequate, data that are simulated from it should resemble the observed data. This plot compares the distribution of
the response with that of 200 data sets simulated from the model, for new speakers.

.. screenshot:: stat-ppc
   :alt: The density of the observed F2 and those of 30 replicates

   The observed F2 of two vowels is more peaked and more skewed than the replicates of a Gaussian model.

The representation depends on the response:

- **Continuous variables and proportions**: the dark curve represents the observed data, and the light curves 30 of the simulated data
  sets. The dark curve should lie among the light ones.
- **Binary variables**: the bars represent the observed proportions, which should lie within the simulated intervals.
- **Counts**: each bar represents the square root of the number of observations for a given count, and should also lie within the
  interval. The square root makes small numbers visible.

.. list-table::
   :header-rows: 1
   :widths: 34 33 33

   * - Pattern
     - Likely cause
     - Remedy
   * - More extreme values than in the simulations
     - Outliers, measurement errors
     - **Continuous (robust)** outcome
   * - Asymmetric distribution
     - Durations, intensities and other positive variables
     - Log transformation
   * - Two peaks
     - Missing predictor, e.g. vowel or gender
     - Additional fixed or random effect
   * - Too many zeros in counts
     - Overdispersion
     - **Overdispersed count** outcome

This check is visual, and there is no test associated with it.

.. _stat-posterior-densities:

Posterior densities
~~~~~~~~~~~~~~~~~~~

This plot displays the posterior distribution of each coefficient. A narrow curve corresponds to a precise estimate. If the curve lies
almost entirely on one side of zero, the direction of the effect is well established. Use the list above the plot to select the
coefficients.

.. _stat-verification-with-stan:

Verification with Stan
----------------------

Phonometrica approximates the posterior distribution, whereas Stan estimates it by simulation. **Export to R…** writes a script that
refits a Bayesian model with Stan and compares the two results. Since Stan receives the same rows, the same design matrix and the same
priors as Phonometrica, you can use it to measure the accuracy of the approximation on your own model and data. The two methods, and
terms such as *chain* and *warmup*, are explained in :ref:`bayesian-mcmc-and-inla`.

Export and requirements
~~~~~~~~~~~~~~~~~~~~~~~

Click **Export to R…** in the toolbar, as for a :ref:`frequentist analysis <stat-exporting-an-analysis-to-r>`, or use the function
:func:`export_r` in a script. If the analysis contains Bayesian models, the folder includes the following files, in addition to
``data.csv`` and ``README.txt``:

- ``fit_bayes.R``: the script, which is independent of ``fit.R``;
- ``stan/m1/model.stan``: the Stan program of the first model of the analysis (``m2`` for the second one, and so on);
- ``stan/m1/data.json``: the data given to Stan, and the values of the priors;
- ``stan/m1/priors.txt``: the list of the priors, with an indication of whether each of them is automatic or was set by the user;
- ``bayesian_estimates.csv``: the estimates obtained in Phonometrica.

The script requires R with the packages ``rstan`` (2.32 or later), ``posterior`` and ``jsonlite``, as well as a C++ compiler, since each
Stan program must be compiled. It does not install anything. The compilation takes about a minute and several gigabytes of memory (4 to
5 GB if the model contains random slopes or smooth terms). If the model contains smooth terms, the package ``mgcv``, which is installed
with R, is also used to verify the smooths.

Open ``fit_bayes.R`` in RStudio, set the working directory to its folder and click **Source**, or run ``Rscript fit_bayes.R`` from the
folder. Stan is much slower than Phonometrica: depending on the model and on the number of observations, sampling takes from a few
seconds to several hours. The number of chains, iterations and processor cores can be changed at the top of the script.

Two environment variables help when the script must be run several times. If ``PHON_STAN_CHECK_ONLY`` is set to ``1``, the script stops
after the verifications that require no compilation: the syntax of the Stan program, then the design and the penalties, which are
described below. If ``PHON_STAN_CACHE`` is set to the path of a folder, the compiled programs are saved there, and a program that has not
changed is not compiled again.

Stages of the script
~~~~~~~~~~~~~~~~~~~~

For each model, the script goes through three stages. If a model fails, the error is reported and the script moves on to the next one.

1. **Design check.** The design matrix and the groups of the random effects are rebuilt in R from ``data.csv``, and compared with the
   data given to Stan. The result is *passed*, *failed*, in which case the model is not sampled, or *not run*, with the reason. In the last
   case, the model is sampled, but its design has not been verified. If the model contains smooth terms, their columns are rebuilt with
   ``mgcv``, and a second line, the *penalty check*, gives the result of the same verification for the penalties of the smooths, on which
   their priors are based.
2. **Sampling.** Stan draws samples from the posterior distribution: by default, 4 chains of 2,000 iterations each, after 2,000
   warmup iterations. The script then reports the problems that it detects: divergent transitions, transitions that reached the maximum
   tree depth, values of R-hat above 1.01 (the chains do not agree with each other), and effective sample sizes below 400 (the samples
   contain too little information).
3. **Comparison.** The estimates of the two programs are displayed side by side and saved to ``bayesian_comparison.csv``.

Comparison table
~~~~~~~~~~~~~~~~

The following output was obtained with 5,400 simulated observations of the realization of schwa by 20 speakers. The model is
``realized ~ position + (1 | speaker)``, with a binary response and the default priors. Phonometrica fitted it in less than a second; in
Stan, sampling took 81 seconds on a single core, in addition to the compilation. The notes and the legend are omitted here.

.. code:: text

   Design check: passed (5400 rows and 3 columns; design, response and offset equal to data.json; grouping of the random term as in data.json)
   Sampling: 4 chains of 2000 warmup and 2000 sampling iterations, 80.8 s.
   No divergent transitions, none at the maximum tree depth; R-hat <= 1.01 and ESS >= 400.

                parameter P.mean S.mean    P.sd    S.sd      d     r     u
                Intercept 0.4992 0.5046  0.1655  0.1615 -0.033 1.025 0.035
        position[initial] 0.7937 0.7953 0.07663 0.07647 -0.021 1.002 0.014
         position[medial] 0.2803 0.2814 0.07252 0.07238 -0.015 1.002 0.014
    sd(Intercept|speaker) 0.6929 0.6928  0.1293  0.1237  0.001 1.046 0.029

                parameter P.lower S.lower P.upper S.upper  Rhat ESS.bulk ESS.tail
                Intercept  0.1725  0.1873  0.8275  0.8243 1.005      832     1574
        position[initial]  0.6435  0.6472  0.9439  0.9452 1.001     5455     5365
         position[medial]  0.1382  0.1409  0.4224  0.4207 1.000     5384     5187
    sd(Intercept|speaker)  0.4900  0.4946  0.9935  0.9700 1.002     1207     2259

The prefix ``P`` refers to Phonometrica and ``S`` to Stan. The first table contains the means and the standard deviations of the
posterior distributions, along with three measures:

- **d** is the difference between the two means, in posterior standard deviations:
  :math:`d = (\mathrm{mean}_P - \mathrm{mean}_S) / \mathrm{SD}_S`. If it is close to 0, the two estimates are the same for practical
  purposes.
- **r** is the ratio of the standard deviations: :math:`r = \mathrm{SD}_P / \mathrm{SD}_S`. If it is below 1, the posterior distribution
  is narrower in Phonometrica than in Stan, i.e. Phonometrica underestimates the uncertainty.
- **u** is the Monte Carlo error of the mean in Stan, on the same scale as d:
  :math:`u = \mathrm{MCSE}(\mathrm{mean}_S) / \mathrm{SD}_S`. The results of Stan are based on a finite number of samples, and would change
  slightly with another seed.

The second table contains the bounds of the 95% credible intervals (``lower`` and ``upper``), followed by R-hat and the effective sample
sizes.

A difference d that is not several times larger than u cannot be told apart from Monte Carlo error. In this example, d is less than
twice as large as u for every parameter, so that no difference between the means can be attributed to the approximation. The standard
deviations differ by less than 5%, and they are also subject to Monte Carlo error. The table displays the three measures with three
decimals and the other estimates with four significant digits; the file ``bayesian_comparison.csv`` contains the unrounded values, along
with the error of the mean, of the standard deviation and of each bound in Stan.

The script does not give any verdict, since the importance of a difference depends on your conclusions. A d of 0.1, for instance, is a
shift of a tenth of a posterior standard deviation: it may be clearly larger than u, and yet have no effect on the interpretation of the
results.

Diverging results
~~~~~~~~~~~~~~~~~

If the two programs differ, the results to report depend on the size of the difference and on its consequences. A difference that is not
several times larger than the Monte Carlo error, or that leaves your conclusions unchanged, requires no action: report the results of
Phonometrica and, if you wish, mention that they were confirmed with Stan. If a difference is clearly larger than the Monte Carlo error
and bears on a conclusion, e.g. if a credible interval excludes zero in one program but not in the other, report the results of Stan and
mention the difference. Stan samples from the posterior distribution, whereas Phonometrica approximates it, so that Stan is the reference
for the model, provided that the sampler reported no problem (see below). If it did, neither result should be reported as it stands:
increase the number of iterations or simplify the model, and compare the two programs again.

Precautions
~~~~~~~~~~~

- **Sampler warnings.** If the script reports a problem during the second stage, the results of Stan are not reliable either, and the
  table should not be used to assess the approximation.
- **Weakly constrained parameters.** The data sometimes provide little information about a parameter, such as :math:`\theta`,
  :math:`\varphi` or :math:`\nu`, the standard deviation or a correlation of a random effect with few levels, or the standard deviation
  of a smooth that is close to a straight line. The standard deviation of its posterior distribution is then poorly estimated from a few
  thousand samples. Compare the bounds of the intervals instead of r, or increase the number of iterations.
- **Offsets.** If an :ref:`offset <stat-offset>` spans dozens of units, which usually means that it is not on the scale of the
  link, Stan may be unable to sample the model from its default starting values. R-hat is then far above 1, and the comparison is
  not valid. Correct the offset before you run the script.
- **Scope of the comparison.** If the two programs agree, they have calculated the same posterior distribution. This does not show
  that the model is appropriate for your data or for your research question (see :ref:`stat-posterior-predictive-check`).

Supported models and other uses
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

All the families are supported, with or without random intercepts, random slopes and correlations, or with smooth terms: ``s()``, smooths
by a factor or a numeric variable, ``te()``, ``ti()``, random effects written ``s(Speaker, bs=re)`` and random smooths,
``s(Time, Speaker, bs=fs)``. A model may still be left out, e.g. if it was saved by an older version or if the data have changed since it was
fitted. The dialog lists these models, with the reason.

If the model contains smooth terms, the table also includes the coefficients of each smooth, such as ``s(Time).1``, and its standard
deviation, such as ``sd(s(Time))``. The coefficients have no simple interpretation on their own, but the shape of the curve depends on all of
them: if they agree, so do the curves.

A random smooth has a coefficient for each basis function and each speaker, and several standard deviations. In the default form,
``sd(s(Time|Speaker))[1]`` is the standard deviation of the shape of the curves, and ``sd(s(Time|Speaker))[2]`` that of their heights, i.e.
of the random intercepts. With ``xt=cr``, the first one is that of the non-linear part of the curves, and the other two
are those of two straight lines, which represent the heights and the slopes together. With many speakers, such a model has hundreds of
coefficients, and the sampling takes much longer.

If you uncheck **Include comparison with Phonometrica's estimates** in the dialog, the script checks the design, samples the model
and displays the results of Stan alone.

The files ``priors.txt`` and ``model.stan`` are also useful if you do not run the script. The former can help you to report the priors in a
publication, and the latter is a complete description of the model, with comments. The data are in the format of CmdStan, so that the
model can be used with this program as well.

Before you share the folder, keep in mind that ``data.csv`` and ``data.json`` contain your data and may make it possible to identify the
speakers.

.. _stat-comparison-of-bayesian-models:

Comparison of Bayesian models
-----------------------------

Bayesian models are :ref:`compared <stat-model-comparison>` with each other in the same way as frequentist models, but with different
criteria. The two types of models cannot be mixed in a comparison.

Predictive accuracy
~~~~~~~~~~~~~~~~~~~

**LOO-IC** and **WAIC** estimate how accurately the model predicts new observations. Like AIC, they are used to compare models, and lower
values are better. The table displays the difference from the best model, along with its standard error. As a rule of thumb, a
difference of less than two standard errors does not distinguish the models.

We recommend that you use LOO-IC, because the report indicates whether it is reliable. If some observations are flagged, or if they have a
high *Pareto k*, examine them: they may be measurement errors, or belong to speakers or words with very few
observations. It must be noted that these indicators concern the computation of the criterion: they do not show that the
approximation of the posterior is accurate for the model as a whole (see :ref:`bayesian-range`).

These criteria concern new observations from the *same* speakers. As a result, they hardly change if you add a predictor that only
differs between speakers, such as gender or dialect, even if its effect is large. In this case, rely on the estimate and its credible
interval instead.

Bayes factors
~~~~~~~~~~~~~

A Bayes factor expresses the relative support of the data for two models. It is reported as a logarithm: a value above 3 is usually
considered as strong evidence for the better model.

Bayes factors must be interpreted with caution, since they depend heavily on the priors. A very wide prior for an effect favors
the model *without* this effect, but the relation is not monotonic: a prior that is too narrow to contain the effect weakens the
evidence for it as well. The default priors are not intended for this purpose, since they are intentionally wide and their scale
is calculated from the observed response. Before you report a Bayes factor, choose realistic priors that do not depend on the
data, use the same priors for the parameters that the two models share, mention them, and verify the result with a narrower and a
wider prior.

A Bayes factor is not given if the straight-line component of the smooths differs between the models, e.g. for a GAM and a linear model.
Use LOO-IC instead.

.. _bayesian-smooths:

Smooth terms
------------

In a Bayesian :ref:`GAM <stat-generalized-additive-models>`, the complexity of each smooth is estimated along with the other parameters,
so that the intervals include the uncertainty about the shape of the curve. It is expressed by a standard deviation, listed among the
hyperparameters as ``sd(s(Time))``: a value close to zero corresponds to a straight line. Its prior is that of the **variance
components**.

The EDF of a smooth is calculated at the most probable values of the hyperparameters and is never exactly 1. A smooth is probably not
necessary if the interval of its standard deviation extends almost to zero. :ref:`AR(1) residuals <ar1-residuals>` are not available
in Bayesian models.

.. _bayesian-smooth-sd-limit:

Upper bound of the standard deviation of a smooth
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The posterior distribution of the standard deviation of a smooth often has a long right tail, especially for tensor product smooths
(``te()`` and ``ti()``) and in models with several smooths. The few hundred values of the hyperparameters over which the coefficients
are averaged (see :ref:`stat-bayesian-estimation-method`) are not sufficient to describe this tail, since only about ten of them fall in
the upper 2.5% of such a distribution. If a GAM has two or more hyperparameters, Phonometrica therefore evaluates the posterior density
of the hyperparameters at eight times as many additional values, and calculates the means, the standard deviations and the intervals of
the hyperparameters from all of them.

We compared four models with tensor products or several smooths (Gaussian, Poisson and binary responses) with long runs of Stan, each
model being fitted with 40 different sets of random numbers. For the standard deviations of their smooths:

- the **posterior mean** and the **lower bound** were within 0.03 posterior standard deviations of those of Stan;
- the **posterior standard deviation** was within 1 to 5% of that of Stan;
- the **upper bound** was within 0.04 to 0.19 posterior standard deviations of that of Stan (root mean square over the sets of random
  numbers), and within 0.5 in the least favorable case. Without the additional values, these figures were 0.12 to 0.52, and 1.9.

The least accurate bound was that of a tensor product in a model with six hyperparameters, which was on average 0.1 posterior standard
deviations too low. Fitting the same model twice gives the same results, since the random numbers have a fixed seed. The additional
values do not change the coefficients, the curves or the comparison criteria, which are averaged over the first set of values: in the
same models, the standard deviations of the coefficients were already within a few percent of those of Stan. If the upper bound of the
standard deviation of a smooth matters for your conclusions in a model with many smooths, you can confirm it with Stan (see
:ref:`stat-verification-with-stan`).

.. seealso::

   :ref:`stat-bayesian-estimation-method` describes the approximation, and :ref:`technical-bayesian-comparison` the computation of WAIC,
   LOO-IC and the log marginal likelihood.
