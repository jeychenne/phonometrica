# =====================================================================
# statistics/bayesian/inla/_helpers.R
# =====================================================================
# Shared helpers for the INLA reference suite. Mirrors the role of
# bayesian/_helpers.R for the brms suite.
#
# Reference engine:
#   R-INLA with PC priors. Each per-chapter gen_reference_*.R script
#   fits its models with priors that match Phonometrica's default
#   priors (see resolve_default_priors in phon/analysis/fitting.cpp),
#   then serialises posterior summaries to a JSON reference.
#
# Why INLA as a second reference engine:
#   The brms suite tests Phon's (Laplace + grid integration) against
#   HMC truth. The INLA suite tests it against the canonical
#   Laplace-style approximation. Disagreements with INLA point to
#   implementation differences; agreement with INLA but disagreement
#   with brms points to Laplace-vs-MCMC fundamentals.
#
# Prior matching (see README.md for the full table; s = 2.5 sd(y) for an
# identity link, max(2.5, 2.5 sd(y_link)) otherwise):
#   * β: independent normals on C β (phon_prior_matrix): the intercept at
#     the means of the columns, N(link(mean(y)), s); every other
#     coefficient N(0, s / d), its numeric variables centred inside every
#     product column. INLA puts its priors on the coefficients of the
#     design it is given, so it is given Z = X C⁻¹ (whose coefficients are
#     C β), and the coefficients of X are read back as linear
#     combinations (fit_inla, extract_fixef_inla).
#   * RE SDs:      PC(scale, 0.05)
#   * Residual:    PC(scale, 0.05) (gaussian only)
#   * Student-t: INLA defaults on ALL controls (β priors + family
#     hypers). Anything narrower destabilises INLA's inner GMRF
#     optimiser. See inla_defaults() and the README carve-out.
#   * NB θ, Beta φ: INLA defaults on family hypers; β stays matched.
#     Tolerances on these specific posteriors are loosened.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(INLA)
    library(brinla)
})

# --------------------------------------------------------------------
# compute_link_stats — exact mirror of bayesian/_helpers.R helper.
# Replicates the link-scale statistics computed by Phonometrica's
# resolve_default_priors() in fitting.cpp.
# --------------------------------------------------------------------

compute_link_stats <- function(y, family) {
    y <- as.numeric(y)
    y <- y[is.finite(y)]
    stopifnot(length(y) >= 2)

    if (family %in% c("binomial", "beta")) {
        yc <- pmin(pmax(y, 0.001), 0.999)
        ly <- log(yc / (1 - yc))
        m <- min(max(mean(y), 0.001), 0.999)
        centre <- log(m / (1 - m))
    } else if (family %in% c("poisson", "negbin")) {
        ly <- log(y + 0.5)
        centre <- log(max(mean(y), 0.001))
    } else {
        # gaussian, student — identity link
        ly <- y
        centre <- mean(y)
    }
    list(mean = centre, sd = sd(ly))
}

phon_default_scale <- function(y, family) {
    s <- compute_link_stats(y, family)
    if (family %in% c("gaussian", "student")) 2.5 * s$sd else max(2.5, 2.5 * s$sd)
}

