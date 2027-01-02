# =====================================================================
# statistics/bayesian/_helpers.R
# =====================================================================
# Shared helpers for the Bayesian validation suite. Mirrors the role
# that frequentist/_helpers.R plays for the frequentist suite.
#
# Reference engine:
#   brms 2.20+ with Stan via rstan/cmdstanr. Each per-family
#   gen_reference_<family>.R script fits 5 models with explicit priors
#   that match Phonometrica's data-dependent default priors (see
#   resolve_default_priors in phon/statistics/fitting.cpp), then
#   serialises posterior summaries to a JSON reference.
#
# Why explicit-prior matching:
#   brms' built-in defaults are flat on slopes and student_t(3, m, s)
#   on the intercept — they are not Phonometrica's. To make the
#   comparison meaningful we state Phonometrica's priors on the brms
#   side (phon_default_priors below).
#
# Intercept handling (fix batch 16, audit A5a-F1):
#   Phonometrica's default intercept prior is on the value of the linear
#   predictor at the means of the columns of the fixed-effects design.
#   That is exactly brms' class = "Intercept": brms centres the columns
#   of the population-level design and puts that prior on the intercept
#   of the centred model, reporting the raw intercept as b_Intercept.
#   (Until batch 16 Phonometrica's prior was on the raw intercept, and
#   the formulas were rewritten as `0 + Intercept + ...`.)
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(brms)
    library(posterior)
    library(loo)
})

# Sampling defaults. Override by setting these env vars before
# running gen_reference_*.R, e.g.:
#   PHON_BAYES_ITER=8000 Rscript gen_reference_gaussian.R
.PHON_BAYES_ITER     <- as.integer(Sys.getenv("PHON_BAYES_ITER",     "4000"))
.PHON_BAYES_WARMUP   <- as.integer(Sys.getenv("PHON_BAYES_WARMUP",   "1000"))
.PHON_BAYES_CHAINS   <- as.integer(Sys.getenv("PHON_BAYES_CHAINS",   "4"))
.PHON_BAYES_CORES    <- as.integer(Sys.getenv("PHON_BAYES_CORES",    "4"))
.PHON_BAYES_SEED     <- as.integer(Sys.getenv("PHON_BAYES_SEED",     "42"))
.PHON_BAYES_ADAPT_DELTA <- as.numeric(Sys.getenv("PHON_BAYES_ADAPT_DELTA", "0.95"))

# --------------------------------------------------------------------
# compute_link_stats — the link-scale statistics of the response, as
# resolve_default_priors() in fitting.cpp computes them on the rows of
# the fit: the SD of y on the link scale (logit of y clamped to
# [0.001, 0.999]; log(y + 0.5) for counts), and the centre of the
# intercept prior, link(mean(y)) (the logit of the share of ones clamped
# to [0.001, 0.999], the log of the mean count, at least 0.001).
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
        # gaussian, student_t — identity link
        ly <- y
        centre <- mean(y)
    }
    list(mean = centre, sd = sd(ly))
}

# The default scale s: 2.5 sd(y) for an identity link, max(2.5, 2.5 sd(y
# on the link scale)) for the logit and log links (audit A5a-F10).
phon_default_scale <- function(y, family) {
    s <- compute_link_stats(y, family)
    if (family %in% c("gaussian", "student")) 2.5 * s$sd else max(2.5, 2.5 * s$sd)
}

# --------------------------------------------------------------------
# phon_prior_matrix — the design of Phonometrica's automatic fixed-effect
# priors (resolve_default_priors in fitting.cpp, FixedEffectPrior in
# prior.hpp), for the model matrix of `rhs` on `data` (the rows of the
# fit). Returns the column names, the scale d of each column (1 for the
# intercept and for the columns of a factor, the SD of a numeric
# variable, the product of the SDs of the numeric variables of an
# interaction; 1 when an SD is zero or not finite) and the matrix C:
# the automatic priors are independent normals on C beta,
#   intercept row: the means of the columns (the linear predictor at the
#     means of the predictors);
#   row k: e_k + the product of the means of the numeric variables of
#     column j that column k lacks, for every column j with the same
#     factor indicators and numeric variables that include k's (the
#     coefficients of the model with the numeric variables centred inside
#     every product column).
# det C = 1. This file and inla/_helpers.R hold the same function.
# --------------------------------------------------------------------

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
    list(names = cn, d = d, C = C, intercept = icpt)
}

