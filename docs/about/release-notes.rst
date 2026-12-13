Release notes
-------------

1.0.0 (25/12/2026)
~~~~~~~~~~~~~~~~~~

**Research notes in Markdown**

- Notes are now stored in Markdown (CommonMark, with GitHub's extensions for strikethrough and checklists), in ``.md``
  files that any text editor can open and that compare cleanly line by line. The editor is unchanged: the formatting
  is still applied with the toolbar. See :ref:`notes-markdown`.
- Notes written by earlier versions (HTML in ``.phon-note`` files) are still opened, and saved in Markdown the next
  time they are saved, under the same name. Underlining is not kept, because Markdown cannot store it, and the
  **Underline** button is gone. A note saved by 1.0 is shown as plain Markdown text by Phonometrica 0.9.
- The properties and the description of a note are stored in the note itself, as YAML front matter (the block of
  metadata at the top of a Markdown file that Pandoc, Quarto and Obsidian use too), so that they travel with it. Other
  entries of the front matter are kept. Notes' properties used to be lost when the project was reopened.
- Markdown files written with other editors can be added to the Notes folder. Code blocks, block quotes, horizontal
  lines and headings of levels 4 to 6 are shown and kept. A note with tables, images, HTML, footnotes or list items
  of several paragraphs opens read-only, and **Edit anyway...** says what saving it would simplify.

**Metadata of native annotations**

- Native annotations (``.phon-annot``) keep their metadata (properties, description, sound file) in their own file
  only; the project file no longer stores a copy. A change of metadata alone is now saved in the annotation file: until
  now it was only saved in the project, so the two copies could differ, and a property removed from an annotation
  could come back when the project was reopened. Projects saved by earlier versions are read as before, and the
  metadata they hold moves into the annotation files the next time the project is saved. TextGrids, whose format has
  no room for metadata, still keep it in the project file.

**A new interface**

- Phonometrica has a new, modern interface, with a **dark** and a **light** theme. By default it follows your system's
  setting; you can choose a theme, an accent colour and the colour map of spectrograms in **Preferences > Appearance**.
  The interface uses the Inter font, and the console, the Output panel and the script editor share one code font
  (JetBrains Mono, at the size of the interface text), which can be changed in the preferences.
- The main window has been redesigned: document tabs with an icon for each kind of file, panels with compact title
  bars, buttons in the menu bar (on macOS, on the right of the document tabs) to show or hide the project panel, the
  Tools panel and the inspector, and a button to record a sound. Every view has the same toolbar layout and height.
  Phonometrica also has a new icon.
- ``Window > Maximize viewer`` (``Ctrl+Up``) is now a toggle: pressed again, it shows the panels that were open.
  Double-clicking a document tab does the same.
- New **command palette** (``Ctrl+K``, or the search field in the menu bar): type a few letters to find and run any
  command of the menus or of the current view, or to open a file of the project. See :ref:`command-palette`.
- New **inspector** panel, on the right, with three tabs. **Selection** shows the selected event of an annotation,
  whose label can be edited there, and live measurements (pitch, formants, intensity) of the selection or at the
  cursor. **File** shows the information and properties of a file. **Signal** holds the settings of the spectrogram,
  pitch, formant and intensity analyses, which apply as you change them; they replace the separate settings dialogs
  (**Display > Signal settings...** in sound and annotation views opens this tab). See :ref:`inspector`.
  In each section, a value you type applies when you press Enter or click **Apply**, which is enabled while a typed
  value is pending; **Reset to defaults** applies at once.
- The project panel shows the **properties** of the file you are working on in a card at its bottom; clicking a file in
  the project tree shows that file's properties instead, until you return to the view. Clicking the card opens the
  inspector to edit them.
- When you add a property, its type is now Text by default and the cursor is placed in the Category field; pressing
  Enter moves to the Value field, and Enter again adds the property.
- Right-clicking the **Scripts** folder of the project offers **New script**, as the Notes folder offers New note.
- The buttons of the Output panel (copy, save, clear) are now in the bar of the Tools panel, next to its tabs.
- The keyboard focus is shown with an accent outline when you move with the keyboard, but no longer after a mouse click.

**Sound and annotation views**

- New toolbar: a round **Play** button, a time readout (cursor or selection, and the visible window), zoom buttons,
  a **Select / Anchor / Erase** switch for annotations, and **Display** and **Measure** menus. An overview of the whole
  file is shown at the top of the view.
- Much faster display. Pitch, intensity and formants are computed in the background, so that the interface never
  waits for them: scrolling, zooming and resizing stay smooth, and the curves appear as soon as they are ready. The
  waveform, spectrogram and annotation layers are drawn much faster, especially on high-resolution screens.
- Formant tracks alternate two colours, red for F1, F3 and F5 and orange for F2 and F4, so that a track that jumps
  to the next formant is easy to spot.
- ``Ctrl`` + mouse wheel zooms in (scrolling down) and out (scrolling up) around the time under the pointer, anywhere
  in the view, and smoothly with touchpads and smooth-scrolling wheels. Both Ctrl keys work, even with keyboard layouts
  that give the right Ctrl key another role (such as the Canadian multilingual layout); on macOS, use Cmd.
- A middle click in an annotation layer zooms to the selection.
- The space bar plays the selection, or the whole window if there is no selection (it used to play the window
  only), and pauses or resumes playing when pressed again; ``Escape`` stops. In the time axis above the plots, the
  selection darkens and shows a play button under the mouse: click it to play the selection, as with the bar above
  the selection in Praat.
- Fixed: ``Escape`` did not stop playback in sound and annotation views, and did nothing at all while the project
  panel was shown (its search field claimed the key for the whole window).
- Each annotation layer has its own menu, opened with the ``⋮`` button next to its name or with a right click on the
  name: **rename**, **duplicate**, **clear**, **move** (up, down or to a given position), **hide**, **show only this
  layer** and **remove**.
  Layers can now be reordered, and clearing a layer can be undone.
- Fixed: on screens with a fractional scale (such as 150 % or 170 %), the two edges of a selection could be drawn
  with different widths. The edges, the cursor, the mouse-tracking line and the playback position now always have the
  same width.
- Fixed: the left and right arrow keys skipped an interval whenever the view had to scroll, could not reach the last
  interval of a layer, and zoomed in near the end of the file. The selected event also changed when the view was
  scrolled, and ``Delete`` could clear the label of another event than the selected one.
- Fixed: undoing the removal of a layer brought back an empty layer; it now restores its events and labels.
- Fixed: **Edit last query** on a query made with a coding protocol of a plugin opened the plain query editor with the
  regular expression that the protocol had produced. It now opens the protocol's form again, with the values that were
  checked in each field. Saved protocol queries also open in their protocol's form.
- Fixed: the **precedes** relation of queries matched the interval two positions before the target instead of the
  one just before it.
- Fixed: with shared anchors, undoing the move of an anchor only moved back the anchor of the layer you dragged, and
  left the anchors of the other layers at their new position. Adding and removing shared anchors are now undone on
  all layers too, and undoing a removal restores the labels. Moving a shared point in a point layer no longer moves
  the previous point.
- The pitch can be drawn **over the spectrogram** instead of in a separate track, in sound and annotation views:
  choose where it goes in **Display > Pitch placement**. The contour has its own scale (the pitch range of the pitch
  settings), shown to the left of the spectrogram.
- **Mouse tracking** in sound and annotation views now shows a crosshair: besides the time, the value at the height
  of the pointer (amplitude, frequency, pitch or intensity) is shown next to the plot's axis. Tracking has its own
  button in the toolbar, is on by default, and your choice is remembered.
- New measurements in the **Measure** menu and in scripts: **spectral level** at a frequency (``Get spectral level...``,
  :func:`get_spectral_level`), and **H1–H2**, raw and corrected for F1 and F2 (H1*–H2*, after Iseli & Alwan, as in
  VoiceSauce), at the cursor or averaged over the selection (``Get H1–H2``, ``Get mean H1–H2``, :func:`get_h1h2`,
  :func:`get_h1h2_corrected` and :func:`get_harmonic_amplitudes`). See :ref:`spectral-level` and :ref:`h1h2`.
- Voice quality queries (``Analysis > Measure voice quality...``) can also measure **H1–H2** and **H1*–H2***,
  averaged over each matched interval. The formant analysis used for the correction is set in the query editor and
  saved with the query. See :ref:`voice-quality-queries`.
- Fixed: a pitch measured near the start or end of a voiced stretch (``Get pitch``, pitch queries, :func:`get_pitch`)
  could be far too low, because it was interpolated between a voiced frame and an unvoiced one (taken as 0 Hz). As in
  Praat, a pitch is now either the voice's or unvoiced.
- New ``Merge layers...`` command in the layer menu of annotations (and ``Merge with another layer...`` in each
  layer's menu): it combines two layers into a new one, keeping every boundary of overlapping intervals or fusing
  them. ``Extract layers to a new annotation...`` is now in the layer menu too. See :ref:`merge-layers`.
- **Merge annotations...** (in the file manager, with several annotations selected) lets you choose which layers of
  each annotation go into the new annotation. The ``merge_annotations`` script function takes the same choice as an
  optional list of layers for each annotation.
- When annotations are merged or concatenated, the new annotation has the properties of all of them, and the first
  annotation (the base, for a merge) wins when two of them give a different value to the same category; the last one
  used to win.
- Fixed: with **Transcribe audio** split at pauses, a word that starts a new segment of the model's output could be glued
  to the previous word (e.g. *euhqui*), with some models such as Whisper models fine-tuned on French.
- Fixed: the operations on annotation files in the file manager (merge, concatenate, extract layers or a slice) could
  write a Praat TextGrid under a ``.phon-annot`` name when the format chosen did not match the file name, and
  Phonometrica then crashed while adding the file to the project. The format now always follows the extension of the
  file name, and a file that cannot be added to the project is reported instead.
- The context menu of sounds and annotations in the file manager has a **Speech** submenu: **Transcribe audio** and
  **Find silences** for a sound, **Tag**, **Phonetize** and **Align transcriptions** for the selected annotations.

**Statistical analysis**

- The **Summary** tab now shows a **report** by default: headline numbers (R², typical error, AIC, log-likelihood;
  LOO-IC and WAIC for Bayesian models), a table of fixed effects with readable term names (``vowel  i vs a``), 95%
  intervals, an **effect plot** of the estimates on a common axis, and *p*-values (or the probability of direction) as
  coloured chips; then smooth terms, random effects (with the share of the variance due to each grouping factor), and
  the priors of Bayesian models. The classic **R-style text** is one click away, and **Preferences > General > Show
  model results as** lets you choose which one new analyses show. See :ref:`analysis-view`.
- Model comparisons have their own **Comparison** tab. The report opens with a verdict (a preferred model when AIC and
  BIC agree and the difference is clear, otherwise no clear winner), shows what each model adds to the previous one,
  gives Akaike weights, and presents the likelihood ratio tests as steps from a simpler to a more complex model.
  Bayesian comparisons rank models by LOO-IC and only name a winner beyond two standard errors.
- Models that predict different responses can no longer be compared without a warning: their likelihoods and
  information criteria are not comparable. This applies to the R-style text and to scripts as well.
- Summaries and comparisons can be copied or saved as text, as a LaTeX table, or as an image.
- The analysis view has been redesigned: a toolbar (Save, Export to R, Help), a model builder with the formula and the
  fitting choices, a Columns panel that shows the type, unit or number of levels of each column, model cards that show
  what each model adds, and result tabs in the style of the Tools panel. The **EDA** tab is now called **Explore**.
- *p*-values close to .05 are shown with enough digits not to be rounded to the other side of the threshold (``.04997``
  rather than ``.050``).
- Mixed models with a **random slope** now give the same fit whatever the units of the predictor: duration in seconds
  or milliseconds, frequency in Hz or kHz, centred or not. A slope predictor measured in small numbers (seconds, kHz,
  ``Days / 100``) used to end far from the maximum of the likelihood or in an error; a logistic model with a predictor
  such as duration in milliseconds stopped with the variance of the slope at zero while reporting convergence.
- **Boundary (singular) fits** of mixed models (a random-effect standard deviation estimated as zero, or a correlation
  of ±1) are reached and reported with a warning that names the effects concerned, as lme4 does; the model is marked
  as not well identified. They used to look like any other fit, and could stop short of the maximum.
- Whether a mixed model **converged** is now decided by one rule, whatever the way the optimizer stopped, and a fit
  that did not converge always says why. A fit can no longer be returned with an invalid log-likelihood (-1e30 or NaN),
  standard errors of 0 and *p*-values of 1 as converged; a standard error that cannot be computed is reported as NaN.
- **Every warning** of a fit is now shown in the report and in the R-style summary (``Warning:`` lines). Warnings such
  as "REML requested but fit used ML" or the summary of a multistart fit used to be shown only when the model was
  marked as not well identified.
- A mixed model that cannot be fitted at all now says so in terms of the random-effects structure; frequentist fits
  were told about priors, which they do not have.
- **Gaussian mixed models are fitted by REML by default** (restricted maximum likelihood), as in lme4 and lmerTest;
  ML was the default. With few speakers or items, ML underestimates the variance components (with 12 speakers and a
  predictor that varies between them, the variance of the speaker means by about a sixth), which makes the tests of
  the fixed effects too liberal; REML does not. Variance components, standard errors and log-likelihoods of these
  models therefore change; the fixed-effect estimates hardly do. To keep ML, choose **Maximum likelihood** in the
  **Method** option of the fitting options, or pass ``{"fit_method": "ML"}`` to ``fit()``. Models without random
  effects, non-Gaussian models and GAMs are not affected. Comparing REML fits whose fixed effects differ (or REML
  and ML fits) is not meaningful: **Compare** and ``compare()`` now refit them by ML for the comparison, as lme4's
  ``anova()`` does, and say so (they used to refuse); REML fits with the same fixed effects are compared by their
  REML criteria. A refit keeps the method of the model, and models in saved analyses keep theirs.
- **The fixed effects of Gaussian mixed models are tested with t tests on Satterthwaite's degrees of freedom**, as
  lmerTest does (and as phoneticians usually report), instead of against the standard normal distribution. The
  coefficient table has a ``df`` column, and its headings say which reference is used (``t value``/``Pr(>|t|)``, or
  ``z value``/``Pr(>|z|)`` for non-Gaussian mixed models, which keep the *z* test of glmmTMB and ``glmer``). With few
  speakers the *z* test rejected a true null hypothesis far too often: in 9 % of datasets at the 5 % level with 12
  speakers and a between-speaker predictor (7 % with REML), against 5 % for the *t* test. The intervals of the
  report, the estimated marginal means, contrasts and trends of these models use the same degrees of freedom (one per
  row, as ``emmeans`` with ``lmer.df = "satterthwaite"``). Scripts can read them in ``m.coef_df``. *p*-values of
  Gaussian mixed models are therefore larger than before, sometimes much larger with few speakers or items.
- **Larger standard errors for non-Gaussian mixed models with random intercepts only** (binomial, Poisson, negative
  binomial, beta): their covariance was computed given the variance parameters, which ignores the uncertainty of the
  variance parameters, correlated in these models with the fixed effects; standard errors were up to 15 % too small
  (logistic models with few observations per speaker). Every non-Gaussian mixed model now has the covariance of
  glmmTMB and ``glmer`` (from the Hessian of the log-likelihood in all the parameters), as models with random slopes
  already had; when that Hessian cannot be used, the model says so in its warning instead of falling back silently.
  Estimates and log-likelihoods do not change.
- **Negative binomial mixed models** now use the curvature of the log-likelihood itself (the observed information) in
  the Laplace approximation, as glmmTMB does, instead of its expectation (as ``lme4::glmer.nb``). The two agree when
  speakers have many observations; with few observations per speaker and strong overdispersion, the estimates were
  those of another criterion than the documented one (an intercept 0.7 standard errors away from glmmTMB's on 60
  speakers × 4 observations), and confidence intervals covered the true value too rarely. Estimates and
  log-likelihoods of these models change, most with few observations per group.
- The **number of parameters** of a REML fit shown by **Compare** and in the report now counts the fixed effects, as
  lme4 does and as the AIC and BIC always did (it used to leave them out, so that AIC − deviance was not twice the
  number of parameters shown). ``evaluate()`` on a REML fit now returns the REML criterion, as ``m.loglik`` (it
  returned the ML log-likelihood at the REML estimates).
- The **export to R** fits Gaussian mixed models with lmerTest as well, prints its *t* tests and compares their
  degrees of freedom with Phonometrica's; negative binomial mixed models are compared with glmmTMB as before, which
  is now the same criterion.
- **Results change for formulas without an intercept or without their lower-order terms**, such as ``y ~ 0 + vowel``,
  ``y ~ vowel:gender``, ``y ~ vowel + vowel:duration``, ``y ~ duration:vowel`` or ``y ~ vowel + vowel:context``. A factor
  used to be coded by treatment contrasts (one column per level except the reference level) whatever the rest of the
  formula, so these formulas were fitted as another model than the one written: in ``y ~ 0 + vowel`` the mean of the
  reference vowel was forced to 0, in ``y ~ vowel + vowel:duration`` the reference vowel had no slope, and the fitted
  values, likelihood and tests depended on which level was the reference. Factors are now coded as in R (the margin
  rule): a factor gets one column per level when the term without it is not in the model, so ``y ~ 0 + vowel`` has one
  mean per vowel and ``y ~ vowel + vowel:duration`` one slope per vowel, and these models are the ones R fits.
  Predictions, estimated marginal means and trends, the export to R (which used to refuse these formulas), mixed
  models, GAMs and Bayesian fits follow. Models that are hierarchical and have an intercept are not affected: their
  design matrix is the same as before, to the bit. See :ref:`how-a-formula-is-read`.
- **Rank-deficient models are refused** with a message that names the coefficients that cannot be estimated, shows
  how their columns depend on the others and gives the likely cause: an empty cell of an interaction (a vowel that
  never occurs in one context), a factor nested in another, a constant or duplicated predictor, or a formula that is
  not hierarchical (for ``y ~ vowel:gender`` it suggests ``y ~ 0 + vowel:gender`` or ``y ~ vowel * gender``). Such
  models used to stop with an obscure message about a Boost distribution, or worse, came back as converged with
  standard errors in the millions. R fits them and reports the redundant coefficients as ``NA``; Phonometrica asks for
  a model in which every coefficient can be estimated.
- **Formulas are read as R reads them**, or refused with a message: ``:`` binds more tightly than ``*`` (``x * z:s`` is
  ``x + z:s + x:z:s``, not the crossing of the three variables), ``a:b`` and ``b:a`` are one term and ``x:x`` is ``x``,
  ``+ 1`` after ``0 +`` or ``- 1`` restores the intercept, and ``y ~ -1 + x`` and ``y ~ x - 0`` are accepted. Numbers
  other than 0 and 1 (``y ~ 2 + x``, which was silently read as ``y ~ x``), the response on the right-hand side,
  functions such as ``log(x)``, parentheses around fixed terms and lme4's ``||`` are refused with a message that says
  how to write the model; a random term such as ``(2 | speaker)`` was silently read as ``(1 | speaker)``.
- **Missing values**: Praat's ``--undefined--`` is now a missing value everywhere (it already was ``undefined``), so a
  table exported from Praat no longer turns a numeric column into a categorical one. In a model, a non-finite number
  (``inf``) is an error that names the column, and a column that would be categorical only because a few of its cells
  are not numbers (``n/a``, ``-``, a typing error) is an error that lists them; setting a reference level for such a
  column makes it a factor if that is what you want. Before, the column silently became a factor, with the token
  sometimes as its reference level.
- A **reference level** that does not exist in the rows the model uses is an error, which says which levels there are;
  in scripts, so is a reference level for a variable that is not a categorical variable of the formula. Such entries
  used to be ignored, giving contrasts against another level than the one asked for.
- A model with an **offset** and no predictor (``y ~ offset(z)``) keeps its offset in the formula it stores (it used to
  be stored as ``y ~ 1``), and a text column given as offset is refused at once.
- **Logistic and Poisson regressions** (models without random effects) are fitted in a way that does not depend on
  the units of the predictors. Each step of the fit is now solved by a QR factorization on columns scaled to unit
  length instead of the normal equations, and the fit stops on a rule that does not depend on the units either (R's
  relative change of the deviance, and a change of each coefficient small against its own size and standard error)
  instead of an absolute change of the coefficients. A model on an uncentred year of birth and its square, which was
  right but reported as "did not converge after 200 iterations", now converges in 4 or 5 iterations; a model without
  intercept on a predictor of order 10⁹ (a frequency in mHz, a duration in ns...) is no longer stopped after one
  iteration far from the maximum (11 standard errors); with correlated predictors the estimates are as accurate as
  R's up to the point where the predictors are refused as linearly dependent. Results of ordinary models change only
  in the last digits.
- **Linear models** take their standard errors from the same factorization as their coefficients, on scaled columns:
  they used to come from an explicit inverse of XᵀX (errors of 6·10⁻⁴ with strongly correlated predictors, 100 % with
  two predictors whose units differ by 10²⁴) computed again for every coefficient, so that a model with 400
  coefficients and 20 000 observations took 113 s; it now takes about a second.
- **Separated data** are diagnosed: when a predictor separates the two outcomes of a logistic regression (for instance,
  every response is 1 in one level of a factor), or every count of a level is 0 in a Poisson or negative binomial
  model, the model comes with a warning that names the coefficients that cannot be estimated (their estimates and
  standard errors are meaningless) and says that the other coefficients are valid; it is marked as not well
  identified. Such fits used to come back without any message (the negative binomial one even as converged). A response
  that is constant (a single outcome, or counts that are all 0) is now an error. A fit that did not converge always
  says why.
- **Residual degrees of freedom, deviance**: ``df`` is now :math:`n - p` for logistic and Poisson regressions too (it
  was 0). New fields ``residual_deviance``, ``null_deviance`` and ``df_null`` give R's ``deviance()``, ``null.deviance``
  and ``df.null`` for Gaussian, binomial, Poisson and negative binomial models without random effects, and the
  R-style summary of the last three prints them. The field ``deviance`` keeps its value, −2 × log-likelihood, which
  the manual wrongly called the residual deviance.
- **Negative binomial models of counts that are not overdispersed** are now fitted correctly. Their dispersion parameter
  :math:`\theta` has no finite estimate on such counts (the likelihood keeps increasing towards the Poisson model), and
  it used to run off to values (10¹⁰ to 10¹⁶) at which the negative binomial density was computed inaccurately: the
  reported log-likelihood could be far above or below the right value, so that the negative binomial model could beat
  the Poisson model by hundreds of AIC units, or be −10³⁰ with the fit called converged; mixed models came back not
  converged, with no log-likelihood. :math:`\theta` is now at most 10⁶ in frequentist fits (models without random
  effects, mixed models and GAMs). A fit whose log-likelihood is not lower at that limit than where the optimizer
  stopped is put on it (the likelihood is very flat there), while a genuine maximum at a large :math:`\theta` is kept. A
  fit on the limit is converged, marked as not well identified, and says that the counts show no evidence of
  overdispersion and by how much its variance still exceeds the Poisson variance. The density is now computed
  accurately for every :math:`\theta`, as R does, in every model.
- **Responses outside the support of the family** are refused, by every model, frequentist or Bayesian: a binomial
  response must be 0 or 1 (or text with two values), counts (Poisson, negative binomial) must be non-negative
  integers. The error names the column, the number of offending rows and the first of them. A logistic regression on a
  response coded 0/1/2, or on proportions, used to be fitted without a message, as were negative or fractional counts
  (some with a log-likelihood of −∞ or −10³⁰).
- **Beta responses very close to 0 or 1** are used as they are: they used to be replaced by 10⁻¹⁰ (or 1 − 10⁻¹⁰) inside
  the likelihood, without a message, so that the fit was that of altered data (five responses of 10⁻¹⁴ moved the
  estimates by half a standard error). A warning now says how many responses are within 10⁻⁸ of 0 or 1, since such
  values dominate the fit. Fits whose responses are farther from the bounds do not change.
- **Logistic regressions with fitted probabilities very close to 0 or 1** have exact log-likelihoods: the probabilities
  used to be clamped to [10⁻¹⁰, 1 − 10⁻¹⁰], so that an observation misclassified with a linear predictor beyond ±23
  counted for less than it should (by 8 log-likelihood units at ±31), and the two codings of the response were not
  treated alike. The log-likelihood and the quantities the fitting algorithms use are now computed from the linear
  predictor, in every model. Ordinary fits change only in the last digits.
- The skewness correction of **Bayesian beta models** uses the exact third derivative of the log-likelihood instead of
  a numerical one that could be inaccurate (by 10⁻³ relative or more, and anything at all far from the mean). On the
  models of the test suite the posterior means move by less than 10⁻⁴ of their posterior standard deviation.
- **R² with an offset** is computed on the response minus the offset, as in R (it ignored the offset). Without an
  intercept, R² keeps the centred total sum of squares, so that ``y ~ 0 + vowel`` and ``y ~ vowel`` (the same model)
  have the same R²; the manual says how this differs from R.
- **Small p-values** are no longer rounded to 0: they are computed from the upper tail of the distribution, and keep
  their accuracy down to about 10⁻³⁰⁰ (they were 0 below about 10⁻¹⁶). This matters for ``log(m.p)`` and for
  corrections for multiple comparisons in scripts; the summary still shows "< 0.001". The same holds for mixed models,
  marginal means, the likelihood ratio tests of model comparisons, the parametric terms of GAMs and the outlier test
  of the scaled residuals. A *p*-value that cannot be computed is NaN, with a warning that says why, never the text of
  an internal error.
- **Gaussian mixed models with many random effects are much faster.** A random intercept for 5,000 words (25,000
  observations) took 7 minutes and now takes 0.2 seconds; with 10,000 words the fit did not finish in 25 minutes and
  now takes 0.4 seconds, in 35 MB of memory; a model with crossed speakers and items and a random slope by speaker on
  200,000 observations takes 26 seconds instead of 4 minutes (lme4: about 30 seconds). The data are summarized once
  per fit and the random effects are handled as a sparse system, as lme4 does; the results are the same to rounding.
  The tests of the fixed effects (Satterthwaite's degrees of freedom), **Compare** and ``evaluate()`` benefit as well.
  Two factors that both have thousands of levels and are crossed at random remain slow (5,000 words crossed with
  4,500 listeners: about 20 minutes, against about 30 for lme4); the manual explains why.
- The optimizer of mixed models no longer stops short on large data sets. Its stopping rules were relative to the
  size of the log-likelihood, which grows with the number of observations: with 30,000 observations a fit could stop
  3 × 10⁻⁵ below the maximum, a random-effect standard deviation off in the fourth digit, and be reported as
  converged. They are now in log-likelihood units (within 10⁻⁷ of the maximum), with a floor at the rounding level of
  the log-likelihood.
- Gaussian mixed models whose **residual standard deviation is tiny** compared with that of the random effects are
  fitted correctly down to a ratio of about 10⁻⁵ (with 10 groups of 5 observations, a REML fit used to return an
  intercept of 0 and a log-likelihood above the maximum, reported as converged). Below that, the fixed effects cannot
  be computed accurately in double precision, and the fit is reported as not converged, with a warning that says why.
  A response **without residual variation** (constant, or constant within the levels of a grouping factor, or
  reproduced exactly by the random intercept and slopes of a factor) stops the fit with an error, "The residual
  variance is zero: ...": the likelihood has no maximum. Such a fit used to return a model of NaN, or nonsense.
- The inner iterations of non-Gaussian mixed models (binomial, Poisson, negative binomial, beta, Student *t*) stop on a
  rule that does not depend on the units of the predictors or of the response (the size of the step in standard
  errors), as ``glm`` fits already did. Ordinary fits change only in the last digits.
- In the random-effects table of the summary and of the report, a variance or standard deviation that is not zero but
  very small is shown with significant digits (``2.054e-10``), no longer as ``0.0000``; the warning about a boundary
  fit, which comes with it, names the effects concerned.
- A random slope for a predictor that is constant within the levels of its grouping factor (a between-speaker
  predictor with a random slope by speaker) gets a clearer warning, which names the term and the factor; frequentist
  fits were told about priors, which they do not have.
- A linear model whose response is an exact linear function of the predictors warns "essentially perfect fit" by R's
  rule (residual variance below 10⁻³⁰ times the mean square of the fitted values), which says that its standard
  errors, tests and log-likelihood are not meaningful; the warning used to need residuals of exactly zero.
- Student *t* models no longer put the summary of their multiple starts in the ``warning`` when some starts did not
  converge but the fit is sound; it is given when several distinct maxima were found.
- The coefficient tables of models without random effects name the reference distribution of their tests: ``t value``
  and ``Pr(>|t|)`` for Gaussian models, ``z value`` and ``Pr(>|z|)`` for the others. Student *t* models were labelled
  ``t value`` although their *p*-values come from the normal distribution, and the other families ``Pr(>|t|)``. The
  intervals of the report of a Student *t* model now use the normal quantile, as its tests do.
- Fixed: **marginal means, contrasts and trends were wrong for a factor with a level containing a colon**, such as the
  SAMPA vowels ``i:`` and ``u:`` or a syllable type ``CV:C``, with no message: those levels got the mean of the
  reference level and contrasts of 0 with *p* = 1, and the means of the other factors of the model were wrong too. The
  reference grid is now built from the design of the model, never from the names of its coefficients, so that any
  label works (colons, brackets, commas, spaces, IPA characters...), in scripts and in the Post-hoc tab, also for
  models reloaded from an analysis file. Lists of labels that contain a comma are now saved without being split.
- Fixed: **predict() and the marginal means left the offset out.** ``predict(model)`` now returns the fitted values of
  a model with an offset (such as ``offset(log_dur)`` for counts per utterance of different durations), and
  ``predict(model, newdata)`` reads the offset column of ``newdata`` (an error if it is missing, NaN for a row whose
  offset is missing). Marginal means and effect plots hold the offset at its mean, as emmeans does, and say so with
  its value; contrasts and trends do not depend on it. The offset is saved with the analysis.
- Fixed: in the Post-hoc tab, choosing both a **within** factor and **slopes of** a variable showed the marginal means
  under the headings of slopes. The tab now shows the slopes of the variable at each level of the factor within each
  level of the other one (``emtrends(~ a | b, var = x)``), with their contrasts adjusted within each level.
- The **intervals of predict() and of effect plots** use the same quantile as the marginal means: *t* with
  :math:`n - p` degrees of freedom for Gaussian models without random effects, Satterthwaite's degrees of freedom of
  each point for Gaussian mixed models, :math:`n -` EDF for Gaussian models with smooths, the normal quantile
  otherwise. They used the normal quantile for every model, which made them too narrow with few observations or few
  speakers (by 15 % with 8 residual degrees of freedom, by 30 % with 6 speakers). At the point of a marginal mean,
  ``predict()`` now gives the interval of ``emmeans()``.
- Fixed: for a Bayesian model, the tables printed by ``emmeans()`` and ``emtrends()`` in scripts showed the probability
  of direction under "p.value", with "p-value adjustment: holm". They now head the columns ``pd``, ``lower.CrI`` and
  ``upper.CrI``, give the credible interval of each contrast, and say that no adjustment applies to pd, as the
  Post-hoc tab does.
- The post hoc tables (scripts and Post-hoc tab) and ``predict()`` repeat the fit's warning when its standard errors
  may not be meaningful (a model not well identified, separated data, a fit that did not converge); they were printed
  without a message.
- Contrasts of slopes that are equal by construction (a model without the interaction of the factor and the variable)
  are no longer tested: they are 0, their *p*-value (or pd) is NA, and a note says why. They were shown with
  *p* = 1 (pd 0.5).
- Fixed: the **interval of a conditional prediction** (``predict()`` with ``re_form = "all"`` or a group name, and the
  per-speaker curves of effect plots) was that of the fixed effects alone, as if the speaker's random effect were
  known exactly: far too narrow for a speaker with few observations (it covered the speaker's true mean in 47 % of
  simulated samples with 2 observations per speaker), too wide for one with many (99.5 % with 30). Its standard error
  is now the square root of the prediction-error variance of the speaker's mean, from Henderson's mixed-model
  equations of the whole fit (the Hessian of the penalised likelihood for families other than Gaussian), as
  ``lme4``'s ``predict(se.fit = TRUE)`` for one grouping factor, computed by solves for models with thousands of
  levels; Gaussian models use *t* with Satterthwaite's degrees of freedom of that variance. The intervals now cover
  the speaker's mean in 93 % to 95 % of simulated samples. With one grouping factor of several (``re_form =
  "speaker"``), the prediction is the mean of the speaker for a typical item. The interval does not include the
  uncertainty of the variance parameters in the random effects; the manual says what this means for small samples.
- Fixed: the **standard errors of Student-t mixed models** were too large when the degrees of freedom were small, by
  up to 40 % for some coefficients (slopes most), although the estimates were right. They come from the curvature of
  the log-likelihood, measured numerically, and the random effects at each point where it was measured were computed
  by an iteration that converges slowly for the Student *t* and stopped before full precision. The random effects are
  now computed by Newton's method, to full precision, for the Student-*t*, negative binomial and beta families, and
  the curvature is measured with steps proportional to each coefficient's standard error, so that it no longer
  depends on the units of the response. The standard errors now agree with glmmTMB's to within 0.002 % on the
  models checked; those of negative binomial and beta mixed models move by less than 0.1 %. Where the Laplace
  approximation changes form close to the estimates (an observation far in the tail of the *t* distribution), the
  model now warns that its standard errors may be inaccurate.
- Fixed: a **Student-t model fitted to a response in other units** could stop short of the maximum of its
  likelihood, without a warning. The optimizer took its steps in the units of the response, and its starting values
  had lower limits in those units too. The same model fitted in kHz rather than in Hz stopped
  :math:`3 \times 10^{-4}` below the maximum, with estimates up to 0.02 standard errors away. With the response
  multiplied by 1000 it stopped 0.03 below it, with estimates up to 0.14 standard errors away. A model with a random
  slope and the response multiplied by a million stopped 7 below it, with :math:`\hat\nu` = 6.1 instead of 4.0.
  Models without random effects were affected too, less. The fit is now the same in every unit of the response: the
  log-likelihood is lower by :math:`n \log c` for a response multiplied by :math:`c`, and the estimates and standard
  errors are multiplied by :math:`c`, to within :math:`10^{-11}` and :math:`10^{-7}` standard errors.
- Fixed: the interval of a **conditional prediction of a Student-t mixed model** was too narrow, by up to 18 % in an
  example, whenever an observation lay far in the tail of the *t* distribution: it was computed with the
  working weights of the fit instead of the curvature of the log-likelihood that the fit itself uses. It now agrees
  with glmmTMB's to within 1 % (glmmTMB's also includes the uncertainty of the variance parameters).
- Fixed: marginal means, contrasts, trends and predictions refused a model whose formula did not list its terms in
  the usual order, for instance ``y ~ a + x + grp + a:x`` (an interaction written after another main effect),
  ``y ~ a + x + x:a`` or ``y ~ a:x + a + x``, and asked for the model to be refitted, which did not help. The formula
  that a model stores, which these tools read to rebuild its design, gathered ``a``, ``x`` and ``a:x`` into ``a * x``
  wherever they stood, and so put the columns in another order than the fit. It now keeps the terms in the order of
  the fit, and the formula shown for such a model keeps the order in which you wrote its terms. The fits themselves
  were not affected. A model saved by an earlier version with such a formula must be refitted.
- Fixed: conditional prediction failed for a **nested grouping factor** (``(1 | speaker/session)``), for a **random
  slope without a fixed counterpart** (``y ~ a + (1 + x | speaker)``) and for a model **without a fixed intercept**. The
  random-effects row of each new observation is now built from the random terms of the model, as in the fit,
  factor slopes included.
- Fixed: **marginal means, contrasts and trends of models with smooth terms** left the smooths out: the "means" of
  ``y ~ a + s(x)`` were not at the mean of *x*, and the contrasts of ``y ~ a + s(x, by = a)`` were wrong. Each smooth
  is now evaluated at the means of its covariates, the curve of each level for a by-factor smooth, as emmeans does on
  a ``gam`` (random-effect smooths are left out); the slope of a covariate of a smooth is the derivative of the
  smooth. Reloaded models with smooth terms keep the covariance of all their coefficients and the degrees of freedom
  of their tests (they were dropped on reload, so that marginal means and predictions failed, or used the normal
  quantile).
- Fixed: for a **Bayesian** model, the credible intervals and pd of marginal means, contrasts, trends and
  ``predict()`` used a normal approximation, while the coefficient table takes them from the posterior mixture over
  the hyperparameters. They now come from the same posterior: the contrast of a level with the reference level has
  exactly the interval and pd of its coefficient. The posterior is saved with the analysis. Script tables of
  contrasts get the credible interval of each contrast from it.
- Fixed: the **tests of the scaled residuals** (Diagnostics tab and ``dharma()``) rejected correct mixed models with
  large groups: with 6 speakers of 100 tokens each and most of the variance between speakers, the uniformity test
  said "The residuals are not uniform" for 53 % of correct models, and with 50 speakers of 200 tokens the uniformity
  and outlier tests did so for about 30 %. The residuals of one speaker share its random effect, which is drawn
  afresh in each simulation, and the tests treated them as independent. They also flagged correct Poisson models
  with many observations (70 % at 100,000 counts) because random tie breaking makes "outliers" more frequent for
  counts. Both tests now compare the observed statistic with its values in the 1,000 simulated data sets, each
  scored exactly as the observed one (Monte Carlo *p*-values), which takes the correlation within groups, counts
  and ties into account: correct models are flagged in at most 3 % of data sets in every design checked. The
  tests are conservative, and a non-significant result is weak evidence that the model is right; the manual says
  what they can and cannot detect. The outlier test is two-sided and its card says "More than expected" or "Fewer
  than expected" (it said "More than expected" for a significant deficit), and its *p*-value is no longer doubled
  where the binomial test's was not.
- Fixed: the plot **Scaled Residuals vs Predicted** (formerly *Scaled Residuals vs Fitted*; the menu and the title
  of the plot now have the same name) of a mixed model rose from left to right even for a correct model,
  because the residuals, computed with the random effects drawn afresh, were plotted against fitted values that
  contain the estimated random effects. The x-axis is now the rank of the fixed-effects predictions, as in DHARMa,
  and is labelled so; models without random effects keep their plot. The plot also shows the 0.25, 0.5 and 0.75
  quantiles of the residuals in bins along the x-axis, with the values a correct model gives: a curved median shows
  a wrong mean structure (a missing quadratic term, for example), which the tests do not detect.
- Fixed: a random effect written as a smooth, ``s(speaker, bs = "re")``, was simulated with its estimated effects
  held fixed, while ``(1 | speaker)`` draws them afresh, so the two forms of the same model gave different scaled
  residuals and tests, and the dispersion test reported "Underdispersion" for correct models with many speakers. The
  smooth is now simulated as the random effect it is, from the variance its smoothing parameter implies, and the
  two forms give the same residuals.
- The scaled residuals use much less memory, about 50 MB instead of about 800 MB for 100,000 observations, and are
  computed faster, on several processor cores and in the background: the Diagnostics tab says that they are being
  computed and stays responsive, and a result that arrives after you have moved to another model is discarded
  (100,000 observations: about 0.6 s on six cores, 3 to 4 s on one, against 4 s before; each simulated data set is
  now scored as the observed one).
- **The scaled residuals change once in this version**: the simulated responses come from samplers written in
  Phonometrica instead of those of the C++ standard library, whose draws differ between GCC, Clang and Microsoft's
  compiler, so the same seed now gives the same simulations on every platform (the results may still differ in rare
  cases, since the fitted parameters and some mathematical functions can differ in their last digits). The residuals
  of a given model are therefore not those of earlier versions; they are the same on average, and the tests behave
  as before. Also fixed: with a fixed seed, observation *i* of every data set of the same size received the same
  random number to break ties, which made the outlier test of 0/1 responses far more conservative than intended
  (0.03 outliers on average where 0.40 are expected); these random numbers now also depend on the data.
- The seed and the number of simulations of the scaled residuals can be set in scripts: ``dharma(m, {"seed": 7,
  "nsim": 2000})``, and the options ``seed`` and ``nsim`` of ``plot(m, d, "scaled_residuals")`` and ``"scaled_qq"``.
  The Diagnostics tab keeps 1000 simulations and the seed 42.
- The **dispersion test** of the scaled residuals no longer gives a verdict for Gaussian, Student *t*, beta and
  negative binomial models: their scale parameter is estimated from the same residuals, so the test cannot detect
  over- or underdispersion (for a Gaussian linear model its ratio is the same for every data set of a given size,
  whatever the data), nor for 0/1 responses, whose variance is fixed by their mean (a logistic model that leaves out
  a large speaker effect was never flagged). The card shows the ratio and says why there is no verdict; ``dharma()``
  prints the same note. For Poisson models, the only family with a verdict, the observed variance is now corrected
  for the coefficients estimated from the data (by the hat values of the fit; for mixed models and GAMs by
  (n - 1)/(n - p)): a correct Poisson model with a factor of 200 levels and 1,000 observations was reported as
  underdispersed in 96 % of data sets.
- With too many estimated coefficients for the number of observations, the tests of the scaled residuals reject
  correct models too often (the observed residuals come from a fit that absorbed the coefficients, the simulated ones
  are not refitted): with a factor of 200 levels and 5 observations per level, the uniformity test rejected 37 % of
  correct Poisson models. The uniformity and outlier cards now show a note instead of a verdict when p/√n is above 3
  (p the estimated coefficients that the simulations do not redraw, n the observations), the dispersion card when
  there are fewer than 5 observations per coefficient; the statistic and p-value are still shown, and dharma()
  prints the same note. The manual describes the test
  as it is computed (the variance of the raw residuals, not of the scaled residuals).
- The Diagnostics tab shows the fit's warning above the cards of the residual tests when the fit did not converge
  or is not well identified (separated data, a boundary fit, a parameter on a bound), as the Post-hoc tab does, and
  ``dharma()`` prints it. For a model that fits the data exactly (residual standard deviation zero), the scaled
  residuals are not defined: a message replaces the plot and the cards (they said "The residuals are not uniform"
  and "Underdispersion").
- The message for a mixed model saved by an earlier version without its random-effects design is shorter, and the
  manual, the scripting reference and the source say that the scaled residuals are derived from the R package DHARMa
  0.4.7 (GPL-3), which DHARMa version and options reproduce them, and that the *p*-values of the uniformity and
  outlier tests are not DHARMa's.
- Messages and headings of post hoc tables: script output says on which scale the means, the contrasts and the slopes
  of a model with a non-identity link are; the Post-hoc tab says that the slopes of such a model are on the link
  scale; the heading *t* or *z* of contrasts within a factor looks at every level of it, not only the first;
  adjustment names may be written in any case (``"Holm"``); ``re_form`` other than ``"none"`` on a model without
  random effects is an error instead of being ignored; an intercept-only model gets a message that says it has no
  factor; a missing column of ``newdata`` no longer prints "predict(): predict():".
- Fixed: **Visualize data...** opened the new analysis on its Effects tab instead of its exploratory plots.
- Fixed: analyses of a concordance used its measurements rounded as displayed (to the nearest hertz by default), not
  the values that were measured. Models, predictions, the Explore tab (plots and summaries), effect plots, exports to
  R, the column summary of the inspector, filters, sorting, **Transform** and normalization now use the full values;
  the display precision only affects what tables show. Results on concordances may therefore differ slightly from
  those of earlier versions. Exporting a concordance to CSV now also writes the full values.
- Fixed: merging two datasets added the columns of the second one as text, even its numeric and logical columns.
  They now keep their type, as well as their unit and how they were computed.
- The documentation and the source code now credit every program that the statistical engine follows, with its
  authors and licence: code translated or adapted from R's **mgcv**, **lmerTest**, **DHARMa** and R itself, and from
  NumPy, is credited with its copyright notice, and the packages that served as references for methods or results
  (lme4, emmeans, loo, INLA, glmmTMB, TMB, brms, MASS) are listed separately. The acknowledgements say which method comes
  from which publication, and the manual asks you to cite them when you report the results. The title of the output of
  ``dharma()`` now says which parts follow DHARMa.

**Column units**

- Columns of datasets and concordances can now have a **unit** (Hz, ms, syll/s...), shown after their name in the
  column header. A unit is a label: values are never converted. See :ref:`units`.
- The measurement columns of acoustic concordances get their units automatically (formants and pitch in Hz, intensity
  in dB, durations in ms or s, semitones, ERB, Bark...). Right-click a column header and choose **Set unit...** to give
  any column a unit.
- In CSV files, units are written after the column name, in square brackets: ``F1 [Hz]`` (``F1::Hz`` is also read).
  Datasets read and write them, concordances can be exported with them, and **Import columns** reads them.
- A column created by **Transform** gets a derived unit (``log(ms)``, ``Bark``, ``s`` for ``x/1000`` on ms...) and
  remembers how it was computed.
- Statistical analyses use units: the summary shows the response's unit, reads numeric effects "per syll/s", and plots
  have units on their axes. In the **Effects** tab, transformed variables can be shown back on their **original
  scale**, e.g. durations in ms for a model of log durations.
- New script functions ``get_unit`` and ``set_unit``.

**Annotations without a sound file**

- An annotation that is not bound to a sound file can now be opened and edited: its view shows the layers only, and
  the commands that need the sound (playback, plots, measurements, figures) are greyed out. A strip offers to bind a
  sound file, and the view then reopens with it. See :ref:`Annotations without a sound file <annotation-without-sound>`.

**Selections**

- In sound and annotation views, the start or the end of a selection can be dragged in the waveform, spectrogram, pitch
  and intensity plots to adjust it, as the edges of the visible window in the wave bar.
- ``Zoom to selection`` shows exactly the selection again, without the small margin added on each side.

**Resampling, conversion to mono and filters**

- New **Process sound** dialog to resample a sound, convert it to mono (average of the channels, or one channel), filter
  it (low-pass, high-pass, band-pass, band-stop) or convert its format, one step or several at once. The result is
  written to a new file, added to the project next to its source. Its commands (Resample, Convert to mono, Filter,
  Convert format) are in a **Process sound** submenu of the ``Speech`` menu, of the "…" menu of sound and annotation
  views, and of the context menu of sounds in the project tree, where several sounds can be processed at once. It
  replaces the ``Convert...`` dialog. See :ref:`process-sound`.
- The filters are linear-phase FIR filters (Kaiser window), applied by fast convolution, whose delay is compensated:
  the filtered sound stays aligned with the source and its annotations. The dialog shows the response of the filter.
- New script functions ``resample``, ``convert_to_mono``, ``extract_channel``, ``low_pass_filter``,
  ``high_pass_filter``, ``band_pass_filter`` and ``band_stop_filter``.
- Converting a sound no longer turns samples beyond full scale into loud clicks: they are clipped, and the dialog
  reports how many were.
- New **Change amplitude...** command in the Process sound submenu: change the level by a number of decibels, or scale
  the peak (dB relative to full scale) or the average intensity (in dB, as Praat's ``Scale intensity...``), e.g. to
  give stimuli the same loudness. New script functions ``change_level``, ``scale_peak`` and ``scale_intensity``.

**Anonymization**

- New **Anonymize...** command, in the "…" menu of sound and annotation views, in the ``Speech`` menu and in the context
  menu of annotations in the project tree: it hides parts of a recording, such as names, by writing a copy of the sound
  (named with ``_anon``) in which they are replaced by silence, a tone ("beep"), a formula of time and of the original
  signal, or the low-pass filtered signal (muffled speech, which keeps the melody and rhythm), with short fades to
  avoid clicks. The parts are the selection, or the intervals of a layer whose label matches (any label, a given text,
  a substring or a regular expression), which also works on a batch of annotations. A copy of the annotation bound to
  the new sound is written too, in which the labels of the anonymized parts can be replaced. See :ref:`anonymize`.
- Formulas (the **Transform** dialog of datasets and the anonymization formulas) now have ``sin``, ``cos`` and ``tan``.

**Playback speed**

- Sounds can be played more slowly (down to 50%) or faster (up to 150%) without changing the pitch, for instance to
  transcribe fast speech: a speed button next to the stop button, ``Ctrl+[`` and ``Ctrl+]`` to change it while playing.
  See :ref:`playback-speed`.

**Queries**

- Acoustic queries (formants, pitch, intensity, spectral moments, voice quality) read the sound files of their matches
  on several threads, like the search and the measurements. Reading sounds was most of the time a first query took:
  over 60 recordings of 14 minutes each, a first intensity query takes 1.5 s instead of 8 s.

**Missing files**

- Files that cannot be found when a project is opened (moved, renamed, on a drive that is not connected) are no longer
  dropped from the project, with one warning per file: they are kept, in grey, with their properties, and a single
  message offers to locate them. ``File > Locate missing files...`` finds them again: locate one file and the files moved
  with it are found too, or search a folder for them by name. See :ref:`missing-files`.

**Projects from older versions**

- Projects saved by versions older than 0.9 can be opened again: their files, folders, scripts and bookmarks are
  loaded, and a message explains that the properties and descriptions of their files, which were stored in a separate
  database, are not read. Saving the project converts it to the current format. A bookmark that cannot be read is
  skipped instead of preventing the project from opening.

**ELAN files**

- Annotations can be imported from and exported to ELAN (``.eaf``) files: ``File > Import > Import ELAN files
  (.eaf)...`` (or drop the files on the window) and ``Export to ELAN...`` in the project's context menu. Tiers become
  layers, annotations without times of their own are placed as ELAN shows them, and the sound is found from the media
  descriptor. See :ref:`elan-files`.

**Praat TextGrids**

- TextGrids saved in Praat's short text format ("Save as short text file", also written by Python libraries such as
  ``textgrid`` and ``praatio``) can now be opened; they used to open with no layer. Times written in scientific
  notation (``1.5e-05``) are now read correctly, and a TextGrid that cannot be read (truncated, wrong number of
  events, events out of order) shows an error naming the file and the line instead of opening empty. TextGrids are
  written with as many digits as Praat uses, so that reading and saving one keeps every time exactly, and the decimal
  separator no longer depends on the system's language.

**Crash recovery**

- Phonometrica keeps a copy of the unsaved changes to annotations, scripts, notes, concordances and analyses,
  updated every minute (the results of a query are copied as soon as they open). If it does not close properly (a crash, a power cut), it offers to restore them at the next
  start, including the results of queries and the analyses that were never saved. See
  :ref:`crash-recovery`.
- Files are now saved safely: projects, annotations, scripts, notes, queries, concordances, datasets, settings and
  exports (TextGrid, ELAN, CSV, R) are written to a temporary file that replaces the original only once it is
  complete, so a crash or a full disk during a save can no longer leave a truncated file. A save that fails (full
  disk, read-only file or folder, file locked by another program) now shows an error, and the document stays marked
  as modified; it used to fail silently.

**Research notes**

- Notes are laid out as a page: a column of text of a comfortable width, with larger text, more space between lines and paragraphs,
  and clearer headings.
- Notes follow the theme: their font, its size and the text colour are no longer stored in the file (the font stored
  by earlier versions is ignored), and pasted text keeps its structure but not its font, size and colours, so that
  text pasted from a web page is readable in the dark theme.
- New formats: **strikethrough**, inline **code**, **checklists** (click a box to tick it) and **links** (Ctrl+click
  to open them), and **Clear formatting**. The list buttons show whether the cursor is in a list. Pressing ``Enter``
  after a heading starts a paragraph of normal text.
- **Find and replace** (``Ctrl+F``, ``Ctrl+H``), with the same search bar as script and annotation views.
- A **Help** button opens the page on notes.

**Script editor**

- Long-running scripts can be stopped with the new **Stop** button (the Run button turns into it while a script runs)
  or with ``Escape``. While a script runs, the window keeps refreshing and ``print`` output appears as it comes.
- The text of a script no longer touches the toolbar, and the bytecode viewer uses the code font.
- **Run** is now the main button of the toolbar, on the right. Indentation and comments are in a new **Edit** menu;
  auto-completion, syntax-error highlighting and the bytecode viewer in a new **View** menu.
- A status bar under the editor shows the cursor's line and column, and how the last run ended (*Finished in 0.42 s*,
  *Error at line 15*...); click it to go to the line of the error.