# phon_prior_matrix: the same function as in ../_helpers.R (see there).
phon_prior_matrix <- function(rhs, data) {
    mm <- model.matrix(rhs, data)
    labels <- attr(terms(rhs), "term.labels")
    asg <- attr(mm, "assign")
    cn <- colnames(mm)
    p <- ncol(mm)
    num <- vector("list", p); fac <- vector("list", p); d <- rep(1, p)
    sd_of <- function(v) {
        s <- sd(data[[v]])
        if (is.finite(s) && s > 0) s else 1
    }
    for (j in seq_len(p)) {
        num[[j]] <- character(0); fac[[j]] <- character(0)
        if (asg[j] == 0) next
        vars <- strsplit(labels[asg[j]], ":", fixed = TRUE)[[1]]
        pieces <- strsplit(cn[j], ":", fixed = TRUE)[[1]]
        stopifnot(length(pieces) == length(vars))
        isnum <- vapply(vars, function(v) is.numeric(data[[v]]), TRUE)
        num[[j]] <- sort(vars[isnum])
        fac[[j]] <- sort(pieces[!isnum])
        d[j] <- prod(vapply(vars[isnum], sd_of, 0))
    }
    C <- diag(p)
    icpt <- which(asg == 0)
    for (k in seq_len(p)) {
        if (asg[k] == 0) { C[k, ] <- colMeans(mm); next }
        for (j in seq_len(p)) {
            if (j == k || asg[j] == 0 || !identical(fac[[j]], fac[[k]])) next
            if (length(num[[j]]) <= length(num[[k]]) || !all(num[[k]] %in% num[[j]])) next
            C[k, j] <- prod(vapply(setdiff(num[[j]], num[[k]]), function(v) mean(data[[v]]), 0))
        }
    }
    list(names = cn, d = d, C = C, intercept = icpt, X = mm)
}

# --------------------------------------------------------------------
# phon_inla_priors — produce the INLA prior controls matching Phon's
# default priors. Returns a list with components:
#   $control.fixed   — prior on β (intercept + slopes)
#   $control.family  — prior on family-level hyper (residual SD via
#                      PC for gaussian/student; INLA default otherwise
#                      — see the dispersion-prior carve-out in README)
#   $pc.prec.scale   — the PC prior scale; caller uses this for
#                      f(g, hyper = pc_re_hyper(scale)) on any RE term
# --------------------------------------------------------------------

phon_inla_priors <- function(y, family) {
    s <- compute_link_stats(y, family)
    scale <- phon_default_scale(y, family)

    # The fixed-effect priors depend on the design: fit_inla builds them
    # (phon_fixed = TRUE).
    ctrl.fixed <- list()

    # PC prior on the family-level SD applies ONLY to gaussian. For
    # Student-t, INLA's PC prior on the t-scale precision combined
    # with weakly-informative β priors makes the inner GMRF Q matrix
    # numerically non-PD (assertion in tabulate-Qfunc.c). brinla's
    # own family="T" fit uses INLA defaults — we follow that idiom.
    # See the "Carve-out" section in README.md.
    if (family == "gaussian") {
        ctrl.family <- list(hyper = list(prec = list(
            prior = "pc.prec",
            param = c(scale, 0.05)
        )))
    } else {
        ctrl.family <- list()
    }

    list(
        control.fixed  = ctrl.fixed,
        control.family = ctrl.family,
        pc.prec.scale  = scale,
        phon_fixed     = TRUE,
        centre         = s$mean
    )
}

# --------------------------------------------------------------------
# phon_inla_fixed — the design and priors INLA is given for
# Phonometrica's default fixed-effect priors: the fixed part of the
# formula (the terms other than f()) gives X and C (phon_prior_matrix);
# INLA fits Z = X C⁻¹, whose coefficients are C β, with independent
# priors N(link(mean(y)), s) on the intercept and N(0, s / d_k) on the
# others; the coefficients of X are β = C⁻¹ (C β), one linear
# combination each.
# --------------------------------------------------------------------