# --------------------------------------------------------------------
# phon_default_priors — brms priors equal to Phonometrica's default
# priors for this model (resolve_default_priors in fitting.cpp):
#
#   Intercept:  N(link(mean(y)), s) at the means of the columns
#               (brms class = "Intercept")
#   slopes:     independent N(0, s / d_k) on the rows of C beta (see
#               phon_prior_matrix): per coefficient when C is the
#               identity on the slopes, otherwise as a Stan statement on
#               brms' vector b (stanvars; det C = 1, so no Jacobian)
#   SD of a random effect: PC(s / d, 0.05) ≡ exponential(-log(0.05) d / s),
#               d the scale of the column it multiplies; in a term with
#               numeric slopes, with the LKJ(1) prior, on the covariance of
#               the effects at the means of the predictors (fix batch 16b,
#               a Stan statement on brms' sd_g and L_g)
#   Residual SD (Gaussian) and scale σ (Student t): PC(s, 0.05)
#   RE correlation: LKJ(1)
#
# `data` must hold the rows of the fit (complete cases). Returns a list:
# `prior` (a brmsprior) and `stanvars` (NULL or a stanvars object).
# --------------------------------------------------------------------

phon_default_priors <- function(formula_str, data, family) {
    f <- as.formula(formula_str)
    y <- data[[all.vars(f)[1]]]
    scale <- phon_default_scale(y, family)
    s <- compute_link_stats(y, family)
    pc_rate <- function(u) -log(0.05) / u

    # brms' own names of the coefficients, of the random-effect terms.
    gp <- get_prior(f, data = data, family = brms_family(family))
    # brms' names are those of the model matrix with special characters
    # removed; get_prior() lists them sorted, brms' vector b is in the order
    # of the model matrix. brms_name(m) is the name brms gives column m.
    clean <- function(x) gsub("[^[:alnum:]_:.]", "", x)
    brms_name <- function(m, available) {
        i <- match(clean(m), clean(available))
        stopifnot(!anyNA(i))
        available[i]
    }

    pri <- prior_string(sprintf("normal(%.17g, %.17g)", s$mean, scale), class = "Intercept")
    sv <- NULL

    fixed_rhs <- reformulas::nobars(f)
    fixed_rhs[[2]] <- NULL
    pm <- phon_prior_matrix(fixed_rhs, data)
    stopifnot(length(pm$intercept) == 1)
    keep <- -pm$intercept
    b_avail <- gp$coef[gp$class == "b" & gp$coef != ""]
    stopifnot(length(b_avail) == length(pm$names[keep]))
    b_names <- brms_name(pm$names[keep], b_avail)
    sb <- scale / pm$d[keep]
    Cb <- pm$C[keep, keep, drop = FALSE]
    if (length(b_names) > 0 && max(abs(Cb - diag(nrow(Cb)))) == 0) {
        for (j in seq_along(b_names))
            pri <- c(pri, prior_string(sprintf("normal(0, %.17g)", sb[j]), class = "b", coef = b_names[j]))
    } else if (length(b_names) > 0) {
        sv <- stanvar(x = nrow(Cb), name = "phon_K", scode = "  int phon_K;", block = "data") +
              stanvar(x = Cb, name = "phon_C", scode = "  matrix[phon_K, phon_K] phon_C;", block = "data") +
              stanvar(x = as.array(sb), name = "phon_s", scode = "  vector[phon_K] phon_s;", block = "data") +
              stanvar(scode = "  target += normal_lpdf(phon_C * b | 0, phon_s);", block = "model")
    }

    bars <- reformulas::findbars(f)
    has_cor <- FALSE
    sdata <- NULL
    flat_sd <- FALSE
    for (bi in seq_along(bars)) {
        b <- bars[[bi]]
        group <- deparse(b[[3]])
        lhs <- as.formula(paste("~", deparse(b[[2]])))
        rs <- phon_prior_matrix(lhs, data)
        sd_avail <- gp$coef[gp$class == "sd" & gp$group == group & gp$coef != ""]
        stopifnot(length(sd_avail) == length(rs$names))
        sd_names <- brms_name(sub("^\\(Intercept\\)$", "Intercept", rs$names), sd_avail)
        if (length(sd_names) >= 2) has_cor <- TRUE
        rates <- pc_rate(scale / rs$d)
        # Fix batch 16b: in a term with a random intercept and numeric
        # slopes, the PC priors of the SDs and the LKJ(1) prior are on the
        # covariance D_c = T D T' of the effects with the predictors at their
        # means (random_term_log_prior in prior.hpp); T is the term's own
        # prior matrix (the intercept row holds the means of the columns).
        # On brms' parameters (sd_g, L_g) the density is
        #   prod_t PC(sc_t) * prod_t sd_t^q / prod_t sc_t^q * lkj_corr_cholesky(L_g | 1),
        # sc the SDs of D_c: lkj_corr_cholesky(L | 1) is brms' own LKJ(1) prior
        # (the Jacobian from R to L), the middle factor the Jacobian from
        # (sd, R) to (sc, R_c) through D and D_c (det T = 1), and LKJ(1) on R_c
        # is a constant. Only all-numeric terms are handled (the references
        # have no term mixing a factor and a numeric predictor).
        Tg <- rs$C
        is_num <- vapply(all.vars(lhs), function(v) is.numeric(data[[v]]), TRUE)
        # A term with only factor slopes has T = I in Phonometrica (rs$C
        # would put the means of the dummy columns in its intercept row).
        if (length(is_num) > 0 && any(is_num) && !all(is_num))
            stop("random term mixing factors and numeric predictors: not handled by _helpers.R")
        if (length(sd_names) >= 2 && length(is_num) > 0 && all(is_num) && max(abs(Tg - diag(nrow(Tg)))) > 0) {
            q <- nrow(Tg)
            # brms' number of this term (sd_g, L_g): not the order of the
            # formula; found from brms' own data (M_g columns, group index J_g).
            if (is.null(sdata)) sdata <- make_standata(f, data = data, family = brms_family(family))
            codes <- as.integer(factor(data[[group]]))
            gi <- NA_integer_
            for (k in seq_len(length(bars) + 1L)) {
                Jk <- sdata[[sprintf("J_%d", k)]]
                if (!is.null(Jk) && sdata[[sprintf("M_%d", k)]] == q && length(Jk) == length(codes) &&
                    all(as.integer(factor(Jk)) == codes)) { gi <- k; break }
            }
            stopifnot(!is.na(gi))
            # A flat prior on the SDs of the term (the statement below is their
            # prior); brms needs it at the level of the class, the other terms
            # keeping their own priors set per coefficient.
            flat_sd <- TRUE
            # sd_g follows the columns of the term in brms' order (that of the model matrix).
            nm_T <- sprintf("phon_T%d", gi)
            nm_r <- sprintf("phon_rate%d", gi)
            code <- sprintf(paste0(
                "  {\n",
                "    matrix[M_%1$d, M_%1$d] phon_D = multiply_lower_tri_self_transpose(diag_pre_multiply(sd_%1$d, L_%1$d));\n",
                "    matrix[M_%1$d, M_%1$d] phon_Dc = %2$s * phon_D * %2$s';\n",
                "    vector[M_%1$d] phon_sc = sqrt(diagonal(phon_Dc));\n",
                "    target += exponential_lpdf(phon_sc | %3$s) + M_%1$d * (sum(log(sd_%1$d)) - sum(log(phon_sc)));\n",
                "  }"), gi, nm_T, nm_r)
            sv_g <- stanvar(x = Tg, name = nm_T, scode = sprintf("  matrix[%d, %d] %s;", q, q, nm_T), block = "data") +
                    stanvar(x = as.array(rates), name = nm_r, scode = sprintf("  vector[%d] %s;", q, nm_r), block = "data") +
                    stanvar(scode = code, block = "model")
            sv <- if (is.null(sv)) sv_g else sv + sv_g
        } else {
            for (t in seq_along(sd_names))
                pri <- c(pri, prior_string(sprintf("exponential(%.17g)", rates[t]), class = "sd",
                                           group = group, coef = sd_names[t]))
        }
    }

    if (flat_sd) pri <- c(pri, prior_string("", class = "sd"))
    if (family == "gaussian" || family == "student") {
        pri <- c(pri, prior_string(sprintf("exponential(%.17g)", pc_rate(scale)), class = "sigma"))
    }
    # NB overdispersion (brms `shape`): Gamma(1, 0.01), Phonometrica's default.
    if (family == "negbin") {
        pri <- c(pri, prior_string("gamma(1, 0.01)", class = "shape"))
    }
    # Beta precision φ.
    if (family == "beta") {
        pri <- c(pri, prior_string("gamma(1, 0.01)", class = "phi"))
    }
    # Student-t degrees of freedom. Phonometrica's default ν prior is
    # Gamma(2, 0.1) (PriorSpec::student_nu, prior.hpp), which is also
    # brms's default. It is stated explicitly here, with lb = 2 to match
    # Phonometrica's NU_MIN clamp (brms's own default lower bound is 1).
    # The upper clamp NU_MAX = 1000 is left out: Gamma(2, 0.1) puts
    # ~1e-42 mass above it.
    if (family == "student") {
        pri <- c(pri, prior_string("gamma(2, 0.1)", class = "nu", lb = 2))
    }
    if (has_cor) {
        # LKJ(1): uniform over correlation matrices, Phonometrica's eta = 1.
        pri <- c(pri, prior_string("lkj(1)", class = "cor"))
    }
    list(prior = pri, stanvars = sv)
}