- When a run fails, the line of the error is marked in the margin and tinted, with the error message as its tooltip.
  The lines of the call-stack trace in the console are links to their line in the script.
- Quieter line numbers, with the current line's number highlighted, and more space between the numbers and the text.
- Call tips (the parameters of the function you call) and the auto-completion list now look like the other tooltips of
  the theme. The parameter you are typing is highlighted, and the highlight follows the cursor from one argument to the
  next.

**Publication figures**

- New **Export figure...** command in sound and annotation views (``Ctrl+Shift+E``) to make figures for articles and
  slides: waveform, spectrogram, pitch and intensity panels with labelled axes, annotation layers whose anchors can be
  drawn across the signal, formant tracks, a pitch contour over the spectrogram with its own axis, glottal pulses, and
  linear, logarithmic or semitone pitch scales. Figures are drawn at the size you choose, in greyscale or colour, with
  a live preview, and saved as PDF, SVG, PNG or TIFF files or copied to the clipboard. See :ref:`figure-export`.
- New ``export_figure()`` script function to make the same figures from scripts, for instance for a whole corpus.

**Plotting in scripts**

- New ``plot()`` script function, which draws the plots of the analysis view in scripts: every plot of the Explore tab
  (``plot("F1 ~ F2", ds, "formant", group = "vowel", ellipses = true)``), and the effects and diagnostic plots of a
  model fitted with ``fit()`` (``plot(m, ds, term = "time", by = "vowel")``). It works as ``fit()`` does: a formula, a
  data table, a kind and options, which have the names of the choices of the tabs and are checked strictly. The
  ``Plot`` it returns is shown with ``view()``, in an analysis view where it can be explored further, written to a PDF,
  SVG, PNG or TIFF file with ``export_figure()``, and its numbers (the summary table of the Explore tab, the predictions
  of an effects plot) are in its ``summary`` field. See :ref:`plotting`.