phon_inla_fixed <- function(formula_obj, data, pri) {
    tt <- terms(formula_obj, specials = "f")
    labels <- attr(tt, "term.labels")
    is_f <- grepl("^f\\(", labels)
    stopifnot(attr(tt, "intercept") == 1)
    rhs <- if (any(!is_f)) reformulate(labels[!is_f]) else ~ 1
    pm <- phon_prior_matrix(rhs, data)
    p <- ncol(pm$X)
    Cinv <- solve(pm$C)
    Z <- pm$X %*% Cinv
    znames <- if (p > 1) sprintf("phon_z%d", seq_len(p - 1)) else character(0)
    data2 <- data
    for (k in seq_along(znames)) data2[[znames[k]]] <- Z[, k + 1]
    resp <- deparse(formula_obj[[2]])
    rhs_str <- paste(c("1", znames, labels[is_f]), collapse = " + ")
    f2 <- as.formula(paste(resp, "~", rhs_str), env = environment(formula_obj))
    prec <- list()
    for (k in seq_along(znames)) prec[[znames[k]]] <- (pm$d[k + 1] / pri$pc.prec.scale)^2
    ctrl <- list(mean.intercept = pri$centre, prec.intercept = 1 / pri$pc.prec.scale^2, mean = 0, prec = prec)
    raw <- sub("^\\(Intercept\\)$", "Intercept", pm$names)
    lc <- list()
    for (j in seq_len(p)) {
        w <- Cinv[j, ]
        args <- list()
        if (w[1] != 0) args[["(Intercept)"]] <- w[1]
        for (k in seq_along(znames)) if (w[k + 1] != 0) args[[znames[k]]] <- w[k + 1]
        one <- do.call(inla.make.lincomb, args)
        names(one) <- raw[j]
        lc <- c(lc, one)
    }
    list(formula = f2, data = data2, control.fixed = ctrl, lincomb = lc, names = raw)
}

# --------------------------------------------------------------------
# inla_defaults — return a `pri` object that asks fit_inla to use
# INLA's own defaults for everything. Used for families where any
# narrower configuration destabilises INLA's optimiser (Student-t on
# the current INLA `devel` build, confirmed via brinla/blr.R).
#
# The fit_inla helper drops empty control.* fields before calling
# inla(), so passing this is equivalent to the brinla idiom:
#     inla(formula, family = "T", data = ..., control.compute = ...)
#
# Trade-off: the β posteriors are no longer matched to Phon's
# auto-scaled defaults. For n in the dozens with weakly-informative
# priors on either side, posteriors are likelihood-dominated and the
# numerical disagreement is small (mean shift typically < 5% of the
# parameter scale). The corresponding test in test_blr.phon
# (tol_b3) already accommodates this.
# --------------------------------------------------------------------

inla_defaults <- function() {
    list(
        control.fixed  = list(),
        control.family = list(),
        pc.prec.scale  = NA_real_
    )
}

# --------------------------------------------------------------------
# pc_re_hyper — INLA hyper-spec for an f(g, ...) RE term with PC prior
# matching Phon's set_variance(p, "pc", scale, 0.05). Caller embeds
# this in the formula:
#     f(g, model = "iid", hyper = pc_re_hyper(scale))
# --------------------------------------------------------------------

pc_re_hyper <- function(scale) {
    list(prec = list(prior = "pc.prec", param = c(scale, 0.05)))
}

# --------------------------------------------------------------------
# fit_inla — wrap inla() with matched priors and the compute toggles
# we need for downstream extraction. Caller passes formula, data,
# family, and any extra args (e.g. offset, Ntrials).
#
# control.compute:
#   * dic, waic, cpo : extracted by extract_fit_inla
#   * return.marginals.predictor : disabled (we don't currently
#     compare fitted values; saves memory on n>1000 models)
# control.predictor:
#   * link = 1 ensures linear predictor is reported on the link scale
#     even when no NA rows are present (defensive, no effect on the fit)
# --------------------------------------------------------------------

