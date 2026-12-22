# =====================================================================
# check_export_bayes.R -- Stan half of the "Export to R" self-test.
#
#     Rscript check_export_bayes.R [out-folder [export ...]]
#     Rscript check_export_bayes.R out-folder long [export ...]
#
# With export names after the folder, only those exports are checked (and
# the mutations only if "mutations" is among them, the comparison with the
# brms references only for the bayes_ref_* exports named, or all of them
# with "references").
#
# With "long", only the long half runs: the bayes_refmix_* exports written
# by export_bayes_references.phon (the brms references of the Bayesian
# suite that have random terms; up to thousands of rows, several
# hours), each checked as in 1. and compared with its reference as
# in 4. Without "long", these exports are left out.
#
# Run by run_export_r.sh --bayes (after test_export_r.phon has written
# out/), or by hand on an existing out/ folder. Compiles Stan programs:
# run it alone, under a memory cap. A program with a random slope takes
# 4.8 GB to compile with the default flags of R on Debian and Ubuntu, which
# include -g, and 3.1 GB without debugging information: this script compiles
# with "-O2 -g0" unless R_MAKEVARS_USER or ~/.R/Makevars says otherwise.
#
# 1. Runs every exported fit_bayes.R as a user would (Rscript fit_bayes.R
#    in the export folder, chains in sequence) and fails unless it exits
#    with status 0, the design check of every model passed, at most 0.1% of
#    the post-warmup transitions diverged (fewer are a warning in the
#    summary line), at most 1% of them reached the maximum tree depth,
#    R-hat <= 1.01, and Stan agrees with Phonometrica within the tolerance
#    of the model's family (the number of iterations is that of fit_bayes.R,
#    except for the exports in ITERATIONS):
#    - Gaussian without random effects: Phonometrica's fixed-effects
#      posterior is exact up to quadrature, so the tolerances come from the
#      Monte Carlo standard errors of Stan's summaries alone:
#        |mean_P - mean_S|          <= 4 MCSE(mean_S)     + 0.01 SD_S
#        |SD_P - SD_S|              <= 4 MCSE(SD_S)       + 0.01 SD_S
#        |q_P - q_S| (2.5%, 50%, 97.5%) <= 4 MCSE(q_S)    + 0.01 SD_S
#      (the 50% quantile only where Phonometrica stores a median);
#    - binomial, Poisson, negative binomial, beta, Student t, and every
#      model with random effects (the Gaussian family included: the
#      integration over the SDs of the random terms is numerical):
#      Phonometrica approximates the posterior, so the tolerance is the one
#      the Bayesian suite applies against brms to the fixed-effects model
#      (M1) of the family and to its models with random intercepts (M2, M4;
#      M2, M5 for the Student t; the same default_tolerance() in
#      test/statistics/bayesian/test_<family>.phon, with
#      scale_tolerance() of test/statistics/lib/bayes_assert.phon), plus
#      the Monte Carlo term:
#        |x_P - x_S| <= max(rel * max(SD_S, 1), abs) + 4 MCSE(x_S)
#      with (rel, abs) = (0.20, 0.02) for the means of the coefficients,
#      (0.20, 0.05) for their SDs, (0.40, 0.10) for their bounds; for the
#      hyperparameters (the SDs of the random terms and the dispersion
#      parameters) (0.25, 0.05) for the means, (0.30, 0.05) for the SDs and
#      (0.40, 0.15) for the bounds, and for the Student t (0.30, 0.05) and
#      (0.35, 0.05) for the means and SDs (test_student.phon widens them
#      for M1, M2 and M5). The scale max(SD, 1) makes these tolerances
#      absolute (in the units of the parameter) wherever the posterior SD is
#      below 1, which is the case of most coefficients on the logit and log
#      scales: they are loose there, and the table prints d and r so that
#      the actual differences can be read. Medians are not checked (the
#      suite does not check them), and a summary that Phonometrica did not
#      store (NA) is skipped. One SD is exempted, for one export: see
#      EXEMPT_SD below. nu of two Student t models of the long half has the
#      tolerance of test_student.phon: see SUITE_OVERRIDE.
#    - models with smooth terms, in every family: the tolerances that
#      test_gam.phon applies to the same models against the reference, plus
#      the Monte Carlo term. For a coefficient, 0.10 SD_S on the mean and 5% on
#      the SD; for the SD of a smooth or a dispersion parameter, 0.10 SD_S and
#      10%; for the bounds of both, 0.10 SD_S + 5% of the bound (10% for the SDs of
#      the smooths of bayes_gam_M_K, as in that file). The penalty check of
#      these models must have passed too.
#    The failures listed in KNOWN_GAPS are printed and do not fail the run.
# 2. Mutations, on copies of exported folders:
#      - a column of X in data.json shifted by one row: the design check
#        must fail and fit_bayes.R must exit with a non-zero status;
#      - the prior SD of a slope divided by 10 on ten observations with
#        weakly informative priors: the design check passes, and the
#        comparison must fail the tolerances above;
#      - the binary response of bayes_binomial_text reversed (1 - y) in
#        data.json: the design check must fail;
#      - the prior of theta of bayes_negbin (60 observations) changed from
#        Gamma(1, 0.01) to Gamma(50, 50), which holds theta near 1: the
#        comparison must fail the tolerances above;
#      - one observation of bayes_re_crossed moved to another level in
#        idx_1: the design check must fail;
#      - the rate of the PC prior of the SD of the random intercept of
#        bayes_re_gaussian (6 groups) multiplied by 100, which holds the SD
#        near 0: the comparison must fail the tolerances above;
#      - the matrix T_1 of both models of bayes_rs_few ((1 + year | g), year
#        near 1970, and the same in decades from 1970) replaced by the
#        identity: the design check must fail;
#      - the same change with the design check told that T_1 cannot be
#        rebuilt (as for a term that mixes a factor and a numeric
#        predictor): the comparison must fail the tolerances above;
#      - eta of the LKJ prior of bayes_rs_few (6 groups) changed from 1 to
#        100, which holds the correlation near 0: the comparison of its
#        second model must fail the tolerances above.
#    On the models with smooth terms:
#      - a column of the smooth of bayes_gam_M_BIN shifted by one row in
#        data.json, and the knots of that smooth moved in the call of mgcv: the
#        design check must fail;
#      - an entry of its penalty S_1 changed by 1%, and its reference SD c_1
#        multiplied by 3: the penalty check must fail;
#      - without the two checks, as when mgcv is not installed (they must then be
#        reported as "not run"): c_1 multiplied by 3, the two penalties of the
#        tensor product of bayes_gam_M_TE swapped, and the log-determinant of its
#        prior precision taken out (the non-centered program contains it
#        implicitly: the mutation subtracts it): Stan's posterior must differ
#        from the reference (4.).
# 3. The exports without the comparison (bayes_no_comparison,
#    bayes_re_no_comparison, bayes_rs_no_comparison, bayes_gam_no_comparison): fit_bayes.R must exit with status 0, pass its
#    design check, print Stan's summary table and write no
#    bayesian_comparison.csv.
# 4. The independent references: for each bayes_ref_<family> export (the
#    model M1 of test/statistics/bayesian/reference_<family>.json, fitted
#    by brms on the raw data with Phonometrica's priors restated), Stan's
#    posterior of the exported program against brms' posterior:
#        |mean_S - mean_brms| <= 2 (4 MCSE(mean_S) + 0.01 SD_S)
#        |SD_S - SD_brms|     <= 2 (4 MCSE(SD_S)   + 0.01 SD_S)
#        |q_S - q_brms| (2.5%, 97.5%) <= 2 (4 MCSE(q_S) + 0.01 SD_S)
#    The references do not record their Monte Carlo errors, hence the
#    factor 2 (brms drew 12,000 draws, Stan 8,000 here). The long half
#    applies the same rule to the bayes_refmix_* exports. The references
#    do not hold the correlations of random terms: these are compared with
#    Phonometrica only (1.).
#    The bayes_gam_M_* exports are compared in the same way with
#    reference_gam.json, and bayes_gam_A_hz with
#    reference_student_gam_units.json: the mean and SD of every coefficient,
#    those of the smooths included, the bounds of the parametric ones, and
#    every hyperparameter. These references come from the Stan program written by
#    hand in gen_reference_gam.R, on the design and penalties of mgcv.
#    bayes_gam_student_nu is compared with reference_student_gam_nu.json (nu
#    and sigma of four models).
# =====================================================================