- **Copy as script**, in the **Save as** menu of the Explore, Effects and Diagnostics tabs, gives the script that draws
  the plot on screen.
- New ``create_dataset()`` script function, which makes a dataset of columns computed in a script, for instance to plot
  them.
- Saving a project no longer fails with *Cannot save a file with an empty path* when it holds datasets made by a
  script (results of ``predict()`` or ``filter()``), which exist in memory only. They are not saved with the project:
  write them with ``to_csv()`` to keep them.

**Scripting**

- Named arguments to built-in functions work again, as in 0.9: they are collected into a ``Table`` passed as the
  function's last argument, so ``get_pitch(snd, 1, 0.5, min_pitch = 80)`` is the same as
  ``get_pitch(snd, 1, 0.5, { "min_pitch": 80 })``. Since the new scripting engine of 0.9.8, such calls raised an error.
- New ``move_layer`` script function, which moves a layer of an annotation to another position.
- New ``merge_layers`` script function, which merges two layers of an annotation into a new layer.
- Scripts run from the command line (``phonometrica script.phon``) can use the analysis functions that take their
  default parameters from the preferences, such as ``get_intensity``, ``get_formants`` and ``get_pitch``: they used
  to crash Phonometrica. The preferences are read but never written in this mode.

0.9.12 (02/12/2026)
~~~~~~~~~~~~~~~~~~~