fit_inla <- function(formula_obj, data, family, pri, ...) {
    extra <- list(...)
    raw_names <- NULL
    if (isTRUE(pri$phon_fixed)) {
        fx <- phon_inla_fixed(formula_obj, data, pri)
        formula_obj <- fx$formula
        data <- fx$data
        pri$control.fixed <- fx$control.fixed
        extra$lincomb <- fx$lincomb
        raw_names <- fx$names
    }
    base_args <- list(
        formula        = formula_obj,
        data           = data,
        family         = family,
        control.compute = list(dic = TRUE, waic = TRUE, cpo = TRUE,
                               return.marginals = TRUE)
    )
    # Force inla.mode = "classic" for Student-t. INLA's current default
    # "compact" mode (and the "experimental" alternative) both crash
    # on family="T" via a Q-matrix non-PD assertion in the inner GMRF
    # init (tabulate-Qfunc.c:121). Bisected with bayesian/inla/probe_b3.R
    # on INLA devel; classic mode produces clean fits without warnings.
    # Caller may override via `...` if a future INLA release fixes it.
    if (family == "T" && !("inla.mode" %in% names(extra))) {
        extra$inla.mode <- "classic"
    }
    # Skip empty control.* fields so INLA falls back to its own
    # defaults. Passing list() explicitly is NOT the same as omitting
    # the argument — INLA's check for "user-supplied prior" hinges on
    # the argument being absent. inla_defaults() relies on this.
    if (length(pri$control.fixed) > 0L) {
        base_args$control.fixed <- pri$control.fixed
    }
    if (length(pri$control.family) > 0L) {
        base_args$control.family <- pri$control.family
    }
    inla_args <- c(base_args, extra)
    fit <- do.call(inla, inla_args)
    # The coefficients of the user's design, as linear combinations.
    fit$phon_raw_names <- raw_names
    fit
}

# --------------------------------------------------------------------
# inla_sd_summary — given an INLA precision marginal, return a list of
# (post_mean, post_sd, ci_lower, ci_upper) on the *SD* scale. Used for
# residual SD (gaussian, student) and all RE SDs.
#
# The "post_sd" output here is the posterior SD of σ itself (a
# scalar), computed as sqrt(E[σ²] - E[σ]²) on the transformed
# marginal. Not to be confused with "the SD" σ as a parameter.
# --------------------------------------------------------------------

inla_sd_summary <- function(prec_marg) {
    sd_marg <- inla.tmarginal(function(x) 1.0 / sqrt(x), prec_marg)
    qs <- inla.qmarginal(c(0.025, 0.975), sd_marg)
    mu  <- inla.emarginal(function(x) x,       sd_marg)
    mu2 <- inla.emarginal(function(x) x * x,   sd_marg)
    list(
        post_mean = mu,
        post_sd   = sqrt(max(mu2 - mu * mu, 0.0)),
        ci_lower  = qs[1],
        ci_upper  = qs[2]
    )
}

# --------------------------------------------------------------------
# inla_xform_summary — apply an arbitrary monotone transform fn(x) to
# an INLA marginal and summarise. Used for NB size→θ inversion
# (transform = 1/x) when INLA's hyperparameter is the inverse of what
# Phonometrica reports.
# --------------------------------------------------------------------

inla_xform_summary <- function(marg, fn) {
    xf_marg <- inla.tmarginal(fn, marg)
    qs <- inla.qmarginal(c(0.025, 0.975), xf_marg)
    mu  <- inla.emarginal(function(x) x,       xf_marg)
    mu2 <- inla.emarginal(function(x) x * x,   xf_marg)
    list(
        post_mean = mu,
        post_sd   = sqrt(max(mu2 - mu * mu, 0.0)),
        ci_lower  = qs[1],
        ci_upper  = qs[2]
    )
}

# --------------------------------------------------------------------
# inla_id_summary — pass-through summary of an INLA marginal (no
# transform). Used for hyperparameters whose INLA-reported value is
# already what Phonometrica reports (e.g. Student-t dof ν).
# --------------------------------------------------------------------

inla_id_summary <- function(marg) {
    qs <- inla.qmarginal(c(0.025, 0.975), marg)
    mu  <- inla.emarginal(function(x) x,       marg)
    mu2 <- inla.emarginal(function(x) x * x,   marg)
    list(
        post_mean = mu,
        post_sd   = sqrt(max(mu2 - mu * mu, 0.0)),
        ci_lower  = qs[1],
        ci_upper  = qs[2]
    )
}

# --------------------------------------------------------------------
# extract_fixef_inla — fixed-effect posterior summaries with pd.
# Names are emitted in INLA's native paste0(var, level) format, which
# matches R's convention used elsewhere in the suite.
# bayes_assert's r_to_phon_name handles the translation to Phon names.
#
# INLA names the raw intercept "(Intercept)" — strip the parens to
# match brms' "Intercept" convention so r_to_phon_name does the right
# thing (it special-cases bare "Intercept").
#
# pd is computed from each fixed-effect marginal directly:
#   pd_i = max( P(β_i ≤ 0), P(β_i > 0) ).
# --------------------------------------------------------------------