brms_family <- function(family) {
    switch(family,
        "gaussian" = gaussian(),
        "binomial" = bernoulli(),
        "poisson"  = poisson(),
        "negbin"   = negbinomial(),
        "beta"     = Beta(),
        "student"  = student(),
        stop(sprintf("brms_family: unsupported family '%s'", family))
    )
}

# --------------------------------------------------------------------
# detect_correlated_random — true if the RHS has a `(1 + something | g)`
# term (correlated random intercept + slope). When true, a `cor`
# prior is applicable.
# --------------------------------------------------------------------

detect_correlated_random <- function(formula_str) {
    grepl("\\(\\s*1\\s*\\+", formula_str)
}

# --------------------------------------------------------------------
# fit_brms — wrap brm() with sampling defaults, prior matching, and
# a Stan-model file cache. The cache lives under stan_cache/ next to
# the R script; safe to delete to force a recompile.
# --------------------------------------------------------------------

# fit_brms returns the model's entry of the reference (build_model_entry_brms),
# not the brmsfit: the fit is summarised and freed at once, so that a
# generator holds one fit at a time (the fits of the larger data sets do not
# fit in memory together). Stan programs are cached under stan_cache/, so a
# rerun with the same priors and data samples nothing.
fit_brms <- function(formula_str, data, family, file_id) {
    # The rows of the fit: complete cases of the variables of the model.
    vars <- intersect(all.vars(as.formula(formula_str)), names(data))
    data <- data[stats::complete.cases(data[, vars, drop = FALSE]), , drop = FALSE]

    pp <- phon_default_priors(formula_str, data, family)

    cache_dir <- file.path(script_dir(), "stan_cache")
    dir.create(cache_dir, showWarnings = FALSE, recursive = TRUE)
    cache_file <- file.path(cache_dir, paste0(file_id, ".rds"))

    fit <- brm(
        formula  = as.formula(formula_str),
        data     = data,
        family   = brms_family(family),
        prior    = pp$prior,
        stanvars = pp$stanvars,
        iter     = .PHON_BAYES_ITER,
        warmup   = .PHON_BAYES_WARMUP,
        chains   = .PHON_BAYES_CHAINS,
        cores    = .PHON_BAYES_CORES,
        seed     = .PHON_BAYES_SEED,
        control  = list(adapt_delta = .PHON_BAYES_ADAPT_DELTA),
        file     = cache_file,
        file_refit = "on_change",
        refresh  = 0
    )
    entry <- build_model_entry_brms(fit, formula_str, family)
    rm(fit)
    invisible(gc())
    structure(entry, class = "phon_entry")
}