**Generalized additive models (GAMs)**

- Gaussian GAMs can now model **autocorrelated residuals** (AR(1)), as R's ``mgcv::bam()`` does, which is needed for trajectories such as formants or f0 measured every few milliseconds. ρ can be fixed or estimated by Phonometrica. Each trajectory is a series: series are identified by a column, by a column marking the first row of each series, or, in a long-format concordance, by the matches themselves. The settings are in the new **AR(1) residuals** panel under the formula bar, or in the ``rho``, ``series``, ``ar_start`` and ``time`` options of ``fit()``. A new **Residual ACF** plot in the Diagnostics tab helps choose ρ and check the fit, and **Export to R** writes the corresponding ``bam()`` call. See :ref:`ar1-residuals`.
- New **tensor product smooths** ``te(x, z)``, which model a smooth function of two or more numeric variables at once, such as an interaction between time and duration in a formant trajectory. They are the same as R's ``mgcv::te(..., bs = "cr")``, with one smoothing parameter per variable, so that variables measured in different units need no rescaling. ``k`` can be set for all variables (``k=6``) or for each one (``k=c(8, 5)``; 5 by default), and ``by=`` gives one surface per level of a factor. See :ref:`tensor-smooths`.
- New **tensor product interactions** ``ti(x, z)``, which leave out the main effects of their variables, as mgcv's ``ti()``. With ``s(x) + s(z) + ti(x, z)``, the main effects and the interaction are separate terms with their own tests in the summary, so you can ask whether the two variables interact. Three-way decompositions (``ti(x, y, z)`` alongside the two-way terms) work too.
- ``te()`` and ``ti()`` terms work everywhere smooth terms do: predictions, Bayesian GAMs, saved analyses and **Export to R**. A formula that repeats part of a ``te()`` term, such as ``s(x) + te(x, z)``, is now refused with an explanation, since the two terms would overlap.
- The **Effects** tab can now show a **surface**: choose a second numeric predictor in the new **Second axis** option to see the prediction over both variables as a colour map with contour lines, with the observed data as dots so that you can see where the surface extrapolates. With **By**, there is one panel per level, all on the same colour scale. Models with a ``te()`` or ``ti()`` term open on their surface. See :ref:`effects-gam`.
- In the variable list, **Add as smooth** now also offers ``te()`` and ``ti()`` terms with a second variable, each with an optional by-variable. Terms that the new one would overlap with are removed from the formula.
- **By-factor smooths** added from the variable list now also add the factor itself as a fixed effect when the formula lacks it. By-factor smooths are centred, so the factor is needed to give each level its own mean.
- GAMs now select their smoothness more accurately when a smooth is close to a straight line, by solving the model as mgcv does rather than through equations that lose precision in this case. Results only change for such smooths: their smoothing parameter can move along the range where it no longer matters (EDF ≈ 1), and in models with several smooths the selection can land on a slightly better optimum.
- In scripts, ``smooth_log_lambda`` lists one smoothing parameter per variable of a ``te()`` or ``ti()`` term, and ``smoothing_score`` now also reports the REML criterion of non-Gaussian GAMs.
- **Bayesian GAMs** no longer fix the smoothing parameters at their REML estimates: each smooth has a standard deviation, with a prior, and the results are averaged over its posterior, as for the variance components of a mixed model. Credible intervals, the bands of the **Effects** tab and predictions now include the uncertainty about how wiggly each smooth is. The standard deviation of each smooth is reported with the hyperparameters (``sd(s(x))``), with its credible interval, as are the residual SD and the dispersion parameters; a random-effect smooth ``s(g, bs=re)`` is reported as ``sd(Intercept|g)``. The prior is the one set for variance components. Compared with Stan sampling exactly the same model, posterior means agree to within a tenth of a posterior standard deviation and standard deviations to within 5%. See :ref:`bayesian-smooths`.
- Bayesian negative binomial, beta and Student *t* GAMs now use the priors on the fixed effects and on their dispersion parameters, which were ignored for these three families.
- Bayesian **binomial GAMs** use a tighter default prior for the standard deviation of their smooths, PC(2.5, 0.05), instead of one scaled from the data (about PC(14, 0.05) for a binary response, which constrained almost nothing and gave very wide bands on small samples). On small binary samples, the results are also corrected for the non-Gaussian shape of the posterior. See :ref:`bayesian-smooths`.
- New **difference smooths**, the model of the GAM tutorials for phoneticians: with ``F2 ~ vowel + s(time) +
  s(time, by=vowel)``, ``s(time)`` is the curve of the reference level of ``vowel`` and ``s(time):vowel[i-a]`` the
  difference between the curve of level *i* and that of the reference level *a*, with its own test. It is mgcv's model
  with an ordered factor; the summary, the coefficient names and the plots label these terms as differences,
  predictions and marginal means give every level its curve, and **Export to R** writes the ordered factor. A second
  ``by``-factor smooth of the same variable is a set of difference smooths too, as in Wieling's (2018)
  ``Lang + ENTenth + s(Time, by=Lang) + s(Time, by=ENTenth)``. See :ref:`the manual <difference-smooths>`.