extract_fixef_inla <- function(fit) {
    sf <- fit$summary.fixed
    margs <- fit$marginals.fixed
    if (!is.null(fit$phon_raw_names)) {
        # The coefficients of the user's design (fit_inla, phon_inla_fixed).
        sf <- fit$summary.lincomb.derived[fit$phon_raw_names, , drop = FALSE]
        margs <- fit$marginals.lincomb.derived[fit$phon_raw_names]
    }
    nm <- rownames(sf)
    nm[nm == "(Intercept)"] <- "Intercept"

    n <- length(nm)
    pd <- numeric(n)
    for (i in seq_len(n)) {
        p_neg <- inla.pmarginal(0, margs[[i]])
        pd[i] <- max(p_neg, 1 - p_neg)
    }

    list(
        names     = I(nm),
        post_mean = I(unname(sf[, "mean"])),
        post_sd   = I(unname(sf[, "sd"])),
        ci_lower  = I(unname(sf[, "0.025quant"])),
        ci_upper  = I(unname(sf[, "0.975quant"])),
        pd        = I(pd)
    )
}

# --------------------------------------------------------------------
# build_hyper_inla — explicit, per-model hyper-block builder.
#
# `specs` is a list of entries, each:
#   list(phon_name = "sd(residual)", inla_idx = 1, transform = "sd")
# where transform is one of:
#   "sd"  — sqrt(1/x);  for precision marginals
#   "inv" — 1/x;        for INLA's NB "size" → θ
#   "id"  — pass-through; for already-meaningful marginals (e.g. ν)
#
# This is called per-model from each gen_reference_*.R, since the
# mapping from INLA's anonymous hyperpar indices to Phon-format names
# is model-specific. The Phon harness matches hyper rows by name, not
# index, so the order in `specs` is free to follow whatever reads
# best in the generator.
# --------------------------------------------------------------------

build_hyper_inla <- function(fit, specs) {
    if (length(specs) == 0L) return(NULL)

    names_out <- character(0)
    pmean <- numeric(0); psd <- numeric(0)
    lo    <- numeric(0); hi    <- numeric(0)

    for (s in specs) {
        marg <- fit$marginals.hyperpar[[s$inla_idx]]
        summ <- switch(s$transform,
            "sd"  = inla_sd_summary(marg),
            "inv" = inla_xform_summary(marg, function(x) 1.0 / x),
            "id"  = inla_id_summary(marg),
            stop(sprintf("build_hyper_inla: unknown transform '%s'",
                         s$transform))
        )
        names_out <- c(names_out, s$phon_name)
        pmean <- c(pmean, summ$post_mean)
        psd   <- c(psd,   summ$post_sd)
        lo    <- c(lo,    summ$ci_lower)
        hi    <- c(hi,    summ$ci_upper)
    }

    list(
        names     = I(names_out),
        post_mean = I(pmean),
        post_sd   = I(psd),
        ci_lower  = I(lo),
        ci_upper  = I(hi)
    )
}

# --------------------------------------------------------------------
# extract_fit_inla — top-level fit summaries: nobs and WAIC.
#
# WAIC: INLA gives fit$waic$waic (total) and fit$waic$p.eff (effective
# parameters). Pointwise terms in fit$waic$local$waic allow computing
# an SE estimate via Vehtari et al. (2017):
#   SE(WAIC) = sqrt(n · var(local_waic_terms))
# Absent on older INLA versions, in which case se_waic is omitted and
# bayes_assert uses a flat absolute tolerance.
#
# LOO-IC is deliberately NOT computed. INLA's CPO/LPML is related but
# not PSIS-LOO. bayes_assert.check_fit skips loo_ic when it's absent.
# --------------------------------------------------------------------