args <- commandArgs(trailingOnly = TRUE)
here <- local({
    f <- sub("^--file=", "", grep("^--file=", commandArgs(trailingOnly = FALSE), value = TRUE))
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
out_dir <- normalizePath(if (length(args) >= 1) args[[1]] else file.path(here, "out"))
only <- if (length(args) >= 2) args[-1] else NULL
long <- "long" %in% only
only <- setdiff(only, "long")
if (length(only) == 0) only <- NULL
selected <- function(name) {
    if (long != grepl("^bayes_refmix_", name)) return(FALSE)
    is.null(only) || name %in% only
}
for (p in c("rstan", "posterior", "jsonlite"))
    if (!requireNamespace(p, quietly = TRUE)) stop("check_export_bayes.R needs the R package ", p)

# Posterior SDs that 8,000 draws cannot check, exempted for one export each
# (every other summary of these parameters is still checked).
#  - bayes_negbin, theta(NB): 60 counts and the default Gamma(1, 0.01) prior,
#    so the posterior of theta has a heavy right tail. Phonometrica's SD is
#    6.04; Stan's 8,000 draws gave 3.06 with a reported MCSE of 0.40, but
#    200,000 draws of the same program give 5.36 (MCSE 0.45; largest draw
#    482.5, P(theta > 100) = 0.0005). The mean (3.50 against 3.46, MCSE 0.03)
#    and the bounds (1.29 and 8.84 against 1.30 and 8.74) agree. The SD of
#    such a tail, and its MCSE, are unreliable from a few thousand draws
#    (2026-12-21).
EXEMPT_SD <- list(bayes_negbin = "theta(NB)")

# Checks expected to fail because of a gap of the engine, not of the export; they do not
# fail the run. A listed check that fails is printed as "known engine gap", one that passes
# as "no longer failing". The 17 checks it held first (posterior of the SDs of a random term
# too narrow with a predictor far from zero, 2026-12-22) pass since the engine fits such
# terms in the coordinates of the centered effects.
#  - bayes_gam_M_K, bounds of s(NumVert).9 (83 binary observations): the bounds of the
#    coefficients of a smooth come from the stored mixture, rescaled to the corrected mean and
#    SD (as in predict()), which does not have all the skewness of the posterior; those of the
#    parametric coefficients come from the candidates of the importance sampling
#    (hyper_integrate in regression.cpp). Phonometrica [1.48, 14.56], Stan [0.44, 17.57], with
#    a posterior SD of 4.5; the means (6.06, 6.14) and SDs (4.43, 4.51) agree (2026-12-22).
KNOWN_GAPS <- read.table(header = TRUE, sep = ";", strip.white = TRUE, colClasses = "character", text = "
    export            ; model ; parameter         ; summary
    bayes_gam_M_K     ; m1    ; s(NumVert).9      ; 2.5%
    bayes_gam_M_K     ; m1    ; s(NumVert).9      ; 97.5%
")

# Sampling iterations per chain of single exports, where the 2,000 of fit_bayes.R are too
# few (PHON_STAN_ITER, if set, wins).
#  - bayes_rs_gaussian: m4 mixes slowly. At 2,000 iterations, R-hat is 1.0114 for
#    cor(Intercept,c[lo]|g) and cor(c[lo],year|g) (bulk ESS 600); at 4,000 it is 1.0050
#    (2026-12-22).
ITERATIONS <- c(bayes_rs_gaussian = 4000)
iterations <- function(tag) {
    set <- Sys.getenv("PHON_STAN_ITER")
    if (nzchar(set)) as.numeric(set) else if (tag %in% names(ITERATIONS)) ITERATIONS[[tag]] else 2000
}

MAX_DIVERGENT <- 0.001 # share of the post-warmup transitions
TOL_MC <- 4       # in Monte Carlo standard errors
TOL_FLOOR <- 0.01 # in posterior SDs

# The tolerances of the Bayesian suite for the fixed-effects models (see the
# header): (rel, abs) per summary, coefficients and dispersion parameters.
SUITE <- list(mean = c(0.20, 0.02), sd = c(0.20, 0.05), ci = c(0.40, 0.10),
              hyper_mean = c(0.25, 0.05), hyper_sd = c(0.30, 0.05), hyper_ci = c(0.40, 0.15))
SUITE_STUDENT <- modifyList(SUITE, list(hyper_mean = c(0.30, 0.05), hyper_sd = c(0.35, 0.05)))
# The overrides of the suite for one parameter: tol_slope["hyper[nu(student)]_mean_rel"]
# (0.75) and tol_slope["hyper[nu(student)]_ci_rel"] (1.10) in test_student.phon, for
# M3 and M4. The header of that file documents the gap (Phonometrica's nu is 0.5 to
# 0.6 posterior SD above brms on these two models).
NU_SLOPES <- list(`nu(student)` = list(hyper_mean = c(0.75, 0.05), hyper_ci = c(1.10, 0.15)))
SUITE_OVERRIDE <- list(bayes_refmix_student_M3 = NU_SLOPES, bayes_refmix_student_M4 = NU_SLOPES)
# The tolerances of test_gam.phon (gam_tolerance()): in units of Stan's SD for the means and
# the bounds, relative for the SDs, with a share of the bound itself for the bounds.
GAM <- list(mean = 0.10, sd = 0.05, hyper_sd = 0.10, ci = 0.10, ci_rel = 0.05)
GAM_CI_REL <- c(bayes_gam_M_K = 0.10)   # gam_tolerance_small_sample(), hyperparameters only
suite_tol <- function(rel_abs, sd) pmax(rel_abs[[1]] * pmax(abs(sd), 1), rel_abs[[2]])

# The family of each model of an export, from the header of its program,
# with "+re" for a model with random terms ("gaussian+re") and "+gam" for one with smooths.
model_families <- function(dir, ids) {
    vapply(ids, function(id) {
        head <- readLines(file.path(dir, "stan", id, "model.stan"), n = 6, encoding = "UTF-8")
        line <- grep("^// Family:", head, value = TRUE)[1]
        paste0(sub("^// Family: ([a-z]+),.*$", "\\1", line), if (grepl("; random terms ", line)) "+re" else if (grepl("; smooth terms ", line)) "+gam" else "")
    }, "")
}

# Compilation without debugging information (see the header).
if (Sys.getenv("R_MAKEVARS_USER") == "" && !file.exists("~/.R/Makevars")) {
    makevars <- tempfile("Makevars")
    writeLines(paste0(c("CXXFLAGS", "CXX14FLAGS", "CXX17FLAGS"), " = -O2 -g0"), makevars)
    Sys.setenv(R_MAKEVARS_USER = makevars)
}

# Run fit_bayes.R in `dir` with chains in sequence; returns the exit status
# and the output, which is also kept in fit_bayes.log.
run_fit_bayes <- function(dir) {
    old <- setwd(dir)
    on.exit(setwd(old))
    t0 <- proc.time()[["elapsed"]]
    unlink("bayesian_comparison.csv")
    out <- suppressWarnings(system2("Rscript", "fit_bayes.R", stdout = TRUE, stderr = TRUE,
                                    env = c("PHON_STAN_CORES=1",
                                            sprintf("PHON_STAN_ITER=%.0f", iterations(basename(dir))))))
    status <- attr(out, "status")
    writeLines(out, "fit_bayes.log")
    list(status = if (is.null(status)) 0L else as.integer(status), out = out,
         secs = proc.time()[["elapsed"]] - t0,
         cmp = if (file.exists("bayesian_comparison.csv"))
                   read.csv("bayesian_comparison.csv", check.names = FALSE, fileEncoding = "UTF-8") else NULL,
         n_models = if (file.exists("bayesian_estimates.csv"))
                        length(unique(read.csv("bayesian_estimates.csv", colClasses = "character")$model)) else NA)
}

# The rows of a comparison table outside the tolerances of their family, with
# the reason; attribute "ratio": the largest |difference| / tolerance of each
# row; attribute "failed": one row per failed check, with its numbers. `fam` is
# the family of each row, `override` the tolerances of single parameters.
outside <- function(cmp, fam, skip_sd = rep(FALSE, nrow(cmp)), override = NULL, tag = "") {
    sd_s <- cmp$stan_sd
    gam <- grepl("[+]gam$", fam)
    hyper <- !grepl("^beta\\[", cmp$stan)
    gauss <- fam == "gaussian"   # without random effects: exact up to quadrature
    tol <- function(mcse, coef, hyp, bound = 0) {
        out <- TOL_MC * mcse + TOL_FLOOR * sd_s
        ci_rel <- ifelse(hyper & tag %in% names(GAM_CI_REL), GAM_CI_REL[tag], GAM$ci_rel)
        of_gam <- switch(coef, mean = GAM$mean, sd = ifelse(hyper, GAM$hyper_sd, GAM$sd), ci = GAM$ci) * sd_s +
            if (coef == "ci") ci_rel * abs(bound) else 0
        out[gam] <- (TOL_MC * mcse + of_gam)[gam]
        for (i in which(!gauss & !gam)) {
            s <- if (sub("[+]re$", "", fam[i]) == "student") SUITE_STUDENT else SUITE
            s <- modifyList(s, as.list(override[[cmp$parameter[i]]]))
            out[i] <- TOL_MC * mcse[i] + suite_tol(s[[if (hyper[i]) hyp else coef]], sd_s[i])
        }
        out
    }
    why <- character(nrow(cmp))
    ratio <- rep(0, nrow(cmp))
    failed <- NULL
    check <- function(a, b, lim, what, rows = rep(TRUE, nrow(cmp))) {
        r <- abs(a - b) / lim
        r[!rows | is.na(r)] <- 0
        ratio <<- pmax(ratio, r)
        bad <- r > 1
        why[bad] <<- paste0(why[bad], ifelse(nzchar(why[bad]), "; ", ""), what)
        failed <<- rbind(failed, data.frame(model = cmp$model[bad], parameter = cmp$parameter[bad],
                                            summary = rep(what, sum(bad)), phon = a[bad], stan = b[bad], tol = lim[bad]))
    }
    check(cmp$phon_mean, cmp$stan_mean, tol(cmp$mcse_mean, "mean", "hyper_mean"), "mean")
    check(cmp$phon_sd, cmp$stan_sd, tol(cmp$mcse_sd, "sd", "hyper_sd"), "sd", rows = !skip_sd)
    check(cmp$phon_lower, cmp$stan_lower, tol(cmp$mcse_lower, "ci", "hyper_ci", cmp$stan_lower), "2.5%")
    check(cmp$phon_upper, cmp$stan_upper, tol(cmp$mcse_upper, "ci", "hyper_ci", cmp$stan_upper), "97.5%")
    check(cmp$phon_median, cmp$stan_median, tol(cmp$mcse_median, "mean", "hyper_mean"), "median",
          rows = gauss & !is.na(cmp$phon_median))
    attr(why, "ratio") <- ratio
    attr(why, "failed") <- failed
    why
}

# The failed checks of `why` that are not in KNOWN_GAPS, as text; prints the
# listed ones that fail and those that no longer do.
unexpected <- function(tag, cmp, why) {
    failed <- attr(why, "failed")
    key <- function(x) paste(x$model, x$parameter, x$summary, sep = "\r")
    gaps <- KNOWN_GAPS[KNOWN_GAPS$export == tag, ]
    for (i in seq_len(nrow(gaps))) {
        g <- gaps[i, ]
        k <- match(key(g), key(failed))
        name <- paste(g$model, g$parameter, g$summary)
        if (!any(cmp$model == g$model & cmp$parameter == g$parameter))
            fail(tag, paste0("KNOWN_GAPS names a parameter that is not in the export: ", name))
        else if (is.na(k))
            cat(sprintf("     %-28s no longer failing, remove it from the list: %s\n", tag, name))
        else
            cat(sprintf("     %-28s known engine gap: %s: Phonometrica %.4g, Stan %.4g, difference %.4g, tolerance %.4g\n",
                        tag, name, failed$phon[k], failed$stan[k], abs(failed$phon[k] - failed$stan[k]), failed$tol[k]))
    }
    new <- failed[!key(failed) %in% key(gaps), ]
    sprintf("%s %s (%s)", new$model, new$parameter, new$summary)
}

show <- function(cmp, why = NULL) {
    x <- data.frame(model = cmp$model, parameter = cmp$parameter, d = cmp$d, u = cmp$u, r = cmp$r,
                    `r.mcse` = cmp$mcse_sd / cmp$stan_sd, rhat = cmp$rhat, ess.bulk = cmp$ess_bulk,
                    ess.tail = cmp$ess_tail, check.names = FALSE)
    if (!is.null(why)) x$`diff/tol` <- attr(why, "ratio")
    print(format(x, digits = 3), row.names = FALSE)
}

failures <- 0L
fail <- function(tag, msg) {
    cat(sprintf("FAIL %-28s %s\n", tag, msg))
    failures <<- failures + 1L
}

t_start <- proc.time()[["elapsed"]]
dirs <- list.dirs(out_dir, recursive = FALSE)
dirs <- dirs[file.exists(file.path(dirs, "fit_bayes.R")) & file.exists(file.path(dirs, "bayesian_estimates.csv")) &
             !grepl("^mutation_", basename(dirs)) & vapply(basename(dirs), selected, logical(1))]
if (length(dirs) == 0 && is.null(only))
    stop("no exported folder with fit_bayes.R in ", out_dir,
         if (long) " (the long half needs the exports of export_bayes_references.phon)" else "")

# ── 1. Every export ──────────────────────────────────────────────────
ran <- list()   # the comparison table of each export run here
cat("== Stan: run each generated fit_bayes.R and compare\n")
for (dir in dirs) {
    tag <- basename(dir)
    r <- run_fit_bayes(dir)
    n_passed <- sum(grepl("^Design check: passed", r$out))
    if (r$status != 0) { fail(tag, sprintf("fit_bayes.R exited with status %d (see fit_bayes.log)", r$status)); next }
    if (n_passed != r$n_models) { fail(tag, sprintf("design check passed for %d of %d models", n_passed, r$n_models)); next }
    if (is.null(r$cmp)) { fail(tag, "no bayesian_comparison.csv"); next }
    cmp <- r$cmp
    # Models with smooth terms: the penalty check (NA for the others).
    if (!is.null(cmp$penalty_check) && !all(cmp$penalty_check %in% c("passed", NA))) { fail(tag, "penalty check not passed"); next }
    ran[[tag]] <- cmp
    fam <- model_families(dir, unique(cmp$model))[cmp$model]
    bad <- character(0)
    if (any(cmp$rhat > 1.01)) bad <- c(bad, sprintf("R-hat %.3f", max(cmp$rhat)))
    n_trans <- as.numeric(Sys.getenv("PHON_STAN_CHAINS", "4")) * iterations(tag)
    n_div <- max(cmp$divergences)
    if (n_div > MAX_DIVERGENT * n_trans) bad <- c(bad, sprintf("%d of %.0f transitions divergent", n_div, n_trans))
    if (any(cmp$max_treedepth > 0.01 * n_trans))
        bad <- c(bad, sprintf("%d of %.0f transitions at the maximum tree depth", max(cmp$max_treedepth), n_trans))
    why <- outside(cmp, fam, skip_sd = cmp$parameter %in% EXEMPT_SD[[tag]], override = SUITE_OVERRIDE[[tag]], tag = tag)
    if (any(grepl("[+]gam$", fam) & is.na(cmp$penalty_check))) { fail(tag, "a model with smooth terms has no penalty check"); next }
    tol_kind <- paste(unique(ifelse(fam == "gaussian", "Monte Carlo", paste0("suite (", fam, ")"))), collapse = ", ")
    new <- unexpected(tag, cmp, why)
    if (length(new) > 0)
        bad <- c(bad, paste0("outside the tolerance (", tol_kind, "): ", paste(new, collapse = ", ")))
    i <- which.max(ifelse(is.na(cmp$d), -1, abs(cmp$d)))
    stats <- sprintf(paste0("%d model(s), %d parameters, divergences %d, tree depth hits %d, min ESS %.0f, ",
                            "max |d| = %.3f (u = %.3f), max |r - 1| = %.3f, max diff/tol = %.2f, tolerance: %s, %.0f s"),
                     r$n_models, nrow(cmp), max(cmp$divergences), max(cmp$max_treedepth),
                     min(cmp$ess_bulk, cmp$ess_tail), abs(cmp$d[i]), cmp$u[i], max(abs(cmp$r - 1), na.rm = TRUE),
                     max(attr(why, "ratio")), tol_kind, r$secs)
    if (n_div > 0 && n_div <= MAX_DIVERGENT * n_trans)
        stats <- paste0(stats, sprintf("; warning: %d of %.0f transitions divergent", n_div, n_trans))
    if (length(bad) > 0) {
        fail(tag, paste(c(bad, stats), collapse = "; "))
        show(cmp, why)
        next
    }
    cat(sprintf("ok   %-28s %s\n", tag, stats))
    show(cmp, why)
}

# The reference of an export with smooth terms: the largest |difference| / tolerance of each
# parameter (4. in the header), with the differences in SDs of the reference.
GAM_REFS <- c(setNames(lapply(c("M_A", "M_RE", "M_BY", "M_TE", "M_BIN", "M_POIS", "M_NB", "M_T", "M_K"),
                              function(m) c("gam", m)), paste0("bayes_gam_", c("M_A", "M_RE", "M_BY", "M_TE", "M_BIN",
                                                                               "M_POIS", "M_NB", "M_T", "M_K"))),
              list(bayes_gam_A_hz = c("student_gam_units", "A_hz")))
ref_dir <- normalizePath(file.path(here, "..", "bayesian"))
against_gam_reference <- function(cmp, tag) {
    ref <- jsonlite::fromJSON(file.path(ref_dir, paste0("reference_", GAM_REFS[[tag]][1], ".json")),
                              simplifyVector = TRUE)$models[[GAM_REFS[[tag]][2]]]
    n_beta <- length(ref$beta$post_mean); n_par <- length(ref$fixef$names)
    basis <- rep(NA_real_, n_beta - n_par)   # the references have no bounds for these coefficients
    # The reference writes "voweli" for "vowel[i]"; the brackets of "sd(te(x*z))[x]" stay.
    names_cmp <- ifelse(seq_len(nrow(cmp)) <= n_par, gsub("[][]", "", cmp$parameter), cmp$parameter)
    if (nrow(cmp) != n_beta + length(ref$hyper$names) || !identical(names_cmp[seq_len(n_par)], ref$fixef$names) ||
        !identical(cmp$parameter[-seq_len(n_beta)], ref$hyper$names))
        return("the parameters do not match those of the reference")
    lim <- function(mcse) 2 * (TOL_MC * mcse + TOL_FLOOR * cmp$stan_sd)
    x <- data.frame(parameter = cmp$parameter,
                    mean = cmp$stan_mean - c(ref$beta$post_mean, ref$hyper$post_mean),
                    sd = cmp$stan_sd - c(ref$beta$post_sd, ref$hyper$post_sd),
                    lower = cmp$stan_lower - c(ref$fixef$ci_lower, basis, ref$hyper$ci_lower),
                    upper = cmp$stan_upper - c(ref$fixef$ci_upper, basis, ref$hyper$ci_upper))
    rsd <- c(ref$beta$post_sd, ref$hyper$post_sd)
    ratio <- pmax(abs(x$mean) / lim(cmp$mcse_mean), abs(x$sd) / lim(cmp$mcse_sd), abs(x$lower) / lim(cmp$mcse_lower),
                  abs(x$upper) / lim(cmp$mcse_upper), na.rm = TRUE)
    data.frame(parameter = cmp$parameter, d.ref = x$mean / rsd, r.ref = cmp$stan_sd / rsd, lower.ref = x$lower / rsd,
               upper.ref = x$upper / rsd, u = cmp$u, `diff/tol` = ratio, check.names = FALSE)
}

# ── 2. Mutations ─────────────────────────────────────────────────────
mutate <- function(from, to, edit = identity, edit_script = NULL, edit_model = NULL) {
    src <- file.path(out_dir, from)
    dst <- file.path(out_dir, to)
    unlink(dst, recursive = TRUE)
    dir.create(dst)
    file.copy(list.files(src, full.names = TRUE), dst, recursive = TRUE)
    unlink(file.path(dst, c("fit_bayes.log", "bayesian_comparison.csv")))
    if (!is.null(edit_script)) {
        f <- file.path(dst, "fit_bayes.R")
        old <- paste(readLines(f, encoding = "UTF-8", warn = FALSE), collapse = "\n")
        new <- edit_script(old)
        stopifnot(!identical(old, new))
        writeLines(new, f, useBytes = TRUE)
    }
    if (!is.null(edit_model)) {
        f <- file.path(dst, "stan", "m1", "model.stan")
        old <- paste(readLines(f, encoding = "UTF-8", warn = FALSE), collapse = "\n")
        new <- edit_model(old)
        stopifnot(!identical(old, new))
        writeLines(new, f, useBytes = TRUE)
    }
    for (json in list.files(file.path(dst, "stan"), pattern = "^data\\.json$", recursive = TRUE, full.names = TRUE)) {
        j <- jsonlite::fromJSON(json, simplifyVector = FALSE)
        j <- edit(j)
        jsonlite::write_json(j, json, auto_unbox = TRUE, digits = NA, pretty = TRUE)
    }
    dst
}

if (!long && selected("mutations")) {
cat("\n== Mutations\n")
if (dir.exists(file.path(out_dir, "bayes_default"))) {
    # Column 3 of X (the indicator of f[c]) shifted down by one row.
    dst <- mutate("bayes_default", "mutation_shifted_column", function(j) {
        col <- vapply(j$X, function(row) row[[3]], numeric(1))
        col <- c(col[length(col)], col[-length(col)])
        for (i in seq_along(j$X)) j$X[[i]][[3]] <- col[i]
        j
    })
    r <- run_fit_bayes(dst)
    line <- grep("^Design check:", r$out, value = TRUE)
    if (r$status != 0 && length(line) == 1 && grepl("^Design check: failed", line))
        cat(sprintf("ok   %-28s %s; exit status %d\n", "mutation_shifted_column", line, r$status))
    else
        fail("mutation_shifted_column", sprintf("expected a failed design check and a non-zero status, got: %s (status %d)",
                                                paste(line, collapse = " | "), r$status))
} else fail("mutation_shifted_column", "no bayes_default export")

if (dir.exists(file.path(out_dir, "bayes_small"))) {
    # The prior SD of x (row 2 of C) divided by 10.
    dst <- mutate("bayes_small", "mutation_prior_sd", function(j) {
        j$prior_sd[[2]] <- j$prior_sd[[2]] / 10
        j
    })
    r <- run_fit_bayes(dst)
    passed <- any(grepl("^Design check: passed", r$out))
    why <- if (!is.null(r$cmp)) outside(r$cmp, rep("gaussian", nrow(r$cmp))) else character(0)
    if (r$status == 0 && passed && any(nzchar(why))) {
        cat(sprintf("ok   %-28s design check passed; outside Monte Carlo error: %s\n", "mutation_prior_sd",
                    paste0(r$cmp$parameter[nzchar(why)], " (", why[nzchar(why)], ")", collapse = ", ")))
        show(r$cmp)
    } else {
        fail("mutation_prior_sd", "the changed prior SD was not detected by the comparison")
        if (!is.null(r$cmp)) show(r$cmp)
    }
} else fail("mutation_prior_sd", "no bayes_small export")

if (dir.exists(file.path(out_dir, "bayes_binomial_text"))) {
    # The binary response reversed: 1 - y.
    dst <- mutate("bayes_binomial_text", "mutation_reversed_response", function(j) {
        j$y <- lapply(j$y, function(v) 1L - as.integer(v))
        j
    })
    r <- run_fit_bayes(dst)
    line <- grep("^Design check:", r$out, value = TRUE)
    if (r$status != 0 && length(line) == 1 && grepl("^Design check: failed", line))
        cat(sprintf("ok   %-28s %s; exit status %d\n", "mutation_reversed_response", line, r$status))
    else
        fail("mutation_reversed_response", sprintf("expected a failed design check and a non-zero status, got: %s (status %d)",
                                                   paste(line, collapse = " | "), r$status))
} else fail("mutation_reversed_response", "no bayes_binomial_text export")

if (dir.exists(file.path(out_dir, "bayes_negbin"))) {
    # The prior of theta changed from Gamma(1, 0.01) to Gamma(50, 50), which
    # holds theta near 1 (its posterior mean is near 2.8 under the default).
    dst <- mutate("bayes_negbin", "mutation_dispersion_prior", function(j) {
        j$nb_theta_shape <- 50
        j$nb_theta_rate <- 50
        j
    })
    r <- run_fit_bayes(dst)
    passed <- any(grepl("^Design check: passed", r$out))
    why <- if (!is.null(r$cmp)) outside(r$cmp, rep("negbin", nrow(r$cmp))) else character(0)
    if (r$status == 0 && passed && any(nzchar(why))) {
        cat(sprintf("ok   %-28s design check passed; outside the tolerance: %s\n", "mutation_dispersion_prior",
                    paste0(r$cmp$parameter[nzchar(why)], " (", why[nzchar(why)], ")", collapse = ", ")))
        show(r$cmp, why)
    } else {
        fail("mutation_dispersion_prior", "the changed prior of theta was not detected by the comparison")
        if (!is.null(r$cmp)) show(r$cmp, why)
    }
} else fail("mutation_dispersion_prior", "no bayes_negbin export")

if (dir.exists(file.path(out_dir, "bayes_re_crossed"))) {
    # Observation 1 moved to the next level of its first random term.
    dst <- mutate("bayes_re_crossed", "mutation_moved_observation", function(j) {
        j$idx_1[[1]] <- as.integer(j$idx_1[[1]]) %% as.integer(j$J_1) + 1L
        j
    })
    r <- run_fit_bayes(dst)
    line <- grep("^Design check:", r$out, value = TRUE)
    if (r$status != 0 && length(line) == 1 && grepl("^Design check: failed", line))
        cat(sprintf("ok   %-28s %s; exit status %d\n", "mutation_moved_observation", line, r$status))
    else
        fail("mutation_moved_observation", sprintf("expected a failed design check and a non-zero status, got: %s (status %d)",
                                                   paste(line, collapse = " | "), r$status))
} else fail("mutation_moved_observation", "no bayes_re_crossed export")

if (dir.exists(file.path(out_dir, "bayes_re_gaussian"))) {
    # The rate of the PC prior of sd(Intercept|g) multiplied by 100: the prior
    # then holds the SD of the 6 speakers near 0.
    dst <- mutate("bayes_re_gaussian", "mutation_sd_prior", function(j) {
        j$sd_1_rate <- list(100 * as.numeric(j$sd_1_rate[[1]]))
        j
    })
    r <- run_fit_bayes(dst)
    passed <- any(grepl("^Design check: passed", r$out))
    why <- if (!is.null(r$cmp)) outside(r$cmp, rep("gaussian+re", nrow(r$cmp))) else character(0)
    if (r$status == 0 && passed && any(nzchar(why))) {
        cat(sprintf("ok   %-28s design check passed; outside the tolerance: %s\n", "mutation_sd_prior",
                    paste0(r$cmp$parameter[nzchar(why)], " (", why[nzchar(why)], ")", collapse = ", ")))
        show(r$cmp, why)
    } else {
        fail("mutation_sd_prior", "the changed prior of the SD of the random intercept was not detected by the comparison")
        if (!is.null(r$cmp)) show(r$cmp, why)
    }
} else fail("mutation_sd_prior", "no bayes_re_gaussian export")

if (dir.exists(file.path(out_dir, "bayes_rs_few"))) {
    # T_1 replaced by the identity: the priors then act on the covariance of
    # the effects as written, at year 0.
    identity_T <- function(j) {
        stopifnot(!is.null(j$T_1))
        j$T_1 <- lapply(seq_along(j$T_1), function(a) lapply(seq_along(j$T_1), function(b) as.integer(a == b)))
        j
    }
    dst <- mutate("bayes_rs_few", "mutation_identity_T", identity_T)
    r <- run_fit_bayes(dst)
    line <- grep("^Design check:", r$out, value = TRUE)
    if (r$status != 0 && length(line) == 2 && all(grepl("^Design check: failed .*T_1\\[1, 2\\]", line)))
        cat(sprintf("ok   %-28s %s; exit status %d\n", "mutation_identity_T", line[1], r$status))
    else
        fail("mutation_identity_T", sprintf("expected a failed design check and a non-zero status, got: %s (status %d)",
                                            paste(line, collapse = " | "), r$status))

    # Each of these must pass the design check and fail the comparison.
    in_comparison <- function(tag, edit, edit_script = NULL, what) {
        r <- run_fit_bayes(mutate("bayes_rs_few", tag, edit, edit_script))
        passed <- any(grepl("^Design check: passed", r$out))
        why <- if (!is.null(r$cmp)) outside(r$cmp, rep("gaussian+re", nrow(r$cmp))) else character(0)
        if (r$status == 0 && passed && any(nzchar(why))) {
            cat(sprintf("ok   %-28s design check passed; outside the tolerance: %s\n", tag,
                        paste0(r$cmp$model[nzchar(why)], " ", r$cmp$parameter[nzchar(why)], " (", why[nzchar(why)], ")",
                               collapse = ", ")))
        } else {
            fail(tag, paste(what, "was not detected by the comparison"))
        }
        if (!is.null(r$cmp)) show(r$cmp, why)
    }
    in_comparison("mutation_identity_T_unchecked", identity_T, what = "the identity matrix T",
                  edit_script = function(x) gsub("numeric = list\\(character\\(0\\), c\\(\"[a-z]+\"\\)\\),", "", x))
    in_comparison("mutation_lkj", function(j) { j$lkj_eta <- 100; j }, what = "the changed LKJ prior")
} else fail("mutation_identity_T", "no bayes_rs_few export")

if (all(dir.exists(file.path(out_dir, c("bayes_gam_M_BIN", "bayes_gam_M_TE"))))) {
    # Caught by a check: the model is not sampled.
    in_check <- function(tag, pattern, ...) {
        r <- run_fit_bayes(mutate("bayes_gam_M_BIN", tag, ...))
        line <- grep("^(Design|Penalty) check:", r$out, value = TRUE)
        if (r$status != 0 && is.null(r$cmp) && length(line) >= 1 && grepl(pattern, line[length(line)]))
            cat(sprintf("ok   %-28s %s; exit status %d\n", tag, line[length(line)], r$status))
        else
            fail(tag, sprintf("expected \"%s\" and a non-zero status, got: %s (status %d)", pattern,
                              paste(line, collapse = " | "), r$status))
    }
    in_check("mutation_smooth_column", "^Design check: failed .*coefficient s\\(duration\\)[.]2", function(j) {
        col <- vapply(j$X, function(row) row[[5]], numeric(1))
        col <- c(col[length(col)], col[-length(col)])
        for (i in seq_along(j$X)) j$X[[i]][[5]] <- col[i]
        j
    })
    # The knots of mgcv are at quantiles of the predictor, as Phonometrica's: here, equally spaced.
    in_check("mutation_knots", "^Design check: failed .*coefficient s\\(duration\\)", edit_script = function(x)
        sub("data = d1, fit = FALSE", paste("data = d1, fit = FALSE, knots = list(duration =",
                                            "seq(min(d1$duration), max(d1$duration), length.out = 8))"), x, fixed = TRUE))
    in_check("mutation_penalty", "^Penalty check: failed .*S_1\\[(2, 3|3, 2)\\]", function(j) {
        j$S_1[[2]][[3]] <- j$S_1[[3]][[2]] <- 1.01 * j$S_1[[2]][[3]]
        j
    })
    times_3 <- function(j) { j$c_1 <- list(3 * j$c_1[[1]]); j }
    in_check("mutation_reference_sd", "^Penalty check: failed .*c_1\\[1\\]", times_3)

    # Not caught by the checks, which do not run without mgcv: the posterior must differ from the reference.
    no_mgcv <- function(x) sub("\n.has_mgcv <- [^\n]*", "\n.has_mgcv <- FALSE", x)
    in_reference <- function(from, tag, what, ...) {
        r <- run_fit_bayes(mutate(from, tag, edit_script = no_mgcv, ...))
        not_run <- sum(grepl("^(Design|Penalty) check: not run .*mgcv, which is not installed", r$out))
        x <- if (!is.null(r$cmp)) against_gam_reference(r$cmp, from)
        if (r$status == 0 && not_run == 2 && is.data.frame(x) && any(x$`diff/tol` > 1)) {
            bad <- x[order(-x$`diff/tol`), ][seq_len(min(4, sum(x$`diff/tol` > 1))), ]
            cat(sprintf("ok   %-28s checks not run; %d of %d parameters differ from the reference: %s\n", tag,
                        sum(x$`diff/tol` > 1), nrow(x),
                        paste(sprintf("%s (d %.2f, r %.2f, diff/tol %.1f)", bad$parameter, bad$d.ref, bad$r.ref,
                                      bad$`diff/tol`), collapse = ", ")))
        } else fail(tag, sprintf("%s was not detected by the reference (status %d, %d of 2 checks not run)", what,
                                 r$status, not_run))
    }
    in_reference("bayes_gam_M_BIN", "mutation_reference_sd_unchecked", "the changed reference SD", edit = times_3)
    in_reference("bayes_gam_M_TE", "mutation_swapped_penalties", "the swap of the penalties", edit = function(j) {
        S <- j$S_1_1
        j$S_1_1 <- j$S_1_2
        j$S_1_2 <- S
        j
    })
    in_reference("bayes_gam_M_TE", "mutation_no_determinant", "the missing log-determinant", edit_model = function(x)
        sub("\n  z_1 ~ std_normal();", paste0("\n  z_1 ~ std_normal();\n  target += -0.5 * log_determinant_spd(A_1_1 / ",
                                                "square(tau_1[1]) + A_1_2 / square(tau_1[2]));"), x, fixed = TRUE))
} else fail("mutation_smooth_column", "no bayes_gam_M_BIN or bayes_gam_M_TE export")
}

# ── 3. Without the comparison ────────────────────────────────────────
for (tag in c("bayes_no_comparison", "bayes_re_no_comparison", "bayes_rs_no_comparison", "bayes_gam_no_comparison")) {
    if (!selected(tag)) next
    cat("\n== Export without the comparison\n")
    dir <- file.path(out_dir, tag)
    if (!dir.exists(dir)) {
        fail(tag, "no such export")
    } else {
        r <- run_fit_bayes(dir)
        line <- grep("^Design check:", r$out, value = TRUE)
        table_head <- grep("^ *parameter +mean +sd +lower +upper +Rhat +ESS.bulk +ESS.tail", r$out)
        bad <- character(0)
        if (r$status != 0) bad <- c(bad, sprintf("exit status %d", r$status))
        if (length(line) != 1 || !grepl("^Design check: passed", line)) bad <- c(bad, "design check not passed")
        if (file.exists(file.path(dir, "bayesian_comparison.csv"))) bad <- c(bad, "bayesian_comparison.csv written")
        if (length(table_head) != 1) bad <- c(bad, "no table of Stan's summaries in the output")
        if (length(bad) > 0) fail(tag, paste(bad, collapse = "; "))
        else {
            cat(sprintf("ok   %-28s %s; no bayesian_comparison.csv; %.0f s\n", tag, line, r$secs))
            cat(r$out[table_head:(table_head + 6)], sep = "\n")
        }
    }
}

# ── 4. The brms references ───────────────────────────────────────────
# Each export and its reference: the file reference_<file>.json and the model.
REFS <- list(bayes_ref_gaussian = c("gaussian", "M1"), bayes_ref_binomial = c("binomial", "M1"),
             bayes_ref_poisson = c("poisson", "M1"), bayes_ref_negbin = c("negbin", "M1"),
             bayes_ref_beta = c("beta", "M1"), bayes_ref_student = c("student", "M1"))
if (long) {
    REFS <- list()
    for (tag in basename(dirs)) {
        m <- regmatches(tag, regexec("^bayes_refmix_(mixed_units|.+(?=_[^_]+$))_(.+)$", tag, perl = TRUE))[[1]]
        if (length(m) == 3) REFS[[tag]] <- m[2:3]
    }
}
todo <- REFS[vapply(names(REFS), function(t) long || is.null(only) || t %in% only || "references" %in% only, logical(1))]
if (length(todo) > 0) cat("\n== Stan's posterior of the exported programs against the brms references\n")
for (tag in names(todo)) {
    fam <- paste(todo[[tag]], collapse = " ")
    cmp <- ran[[tag]]
    csv <- file.path(out_dir, tag, "bayesian_comparison.csv")
    if (is.null(cmp) && file.exists(csv)) cmp <- read.csv(csv, check.names = FALSE, fileEncoding = "UTF-8")
    if (is.null(cmp)) { fail(paste0("reference_", fam), paste("no comparison table for", tag)); next }
    ref <- jsonlite::fromJSON(file.path(ref_dir, paste0("reference_", todo[[tag]][1], ".json")),
                              simplifyVector = TRUE)$models[[todo[[tag]][2]]]
    rn <- c(ref$fixef$names, ref$hyper$names)
    rmean <- c(ref$fixef$post_mean, ref$hyper$post_mean)
    rsd <- c(ref$fixef$post_sd, ref$hyper$post_sd)
    rlo <- c(ref$fixef$ci_lower, ref$hyper$ci_lower)
    rhi <- c(ref$fixef$ci_upper, ref$hyper$ci_upper)
    # The references do not hold the correlations of the random terms.
    n_cor <- sum(grepl("^cor\\(", cmp$parameter))
    if (!any(grepl("^cor", rn))) cmp <- cmp[!grepl("^cor\\(", cmp$parameter), , drop = FALSE]
    # brms' names are Phonometrica's without the brackets of the levels.
    i <- match(gsub("[][]", "", cmp$parameter), rn)
    if (anyNA(i) || length(rn) != nrow(cmp)) {
        fail(paste0("reference_", fam), sprintf("parameters do not match: %s against %s",
                                                paste(cmp$parameter, collapse = ", "), paste(rn, collapse = ", ")))
        next
    }
    lim <- function(mcse) 2 * (TOL_MC * mcse + TOL_FLOOR * cmp$stan_sd)
    ratio <- pmax(abs(cmp$stan_mean - rmean[i]) / lim(cmp$mcse_mean), abs(cmp$stan_sd - rsd[i]) / lim(cmp$mcse_sd),
                  abs(cmp$stan_lower - rlo[i]) / lim(cmp$mcse_lower), abs(cmp$stan_upper - rhi[i]) / lim(cmp$mcse_upper))
    x <- data.frame(parameter = cmp$parameter, d.ref = (cmp$stan_mean - rmean[i]) / rsd[i], r.ref = cmp$stan_sd / rsd[i],
                    lower.ref = (cmp$stan_lower - rlo[i]) / rsd[i], upper.ref = (cmp$stan_upper - rhi[i]) / rsd[i],
                    u = cmp$u, `diff/tol` = ratio, check.names = FALSE)
    k <- which.max(abs(x$d.ref))
    stats <- sprintf("%d parameters%s, max |d| = %.3f (u = %.3f), max |r - 1| = %.3f, max diff/tol = %.2f",
                     nrow(x), if (n_cor > 0) sprintf(" (%d correlations not in the reference)", n_cor) else "",
                     abs(x$d.ref[k]), x$u[k], max(abs(x$r.ref - 1)), max(ratio))
    if (any(ratio > 1))
        fail(paste0("reference_", fam), paste0("Stan differs from brms beyond 2 (4 MCSE + 0.01 SD): ",
                                               paste(cmp$parameter[ratio > 1], collapse = ", "), "; ", stats))
    else
        cat(sprintf("ok   %-28s %s\n", paste0("reference_", fam), stats))
    print(format(x, digits = 3), row.names = FALSE)
}

# The references of the models with smooth terms.
from_run <- function(tag) {
    csv <- file.path(out_dir, tag, "bayesian_comparison.csv")
    if (!is.null(ran[[tag]])) ran[[tag]]
    else if (file.exists(csv)) read.csv(csv, check.names = FALSE, fileEncoding = "UTF-8")
}
wanted <- function(tag) !long && (is.null(only) || tag %in% only || "references" %in% only)
gam_todo <- Filter(wanted, names(GAM_REFS))
if (length(gam_todo) > 0) cat("\n== Stan's posterior of the exported programs against the references with smooth terms\n")
for (tag in gam_todo) {
    name <- paste("reference_", paste(GAM_REFS[[tag]], collapse = " "), sep = "")
    cmp <- from_run(tag)
    if (is.null(cmp)) { fail(name, paste("no comparison table for", tag)); next }
    x <- against_gam_reference(cmp, tag)
    if (!is.data.frame(x)) { fail(name, x); next }
    k <- which.max(abs(x$d.ref))
    stats <- sprintf("%d parameters, max |d| = %.3f (u = %.3f), SD ratios %.3f to %.3f, max diff/tol = %.2f", nrow(x),
                     abs(x$d.ref[k]), x$u[k], min(x$r.ref), max(x$r.ref), max(x$`diff/tol`))
    bad <- x$`diff/tol` > 1
    if (any(bad))
        fail(name, paste0("Stan differs from the reference beyond 2 (4 MCSE + 0.01 SD): ",
                          paste(x$parameter[bad], collapse = ", "), "; ", stats))
    else
        cat(sprintf("ok   %-28s %s\n", name, stats))
    print(format(x[bad | !grepl("[.][0-9]+$", x$parameter), ], digits = 3), row.names = FALSE)
}
tag <- "bayes_gam_student_nu"
if (wanted(tag)) {
    cmp <- from_run(tag)
    ref <- jsonlite::fromJSON(file.path(ref_dir, "reference_student_gam_nu.json"), simplifyVector = TRUE)$models
    if (is.null(cmp)) fail("reference_student_gam_nu", paste("no comparison table for", tag))
    else for (k in seq_along(ref)) {   # the models are in the order of the reference
        x <- cmp[cmp$model == paste0("m", k), ]
        nu <- x[x$parameter == "nu(student)", ]; sigma <- x[x$parameter == "sigma(student)", ]
        lim <- function(row, mcse) 2 * (TOL_MC * row[[mcse]] + TOL_FLOOR * row$stan_sd)
        r <- ref[[k]]
        ratio <- c(nu.mean = abs(nu$stan_mean - r$nu_mean) / lim(nu, "mcse_mean"), nu.sd = abs(nu$stan_sd - r$nu_sd) / lim(nu, "mcse_sd"),
                   nu.lower = abs(nu$stan_lower - r$nu_lower) / lim(nu, "mcse_lower"),
                   nu.upper = abs(nu$stan_upper - r$nu_upper) / lim(nu, "mcse_upper"),
                   sigma.mean = abs(sigma$stan_mean - r$sigma_mean) / lim(sigma, "mcse_mean"),
                   sigma.sd = abs(sigma$stan_sd - r$sigma_sd) / lim(sigma, "mcse_sd"))
        name <- paste("reference_student_gam_nu", names(ref)[k])
        stats <- sprintf("nu %.3f / %.3f, reference %.3f / %.3f; max diff/tol = %.2f (%s)", nu$stan_mean, nu$stan_sd,
                         r$nu_mean, r$nu_sd, max(ratio), names(ratio)[which.max(ratio)])
        if (any(ratio > 1)) fail(name, stats) else cat(sprintf("ok   %-28s %s\n", name, stats))
    }
}

cat(sprintf("\nStan export check: %d failure(s), %.0f s\n", failures, proc.time()[["elapsed"]] - t_start))
quit(save = "no", status = if (failures > 0) 1L else 0L)