- New **random smooths**, ``s(time, speaker, bs=fs)``: a curve of *time* for each speaker, shrunk as a random effect,
  with three variance components (the wiggliness of the curves, and a random intercept and slope). They are mgcv's
  factor-smooth interaction on the cubic regression spline basis (``bs = "fs", xt = "cr"``), which the GAM tutorials
  for phoneticians use for speakers and words: Sóskuthy (2021) shows that without them the tests of the smooths that
  compare groups of trajectories have type I error rates far above 5 %. mgcv's spelling is accepted (``bs="fs"``,
  the variables in either order, ``xt="cr"``, ``m=``, which has no effect on this basis, with a note), as are ``by``
  factors and random reference/difference smooths (``s(time, speaker, bs=fs) + s(time, speaker, by=vowel,
  bs=fs)``). Predictions include the speaker's curve unless ``re_smooths = "none"``; marginal means leave it out;
  the scaled residuals redraw it; the **Effects** tab shows the curves of chosen speakers under **Random**; saved
  analyses, **Export to R**, AR(1) residuals, every family and Bayesian GAMs support them. At the same smoothing
  parameters the fit is mgcv's to rounding. See :ref:`the manual <random-smooths>`.
- GAMs with **random smooths fit much faster**. The smoothing parameters are refined by Newton's method on the
  derivatives of the criterion (REML, GCV or UBRE), as ``mgcv`` does, within a search that still explores the whole
  range of every smoothing parameter, and the computations use the structure of random smooths and random effects
  (each observation involves the coefficients of one speaker only). The results are those of the previous search,
  to its precision: the criterion reached is the same or lower on every model tested, including small and noisy
  data, and the smoothing parameters differ only in their last digits or along directions where the criterion is
  flat. A Gaussian model with random smooths of the size of Wieling's (2018) final model (31,000 observations,
  1,240 coefficients, 16 smoothing parameters) now takes about a minute and a half instead of 25 minutes, and half
  the memory; a binomial model with random smooths for 20 speakers about 15 seconds instead of 2 minutes. Other
  models are as fast as before or faster.
- New **numeric by-variables** on splines, ``s(x, by=z)``: the term *z*·*f*\ (*x*), mgcv's varying-coefficient
  term, not centred. With *z* coded 0/1 it is the **binary difference smooth** of the GAM tutorials
  (``s(Time) + s(Time, by=IsTenth)``), which carries the difference between two groups in height and in shape. See
  :ref:`the manual <numeric-by>`.
- Fixed: GAMs whose smooth terms overlap, such as ``y ~ x + s(x)`` or ``y ~ g + s(x) + s(x, by=g)`` before difference
  smooths, were fitted without a warning and returned meaningless numbers (effective degrees of freedom of
  :math:`10^{13}`, standard errors a thousand times too small, "converged"). Such formulas are now refused before the
  fit, with a message that names the terms and says what to write.
- Fixed: a **Student-t GAM** was not the same model in every unit of the response: its smoothing parameters were
  searched for within fixed limits that a response in large units fell outside of, so that a spectral moment in Hz, or
  formants with a speaker smooth, could be oversmoothed without a warning (with ``s(speaker, bs=re)`` and speakers
  differing by 700 Hz, the speaker smooth was already shrunk in Hz). The fit is now made on a rescaled response and
  carried back: the same effective degrees of freedom and :math:`\nu` in every unit, :math:`\sigma` proportional to
  the unit, as mgcv's ``scat()``.
- Fixed: binomial and Poisson GAMs whose response is **separated** by the predictors, **constant**, or **all zero**
  were reported as converged, with coefficients of :math:`\pm 25` to :math:`\pm 270` and standard errors in the
  thousands. As without smooths, a constant binary response and counts that are all zero are now refused, a separated
  response gets the warning "the data are separated" and the model is marked as not well identified; a Gaussian or
  Student-*t* GAM with a constant response is refused too.
- The documentation and the source code now credit R's **mgcv**, by Simon N. Wood (GPL-2 or later), in full: the
  acknowledgements list every part of the GAM implementation that follows it, and the manual asks you to cite Wood
  (2017) when you report GAM results.
- A smoothing parameter that stops on the lower bound of its search while the criterion still decreases and the fit
  would still change is now reported with a warning (the search was cut short; a smooth that is already at its
  unpenalized fit, as with a response with almost no noise, is not), and a random-effect smooth whose variance is
  estimated as zero with a note, as for the boundary fits of mixed models.

**Exploratory data analysis**

- The **Boxplot** plot type can now show a single numeric variable, such as a duration, without a categorical X: select the variable in X or in Y and leave the other one empty. **Group** splits the box into side-by-side boxes and **Facet** into panels, and the summary table gives the variable's statistics.
- Boxplots can mark the **mean** of each box with a red diamond (**Means** option).
- Columns that contain only 0s and 1s are now accepted as categorical variables by the plot types that need one: the X of a bar chart, a boxplot or a proportion plot, and both variables of a heatmap. **Auto** still treats them as numeric.

**Intensity**

- Improved intensity tracking: intensity is now computed as in Praat's ``To Intensity...``, and gives the same values to within 0.01 dB.

**Queries**

- Search constraints can now be **inserted, duplicated, moved and removed** anywhere in a complex query, from the ``⋮`` menu of each constraint, by dragging its handle, or with the keyboard (``Alt+Up``/``Alt+Down``, ``Alt+Insert``, ``Alt+Delete``). Relations and the reference constraint follow the constraints they belong to. See :ref:`complex-queries`.
- New **overlaps with** relation, which matches events that share a stretch of time, even if either one extends beyond the other.

**Concordances**

- The targets and their left and right contexts are shown in a monospaced font that covers the IPA (Noto Sans Mono,
  included with Phonometrica), so that contexts of a given number of characters line up from one row to the next.
- The new **Import columns** button adds columns from a CSV file to a concordance (see :ref:`import-columns`). The file's lines can be matched with the concordance's rows in three ways: **by ID**, through a column of unique identifiers present in both; **by line**, in order; or **by key lookup**, where each row looks up a value such as its word in the file, so that properties from a lexicon (frequency, neighborhood density, etc.) can be added to every occurrence of each word. The dialog previews the file, guesses its separator, lets you choose and rename the columns to import, and tells you how many rows were matched before importing. Missing values can be left empty, set to ``nan`` or to a value of your choice, or reported as an error.