# --------------------------------------------------------------------
# check_convergence_brms — Rhat-based convergence flag. Threshold of
# 1.05 is Vehtari et al. 2021's recommended value; we don't gate on
# ESS because some hyperparameters with thick posterior tails have
# legitimately low ESS that doesn't indicate non-convergence.
# --------------------------------------------------------------------

check_convergence_brms <- function(fit, rhat_threshold = 1.05) {
    s <- posterior::summarise_draws(as_draws(fit), default_convergence_measures())
    rhats <- s$rhat[is.finite(s$rhat)]
    if (length(rhats) == 0L) return(FALSE)
    all(rhats < rhat_threshold)
}

# --------------------------------------------------------------------
# extract_fixef_brms — fixed-effect posterior summaries.
# Returns names in R's paste0(var, level) format; the phon-side
# harness translates via lib/assert.phon's r_to_phon_name. The
# special "Intercept" name (brms' b_Intercept, the raw intercept)
# round-trips through the translator unchanged.
# --------------------------------------------------------------------

extract_fixef_brms <- function(fit) {
    draws_df <- as_draws_df(fit)
    # brms exposes population-level coefficients as "b_<name>".
    b_cols <- grep("^b_", colnames(draws_df), value = TRUE)
    if (length(b_cols) == 0L) {
        return(list(names = character(0)))
    }

    raw_names <- sub("^b_", "", b_cols)

    nm <- length(raw_names)
    post_mean <- numeric(nm)
    post_sd   <- numeric(nm)
    ci_lo     <- numeric(nm)
    ci_hi     <- numeric(nm)
    pd        <- numeric(nm)

    for (i in seq_along(b_cols)) {
        x <- draws_df[[b_cols[i]]]
        post_mean[i] <- mean(x)
        post_sd[i]   <- sd(x)
        qs <- quantile(x, c(0.025, 0.975), names = FALSE)
        ci_lo[i] <- qs[1]
        ci_hi[i] <- qs[2]
        # Probability of direction: max(P(x > 0), P(x < 0)).
        pd[i] <- max(mean(x > 0), mean(x < 0))
    }

    list(
        names     = I(raw_names),
        post_mean = I(post_mean),
        post_sd   = I(post_sd),
        ci_lower  = I(ci_lo),
        ci_upper  = I(ci_hi),
        pd        = I(pd)
    )
}

