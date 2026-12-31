.. title:: Post-hoc tests and marginal means
.. meta::
   :description: Compare the levels of a factor with estimated marginal means, pairwise contrasts and comparisons of slopes, as in the R package emmeans.

.. _stat-post-hoc-tests:

Post-hoc tests
==============

The coefficients of a model only compare each level of a factor with the reference level, or with the mean of the levels. In order to compare all the levels with
each other, use the **Post-hoc** tab, which provides estimated marginal means, pairwise contrasts and comparisons of slopes. The
method is that of the R package ``emmeans`` (Lenth, 2016). The test of a factor as a whole, which usually comes first, is in the
:ref:`tests of the terms <stat-tests-of-the-terms>` of the summary.

.. screenshot:: stat-posthoc
   :alt: The estimated marginal mean of each vowel with its interval

   Estimated marginal means of the vowels.

The comparison is specified at the top of the tab:

- **Compare**: the factor whose levels are compared (e.g. *Vowel*).
- **within**: a second factor. The levels of the first factor are compared separately for each level of this factor (e.g. the
  vowels within each gender). If you choose *(None)*, the results are averaged over the other factors.
- **slopes of**: a numeric variable. If you choose one, the slopes of this variable are compared instead of the means.
- **Adjustment**: the correction for multiple comparisons. *Holm* (the default; Holm, 1979) and *Bonferroni* both control the probability of
  at least one false positive, but Holm's method is more powerful. *None* leaves the *p*-values as they are. If there is a **within** factor, the correction is applied
  separately for each of its levels. There is no correction for a Bayesian model.
- **Level**: the confidence level of the intervals (0.95 by default).

If the fit raised a warning that affects the standard errors, it is repeated above the results.

.. _stat-estimated-marginal-means:

Estimated marginal means
------------------------

An estimated marginal mean is the value predicted by the model for a level of the factor, all other things being equal: the other
factors are averaged with equal weights, and the numeric variables are set to their mean. Contrary to raw means,
marginal means do not depend on the number of observations in each cell of the design. For example, if the vowel [a] is mostly
produced by women in the data, its raw mean F1 is too high, but its marginal mean is not. An unbalanced design still makes the
marginal means less precise.

The table contains the mean for each level, its confidence interval and its standard error. In a logistic or Poisson model, the
means are converted to the scale of the response (probabilities or counts). The average over the other factors is calculated on
the scale of the model, before this conversion: the marginal mean of two cells with probabilities of 0.10 and 0.50 is thus 0.25,
and not 0.30. In a mixed model, the means correspond to a typical speaker, whose random effects are equal to zero. With a logit
or log link, this is not the average over speakers: in a Poisson model whose random intercept has a variance of 1, for instance,
the mean count over all speakers is 1.65 times higher. In a GAM, the smooths are evaluated at the mean of the covariates.

Two limitations should be pointed out. First, a variable coded as 0 and 1 is treated as a numeric variable and set to its mean:
use text labels to treat it as a factor. Second, if the model contains both a variable and a transformation of the same
variable (e.g. a column with the square of the duration), the marginal means and the slopes are not meaningful, since the two
columns are treated as unrelated variables.

.. _stat-pairwise-contrasts:

Pairwise contrasts
------------------

The second table contains the difference between each pair of levels, along with its standard error, its test and its adjusted
*p*-value. A contrast *a − i* is the mean of *a* minus the mean of *i*. Significant contrasts (*p* < .05) are shown in bold. Note
that the interval displayed in the plot is not adjusted for multiple comparisons.

In a model with a logit or log link, the differences are expressed on the scale of the link, i.e. as differences in log-odds or
in log counts. The tests are the same as for the :ref:`fixed effects <stat-tests-of-the-fixed-effects>`: a *t* test for Gaussian
models, with Satterthwaite's degrees of freedom for mixed models, and a *z* test for the other families. For a Bayesian model, the table contains credible intervals and
the probability of direction (pd) instead (see :ref:`stat-summary-of-a-bayesian-model`).

.. _stat-emtrends-mode:

Comparison of slopes
--------------------

If you choose a numeric variable in **slopes of**, the tab displays the slope of this variable for each level of the
factor, followed by the pairwise differences between the slopes. With the model ``F2 ~ Frequency * Group``, for instance, you can
determine whether the effect of word frequency on F2 differs between two groups of speakers.

The slopes are expressed on the scale of the link, e.g. as a change in log-odds in a logistic model. If the formula
does not contain an interaction between the variable and the factor, the slope is the same for all levels by definition and
the differences cannot be tested. In a GAM, the slope is that of the curve at the mean of the variable.

Export
------

**Copy** and **Save as** export the results as text, as LaTeX tables or as an image. The text can be pasted into a spreadsheet. An
image can be saved as a PDF, SVG, PNG or TIFF file (see :ref:`figure-formats`).

.. seealso::

   :ref:`technical-marginal-means` describes the computations and the differences from ``emmeans``.