**Annotation views**

- Annotation labels and the IPA panel now use a font suited to phonetic transcriptions (Charis SIL, Doulos SIL or Gentium when installed), so that combining diacritics such as the nasal tilde are displayed correctly.

**Speech**

- **Find silences** can now use a neural speech detector (Silero VAD, shipped with Phonometrica), which is the new default and usually needs no tuning. The intensity method is still available for heavily processed recordings, and its default minimum pause is now 0.20 s. Both dialogs share the same settings, including the speech and silence labels. See :ref:`pause-detection`.
- New **Fill intervals from text** command (``Manage layers`` menu of the annotation editor), which fills a layer with the lines of a text file and previews the alignment before filling. Find silences can also fill the speech intervals directly. See :ref:`fill-intervals`.
- **Transcribe audio** can detect pauses: silences are skipped, the transcription can be split at pauses (one word per interval for a word list), and a speech/silence layer can be added. See :ref:`transcribe-pauses`.
- Transcription uses whisper.cpp 1.9.6, which is about 1.5 times faster.
- Help buttons in these dialogs open the relevant section of the documentation.

**Fixes**

- The intensity track was drawn 16 ms too early when the view started at the beginning of the file, and drifted with time in files sampled at 22.05 kHz or 11.025 kHz (about 23 ms over 10 s), because the step between measurements was rounded to a whole number of samples.
- Adding a term from the variable list of an analysis to a formula ending in ``+`` (e.g. ``y ~ vowel +``) produced ``+ +``.
- Undoing the addition of a column to a concordance (e.g. a metric column or a recoded column) could move filter rules to the wrong column.
- The **dominates** relation also matched events that only touched the dominating event or extended beyond its boundaries, and missed points lying exactly on its right boundary.
- In the concordance of a complex query, choosing any target but the first one to view, play or bookmark a match, or to open it in Praat, used the previous target instead. The concordance now also starts on the query's reference constraint rather than on the first target.
- Saving a project no longer resets the folders expanded or collapsed in the file manager, and clearing the file manager's search filter restores the previous view.
- Development versions are now notified when the release they lead up to is published.
- Annotations created by Find silences or Transcribe audio were not added to the project when saved. The save dialog now also suggests the sound's name and folder.
- Transcription layers now cover the whole sound, without gaps between intervals.

0.9.11 (23/11/2026)
~~~~~~~~~~~~~~~~~~~

**Generalized additive models (GAMs)**

- Smooth terms now match R's **mgcv**: ``s(x)`` builds exactly the same spline and penalty as mgcv's ``s(x, bs = "cr")``, and smoothing parameters are on the same scale, so the two programs' results can be compared directly. The validation suite now checks GAMs of every family against mgcv, and the documentation no longer describes them as a preview.
- **Poisson and binomial GAMs** choose their smoothness as mgcv does, with a separate smoothing parameter for each smooth term. They were often too smooth before.
- **REML** can now be used to select the smoothness of any GAM, from the **Method** option in the Analysis view's fitting options or with ``{"fit_method": "REML"}`` in scripts.
- **Significance tests of smooth terms** now give the same statistics and *p*-values as mgcv's ``summary.gam`` (Wood's 2013 tests for splines and random-effect smooths).
- **By-factor smooths** (``s(x, by=group)``) and **random-effect smooths** (``bs=re``) can now be used with ``predict()`` and plotted in the **Effects** tab, with one curve per level. A new ``re_smooths`` option of ``predict()`` chooses which random-effect smooths to include.
- **Export to R** now handles GAMs: it writes an ``mgcv::gam()`` script that refits the model and prints both sets of estimates side by side.
- **Negative binomial, beta and Student t GAMs** now fit the right model: their extra parameter (θ, φ, or σ and ν) is estimated together with the smooths, as in mgcv. It used to be fixed, and beta and Student t GAMs did not use their own likelihood.
- Random slopes written as ``s(group, by=x, bs=re)`` no longer force the slopes to average zero, as in mgcv.
- Predictions beyond the range of the data continue the curve as a straight line instead of leveling off.
- The model summary states how the smoothness was selected (GCV, UBRE or REML), and the table of smooth terms shows χ² rather than *F* for non-Gaussian models.

**Bayesian models**

- Bayesian GAMs with more than one parametric term reported wrong posterior standard deviations, and binomial GAMs could collapse to an extreme intercept. Both are fixed, and Bayesian GAMs now select their smoothness by REML.
- In Bayesian Student t models, the credible interval for ν now reflects the skewness of its posterior and agrees much more closely with Stan when the data are close to Gaussian.

**Fixes**

- AIC and BIC of Gaussian GAMs were 2 units too low (the residual variance was not counted as a parameter).

0.9.10 (21/11/2026)
~~~~~~~~~~~~~~~~~~~

**Formant measurement**

- Automatic formant measurement now uses **Fast Track**, a reimplementation of Santiago Barreda's method (Barreda 2021). Each match is analysed at a range of maximum frequencies; the analysis whose formant tracks are best captured by smooth curves wins, and formants are read from those curves (or, optionally, measured with the winning setting). See :ref:`automatic parameter selection <automatic-formants>`.
- Fast Track replaces **Weenink's method** and the method labelled **Optimal**, which are no longer offered for new queries. Queries saved with either still run with the method they were saved with.
- The range of maximum frequencies now **defaults to 5000–7000 Hz**, and the editor offers Barreda's recommended ranges by speaker height. A range can also be set for each level of a property, such as sex or speaker. A new note in the documentation explains how to choose the range: a wider range is not safer.
- After a query, Phonometrica lists the files in which **many matches got the lowest or highest maximum frequency** of the range, a sign that the range does not suit the speaker.

**Acoustic queries**

- Formant, pitch, intensity and spectral moments queries can now measure **at a fixed step** (*Every (ms)*, 5 ms by default) in addition to the midpoint and n points. The points are centred in each event, so their number depends on the event's duration; the results are always shown in long format, with the position of each point in the event and, optionally, its absolute time. See :ref:`measurement-points`.

**Concordances and datasets**

- **Column names must now be unique.** Renaming, adding (recode, transform, vowel normalization, coding protocols, scripts), duplicating and merging columns are refused with an error when they would create a second column with the same name. For instance, a coding protocol with a field named *Left context* can no longer be applied to a concordance that shows the left context; the fields of the PFC schwa protocol have been renamed *Left* and *Right* accordingly. A CSV file whose header repeats a column name cannot be opened as a dataset.
- Concordances only show columns for the **properties that their files actually use**, instead of one column per property in the project. The columns follow changes to the files' properties and to the matches, and the same columns are exported.
- **Duplicating a dataset column** now asks for the name of the copy.

**Sound and annotation views**

- New **Move cursor to nearest zero crossing** button (``Ctrl+0``), which moves the cursor, or both edges of the selection, to the nearest point where the waveform crosses zero. Combined with the dashed cursor line shown on annotation layers, it lets you place boundaries exactly at zero crossings.

**Analysis**

- The summary table below exploratory plots now follows the plot's **Facet** and **Group** variables, with one row per panel and group (each box of a box plot, each overlaid histogram, each scatter group...). The box plot summary also reports the **quartiles** (Q1 and Q3).
- Export frequentist analyses to R.

**Fixes**

- **Opening a match in Praat** failed with *No Sound #-1 selected*: the script sent to Praat opened the recording as a LongSound but then looked for a Sound.
- In the long format of a concordance, **Delete row(s)** and **Create subset** acted on the wrong matches.
- Improved compatibility with older versions of macOS.
- Improved accuracy of Student-t regression for complex mixed effects models
- Fixed a crash when trying to open a file whose path contains corrupted accented characters.

0.9.9 (16/11/2026)
~~~~~~~~~~~~~~~~~~

**Fixes**

- Playback now works with **Bluetooth headphones** and other output devices: Phonometrica negotiates a sample rate the device accepts instead of assuming one, and reports an error if none is available.
- Moving an anchor on an **instant layer** no longer turns the instant into an interval.
- Selecting a sound file that is **missing or unreadable** no longer crashes the application; it is reported instead.
- The spectrogram frequency range now **defaults to 5000 Hz**, and pitch tracking now **defaults to the Praat algorithm**.
- In concordance views, opening a match in split view keeps **at most two panes**: the annotation on the right is updated in place instead of adding more panes.
- CSV export of a concordance now lets you **choose the field separator** (comma, semicolon or tab), so a comma inside an annotation no longer spills into the neighbouring context column.

**Interface**

- The file manager now has **Expand all / Collapse all** buttons, and *Collapse all* folds the whole tree rather than only the top level.
- Property value lists in the query editors **widen to fit the longest value**, with the full value shown on hover.


0.9.8 (09/09/2026)
~~~~~~~~~~~~~~~~~~

**Changes/new features**

- **Phonometrica's scripting engine has been rewritten from the ground up, and the language has changed.** This is by far the largest change in this release, and it is a **breaking** one: scripts written for earlier versions may not run unmodified.
- **Queries now run on several threads.** Both the text scan and the acoustic measurement of matches are distributed over a pool of worker threads. Parallel execution is on by default. The thread count and the number of files below which a query stays serial live in the ``query`` settings category; they are not exposed in the Preferences dialog in this release.
- The query editors now share a **single progress dialog with two progress bars**, one for reading files and one for the work done on them.
- **Phonometrica can check for a new version**, on startup and on demand from **Help ▸ Check for Updates...**. The automatic check can be disabled in **Preferences**.

**Fixes**

- **Pitch measurements were read 5 ms too early.** ``Sound::get_pitch`` interpolates the pitch contour returned by the tracker to obtain a value at the requested time; the index arithmetic was off by one, so it evaluated the contour half an analysis frame before the requested time (a full frame for time points near the start or end of a file). Because it is a shift in time rather than a scaling, the size of the correction depends on how fast F0 is moving: measurements on steady pitch move by a fraction of a hertz, while measurements taken during a rapid rise or fall move by a few hertz, in the direction of the movement. Verified against a synthetic F0 sweep, where the corrected code now recovers the true value exactly for the default Praat tracker. **Pitch values will differ slightly from previous releases**; measurements on moving pitch are the ones that change appreciably.
- The same arithmetic read outside the pitch contour for time points at the very start or end of a file, which aborted debug builds and read unallocated memory in release builds.
- **Preferences could be silently reset.** The settings file was read by executing it as a script, so a preference whose value contained a brace — ``last_directory`` is whatever directory you last opened a file from — was either altered silently or made the whole file unparsable, at which point every preference reverted to its default without a word. Settings are now parsed as data, and nothing in the file is executed.


0.9.7 (30/05/2026)
~~~~~~~~~~~~~~~~~~

**Queries**

- New **Within event** context option in all query editors: extracts the text to the left and right of the match inside the matched interval/instant only, without spanning neighbouring events.
- Numeric **property filters** now support half-open ranges (``a ≤ x < b`` and ``a < x ≤ b``), in addition to the existing closed and open ranges.
- Constraints that select an annotation layer **by name** now match every layer whose name matches the pattern (logical OR), rather than only the first.

**Fixes**

- Fixed a crash in multi-constraint queries when a constraint's target layer is selected by name and the file has no matching layer.


0.9.6 (21/05/2026)
~~~~~~~~~~~~~~~~~~

**Acoustic queries**

- **Per-property parameter overrides** for formant, pitch, and voice quality queries. Each editor now has an inline disclosure panel: choose a metadata property (typically *Gender*, but any property works) and the query looks up that property on every annotation, applying the parameters you assign to each level instead of the global settings. For **formant queries** the override is the frequency ceiling in manual mode, or the search-range bounds in automatic (Weenink) mode; for **pitch queries** it is the pitch range (minimum/maximum F0); for **voice quality queries** it is the F0 range. While the panel is expanded, the corresponding global fields are disabled to make clear that the per-level table is in control. Files whose property value is missing or matches no row in the table silently fall back to the global defaults, and ``execute()`` prints a single warning at the start of measurement listing the uncovered levels. When an override is active, the concordance carries trailing per-match columns recording the parameters actually used — a *Max freq* column for manual formant queries, *Min pitch* / *Max pitch* columns for pitch queries — so the provenance of every measurement stays visible in the exported table. This replaces the previous practice of running a separate query per gender and merging the concordances by hand.

**Pitch tracking and voice quality**

- **Praat raw autocorrelation is now the default pitch algorithm**, replacing REAPER as the default in the pitch settings dialog, the pitch query editor, and new project defaults. REAPER, RAPT, SWIPE and Harvest are still selectable as non-default pitch algorithms. The default voicing threshold changes from ``0.9`` (REAPER) to ``0.45`` (Praat); existing saved settings, queries, and project files carrying ``method = reaper`` continue to work and use REAPER, only the default for new state changes.
- **Voice quality analysis now uses Praat-derived pulses**, replacing the previous REAPER-based pulse detector. Pulses are produced from the Praat-style pitch contour using the same algorithm as Praat's ``Sound & Pitch: To PointProcess (cc)``: each voiced run is walked forward at intervals of the local period (1/F0) and each predicted pulse time is snapped to the nearest local signal extremum within a quarter-period window. The pitch tracker is run only once per voice report or voice quality query, and the same voicing decisions drive pulse derivation, jitter, shimmer, voicing fraction, mean F0, and HNR — there is no longer any possibility of disagreement between the algorithm that produces pulses and the one that produces voicing/HNR. Reported numbers will shift slightly from previous releases and now match Praat's *Voice report* on the same recording.
- **Short selections no longer produce 0 pulses / NaN measures.** The voice report and voice quality query automatically pad the analysis window around the selected interval so the pitch tracker has enough Viterbi neighbourhood to commit to its voicing decisions on intervals shorter than the analysis window (≲ 50 ms). Reported measures are still restricted to the original selection.