# --------------------------------------------------------------------
# extract_hyper_brms — hyperparameter posteriors. Names are formatted
# to match Phonometrica's hyper_names format:
#
#   sd(<term>|<group>)             (one per RE term, e.g. sd(Intercept|s))
#   sd(residual)                    (Gaussian residual SD; appended last)
#
# brms exposes RE SDs as "sd_<group>__<term>" and the residual SD as
# "sigma". The translation is purely syntactic.
#
# Returns NULL when there are no random effects AND no Gaussian
# residual SD (i.e. binomial/poisson fixed-effects-only models).
# --------------------------------------------------------------------

extract_hyper_brms <- function(fit, family) {
    draws_df <- as_draws_df(fit)
    cols <- colnames(draws_df)

    sd_cols <- grep("^sd_", cols, value = TRUE)

    # Family-specific dispersion parameters. Names match Phonometrica's
    # hyper_names format (see write_lognormal_hyper calls in mixed_model.cpp):
    #   gaussian → sd(residual)        ← brms `sigma`
    #   student  → sigma(student) + nu(student)
    #   negbin   → theta(NB)           ← brms `shape`
    #   beta     → phi(beta)           ← brms `phi`
    #   binomial / poisson : no dispersion parameter
    extra_names <- character(0)
    extra_cols  <- character(0)

    if (family == "gaussian" && "sigma" %in% cols) {
        extra_names <- c(extra_names, "sd(residual)")
        extra_cols  <- c(extra_cols,  "sigma")
    } else if (family == "student") {
        if ("sigma" %in% cols) {
            extra_names <- c(extra_names, "sigma(student)")
            extra_cols  <- c(extra_cols,  "sigma")
        }
        if ("nu" %in% cols) {
            extra_names <- c(extra_names, "nu(student)")
            extra_cols  <- c(extra_cols,  "nu")
        }
    } else if (family == "negbin" && "shape" %in% cols) {
        extra_names <- c(extra_names, "theta(NB)")
        extra_cols  <- c(extra_cols,  "shape")
    } else if (family == "beta" && "phi" %in% cols) {
        extra_names <- c(extra_names, "phi(beta)")
        extra_cols  <- c(extra_cols,  "phi")
    }

    if (length(sd_cols) == 0L && length(extra_cols) == 0L) {
        return(NULL)
    }

    names_out <- character(0)
    cols_out  <- character(0)

    for (col in sd_cols) {
        # Format: "sd_<group>__<term>", e.g. "sd_s__Intercept" or
        # "sd_speaker__styleformal".
        rest <- sub("^sd_", "", col)
        spl <- strsplit(rest, "__", fixed = TRUE)[[1]]
        if (length(spl) != 2L) next
        gname <- spl[1]
        tname <- spl[2]
        names_out <- c(names_out, sprintf("sd(%s|%s)", tname, gname))
        cols_out  <- c(cols_out,  col)
    }

    # Append family-specific dispersion params at the end, in the order
    # Phonometrica places them.
    names_out <- c(names_out, extra_names)
    cols_out  <- c(cols_out,  extra_cols)

    n <- length(cols_out)
    post_mean <- numeric(n)
    post_sd   <- numeric(n)
    ci_lo     <- numeric(n)
    ci_hi     <- numeric(n)
    for (i in seq_len(n)) {
        x <- draws_df[[cols_out[i]]]
        post_mean[i] <- mean(x)
        post_sd[i]   <- sd(x)
        qs <- quantile(x, c(0.025, 0.975), names = FALSE)
        ci_lo[i] <- qs[1]
        ci_hi[i] <- qs[2]
    }

    list(
        names     = I(names_out),
        post_mean = I(post_mean),
        post_sd   = I(post_sd),
        ci_lower  = I(ci_lo),
        ci_upper  = I(ci_hi)
    )
}