extract_fit_inla <- function(fit, data, response_col) {
    n_obs <- sum(!is.na(data[[response_col]]))
    out <- list(nobs = n_obs)

    if (!is.null(fit$waic)) {
        out$waic   <- fit$waic$waic
        out$p_waic <- fit$waic$p.eff
        loc <- fit$waic$local$waic
        if (!is.null(loc) && length(loc) > 1L) {
            out$se_waic <- sqrt(length(loc) * var(loc))
        }
    }
    out
}

# --------------------------------------------------------------------
# check_convergence_inla — the practical check is that INLA's internal
# optimiser reached a mode and the marginals are non-degenerate.
# fit$mode$mode.status is the optimiser exit code (0 = converged).
# Falls back to "marginals.fixed is non-null" on older INLA versions.
# --------------------------------------------------------------------

check_convergence_inla <- function(fit) {
    if (is.null(fit$mode) || is.null(fit$mode$mode.status)) {
        return(!is.null(fit$marginals.fixed))
    }
    fit$mode$mode.status == 0
}

# --------------------------------------------------------------------
# build_model_entry_inla — single dispatch point for one model entry
# in the reference JSON. `response_col` is the response column name in
# `data` (used only for nobs). `hyper_specs` is passed straight to
# build_hyper_inla; pass list() for fixed-effects-only models.
# --------------------------------------------------------------------

build_model_entry_inla <- function(fit, formula_str, family,
                                   data, response_col, hyper_specs) {
    list(
        formula   = formula_str,
        engine    = "inla",
        family    = family,
        converged = check_convergence_inla(fit),
        fit       = extract_fit_inla(fit, data, response_col),
        fixef     = extract_fixef_inla(fit),
        hyper     = build_hyper_inla(fit, hyper_specs)
    )
}

# --------------------------------------------------------------------
# write_reference_inla — same JSON layout as the brms reference, with
# "engine": "inla" so future debuggers know which reference engine
# produced each entry. Self-describing header captures the R / INLA /
# brinla versions for re-run apples-to-apples comparison.
# --------------------------------------------------------------------

write_reference_inla <- function(chapter, models, dataset, path) {
    ref <- list(
        chapter        = chapter,
        dataset        = dataset,
        engine         = "inla",
        generated_at   = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"),
        R_version      = R.version.string,
        INLA_version   = as.character(packageVersion("INLA")),
        brinla_version = as.character(packageVersion("brinla")),
        prior_spec = list(
            note = paste(
                "Matched to Phonometrica's resolve_default_priors() (fix batch 16):",
                "s = 2.5*sd(y) (identity link) or max(2.5, 2.5*sd(y_link));",
                "independent normals on C beta (phon_prior_matrix): intercept at the means",
                "of the predictors ~ N(link(mean(y)), s), slopes ~ N(0, s/d); fitted on",
                "Z = X C^-1, coefficients of X as linear combinations;",
                "RE SD and gaussian residual SD ~ PC(s, 0.05).",
                "Carve-out: INLA default priors on NB size, beta",
                "precision, and student dof. Tolerances on those",
                "specific posteriors are loosened — see test_*.phon."
            )
        ),
        models = models
    )
    json <- toJSON(ref, auto_unbox = TRUE, null = "null", na = "null",
                   pretty = TRUE, digits = 12)
    writeLines(json, path)
    cat(sprintf("Wrote %s (%d models)\n", path, length(models)))
}

# --------------------------------------------------------------------
# script_dir / resolve_data_path / resolve_output_path
# This file lives in bayesian/inla/, so test/data/ is THREE levels up.
# --------------------------------------------------------------------

script_dir <- function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) {
        return(normalizePath(dirname(sub("^--file=", "", file_arg[1]))))
    }
    for (i in seq_len(sys.nframe())) {
        ofile <- sys.frame(i)$ofile
        if (!is.null(ofile)) return(normalizePath(dirname(ofile)))
    }
    getwd()
}

resolve_data_path <- function(rel) {
    file.path(script_dir(), "..", "..", "..", "data", rel)
}

resolve_output_path <- function(rel) {
    file.path(script_dir(), rel)
}