**Scripting**

- **Reference classes are now declared** ``ref class T`` instead of ``class ref T``, for consistency with the rest of the grammar (the ``ref`` modifier now precedes the keyword it qualifies, as elsewhere in the language). This is a breaking change: existing scripts that declare reference classes with the old ``class ref T`` form must be updated.
- **Runtime errors and warnings raised during script or console execution are now reported in the console**, rendered in red, with the console tab raised automatically so failures are not missed when output is directed elsewhere.

**General**

- Save buttons in the formant, pitch, intensity, spectral-moments, voice-quality, protocol, and text query editors are now always enabled, rather than being disabled until the query is considered complete.

**macOS**

- Fixed the layout of the analysis view's exploratory-data-analysis tab: the *Add to data…* button no longer has its label elided, and the variable combo boxes no longer inflate the tab's minimum width past what a 15" screen can grant.


0.9.5 (18/05/2026)
~~~~~~~~~~~~~~~~~~

**Sound and annotation views**

- **Mouse-wheel navigation** now follows the convention used by recent versions of Praat and wavesurfer.js: a plain scroll over the waveform, spectrogram, pitch track, intensity track, or annotation layers pans the visible window left (scroll up) or right (scroll down). Zooming has been remapped to ``Ctrl+Scroll`` (``Cmd+Scroll`` on macOS), which still zooms around the time under the cursor. The wave bar's pan-on-scroll behaviour is unchanged.
- **Annotation file operations** in the file manager context menu: *Duplicate*, *Extract layers...*, *Extract slice...*, *Merge annotations...*, and *Concatenate annotations...*. Each produces a new file on disk and adds it to the project, inheriting properties, description, and (where preserved) sound binding from the source(s). Merge requires matching durations within 1 ms; concatenate accepts per-source explicit durations for unbound inputs. The new annotation keeps the source's format by default (native ``.phon-annot`` or Praat TextGrid), with a selector when sources disagree.
- **Sound file operations**: *Extract slice...* (single sound or as the sound side of an annotation slice) and *Concatenate sounds...*. Concatenation is strict-mode (matching sample rate and channel count); resample-on-concatenate is planned. Output format (WAV, AIFF, FLAC, OGG) is selectable.
- *Extract slice...* on a bound annotation offers three modes — annotation only, sound only, or both; the *both* mode binds the new annotation to the new sound automatically.

**Acoustic queries**

- **Voice quality query** (``Analysis > Measure voice quality...``): batch-mode equivalent of the interactive *Voice report* (``F9`` in the sound view). Runs a text search and then computes jitter, shimmer, HNR, voicing fraction and pulse-summary measures on each matched interval. The dialog exposes the F0 range and a 15-checkbox grid for selecting which measures appear as concordance columns, with *Select essentials* (pulses, voicing, mean F0, jitter local, shimmer local, HNR) and *Select all* presets. Measurements are stored in display units (ms, %, µs, dB, Hz, integer pulses) so CSV exports are immediately readable. Voice quality is whole-interval only — there is no midpoint or n-point option — and instant targets are skipped with a single summary warning. Headers mirror Praat's naming.

**Scripting**

- **List comprehensions** for building lists in expression form: ``[expr foreach var in coll]``, with optional ``if cond`` filter and ``if cond else other_expr`` conditional clauses. The two-variable form ``foreach k, v in coll`` supports tables and indexed iteration over lists. Lowered directly to a foreach-shaped loop over a hidden accumulator (no closure overhead).
- New globals matching the GUI operations: ``duplicate_annotation``, ``extract_layers``, ``merge_annotations``, ``extract_annotation_slice`` (two overloads), ``concatenate_annotations`` (two overloads), ``extract_sound_slice``, ``concatenate_sounds``. All return a fresh handle to a file written on disk; the caller decides whether to import it into the project.
- improved scripting editor: better error reporting, go to definition, auto-complete and call tips for locally defined symbols


0.9.4 (14/05/2026)
~~~~~~~~~~~~~~~~~~

**General**

- New **Fitting options** popup (gear icon next to the **Fit** button in the analysis view) gathers settings that apply to the next fit: default estimation type (frequentist / Bayesian), maximum optimizer iterations, and — for Gaussian linear mixed models — the choice between **ML** and **REML**.

**Statistical analysis**

- **Restricted maximum likelihood** is now available as an opt-in alternative to maximum likelihood for Gaussian linear mixed models.
- improvements to the statistical engine

**Exploratory data analysis**

- **Group** and **Facet** variables are now available across **all** EDA plot types (Histogram, Bar chart, Boxplot, Scatter, Formant chart). *Group* splits the data within each panel into colored subseries — overlaid translucent fills for histograms, dodged sub-bars for bar charts, side-by-side boxes for boxplots, and color (plus marker shape via *Style*) for scatter plots. *Facet* builds small multiples, one panel per level of a categorical variable; panels are laid out near-square with a four-column cap by default, overridable via the Customize dialog. Group and Facet combine freely.
- **Pool by** *(scatter and formant chart, with Group set)*: average X and Y values within each (group, pool) cell before plotting — for example, pool by speaker to obtain one point per speaker per vowel. This restores the pre-grouping behaviour of formant charts as an explicit, named option.
- **Style** *(scatter and formant chart, with Group set)*: encode a second categorical variable as marker shape (and confidence-ellipse line style), freeing colour to encode Group.
- New **Customize…** dialog for EDA plots gives access to the plot title, X / Y / legend titles, X and Y range overrides (with comma- or dot-decimal separators), and the per-row facet column count. Customizations persist across variable changes but reset automatically on plot-type change. A **Reset** button clears all customizations at once.
- The plot type can now be forced manually (Histogram / Bar chart / Boxplot / Scatter / Formant chart) instead of always being inferred from the selected variables, with an inline hint when the chosen variables don't fit the chosen plot type.

**Internal**

- New R-INLA-based validation suite (``test/statistics/bayesian/inla/``): four chapters of brinla reference fits (BLR / GLM / GLMM / GAM) with reference posteriors stored as JSON and matching ``.phon`` test scripts.
- New REML validation suite against ``lme4`` / ``glmmTMB`` reference fits.



0.9.3 (10/05/2026)
~~~~~~~~~~~~~~~~~~

**General**

- All plots in analysis views are now detachable into their own window.
- Save dialogs for analyses propose a default filename derived from the source data table.
- The user manual now opens in the system web browser instead of the embedded Qt help viewer; equation rendering in the documentation has been improved.

**Sound and annotation views**

- New audio recording capability (WAV PCM_16, unbounded duration), accessible from the main window.

**Statistical analysis**

- **Nested random effects** are now supported, in either of two equivalent forms: lme4-style slash sugar ``(1 | school/classroom)``, which expands at parse time to ``(1 | school) + (1 | classroom:school)``; and explicit bare-colon synthetic groups ``(1 | g1:g2)``, which build a grouping factor over the observed pairs of values. Slash sugar follows the lme4 convention with the inner factor on the left of the synthetic name; the bare-colon form preserves the order written. The right-click menu in the analysis view now offers an *Add as nested grouping factor in...* submenu listing existing grouping factors in the formula.
- **Predicted effects** for fixed-effects, mixed-effects, and Bayesian models. Mixed-effects predictions are available in both conditional and population-averaged forms.
- **Posterior predictive checks** for Bayesian models, with a residual-diagnostics tab using frequentist DHARMa-style p-values for cross-family consistency.
- **Refit model** action re-runs the fit with the current settings without reopening the analysis.
- Improved accuracy of frequentist Student-t (robust) regression: multi-start optimisation, exact-Hessian Laplace correction with Fisher-information fallback when the Hessian is non-positive-definite.
- Improved accuracy of Bayesian negative binomial models and of Bayesian robust regression in both fixed-only and mixed forms.
- Improved GAM accuracy. GAMs are now explicitly marked as **experimental** in the documentation pending further validation.
- Validation suites against ``glmmTMB`` (frequentist) and ``brms`` (Bayesian) reference fits for the negative binomial, Student-t, and Bayesian Gaussian families.
- EDA scatter plots: the *Regression line* option now stays available when a grouping variable is selected. With grouping, one OLS line is drawn per group, in the group's colour and clipped to that group's own x-range; it can be combined freely with the existing means and confidence ellipses.
- Clicking an observation in an EDA or residual-diagnostics plot opens the corresponding row in the source data table.

**Scripting**

- New ``get_script_path()`` builtin returning the absolute path of the currently-running script.
- Numeric literals can now be written in scientific notation (e.g. ``1.5e-3``).
- Syntactic sugar for named arguments: positional arguments are passed first, followed by ``key = value`` pairs that are collected into a single ``Table`` argument.
- Fixed compound assignment on ``Module`` fields (e.g. ``module.x += 1``).
- VM instruction format widened to 16-bit operands, raising the per-function limits on constants, locals, and arguments.

**Internal**

- Updated bundled r8brain resampler to the latest upstream version.



0.9.2 (04/05/2026)
~~~~~~~~~~~~~~~~~~

**General**

- Support for drag'n drop in a running instance
- Save dialogs propose the document's label as the default filename, falling back to ``untitled`` when no label has been set.

**Sound and annotation views**

- The mouse cursor is now tracked across linked sound plots while dragging an anchor on an annotation layer.

**Concordance views**

- The tab title now reliably shows the modified-state asterisk for all concordance edits — editing match text, editing the underlying annotation event, toggling the Wide/Long layout, and cell-level changes via undo/redo.
- Fixed a bug whereby filter rules could appear duplicated (sometimes many times over) after reopening a project, and where clearing a filter via the toolbar did not persist across reopens. Filter rules are now stored exclusively in the project file; existing concordance files with stale or duplicated rules are silently cleaned up the next time they are saved.
- Fixed row removal in concordances containing auxiliary columns.

**Statistical analysis**

- Improved accuracy and speed of binomial (logistic) regression, with further improvements to Bayesian logistic models that include random slopes.
- Improved accuracy of robust (Student-t) regression in both frequentist and Bayesian fits.
- Improved accuracy of Bayesian negative binomial models.
- Bayesian models now report a posterior summary for random-effect correlations.
- Random-slope terms can now contain interactions (e.g. ``(1 + x:y | g)``).
- Variables with parentheses in their names are now properly quoted in formulas; main effects and interactions are kept in shorthand form (e.g. ``x*y`` rather than ``x + y + x:y``) in formula summaries.
- Column-width formatting in model summary tables now adapts to the longest coefficient or hyperparameter name, so long names no longer push value columns out of alignment.

**Speech**

- Audio transcription no longer offers a translation option; transcription is performed in the source language only.

**Scripting**

- New ``try ... catch ... end`` block to catch errors to catch errors thrown by Phonometrica or by a user script with ``throw``.
- New Python-style triple-quoted string literals (``"""..."""`` and ``'''...'''``) for writing multi-line strings without manual concatenation. Line breaks and isolated occurrences of the delimiter are part of the content; the string is closed by three delimiter characters in a row. Escape sequences are processed as in single-line strings.
- Single-quoted and double-quoted strings now report a syntax error when a literal line break is encountered before the closing delimiter. The error message points to the triple-quoted form. This matches the behaviour of most mainstream scripting languages and is a one-time, intentional break in compatibility with previous versions.
- New ``get_column(datatable, name)`` to retrieve a column by name from a dataset or concordance, complementing the existing index-based form, as well as ``append(datatable, column, name)`` to add a column to a data table.
- Additional model-checking accessors exposed for analyses (fixed-effect inference, coefficient and hyperparameter names, hyperparameter posteriors, random-effects summaries).
- Documents (annotations, concordances, datasets, notes, scripts, sounds, spectra) are now explicitly non-clonable.


0.9.1 (24/04/2026)
~~~~~~~~~~~~~~~~~~~

This release features usability improvements and bug fixes.

**General**

- Settings dialogs for formants, pitch, intensity, and spectrograms are now non-modal: you can keep them open while interacting with the sound view and see parameter changes take effect immediately.
- macOS: fixed communication with Praat when launching files from the file manager, annotation views, and concordance views.
- macOS: toolbar separators in sound views are now drawn reliably, matching the appearance on other platforms.

**Sound and annotation views**

- Rewritten pitch-tracking algorithm (Praat backend) for improved accuracy and robustness across voice types, with additional parameters exposed in the pitch settings dialog.
- New keyboard shortcuts for acoustic measurements under the cursor or within a selection: ``F5`` / ``Shift+F5`` for FFT and FFT+LPC spectra; ``F6`` / ``Shift+F6`` for formants and mean formants; ``F7`` / ``Shift+F7`` for pitch and mean pitch; ``F8`` / ``Shift+F8`` for intensity and mean intensity.

**Concordance views**