# --------------------------------------------------------------------
# extract_fit_brms — top-level fit summaries: nobs, WAIC, LOO, and
# diagnostic metadata (max Pareto k).
#
# WAIC and LOO are computed via the loo package, which brms re-exports.
# They're slow on large models — runs ~5-30s on M5-class fits.
# --------------------------------------------------------------------

extract_fit_brms <- function(fit) {
    # WAIC: log-likelihood-based; relatively cheap.
    # pointwise = TRUE: the log-likelihood one observation at a time rather
    # than the draws x observations matrix (0.5 GB per copy for 5,000
    # observations; brms makes several), the same values in less memory.
    w <- tryCatch(waic(fit, pointwise = TRUE), error = function(e) NULL)
    # LOO: PSIS-LOO; slower but more reliable.
    l <- tryCatch(loo(fit, moment_match = FALSE, pointwise = TRUE), error = function(e) NULL)

    out <- list(
        nobs = nobs(fit)
    )
    if (!is.null(w) && !is.null(w$estimates)) {
        out$waic    <- unname(w$estimates["waic",    "Estimate"])
        out$p_waic  <- unname(w$estimates["p_waic",  "Estimate"])
        out$se_waic <- unname(w$estimates["waic",    "SE"])
    }
    if (!is.null(l) && !is.null(l$estimates)) {
        out$loo_ic <- unname(l$estimates["looic", "Estimate"])
        out$p_loo  <- unname(l$estimates["p_loo", "Estimate"])
        out$se_loo <- unname(l$estimates["looic", "SE"])
        # Monte Carlo error, on the scale of LOO-IC (ic_target() in
        # bayes_assert.phon). An undefined error of an observation is left out.
        if (!is.null(l$pointwise) && "mcse_elpd_loo" %in% colnames(l$pointwise)) {
            out$loo_ic_mcse <- 2 * sqrt(sum(l$pointwise[, "mcse_elpd_loo"]^2, na.rm = TRUE))
        }
        # The largest Pareto k (asserted loosely: other draws, see bayes_assert.phon).
        if (!is.null(l$diagnostics$pareto_k)) {
            out$max_pareto_k <- max(l$diagnostics$pareto_k, na.rm = TRUE)
        }
    }
    out
}