- Base cells (match text and auxiliary columns) are now editable inline: double-click a cell, or use the column's context menu, to edit it in place. Edits participate in the undo/redo stack.
- New keyboard shortcuts in the concordance table: ``Space`` plays the selected match, ``Esc`` stops playback, and ``Ctrl+Return`` opens the match in its annotation.
- Protocol queries: split-field output (one column per protocol field in the concordance) is once again controlled by the coding protocol, matching the documented behaviour.
- Fixed a bug whereby imported concordance files were filed under the *Scripts* folder instead of *Concordances* in the project tree.
- Fixed serialization of ``NaN`` values in concordance and dataset files, which could prevent re-opening documents containing missing measurements.

**Bookmarks**

- Creating a bookmark from a concordance now opens a dedicated editor where you can set the bookmark's title and add free-form notes. The title is used as the label in the file manager.
- Bookmarks can now be created from annotation views: select an event on a focused layer and click the new bookmark button in the toolbar, or press ``Ctrl+B``. The selected event's text seeds the default title.
- Hovering over a bookmark in the file manager now displays a tooltip showing the file, the match (with KWIC context for concordance bookmarks, or the layer and time span for annotation-view bookmarks), and any notes you entered.

**Scripting**

- Fixed ``String::to_float()`` for a class of numeric strings that previously produced incorrect conversions or failed to parse.


0.9.0 (17/04/2026)
~~~~~~~~~~~~~~~~~~

This is a major release. Phonometrica has gained substantial new functionality for acoustic analysis, data exploration, and statistical modeling.

**General**

- New user interface based on Qt 6.
- Start view with quick-access buttons (Open Project, Add Files, New Annotation, Analyze Data, Documentation) and a recent projects list.
- Preferences dialog with three tabs (General, Measurement, Appearance): configure Praat path, default estimation method, query context settings, display precision, and monospaced font.
- IPA panel for inserting phonetic symbols into annotations and scripts.
- Output panel for script execution output, separate from the interactive console.
- Batch property editing: select multiple files in the file manager and edit their properties at once through the information panel, with a union property table showing coverage counts.
- File metadata (properties and descriptions) is now stored in the project file itself, instead of a separate SQLite database in the user's metadata folder, so that a project carries its metadata with it when it is copied or shared. Projects created with versions earlier than 0.9 cannot be opened.
- Context-sensitive help: each view has a Help button that links to the relevant documentation page.
- Research notes: create and edit rich-text notes (bold, italic, headings, lists) within your project, stored as HTML (``.phon-note``).
- Praat integration: configure the Praat path in preferences; "Open in Praat" from the file manager, annotation views, and concordance views; auto-detection of Praat on macOS and Windows.
- Bidirectional TextGrid ↔ native annotation conversion with property, description, and sound binding transfer.

**Sound visualization**

- Spectral slice (power spectrum): view the FFT and/or LPC spectral envelope at the cursor position; export to PNG, PDF, or SVG.
- Spectral moments: compute centre of gravity, spread, skewness, and kurtosis at the cursor position or within a selection.
- Plot export improvements: waveforms, spectrograms, pitch tracks, and other plots can be exported with Retina-quality rendering.

**Queries**

- New query relation types: *left alignment*, *right alignment*, *strict dominance*, *precedes*, and *follows*, in addition to the existing *alignment*, *dominance*, and *precedence*.
- **Formant queries**: extract formant measurements (F1–F5 and bandwidths) at the midpoint or as n-point averages; automatic formant selection using Weenink's method; on-the-fly ERB and Bark conversion.
- **Pitch queries**: extract pitch (F0) measurements using one of five algorithms (REAPER, Harvest, RAPT, SWIPE, Praat); semitone and ERB conversion.
- **Intensity queries**: extract intensity (dB) measurements at the midpoint or as n-point averages.
- **Spectral moments queries**: extract centre of gravity, spread, skewness, and kurtosis from the power spectrum; configurable window duration, window type, frequency range, and pre-emphasis.

**Concordance views**

- New concordance view with toolbar for playback, annotation viewing, bookmarking, editing, and CSV export.
- Set operations on concordances: union, intersection, and complement.
- Horizontal merge: add columns from another concordance or dataset.
- Column-level operations: rename, sort, recode (categorical), and transform (numeric).
- Filter bar: define filter rules on any column (text or numeric) with operators such as *equals*, *contains*, *matches regex*, *is one of*, comparison operators.
- Subset creation from filtered rows.
- Metric columns for outlier detection: z-score, modified z-score, Mahalanobis distance.
- Wide/long format toggle for n-point acoustic data.
- Scales menu for toggling ERB, Bark, and semitone columns.
- Vowel normalization: Lobanov, Nearey 1, Nearey 2, and Watt & Fabricius methods, accessible from concordance and dataset views.
- Target highlighting (bold red).
- Split view: option to open annotations beside the concordance.

**Dataset views**

- New dataset view for tabular data (CSV import).
- Same filtering, set operation, merge, recode, transform, and metric column features as concordance views.
- Column operations: rename, duplicate, move, delete.

**Statistical analysis**

- Analysis view: visual workspace for fitting, comparing, and diagnosing statistical models.
- Visual formula builder with right-click context menus on columns.
- Fixed-effects GLMs: Gaussian, binomial, Poisson, and negative binomial (NB2) regression.
- Beta regression (logit link) for proportion response variables.
- Student *t* regression (identity link) for robust estimation with heavy-tailed residuals; jointly estimates scale σ and degrees-of-freedom ν parameters.
- Mixed-effects models (LMM/GLMM): support for random intercepts and correlated random slopes; crossed random effects.
- Generalized additive models (GAM): support for penalized cubic regression splines, per-smooth GCV, by-variable smooths, EDF and F-statistics.
- Random intercepts and random slopes via ``s(group, bs=re)`` and ``s(group, by=x, bs=re)`` in GAMs.
- Model comparison: AIC/BIC table, pairwise likelihood ratio tests with automatic nestedness checking.
- Approximate Bayesian inference (INLA-style): data-dependent weakly informative priors, posterior summaries (mean, credible intervals, probability of direction), customizable priors.
- Bayesian model comparison: WAIC, PSIS-LOO-IC with Pareto *k* diagnostics, log Bayes factors.
- Estimated marginal means (EMMs) and pairwise contrasts with Holm/Bonferroni adjustment; emtrends mode for testing slopes across groups. Bayesian EMMs report credible intervals and probability of direction.
- Reference level setting for categorical variables.
- DHARMa-style simulation-based scaled residuals for all model families.
- Pseudo R² (Nakagawa & Schielzeth) for mixed-effects models.
- Diagnostic plots: residuals vs. fitted, Normal Q-Q, scaled residual plots with Kolmogorov–Smirnov, dispersion, and outlier tests.
- Exploratory data analysis (EDA): scatter plots, histograms with kernel density, grouped strip charts; confidence ellipses; formant chart mode (reversed axes); pooled means; regression lines; detachable plot window.
- Summary export to plain text, clipboard, and LaTeX.
- Analysis documents saved in XML format with full-precision coefficients.

**Column transformations**

- Transform dialog with real-time preview: apply mathematical formulas to create new numeric columns.
- Built-in phonetic scale functions: ``bark()``, ``erb()``, ``mel()``, ``st()``.
- Standard math functions: ``log()``, ``log10()``, ``log2()``, ``sqrt()``, ``abs()``, ``exp()``, ``pow()``, ``round()``, ``floor()``, ``ceil()``.

**Plugins**

- Plugin management from the GUI: install and uninstall plugins via the Plugins menu.
- Plugin actions appear as submenus in the Plugins menu.


0.8.0 (2020)
~~~~~~~~~~~~~

This is an internal development version that was not released publicly.

- new scripting engine
- faster hash table based on Robin Hood hashing
- save annotation in annotation view with ``Ctrl+S``


0.7.6 (18/05/2020)
~~~~~~~~~~~~~~~~~~~

- properties are now displayed in a table in the information panel
- better error reporting
- bug fixes

0.7.5 (09/11/2019)
~~~~~~~~~~~~~~~~~~~

- n-point average in formant analysis
- ability to remove rows in query views
- fix navigation with arrows in annotation views when some layers are hidden
- return empty label instead of crashing in formant analysis when intervals are misaligned
- ``get_selected_annotations()`` and ``get_selected_sounds()`` functions

0.7.4 (14/11/2019)
~~~~~~~~~~~~~~~~~~~

- robust sandwich variance estimator for Poisson regression
- fix project finalization when views are modified
- ``covrc()`` was renamed to ``cov()``
- ``Run script...`` is now in the ``Tools`` menu

0.7.3 (10/11/2019)
~~~~~~~~~~~~~~~~~~~

- ``poisson()`` function for Poisson regression
- negative numbers are now parsed correctly in ``String`` to ``Number`` conversion
- fix ``split()`` method in ``String`` type

0.7.2 (09/11/2019)
~~~~~~~~~~~~~~~~~~~

- ``lm()`` function for linear regression
- ``logit()`` function for logistic regression
- ``read_matrix()`` and ``write_matrix()`` functions to read/write a numeric array to/from a text file
- DFT now uses double precision
- ``slice()`` method to obtain a slice of an ``Array``

0.7.1 (07/11/2019)
~~~~~~~~~~~~~~~~~~~

- license is now GPL 3
- Gaussian window for spectrograms and LPC analysis
- improved LPC analysis
- experimental automatic formant selection using Weenink's method in formant queries

0.7.0 (05/11/2019)
~~~~~~~~~~~~~~~~~~~

- formant queries (``Analysis > Analyze formants...``)
- fix formant bandwidth estimation
- ``maximum bandwidth`` parameter in formant analysis
- fix path compression in project files

0.6.3 (02/11/2019)
~~~~~~~~~~~~~~~~~~~

- fix regression in ``report_formants()`` due to the new array indexing syntax
- documentation for the ``List`` type
- anchors are now only edited on the visible layers
- new statistical functions: ``covrc()`` (covariance) and ``corr()`` (Pearson's correlation coefficient)

0.6.2 (31/10/2019)
~~~~~~~~~~~~~~~~~~~

This release brings improvements to the scripting engine, statistical functions, and fixes a regression.

- new concatenation operator ``&``
- improved ``Array`` type
- the multiplication and division operators can now operate on two arrays, or on an array and a scalar value
- mathematical functions for numbers and arrays
- statistical functions: sum, mean, variance, standard deviation and hypothesis testing (chi-squared test, F-test, one-sample t-test, two sample independent t-test with or without equal variance)
- ``to_string()`` method for lists, arrays and objects
- comment/uncomment selection in script views
- bug fixes

0.6.1 (27/10/2019)
~~~~~~~~~~~~~~~~~~~

- improved LPC analysis
- scripting functions to convert between Hertz and bark, ERB units, mel and semitones (see :ref:`sound-type`). These functions accept a ``Number`` or an ``Array``.
- ``get_annotations()`` and ``get_sounds()`` now return a sorted list
- automatic indentation in script views

0.6.0 (25/10/2019)
~~~~~~~~~~~~~~~~~~~

This release brings more sound visualization and analysis options, as well as a number of enhancements and bug fixes.

- spectrogram in sound and annotation views
- LPC-based formant tracking
- waveform scaling using global, local or fixed magnitude
- intensity settings
- click on middle button (wheel) to zoom on the active selection
- user dialogs
- uninstall plugin (``Tools > uninstall plugin``)
- new resampler
- resample and/or convert sound to WAV, AIFF or FLAC
- Sound objects are now accessible from the scripting engine
- measure pitch, intensity and formants under the cursor
- show/hide layers in annotation views
- ``Export annotation(s) to plain text...`` (in ``File > Export``)
- updated documentation


0.5.2 (04/10/2019)
~~~~~~~~~~~~~~~~~~~

- new import dialog for metadata
- bug fixes


0.5.1 (29/09/2019)
~~~~~~~~~~~~~~~~~~~

-  new regular expression engine based on PCRE2
-  faster loading time for TextGrid annotations (~ 23%) thanks to the new regex engine


0.5.0 (27/09/2019)
~~~~~~~~~~~~~~~~~~~

-  new website at http://www.phonometrica-ling.org
-  create and edit annotations
-  scripting API to access the content of annotations
-  export metadata to CSV
-  bookmarks
-  fix initialization on Windows when the user's directory contains non-ASCII characters


0.4.1 (21/09/2019)
~~~~~~~~~~~~~~~~~~~

-  fix communication with Praat on Windows when the user's directory contains non-ASCII characters
-  better monospace font on Windows
-  improved preferences dialog


0.4.0 (20/09/2019)
~~~~~~~~~~~~~~~~~~~

This is the first functional version of Phonometrica. It brings the following features:

-  project management
-  native format for annotations based on annotation graphs
-  conversion between Praat TextGrids and Phonometrica annotations
-  typed properties (Boolean, numeric or textual)
-  query editor for single layer queries
-  query protocols
-  plugins


0.3.0 (30/08/2019)
~~~~~~~~~~~~~~~~~~~

-  initial implementation of annotation views


0.2.0 (17/03/2019)
~~~~~~~~~~~~~~~~~~~

-  project management, with support for metadata
-  script editor and scripting console
-  basic interaction with Praat
-  initial documentation
-  installers for Windows, macOS and Linux (Debian/Ubuntu)


0.1.0 (26/02/2019)
~~~~~~~~~~~~~~~~~~~

-  Scripting engine based on MuJS 1.0.5.


Phonometrica is partly based on Dolmen, developed and maintained by Julien Eychenne from 2010 to 2018. A python
proof-of-concept of Dolmen was sketched out in April/May 2010. Dolmen was a complete redesign of the PFC
platform (2006/2008), a concordancer implemented in Python and specifically written for the PFC project
(www.projet-pfc.net).