# --------------------------------------------------------------------
# build_model_entry_brms — single dispatch point for one model.
# --------------------------------------------------------------------

build_model_entry_brms <- function(fit, formula_str, family) {
    # Already an entry (fit_brms summarises each fit and frees it).
    if (inherits(fit, "phon_entry")) return(unclass(fit))
    list(
        formula   = formula_str,
        engine    = "brms",
        family    = family,
        converged = check_convergence_brms(fit),
        fit       = extract_fit_brms(fit),
        fixef     = extract_fixef_brms(fit),
        hyper     = extract_hyper_brms(fit, family)
    )
}

# --------------------------------------------------------------------
# write_reference_brms — serialise to a single JSON file with all
# models. Self-describing header captures the brms / rstan / R
# versions and sampling settings, so a re-run later can be compared
# apples-to-apples. Same shape as frequentist references — the
# phon-side harness loads the index and indexes by model tag.
#
# Earlier iterations of this file split each model into its own
# JSON to dodge the bytecode compiler's 256-entry constant pool.
# That cap was raised by widening Instruction to uint16_t (May 2026),
# so the consolidated layout is fine and matches the frequentist
# suite's convention.
# --------------------------------------------------------------------

write_reference_brms <- function(family, models, dataset, path) {
    ref <- list(
        family       = family,
        dataset      = dataset,
        engine       = "brms",
        generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"),
        R_version    = R.version.string,
        brms_version = as.character(packageVersion("brms")),
        rstan_version = if (requireNamespace("rstan", quietly = TRUE))
                            as.character(packageVersion("rstan")) else NA,
        sampling = list(
            iter        = .PHON_BAYES_ITER,
            warmup      = .PHON_BAYES_WARMUP,
            chains      = .PHON_BAYES_CHAINS,
            seed        = .PHON_BAYES_SEED,
            adapt_delta = .PHON_BAYES_ADAPT_DELTA
        ),
        prior_spec = list(
            note = paste(
                "Default priors matching Phonometrica's resolve_default_priors()",
                "(fix batch 16): s = 2.5*sd(y) (identity link) or max(2.5, 2.5*sd(y_link));",
                "intercept ~ N(link(mean(y)), s) at the means of the predictors (class Intercept);",
                "slopes ~ N(0, s/d), d the SD of the numeric predictors of the term, terms that",
                "interact with a numeric predictor at its mean (phon_prior_matrix);",
                "sd ~ PC(s/d, 0.05) i.e. exponential(-log(0.05)*d/s); sigma ~ PC(s, 0.05)",
                "(Gaussian/Student); shape ~ Gamma(1, 0.01) (NB);",
                "phi ~ Gamma(1, 0.01) (Beta); nu ~ Gamma(2, 0.1) truncated to nu >= 2",
                "(Student); cor ~ LKJ(1)."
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
# script_dir / resolve_data_path — same idiom as frequentist/_helpers.R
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
    file.path(script_dir(), "..", "..", "data", rel)
}

resolve_output_path <- function(rel) {
    file.path(script_dir(), rel)
}
