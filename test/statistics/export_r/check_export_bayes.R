# =====================================================================
# check_export_bayes.R -- Stan half of the "Export to R" self-test.
#
#     Rscript check_export_bayes.R [mode] [out-folder [export ...]]
#     Rscript check_export_bayes.R [mode] out-folder long [export ...]
#
# The results of the Stan runs are stored in stan_store/<export>/<model>.json
# (format and key: header of stan_store.R). An entry holds as long as the
# program, the data and the sampler settings of the model do not change.
# Modes:
#   (none)     compares Phonometrica's estimates with the stored results,
#              without Stan. A model whose entry is missing or stale is
#              reported as "not checked", which is not a failure;
#   --strict   the same, but a model that is not checked is a failure;
#   --sample   samples the models whose entries are missing or stale, writes
#              these entries, then compares;
#   --refresh  samples every model and rewrites its entry, then compares.
# In every mode, the checks of fit_bayes.R that need no sampling (syntax of the
# program, design, penalties) run first, with PHON_STAN_CHECK_ONLY=1.
# Needs jsonlite, and mgcv for the models with smooth terms; rstan and
# posterior to sample. Without rstan, the syntax check is reported as not run.
#
# With export names after the folder, only those exports are checked (and
# the mutations only if "mutations" is among them, the comparison with the
# brms references only for the bayes_ref_* exports named, or all of them
# with "references"). The name of one mutation (mutation_lkj) selects it alone.
#
# With "long", only the long half runs: the bayes_refmix_* exports written
# by export_bayes_references.phon (the brms references of the Bayesian
# suite that have random terms; up to thousands of rows, several hours
# to sample), each checked as in 1. and compared with its reference as
# in 4. Without "long", these exports are left out.
#
# Run by run_export_r.sh (after test_export_r.phon has written out/), or by
# hand on an existing out/ folder. The two sampling modes compile Stan programs:
# run them alone, under a memory cap. A program with a random slope takes
# 4.8 GB to compile with the default flags of R on Debian and Ubuntu, which
# include -g, and 3.1 GB without debugging information: this script compiles
# with "-O2 -g0" unless R_MAKEVARS_USER or ~/.R/Makevars says otherwise.
#
# Environment variables: PHON_STAN_CACHE, the folder of the compiled programs
# (default: ~/Temp/phonometrica/stan-cache); PHON_STAN_CORES, the number of
# chains sampled at once (default: 1); PHON_STAN_STORE, the folder of the
# entries (default: stan_store/ next to this script); PHON_CHECK_JOBS, the
# number of exports whose checks without sampling run at once (default: the number of cores, up to 8).
#
# 1. Checks every exported fit_bayes.R, run as a user would (Rscript
#    fit_bayes.R in the export folder), and fails unless it exits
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
#      Phonometrica approximates the posterior, so the tolerance is in units
#      of Stan's posterior SD, for coefficients and hyperparameters alike:
#        |mean_P - mean_S|       <= 0.10 SD_S + 4 MCSE(mean_S)
#        |SD_P - SD_S|           <= 0.10 SD_S + 4 MCSE(SD_S)
#        |q_P - q_S| (2.5%, 97.5%) <= 0.10 SD_S + 4 MCSE(q_S)
#      It is the rule of the Bayesian suite against its brms references
#      (default_tolerance() in test/statistics/lib/bayes_assert.phon), where
#      fixed terms stand for the Monte Carlo errors, which the references
#      do not store. Medians are not checked (the suite does not check
#      them), and a summary that Phonometrica did not store (NA) is
#      skipped. One SD is exempted, for one export: see EXEMPT_SD below.
#    - models with smooth terms, in every family: the tolerances that
#      test_gam.phon applies to the same models against the reference, plus
#      the Monte Carlo term. For a coefficient, 0.10 SD_S on the mean and 5% on
#      the SD; for the SD of a smooth or a dispersion parameter, 0.10 SD_S and
#      10%; for the bounds of both, 0.10 SD_S. The penalty check of these
#      models must have passed too.
#    The failures listed in KNOWN_GAPS are printed and do not fail the run, as
#    long as each stays within its own limit.
# 2. Mutations, on copies of exported folders. Those that the comparison must
#    detect have entries of their own in the store, since their program or data
#    are not those of the original export; the others are never sampled:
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
#      - the matrix T_1 of bayes_rs_raw_far (priors set by the user, on the
#        effects as written: T_1 gives the coordinates of the sampling)
#        replaced by the identity, with a mean changed by 0.1%, and with a
#        determinant of 2: the design check must fail;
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
#    On the models with random smooths, s(x, g, bs=fs) (nothing is sampled):
#      - a column shifted by one row, a column with the opposite sign in one
#        level of g only, and the thin plate basis replaced by the cubic one in
#        the call of mgcv: the design check must fail;
#      - a coefficient moved to the other penalty in pen_2, an entry of S_diag_2
#        changed by 1%, and the second reference SD of c_2 multiplied by 3: the
#        penalty check must fail.
#    Four more checks concern these models, also without Stan:
#      - the signs of the basis functions of the random smooths in data.json
#        follow the convention of the engine, so that the data (hence the keys
#        of the stored results) do not depend on the machine;
#      - the prior that the program gives to the coefficients, from the text of
#        its two lines on them, has the density of the normal distribution whose
#        precision matrix is the sum of the (c[m] / tau[m])^2 S_m, with the full
#        penalty matrices of mgcv and the reference SDs from their definition,
#        whichever pair of straight lines mgcv returns on the cubic basis (its
#        two lines are also exchanged and rotated), while the same program with
#        the priors of the two lines exchanged is detected;
#      - the two straight lines of the cubic basis rotated in the design of
#        mgcv, which leaves them to rounding: the checks must pass, with a note;
#      - the exports checks_fs_* (random smooths by a factor, more than 2,000
#        values of x, names with accents, another order of the levels) pass the
#        checks of fit_bayes.R. They are not sampled: their programs consist of
#        the same blocks as those of the bayes_gam_fs* exports.
# 3. The exports without the comparison (bayes_no_comparison,
#    bayes_re_no_comparison, bayes_rs_no_comparison, bayes_gam_no_comparison):
#    fit_bayes.R must exit with status 0, pass its design check, print Stan's
#    summary table and write no bayesian_comparison.csv. There is no
#    posterior to compare: the entry records that a sampling run passed, and its
#    key includes the text of the script.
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
modes <- grep("^--", args, value = TRUE)
if (length(setdiff(modes, c("--strict", "--sample", "--refresh"))) > 0)
    stop("unknown option ", setdiff(modes, c("--strict", "--sample", "--refresh"))[1])
strict <- "--strict" %in% modes
refresh <- "--refresh" %in% modes
sampling <- refresh || "--sample" %in% modes
args <- setdiff(args, modes)
here <- local({
    f <- sub("^--file=", "", grep("^--file=", commandArgs(trailingOnly = FALSE), value = TRUE))
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
source(file.path(here, "stan_store.R"))
out_dir <- normalizePath(if (length(args) >= 1) args[[1]] else file.path(here, "out"))
store_dir <- Sys.getenv("PHON_STAN_STORE", file.path(here, "stan_store"))
only <- if (length(args) >= 2) args[-1] else NULL
long <- "long" %in% only
only <- setdiff(only, "long")
if (length(only) == 0) only <- NULL
selected <- function(name) {
    if (long != grepl("^bayes_refmix_", name)) return(FALSE)
    is.null(only) || name %in% only
}
for (p in c("jsonlite", if (sampling) c("rstan", "posterior")))
    if (!requireNamespace(p, quietly = TRUE)) stop("check_export_bayes.R needs the R package ", p)
if (sampling) {
    cache <- path.expand(Sys.getenv("PHON_STAN_CACHE", "~/Temp/phonometrica/stan-cache"))
    dir.create(cache, recursive = TRUE, showWarnings = FALSE)
    versions <- list(R = paste(R.version$major, R.version$minor, sep = "."),
                     rstan = as.character(packageVersion("rstan")), stan = rstan::stan_version())
}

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

# Checks expected to fail because of a gap of the engine, not of the export. `limit` is the
# coefficient, in posterior SDs of Stan, that replaces that of the rule (0.10) for this check;
# the Monte Carlo term stays. A listed check that fails the rule but
# is within its limit is printed as "known engine gap", one that passes the rule as "no longer
# failing"; neither fails the run. One beyond its limit does. Each limit is the coefficient
# needed on 2026-12-23 plus 0.05 (0.10 for a bound), rounded up to a multiple of 0.05. The
# gaps below are (Phonometrica - Stan) / SD of Stan, on that date.
#  (a) Student t with random effects: the Laplace approximation of the integral over the random
#      effects is biased under a heavy-tailed likelihood. nu is 0.51 (M3) and 0.57 (M4) above,
#      sigma 0.50 and 0.53, and the SD of the slope 0.46 and 0.38 below; about 0.2 for nu and
#      sigma in M2 and for nu in bayes_rs_student. The bounds are shifted in the same direction
#      (nu 0.26 to 0.99, sigma 0.48 to 0.61). test_student.phon documents the same gap against
#      brms.
#  (b) Random slopes on few groups or with several correlated effects: bounds of the SDs of
#      the random effects (0.21 to 0.66) and of the correlations (0.23 to 0.58, and 1.45 for the
#      correlation below), and means of a few of them (0.17 to 0.23). In m5 of bayes_rs_gaussian
#      (10 variance and correlation parameters), the SD of cor(c[lo],c[lo]:year|g) is 0.32 of
#      Stan's. The group includes the upper bound of the residual SD in four Gaussian models with
#      such terms (0.25 to 0.37), and single correlations of models with one slope
#      (bayes_rs_binomial, bayes_refmix_negbin_M3, bayes_refmix_negbin_owls_M3).
#  (c) Smooth terms: no row. Until 2026-12-23 the upper bound of the SD of a smooth, a skewed
#      posterior, was listed for bayes_gam_M_K (0.37 below, sd(s(StartVert))) and for bayes_gam_te_by
#      (0.49 below, sd(te(duration*age:a))[age]): the sampling error of the integration rule over
#      the hyperparameters, of whose 320 to 512 points about 10 fall in the upper 2.5% of such an
#      SD. The rule now evaluates the density at eight times as many more points for the summaries
#      of the hyperparameters (the second stage of hyper_integrate in regression.cpp), and both
#      checks pass the rule: that of bayes_gam_te_by is 0.09 above the stored bound, for a
#      tolerance of 0.48; that of bayes_gam_M_K is 0.32 below, for a tolerance of 0.34. The second
#      one passes by little because the stored bound of 8,000 draws is itself 0.15 above that of
#      100,000 draws of the same program (2.267 for 2.179; its MCSE is 0.06): Phonometrica is 0.17
#      below the long run with the default seed. Against long runs of Stan over 40 seeds of the
#      rule, the root mean square error of these two bounds is 0.07 (M_K) and 0.19 posterior SD
#      (te_by; 0.15 and 0.52 before), and that of the upper bounds of the other smooth SDs of
#      these exports and of bayes_gam_structures at most 0.15: a change of the rule or of its
#      seed can still bring out a row for one of them (test_gam_tails.phon checks the same
#      models against the long runs). The bounds of the coefficients of
#      non-Gaussian models, those of the smooths included, come from the candidates of the
#      importance sampling (hyper_integrate), which have the skewness of the posterior; no
#      coefficient is listed.
KNOWN_GAPS <- read.table(header = TRUE, sep = ";", strip.white = TRUE, quote = "", encoding = "UTF-8",
                         colClasses = c(rep("character", 4), "numeric"), text = "
    export                                      ; model ; parameter                                ; summary ; limit
    # (a) Student t with random effects
    bayes_rs_student                            ; m1    ; nu(student)                              ; mean    ; 0.20
    bayes_refmix_student_M2                     ; m1    ; sigma(student)                           ; mean    ; 0.20
    bayes_refmix_student_M2                     ; m1    ; nu(student)                              ; mean    ; 0.20
    bayes_refmix_student_M2                     ; m1    ; nu(student)                              ; 2.5%    ; 0.30
    bayes_refmix_student_M2                     ; m1    ; nu(student)                              ; 97.5%   ; 0.25
    bayes_refmix_student_M3                     ; m1    ; sd(Intercept|Sujet)                      ; mean    ; 0.20
    bayes_refmix_student_M3                     ; m1    ; sd(Intercept|Sujet)                      ; 2.5%    ; 0.25
    bayes_refmix_student_M3                     ; m1    ; sd(Voyelle[ɑ]|Sujet)                     ; mean    ; 0.45
    bayes_refmix_student_M3                     ; m1    ; sd(Voyelle[ɑ]|Sujet)                     ; 97.5%   ; 0.35
    bayes_refmix_student_M3                     ; m1    ; cor(Intercept,Voyelle[ɑ]|Sujet)          ; mean    ; 0.25
    bayes_refmix_student_M3                     ; m1    ; sigma(student)                           ; mean    ; 0.50
    bayes_refmix_student_M3                     ; m1    ; sigma(student)                           ; 2.5%    ; 0.55
    bayes_refmix_student_M3                     ; m1    ; sigma(student)                           ; 97.5%   ; 0.50
    bayes_refmix_student_M3                     ; m1    ; nu(student)                              ; mean    ; 0.55
    bayes_refmix_student_M3                     ; m1    ; nu(student)                              ; 2.5%    ; 0.40
    bayes_refmix_student_M3                     ; m1    ; nu(student)                              ; 97.5%   ; 0.75
    bayes_refmix_student_M4                     ; m1    ; sd(Voyelle[ɑ]|Sujet)                     ; mean    ; 0.35
    bayes_refmix_student_M4                     ; m1    ; sd(Voyelle[ɑ]|Sujet)                     ; 2.5%    ; 0.40
    bayes_refmix_student_M4                     ; m1    ; sd(Voyelle[ɑ]|Sujet)                     ; 97.5%   ; 0.35
    bayes_refmix_student_M4                     ; m1    ; sigma(student)                           ; mean    ; 0.55
    bayes_refmix_student_M4                     ; m1    ; sigma(student)                           ; 2.5%    ; 0.55
    bayes_refmix_student_M4                     ; m1    ; sigma(student)                           ; 97.5%   ; 0.50
    bayes_refmix_student_M4                     ; m1    ; nu(student)                              ; mean    ; 0.60
    bayes_refmix_student_M4                     ; m1    ; nu(student)                              ; 2.5%    ; 0.40
    bayes_refmix_student_M4                     ; m1    ; nu(student)                              ; 97.5%   ; 0.85
    # (b) random slopes on few groups or with several correlated effects
    bayes_rs_binomial                           ; m1    ; cor(Intercept,year|g)                    ; 97.5%   ; 0.35
    bayes_rs_few                                ; m1    ; sd(residual)                             ; 97.5%   ; 0.30
    bayes_rs_few                                ; m2    ; sd(residual)                             ; 97.5%   ; 0.30
    bayes_rs_gaussian                           ; m3    ; sd(dur|g)                                ; 2.5%    ; 0.25
    bayes_rs_gaussian                           ; m4    ; sd(Intercept|g)                          ; 97.5%   ; 0.35
    bayes_rs_gaussian                           ; m4    ; sd(c[lo]|g)                              ; 2.5%    ; 0.30
    bayes_rs_gaussian                           ; m4    ; sd(year|g)                               ; 97.5%   ; 0.40
    bayes_rs_gaussian                           ; m4    ; cor(c[lo],year|g)                        ; 97.5%   ; 0.25
    bayes_rs_gaussian                           ; m4    ; sd(residual)                             ; 97.5%   ; 0.25
    bayes_rs_gaussian                           ; m5    ; cor(c[lo],c[lo]:year|g)                  ; sd      ; 0.55
    bayes_rs_gaussian                           ; m5    ; cor(c[lo],c[lo]:year|g)                  ; 97.5%   ; 0.70
    bayes_rs_odd_names                          ; m1    ; sd(voix (type)[élevé]|g)                 ; mean    ; 0.20
    bayes_rs_odd_names                          ; m1    ; sd(voix (type)[élevé]|g)                 ; 2.5%    ; 0.35
    bayes_rs_odd_names                          ; m1    ; cor(Intercept,durée (ms)|g)              ; 97.5%   ; 0.35
    bayes_rs_raw                                ; m1    ; sd(f[b]|g)                               ; 2.5%    ; 0.45
    bayes_rs_raw                                ; m1    ; sd(f[c]|g)                               ; 2.5%    ; 0.35
    bayes_rs_raw                                ; m1    ; cor(Intercept,f[b]|g)                    ; mean    ; 0.20
    bayes_rs_raw                                ; m1    ; cor(Intercept,f[b]|g)                    ; 2.5%    ; 0.40
    bayes_rs_raw                                ; m1    ; cor(Intercept,f[c]|g)                    ; mean    ; 0.20
    bayes_rs_raw                                ; m1    ; cor(Intercept,f[c]|g)                    ; 2.5%    ; 0.35
    bayes_refmix_gaussian_M5                    ; m1    ; cor(Intercept,service[Yes]|s)            ; 2.5%    ; 0.30
    bayes_refmix_highdim_G7                     ; m1    ; cor(vowel[i],vowel[u]|speaker)           ; 2.5%    ; 0.30
    bayes_refmix_mixed_units_crossed_seconds_hz ; m1    ; sd(x1|speaker)                           ; 2.5%    ; 0.50
    bayes_refmix_mixed_units_crossed_seconds_hz ; m1    ; sd(x2|speaker)                           ; 2.5%    ; 0.35
    bayes_refmix_mixed_units_crossed_seconds_hz ; m1    ; cor(Intercept,x1|speaker)                ; 97.5%   ; 0.30
    bayes_refmix_mixed_units_crossed_seconds_hz ; m1    ; sd(residual)                             ; 97.5%   ; 0.35
    bayes_refmix_negbin_M3                      ; m1    ; cor(Intercept,condition[primed]|subject) ; 97.5%   ; 0.25
    bayes_refmix_negbin_owls_M3                 ; m1    ; cor(Intercept,food[Satiated]|nest)       ; 2.5%    ; 0.25
    bayes_refmix_negbin_owls_M5                 ; m1    ; sd(food[Satiated]|nest)                  ; 97.5%   ; 0.35
    bayes_refmix_real_schwa_M3                  ; m1    ; sd(task[informal]|subject)               ; mean    ; 0.20
    bayes_refmix_real_schwa_M3                  ; m1    ; sd(task[informal]|subject)               ; 2.5%    ; 0.35
    bayes_refmix_real_schwa_M3                  ; m1    ; sd(task[text]|subject)                   ; 2.5%    ; 0.25
    bayes_refmix_real_schwa_M3                  ; m1    ; cor(Intercept,task[informal]|subject)    ; 2.5%    ; 0.30
    bayes_refmix_real_schwa_M3                  ; m1    ; cor(Intercept,task[informal]|subject)    ; 97.5%   ; 0.35
    bayes_refmix_real_schwa_M3                  ; m1    ; cor(Intercept,task[text]|subject)        ; 97.5%   ; 0.40
    bayes_refmix_real_schwa_M5                  ; m1    ; cor(Intercept,task[informal]|subject)    ; 97.5%   ; 0.50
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

# The models that Phonometrica approximates, without smooth terms (see the header): in units
# of Stan's SD. The same values as default_tolerance() in test/statistics/lib/bayes_assert.phon.
RULE <- list(mean = 0.10, sd = 0.10, ci = 0.10)
# The tolerances of test_gam.phon (gam_tolerance()): in units of Stan's SD for the means and
# the bounds, relative for the SDs.
GAM <- list(mean = 0.10, sd = 0.05, hyper_sd = 0.10, ci = 0.10)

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

failures <- 0L
fail <- function(tag, msg) {
    cat(sprintf("FAIL %-28s %s\n", tag, msg))
    failures <<- failures + 1L
}

# Run `script` in `dir` with the variables `env`; returns the exit status and the output,
# which is also kept in the file `log`.
run_script <- function(dir, env, log, script = "fit_bayes.R") {
    old <- setwd(dir)
    on.exit(setwd(old))
    t0 <- proc.time()[["elapsed"]]
    out <- suppressWarnings(system2("Rscript", script, stdout = TRUE, stderr = TRUE, env = env))
    status <- attr(out, "status")
    writeLines(out, log)
    list(status = if (is.null(status)) 0L else as.integer(status), out = as.character(out),
         secs = proc.time()[["elapsed"]] - t0)
}

# The checks without sampling.
check_only <- function(dir) run_script(dir, "PHON_STAN_CHECK_ONLY=1", "fit_bayes_check.log")

entry_file <- function(tag, id) file.path(store_dir, tag, paste0(id, ".json"))
n_sampled <- 0L

# Sample the models `ids` of the export in `dir` (all of them, or a copy of the script that
# leaves the others out) and write their entries. Returns the run.
sample_models <- function(dir, ids, all_ids, keys, plain) {
    script <- "fit_bayes.R"
    if (!setequal(ids, all_ids)) {
        old <- read_text(file.path(dir, script))
        run <- "\n# A model that fails is reported, and the next one still runs.\n"
        new <- sub(run, paste0("\n.models <- .models[c(", paste0("\"", ids, "\"", collapse = ", "), ")]\n", run), old, fixed = TRUE)
        stopifnot(!identical(old, new))
        script <- "fit_bayes_subset.R"
        writeLines(new, file.path(dir, script), useBytes = TRUE)
        on.exit(unlink(file.path(dir, script)))
    }
    csv <- file.path(dir, "bayesian_comparison.csv")
    unlink(csv)
    r <- run_script(dir, c(paste0("PHON_STAN_CORES=", Sys.getenv("PHON_STAN_CORES", "1")),
                           sprintf("PHON_STAN_ITER=%.0f", iterations(basename(dir))), paste0("PHON_STAN_CACHE=", shQuote(cache))),
                    "fit_bayes.log", script)
    cmp <- if (file.exists(csv)) read.csv(csv, check.names = FALSE, fileEncoding = "UTF-8")
    for (id in ids) {
        tag <- basename(dir)
        if (plain) {
            if (length(plain_run_faults(dir, r)) > 0) next
            entry <- list(export = tag, model = id, key = keys[[id]], date = format(Sys.Date()), versions = versions)
        } else {
            if (!id %in% cmp$model) next
            entry <- entry_from_csv(tag, id, keys[[id]], cmp, versions)
        }
        write_entry(entry_file(tag, id), entry)
        n_sampled <<- n_sampled + 1L
    }
    r
}

# Stan's results for the export in `dir`: the checks without sampling, then the entries of
# its models, sampled first if the mode asks for it. Returns the status and the output of
# the checks (of the sampling run if it failed), the comparison table `cmp` of the models with a valid entry
# (NULL if none), `ids` (every model) and `not_checked` (a reason per model without one).
# `plain`: an export without the comparison.
results <- function(dir, checked = check_only(dir), plain = FALSE) {
    r <- checked
    tag <- basename(dir)
    r$ids <- list.files(file.path(dir, "stan"))
    r$ids <- r$ids[order(as.numeric(sub("^m", "", r$ids)))]
    r$n_models <- length(r$ids)
    if (r$status != 0) return(r)
    settings <- sampler_settings(file.path(dir, "fit_bayes.R"), r$ids, iterations(tag))
    keys <- lapply(setNames(r$ids, r$ids), function(id) store_key(dir, id, settings[[id]], with_script = plain))
    est <- if (!plain) read.csv(file.path(dir, "bayesian_estimates.csv"), check.names = FALSE, fileEncoding = "UTF-8",
                                colClasses = c(rep("character", 3), rep("numeric", 5)))
    tables <- list()
    look_up <- function(id) {   # "" if the entry holds; otherwise the reason why it does not
        entry <- read_entry(entry_file(tag, id))
        if (is.null(entry)) return("no entry")
        why <- stale_reason(entry, keys[[id]])
        if (!nzchar(why) && !plain) {
            tables[[id]] <<- table_from_entry(entry, est[est$model == id, ])
            if (is.null(tables[[id]])) why <- "the entry does not have every parameter"
        }
        if (nzchar(why)) paste("stale entry:", why) else ""
    }
    state <- vapply(r$ids, look_up, "")
    todo <- if (refresh) r$ids else if (sampling) r$ids[nzchar(state)]
    if (length(todo) > 0) {
        s <- sample_models(dir, todo, r$ids, keys, plain)
        r$sampled <- todo
        r$secs <- s$secs
        r$sampling_out <- s$out
        if (s$status != 0) { r$status <- s$status; r$out <- s$out; return(r) }
        tables <- list()
        state <- vapply(r$ids, look_up, "")
    }
    r$not_checked <- state[nzchar(state)]
    r$cmp <- if (length(tables) > 0) do.call(rbind, unname(tables))
    r
}

unchecked <- character(0)
# Report the models without a valid entry; TRUE if there are any.
report_unchecked <- function(tag, r) {
    if (length(r$not_checked) == 0) return(FALSE)
    msg <- paste0("not checked: ", paste0(names(r$not_checked), " (", r$not_checked, ")", collapse = ", "))
    if (strict) fail(tag, msg) else cat(sprintf("---- %-28s %s\n", tag, msg))
    unchecked <<- c(unchecked, paste0(tag, "/", names(r$not_checked)))
    TRUE
}

# The faults of a sampling run of an export without the comparison.
plain_run_faults <- function(dir, r) {
    c(if (r$status != 0) sprintf("exit status %d", r$status),
      if (sum(grepl("^Design check: passed", r$out)) != 1) "design check not passed",
      if (file.exists(file.path(dir, "bayesian_comparison.csv"))) "bayesian_comparison.csv written",
      if (sum(grepl(PLAIN_TABLE, r$out)) != 1) "no table of Stan's summaries in the output")
}
PLAIN_TABLE <- "^ *parameter +mean +sd +lower +upper +Rhat +ESS.bulk +ESS.tail"

# The rows of a comparison table outside the tolerances of their family, with
# the reason; attribute "ratio": the largest |difference| / tolerance of each
# row; attribute "failed": one row per failed check, with its numbers: `k` is the coefficient
# of the SD in the tolerance `tol`. `fam` is the family of each row.
outside <- function(cmp, fam, skip_sd = rep(FALSE, nrow(cmp))) {
    sd_s <- cmp$stan_sd
    fam <- unname(fam)
    gam <- grepl("[+]gam$", fam)
    hyper <- !grepl("^beta\\[", cmp$stan)
    gauss <- fam == "gaussian"   # without random effects: exact up to quadrature
    # The coefficient of the SD for each row.
    coefficient <- function(summary)
        ifelse(gauss, TOL_FLOOR, ifelse(gam, if (summary == "sd") ifelse(hyper, GAM$hyper_sd, GAM$sd) else GAM[[summary]],
                                        RULE[[summary]]))
    why <- character(nrow(cmp))
    ratio <- rep(0, nrow(cmp))
    failed <- NULL
    check <- function(a, b, mcse, summary, what, rows = rep(TRUE, nrow(cmp))) {
        k <- coefficient(summary)
        lim <- k * sd_s + TOL_MC * mcse
        r <- abs(a - b) / lim
        r[!rows | is.na(r)] <- 0
        ratio <<- pmax(ratio, r)
        bad <- r > 1
        why[bad] <<- paste0(why[bad], ifelse(nzchar(why[bad]), "; ", ""), what)
        failed <<- rbind(failed, data.frame(model = cmp$model[bad], parameter = cmp$parameter[bad],
                                            summary = rep(what, sum(bad)), phon = a[bad], stan = b[bad], tol = lim[bad],
                                            k = k[bad], sd = sd_s[bad]))
    }
    check(cmp$phon_mean, cmp$stan_mean, cmp$mcse_mean, "mean", "mean")
    check(cmp$phon_sd, cmp$stan_sd, cmp$mcse_sd, "sd", "sd", rows = !skip_sd)
    check(cmp$phon_lower, cmp$stan_lower, cmp$mcse_lower, "ci", "2.5%")
    check(cmp$phon_upper, cmp$stan_upper, cmp$mcse_upper, "ci", "97.5%")
    check(cmp$phon_median, cmp$stan_median, cmp$mcse_median, "mean", "median", rows = gauss & !is.na(cmp$phon_median))
    attr(why, "ratio") <- ratio
    attr(why, "failed") <- failed
    why
}

# The failed checks of `why` that are not in KNOWN_GAPS, or are beyond their limit there, as
# text; prints the listed ones within their limit and those that no longer fail.
unexpected <- function(tag, cmp, why) {
    failed <- attr(why, "failed")
    key <- function(x) paste(x$model, x$parameter, x$summary, sep = "\r")
    numbers <- function(f, tol) sprintf("Phonometrica %.4g, Stan %.4g, difference %.4g (%.2f SD), tolerance %.4g", f$phon,
                                        f$stan, abs(f$phon - f$stan), abs(f$phon - f$stan) / f$sd, tol)
    gaps <- KNOWN_GAPS[KNOWN_GAPS$export == tag, ]
    beyond <- character(0)
    for (i in seq_len(nrow(gaps))) {
        g <- gaps[i, ]
        k <- match(key(g), key(failed))
        name <- paste(g$model, g$parameter, g$summary)
        if (!g$model %in% cmp$model) next   # not checked
        if (!any(cmp$model == g$model & cmp$parameter == g$parameter)) {
            fail(tag, paste0("KNOWN_GAPS names a parameter that is not in the export: ", name))
            next
        }
        if (is.na(k)) {
            cat(sprintf("     %-28s no longer failing, remove it from the list: %s\n", tag, name))
            next
        }
        f <- failed[k, ]
        limit <- f$tol + (g$limit - f$k) * f$sd   # the rule with the coefficient of the list
        if (abs(f$phon - f$stan) <= limit)
            cat(sprintf("     %-28s known engine gap: %s: %s, limit %.4g\n", tag, name, numbers(f, f$tol), limit))
        else
            beyond <- c(beyond, sprintf("%s %s (%s) beyond its limit in KNOWN_GAPS: %s, limit %.4g", g$model, g$parameter,
                                        g$summary, numbers(f, f$tol), limit))
    }
    new <- failed[!key(failed) %in% key(gaps), ]
    c(sprintf("%s %s (%s): %s", new$model, new$parameter, new$summary, numbers(new, new$tol)), beyond)
}

show <- function(cmp, why = NULL) {
    x <- data.frame(model = cmp$model, parameter = cmp$parameter, d = cmp$d, u = cmp$u, r = cmp$r,
                    `r.mcse` = cmp$mcse_sd / cmp$stan_sd, rhat = cmp$rhat, ess.bulk = cmp$ess_bulk,
                    ess.tail = cmp$ess_tail, check.names = FALSE)
    if (!is.null(why)) x$`diff/tol` <- attr(why, "ratio")
    print(format(x, digits = 3), row.names = FALSE)
}

t_start <- proc.time()[["elapsed"]]
dirs <- list.dirs(out_dir, recursive = FALSE)
dirs <- dirs[file.exists(file.path(dirs, "fit_bayes.R")) & file.exists(file.path(dirs, "bayesian_estimates.csv")) &
             !grepl("^(mutation|checks)_", basename(dirs)) & vapply(basename(dirs), selected, logical(1))]
if (length(dirs) == 0 && is.null(only))
    stop("no exported folder with fit_bayes.R in ", out_dir,
         if (long) " (the long half needs the exports of export_bayes_references.phon)" else "")

# ── 1. Every export ──────────────────────────────────────────────────
ran <- list()   # the comparison table of each export
n_compared <- 0L
cat(if (sampling) "== Stan: check each generated fit_bayes.R, sample and compare\n" else
    "== Stan: check each generated fit_bayes.R and compare with the stored results\n")
plain <- Filter(selected, c("bayes_no_comparison", "bayes_re_no_comparison", "bayes_rs_no_comparison",
                            "bayes_gam_no_comparison"))   # for 3.
to_check <- c(dirs, Filter(dir.exists, file.path(out_dir, plain)))
jobs <- if (.Platform$OS.type == "windows") 1L else
    as.integer(Sys.getenv("PHON_CHECK_JOBS", as.character(min(8L, parallel::detectCores(), na.rm = TRUE))))
checks <- setNames(parallel::mclapply(to_check, check_only, mc.cores = jobs, mc.preschedule = FALSE), basename(to_check))
no_syntax <- sum(vapply(checks, function(r) any(grepl("^Syntax check: not run", r$out)), NA))
if (no_syntax > 0) cat(sprintf("     syntax check not run for %d export(s): rstan is not installed\n", no_syntax))
for (dir in dirs) {
    tag <- basename(dir)
    r <- results(dir, checks[[tag]])
    n_passed <- sum(grepl("^Design check: passed", r$out))
    if (r$status != 0) {
        fail(tag, sprintf("fit_bayes.R exited with status %d (see %s): %s", r$status,
                          if (is.null(r$sampled)) "fit_bayes_check.log" else "fit_bayes.log",
                          paste(c(grep("check: failed", r$out, value = TRUE), tail(r$out, 1)), collapse = " | ")))
        next
    }
    if (n_passed != r$n_models) { fail(tag, sprintf("design check passed for %d of %d models", n_passed, r$n_models)); next }
    fam <- model_families(dir, r$ids)
    if (sum(grepl("^Penalty check: passed", r$out)) != sum(grepl("[+]gam$", fam))) { fail(tag, "penalty check not passed"); next }
    report_unchecked(tag, r)
    if (is.null(r$cmp)) next
    cmp <- r$cmp
    ran[[tag]] <- cmp
    n_compared <- n_compared + length(unique(cmp$model))
    fam <- fam[cmp$model]
    bad <- character(0)
    if (any(cmp$rhat > 1.01)) bad <- c(bad, sprintf("R-hat %.3f", max(cmp$rhat)))
    n_trans <- max(cmp$n_trans)
    n_div <- max(cmp$divergences)
    if (n_div > MAX_DIVERGENT * n_trans) bad <- c(bad, sprintf("%.0f of %.0f transitions divergent", n_div, n_trans))
    if (any(cmp$max_treedepth > 0.01 * n_trans))
        bad <- c(bad, sprintf("%.0f of %.0f transitions at the maximum tree depth", max(cmp$max_treedepth), n_trans))
    why <- outside(cmp, fam, skip_sd = cmp$parameter %in% EXEMPT_SD[[tag]])
    tol_kind <- paste(unique(ifelse(fam == "gaussian", "Monte Carlo", paste0("posterior SD (", fam, ")"))), collapse = ", ")
    new <- unexpected(tag, cmp, why)
    if (length(new) > 0)
        bad <- c(bad, paste0("outside the tolerance (", tol_kind, "): ", paste(new, collapse = " | ")))
    i <- which.max(ifelse(is.na(cmp$d), -1, abs(cmp$d)))
    stats <- sprintf(paste0("%d model(s), %d parameters, divergences %.0f, tree depth hits %.0f, min ESS %.0f, ",
                            "max |d| = %.3f (u = %.3f), max |r - 1| = %.3f, max diff/tol = %.2f, tolerance: %s, %s"),
                     length(unique(cmp$model)), nrow(cmp), max(cmp$divergences), max(cmp$max_treedepth),
                     min(cmp$ess_bulk, cmp$ess_tail), abs(cmp$d[i]), cmp$u[i], max(abs(cmp$r - 1), na.rm = TRUE),
                     max(attr(why, "ratio")), tol_kind,
                     if (is.null(r$sampled)) "stored results" else
                         sprintf("%s sampled in %.0f s", paste(r$sampled, collapse = ", "), r$secs))
    if (n_div > 0 && n_div <= MAX_DIVERGENT * n_trans)
        stats <- paste0(stats, sprintf("; warning: %.0f of %.0f transitions divergent", n_div, n_trans))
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
    unlink(file.path(dst, c("fit_bayes.log", "fit_bayes_check.log", "bayesian_comparison.csv")))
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

# A mutation that the design check or the penalty check must fail: `pattern` describes the
# last line of the checks, in the `n` models of the export. Nothing is sampled.
in_check <- function(from, tag, pattern, ..., n = 1) {
    if (!wanted_mutation(tag, from)) return(invisible())
    r <- check_only(mutate(from, tag, ...))
    line <- grep("^(Design|Penalty) check:", r$out, value = TRUE)
    last <- line[grepl("failed", line)]
    if (r$status != 0 && length(last) == n && all(grepl(pattern, last)) && identical(tail(line, 1), tail(last, 1)))
        cat(sprintf("ok   %-28s %s; exit status %d\n", tag, last[1], r$status))
    else
        fail(tag, sprintf("expected \"%s\" and a non-zero status, got: %s (status %d)", pattern,
                          paste(line, collapse = " | "), r$status))
}

# A mutation that passes the design check and must fail the tolerances of the comparison.
# `family`: the family of the models, as given by model_families().
in_comparison <- function(from, tag, family, what, ...) {
    if (!wanted_mutation(tag, from)) return(invisible())
    r <- results(mutate(from, tag, ...))
    if (r$status == 0 && report_unchecked(tag, r)) return(invisible())
    passed <- sum(grepl("^Design check: passed", r$out)) == r$n_models
    why <- if (!is.null(r$cmp)) outside(r$cmp, rep(family, nrow(r$cmp))) else character(0)
    if (r$status == 0 && passed && any(nzchar(why)))
        cat(sprintf("ok   %-28s design check passed; outside the tolerance: %s\n", tag,
                    paste0(if (r$n_models > 1) paste0(r$cmp$model[nzchar(why)], " "), r$cmp$parameter[nzchar(why)],
                           " (", why[nzchar(why)], ")", collapse = ", ")))
    else fail(tag, paste(what, "was not detected by the comparison"))
    if (!is.null(r$cmp)) show(r$cmp, why)
}

# A mutation that must differ from the reference, with the two checks not run, as without mgcv.
no_mgcv <- function(x) sub("\n.has_mgcv <- [^\n]*", "\n.has_mgcv <- FALSE", x)
in_reference <- function(from, tag, what, ...) {
    if (!wanted_mutation(tag, from)) return(invisible())
    r <- results(mutate(from, tag, edit_script = no_mgcv, ...))
    not_run <- sum(grepl("^(Design|Penalty) check: not run .*mgcv, which is not installed", r$out))
    if (r$status == 0 && not_run == 2 && report_unchecked(tag, r)) return(invisible())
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

# "mutations" selects them all, the name of a mutation selects it alone.
wanted_mutation <- function(tag, from) {
    if (!is.null(only) && !any(c("mutations", tag) %in% only)) return(FALSE)
    if (dir.exists(file.path(out_dir, from))) return(TRUE)
    fail(tag, sprintf("no %s export", from))
    FALSE
}
# Column `k` of X shifted down by one row.
shift_column <- function(k) function(j) {
    col <- vapply(j$X, function(row) row[[k]], numeric(1))
    col <- c(col[length(col)], col[-length(col)])
    for (i in seq_along(j$X)) j$X[[i]][[k]] <- col[i]
    j
}

if (!long && (is.null(only) || any(grepl("^mutation", only)))) {
    cat("\n== Mutations\n")
    # The indicator of f[c].
    in_check("bayes_default", "mutation_shifted_column", "^Design check: failed", shift_column(3))
    # The prior SD of x (row 2 of C) divided by 10.
    in_comparison("bayes_small", "mutation_prior_sd", "gaussian", "the changed prior SD", function(j) {
        j$prior_sd[[2]] <- j$prior_sd[[2]] / 10
        j
    })
    # The binary response reversed: 1 - y.
    in_check("bayes_binomial_text", "mutation_reversed_response", "^Design check: failed", function(j) {
        j$y <- lapply(j$y, function(v) 1L - as.integer(v))
        j
    })
    # The prior of theta changed from Gamma(1, 0.01) to Gamma(50, 50), which
    # holds theta near 1 (its posterior mean is near 2.8 under the default).
    in_comparison("bayes_negbin", "mutation_dispersion_prior", "negbin", "the changed prior of theta", function(j) {
        j$nb_theta_shape <- 50
        j$nb_theta_rate <- 50
        j
    })
    # Observation 1 moved to the next level of its first random term.
    in_check("bayes_re_crossed", "mutation_moved_observation", "^Design check: failed", function(j) {
        j$idx_1[[1]] <- as.integer(j$idx_1[[1]]) %% as.integer(j$J_1) + 1L
        j
    })
    # The rate of the PC prior of sd(Intercept|g) multiplied by 100: the prior
    # then holds the SD of the 6 speakers near 0.
    in_comparison("bayes_re_gaussian", "mutation_sd_prior", "gaussian+re",
                  "the changed prior of the SD of the random intercept", function(j) {
        j$sd_1_rate <- list(100 * as.numeric(j$sd_1_rate[[1]]))
        j
    })
    # T_1 replaced by the identity: the priors then act on the covariance of
    # the effects as written, at year 0.
    identity_T <- function(j) {
        stopifnot(!is.null(j$T_1))
        j$T_1 <- lapply(seq_along(j$T_1), function(a) lapply(seq_along(j$T_1), function(b) as.integer(a == b)))
        j
    }
    in_check("bayes_rs_few", "mutation_identity_T", "^Design check: failed .*T_1\\[1, 2\\]", identity_T, n = 2)
    in_comparison("bayes_rs_few", "mutation_identity_T_unchecked", "gaussian+re", "the identity matrix T", identity_T,
                  edit_script = function(x) gsub("numeric = list\\(character\\(0\\), c\\(\"[a-z]+\"\\)\\),", "", x))
    in_comparison("bayes_rs_few", "mutation_lkj", "gaussian+re", "the changed LKJ prior",
                  function(j) { j$lkj_eta <- 100; j })
    # The same matrix for priors set by the user, where it only gives the coordinates of the
    # sampling. The program takes its determinant to be 1.
    in_check("bayes_rs_raw_far", "mutation_raw_identity_T", "^Design check: failed .*T_1\\[1, 2\\]", identity_T)
    in_check("bayes_rs_raw_far", "mutation_raw_mean", "^Design check: failed .*T_1\\[1, 2\\]", function(j) {
        j$T_1[[1]][[2]] <- 1.001 * j$T_1[[1]][[2]]
        j
    })
    in_check("bayes_rs_raw_far", "mutation_raw_determinant", "^Design check: failed .*T_1 is not unit triangular", function(j) {
        j$T_1[[2]][[2]] <- 2
        j
    })

    # Models with smooth terms.
    in_check("bayes_gam_M_BIN", "mutation_smooth_column", "^Design check: failed .*coefficient s\\(duration\\)[.]2",
             shift_column(5))
    # The knots of mgcv are at quantiles of the predictor, as Phonometrica's: here, equally spaced.
    in_check("bayes_gam_M_BIN", "mutation_knots", "^Design check: failed .*coefficient s\\(duration\\)",
             edit_script = function(x)
        sub("data = d1, fit = FALSE", paste("data = d1, fit = FALSE, knots = list(duration =",
                                            "seq(min(d1$duration), max(d1$duration), length.out = 8))"), x, fixed = TRUE))
    in_check("bayes_gam_M_BIN", "mutation_penalty", "^Penalty check: failed .*S_1\\[(2, 3|3, 2)\\]", function(j) {
        j$S_1[[2]][[3]] <- j$S_1[[3]][[2]] <- 1.01 * j$S_1[[2]][[3]]
        j
    })
    times_3 <- function(j) { j$c_1 <- list(3 * j$c_1[[1]]); j }
    in_check("bayes_gam_M_BIN", "mutation_reference_sd", "^Penalty check: failed .*c_1\\[1\\]", times_3)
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

    # Models with random smooths: y ~ c + s(t) + s(t, speaker, bs=fs), the random smooth being the
    # second one, with 9 coefficients per speaker.
    in_check("bayes_gam_fs", "mutation_fs_column", "^Design check: failed .*coefficient s\\(t,speaker\\)[.]",
             function(j) shift_column(as.integer(j$from_2) + 12L)(j))
    in_check("bayes_gam_fs", "mutation_fs_sign", "^Design check: failed .*coefficient s\\(t,speaker\\)[.]", function(j) {
        k <- as.integer(j$from_2) + 12L
        for (i in seq_along(j$X)) j$X[[i]][[k]] <- -j$X[[i]][[k]]
        j
    })
    in_check("bayes_gam_fs", "mutation_fs_basis", "^Design check: failed .*coefficient s\\(t,speaker\\)[.]",
             edit_script = function(x) sub("bs = \"fs\", m = 1", "bs = \"fs\", xt = \"cr\"", x, fixed = TRUE))
    in_check("bayes_gam_fs", "mutation_fs_group", "^Penalty check: failed .*pen_2", function(j) {
        stopifnot(j$pen_2[[5]] == 1)
        j$pen_2[[5]] <- 2L
        j
    })
    in_check("bayes_gam_fs", "mutation_fs_penalty", "^Penalty check: failed .*entry 9 of the diagonal of penalty 2", function(j) {
        j$S_diag_2[[9]] <- 1.01 * j$S_diag_2[[9]]
        j
    })
    in_check("bayes_gam_fs_cr", "mutation_fs_reference_sd", "^Penalty check: failed .*c_2\\[2\\]", function(j) {
        j$c_2[[2]] <- 3 * j$c_2[[2]]
        j
    })
}

# ── 2b. Random smooths: the density of the prior, and checks alone ───
# The program states the prior of the coefficients in two lines,
#     vector[...] s_k = inv(c_k[pen_k] .* sqrt(S_diag_k));
#     beta[from_k:to_k] = tau_k[pen_k] .* s_k .* z_k;
# with z_k ~ std_normal(). Evaluated here from the text of the program with z_k = 1, they give the
# SD of each coefficient, hence the density. The basis of mgcv is first put in the form of that of
# data.json by the function of fit_bayes.R: mgcv leaves the order of its two straight lines on the
# cubic basis, and seldom their orientation, to rounding, and each has its own tau. The reference SDs
# are computed on the aligned basis, so that a prior on the wrong line still shows.
# `turn`: an angle by which the two lines of mgcv are rotated first (pi / 2 exchanges them), with
# another common factor of the penalties, as when mgcv returns that pair. `edit`: a change of the
# data, which must show. Returns the relative difference between the two densities (Inf if the
# comparison is not possible), with the numbers of coefficients and penalties.
prior_gap <- function(tag, term, k, turn = 0, edit = identity) {
    dir <- file.path(out_dir, tag)
    j <- edit(jsonlite::fromJSON(file.path(dir, "stan", "m1", "data.json")))
    lines <- readLines(file.path(dir, "stan", "m1", "model.stan"), encoding = "UTF-8")
    text <- function(pattern) {   # the right-hand side of one line, as R code
        x <- grep(pattern, lines, value = TRUE)
        if (length(x) != 1) return("NA")
        gsub(".*", "*", sub(";.*$", "", sub("^[^=]*= ", "", x)), fixed = TRUE)
    }
    n_coef <- j[[paste0("to_", k)]] - j[[paste0("from_", k)]] + 1
    env <- c(j, list(inv = function(x) 1 / x))
    env[[paste0("s_", k)]] <- eval(parse(text = text(sprintf("^  vector\\[.*\\] s_%d = ", k))), env)
    env[[paste0("z_", k)]] <- rep(1, n_coef)
    normal_z <- any(lines == sprintf("  z_%d ~ std_normal();", k))
    d <- read.csv(file.path(dir, "data.csv"), stringsAsFactors = TRUE, fileEncoding = "UTF-8")
    sm <- mgcv::smoothCon(eval(term), d)[[1]]
    none <- list(gap = Inf, n_coef = n_coef, n_pen = length(sm$S))
    if (!normal_z || ncol(sm$X) != n_coef) return(none)
    if (turn != 0) {
        q <- n_coef / length(sm$flev)
        for (l in seq_along(sm$flev)) {
            i <- q * l - 1:0
            sm$X[, i] <- sm$X[, i] %*% matrix(c(cos(turn), sin(turn), -sin(turn), cos(turn)), 2)
        }
        sm$S <- lapply(sm$S, function(S) 1.1 * S)
    }
    script <- parse(file.path(dir, "fit_bayes.R"), encoding = "UTF-8")
    align <- Filter(function(e) is.call(e) && identical(e[[2]], quote(.align_random_smooths)), as.list(script))
    if (length(align) != 1) return(none)
    align <- eval(align[[1]][[3]], new.env(parent = globalenv()))
    # The design with this smooth alone, the k-th; the others are skipped.
    cols <- j[[paste0("from_", k)]]:j[[paste0("to_", k)]]
    dd <- list(X = matrix(0, nrow(sm$X), ncol(j$X)), smooths = rep(list(list(first.para = 1, last.para = 1)), k))
    dd$X[, cols] <- sm$X
    sm$first.para <- min(cols)
    sm$last.para <- max(cols)
    dd$smooths[[k]] <- sm
    dd <- align(dd, j[c("X", paste0(c("pen_", "S_diag_"), k))])
    sm$X <- dd$X[, cols]
    sm$S <- dd$smooths[[k]]$S
    ref_sd <- vapply(sm$S, function(S) {
        e <- eigen(S, symmetric = TRUE)
        pos <- e$values > 1e-10 * max(e$values)
        exp(mean(log(rowSums((sm$X %*% e$vectors[, pos] %*% diag(1 / sqrt(e$values[pos])))^2))) / 2)
    }, 0)
    set.seed(1)
    gap <- vapply(1:20, function(i) {
        tau <- exp(rnorm(length(sm$S), 0, 2))
        env[[paste0("tau_", k)]] <- tau
        sds <- eval(parse(text = text(sprintf("^    beta\\[from_%d:to_%d\\] = ", k, k))), env)
        if (length(sds) != n_coef) return(Inf)
        b <- rnorm(n_coef, 0, 1)
        Q <- Reduce(`+`, Map(function(S, cc, t) (cc / t)^2 * S, sm$S, ref_sd, tau))
        full <- (as.numeric(determinant(Q)$modulus) - sum(b * (Q %*% b)) - n_coef * log(2 * pi)) / 2
        abs(sum(dnorm(b, 0, sds, log = TRUE)) / full - 1)
    }, 0)
    list(gap = if (all(is.finite(gap))) max(gap) else Inf, n_coef = n_coef, n_pen = length(sm$S))
}
prior_density <- function(tag, term, k, lines = FALSE) {
    if (!dir.exists(file.path(out_dir, tag))) return(fail(tag, "no such export"))
    TOL <- 1e-7
    r <- prior_gap(tag, term, k)
    if (r$gap < TOL)
        cat(sprintf("ok   %-28s prior of %d coefficients with %d penalties: the density of the full penalties of mgcv (relative difference %.1e)\n",
                    tag, r$n_coef, r$n_pen, r$gap))
    else fail(tag, sprintf("the prior of the random smooth is not that of the penalties of mgcv (relative difference %.3g)", r$gap))
    if (!lines) return(invisible())
    # The other pairs of lines that mgcv may return, then two wrong priors: the penalties of the two
    # lines exchanged in the program's data, and their reference SDs exchanged.
    gaps <- vapply(c(exchanged = pi / 2, rotated = pi / 6), function(a) prior_gap(tag, term, k, turn = a)$gap, 0)
    if (all(gaps < TOL))
        cat(sprintf("ok   %-28s the same with the two lines of mgcv exchanged or rotated (relative difference %.1e)\n", tag, max(gaps)))
    else fail(tag, paste("the prior check depends on the straight lines of mgcv:",
                         paste(names(gaps), sprintf("%.3g", gaps), collapse = ", ")))
    pen <- paste0("pen_", k)
    cc <- paste0("c_", k)
    wrong <- list(pen = function(j) { j[[pen]] <- c(1, 3, 2)[j[[pen]]]; j },
                  c = function(j) { j[[cc]] <- j[[cc]][c(1, 3, 2)]; j })
    gaps <- unlist(lapply(wrong, function(edit) vapply(c(0, pi / 2, pi / 6), function(a) prior_gap(tag, term, k, a, edit)$gap, 0)))
    if (all(is.finite(gaps)) && min(gaps) > 1000 * TOL)
        cat(sprintf("ok   %-28s a prior with the two lines exchanged is detected (relative difference at least %.1e)\n", tag, min(gaps)))
    else fail(tag, sprintf("a prior with the two lines exchanged is not detected (relative difference %.3g)", min(gaps)))
}
# The signs of the basis functions of a random smooth, which the decompositions behind them leave
# to rounding, follow the convention of canonical_sign() in smooth.cpp: going up the values of x,
# the first value above rms / pi in absolute value is positive. Without it, the data of a model
# would change from one machine to another, and with them the keys of the stored results.
sign_convention <- function(tag, x, k) {
    dir <- file.path(out_dir, tag)
    if (!dir.exists(dir)) return(fail(tag, "no such export"))
    j <- jsonlite::fromJSON(file.path(dir, "stan", "m1", "data.json"))
    x <- read.csv(file.path(dir, "data.csv"), fileEncoding = "UTF-8")[[x]]
    cols <- j[[paste0("from_", k)]]:j[[paste0("to_", k)]]
    pen <- j[[paste0("pen_", k)]]
    # The levels have the same functions: q is the period of the penalties of the coefficients.
    q <- Find(function(q) length(pen) %% q == 0 && all(pen == pen[seq_len(q)]), seq_along(pen))
    first <- vapply(seq_len(q), function(b) {
        f <- rowSums(j$X[, cols[seq(b, length(cols), by = q)], drop = FALSE])[order(x)]
        f[abs(f) > sqrt(mean(f^2)) / pi][1]
    }, 0)
    if (all(first > 0))
        cat(sprintf("ok   %-28s the signs of the %d basis functions follow the convention\n", tag, q))
    else fail(tag, paste("basis functions of the random smooth with the wrong sign:", paste(which(first < 0), collapse = ", ")))
}
if (!long && (is.null(only) || any(c("bayes_gam_fs", "bayes_gam_fs_poisson", "bayes_gam_fs_cr") %in% only))) {
    cat("\n== Random smooths: the signs of the basis and the density of the prior\n")
    s <- mgcv::s
    for (tag in Filter(selected, c("bayes_gam_fs", "bayes_gam_fs_poisson", "bayes_gam_fs_cr"))) sign_convention(tag, "t", 2)
    if (selected("bayes_gam_fs")) prior_density("bayes_gam_fs", quote(s(t, speaker, bs = "fs", m = 1, k = 9)), 2)
    if (selected("bayes_gam_fs_cr"))
        prior_density("bayes_gam_fs_cr", quote(s(t, spk, bs = "fs", xt = "cr", k = 5)), 2, lines = TRUE)
}
# mgcv may give other straight lines on the cubic basis, by rounding. Here its two lines (functions 4
# and 5 of each speaker) are rotated by 30 degrees, and the common factor of its penalties is changed,
# as it is in that case: the checks must put them back and pass, with a note.
if (wanted_mutation("mutation_fs_rotated_lines", "bayes_gam_fs_cr") && !long) {
    r <- check_only(mutate("bayes_gam_fs_cr", "mutation_fs_rotated_lines", edit_script = function(x)
        sub("\n    list(X = matrix(G$X", paste0(
            "\n    a <- pi / 6",
            "\n    for (l in 0:7) { i <- G$smooth[[2]]$first.para + 5 * l + 3:4",
            "\n        G$X[, i] <- G$X[, i] %*% matrix(c(cos(a), sin(a), -sin(a), cos(a)), 2) }",
            "\n    G$smooth[[2]]$S <- lapply(G$smooth[[2]]$S, function(S) 1.1 * S)",
            "\n    list(X = matrix(G$X"), x, fixed = TRUE)))
    line <- grep("^(Note on mgcv|Design check|Penalty check)", r$out, value = TRUE)
    if (r$status == 0 && length(line) == 3 && grepl("two straight lines of smooth 2 were rotated", line[1]) &&
        all(grepl("check: passed", line[2:3])))
        cat(sprintf("ok   %-28s %s; checks passed\n", "mutation_fs_rotated_lines", line[1]))
    else fail("mutation_fs_rotated_lines", paste(c(line, tail(r$out, 1)), collapse = " | "))
}
checks_alone <- list.files(out_dir, pattern = "^checks_")
if (!is.null(only)) checks_alone <- intersect(checks_alone, only)
if (!long && length(checks_alone) > 0) cat("\n== Exports whose checks alone run (not sampled)\n")
for (tag in if (!long) checks_alone) {
    r <- check_only(file.path(out_dir, tag))
    n <- length(list.files(file.path(out_dir, tag, "stan")))
    line <- grep("^(Design|Penalty) check:", r$out, value = TRUE)
    if (r$status == 0 && length(line) == 2 * n && all(grepl("check: passed", line)))
        cat(sprintf("ok   %-28s %d model(s): design and penalties equal to those of mgcv\n", tag, n))
    else fail(tag, paste(c(line, tail(r$out, 2)), collapse = " | "))
}

# ── 3. Without the comparison ────────────────────────────────────────
if (length(plain) > 0) cat("\n== Exports without the comparison\n")
for (tag in plain) {
    dir <- file.path(out_dir, tag)
    if (!dir.exists(dir)) { fail(tag, "no such export"); next }
    unlink(file.path(dir, "bayesian_comparison.csv"))
    r <- results(dir, checks[[tag]], plain = TRUE)
    line <- grep("^Design check:", r$out, value = TRUE)
    bad <- if (!is.null(r$sampled)) plain_run_faults(dir, list(status = r$status, out = r$sampling_out)) else
        c(if (r$status != 0) sprintf("exit status %d", r$status),
          if (length(line) != 1 || !grepl("^Design check: passed", line)) "design check not passed",
          if (file.exists(file.path(dir, "bayesian_comparison.csv"))) "bayesian_comparison.csv written")
    if (length(bad) > 0) { fail(tag, paste(bad, collapse = "; ")); next }
    if (report_unchecked(tag, r)) next
    n_compared <- n_compared + 1L
    cat(sprintf("ok   %-28s %s; %s\n", tag, line, if (is.null(r$sampled)) "stored run passed" else
        sprintf("sampled in %.0f s, no bayesian_comparison.csv", r$secs)))
    if (!is.null(r$sampled)) {
        k <- grep(PLAIN_TABLE, r$sampling_out)
        cat(r$sampling_out[k:(k + 6)], sep = "\n")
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
# The comparison table of an export: that of 1., or the stored results of an export that was
# not selected (with "references"). NULL without a valid entry, which is reported.
stored_table <- function(tag, name) {
    if (file.path(out_dir, tag) %in% dirs) return(ran[[tag]])   # already reported in 1.
    dir <- file.path(out_dir, tag)
    if (!dir.exists(dir)) { fail(name, paste("no export", tag)); return(NULL) }
    r <- results(dir)
    if (r$status != 0) { fail(name, sprintf("fit_bayes.R of %s exited with status %d", tag, r$status)); return(NULL) }
    report_unchecked(tag, r)
    ran[[tag]] <<- r$cmp
    r$cmp
}
todo <- REFS[vapply(names(REFS), function(t) long || is.null(only) || t %in% only || "references" %in% only, logical(1))]
if (length(todo) > 0) cat("\n== Stan's posterior of the exported programs against the brms references\n")
for (tag in names(todo)) {
    fam <- paste(todo[[tag]], collapse = " ")
    cmp <- stored_table(tag, paste0("reference_", fam))
    if (is.null(cmp)) next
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
wanted <- function(tag) !long && (is.null(only) || tag %in% only || "references" %in% only)
gam_todo <- Filter(wanted, names(GAM_REFS))
if (length(gam_todo) > 0) cat("\n== Stan's posterior of the exported programs against the references with smooth terms\n")
for (tag in gam_todo) {
    name <- paste("reference_", paste(GAM_REFS[[tag]], collapse = " "), sep = "")
    cmp <- stored_table(tag, name)
    if (is.null(cmp)) next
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
    cmp <- stored_table(tag, "reference_student_gam_nu")
    ref <- jsonlite::fromJSON(file.path(ref_dir, "reference_student_gam_nu.json"), simplifyVector = TRUE)$models
    for (k in seq_along(ref)) {   # the models are in the order of the reference
        x <- cmp[cmp$model == paste0("m", k), ]
        if (is.null(cmp) || nrow(x) == 0) next   # not checked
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

# Entries that no export uses any more, in a complete run.
if (is.null(only)) {
    stored <- list.files(store_dir, pattern = "[.]json$", recursive = TRUE)
    stored <- stored[grepl("^bayes_refmix_", stored) == long]
    orphans <- stored[!file.exists(file.path(out_dir, dirname(stored), "stan", sub("[.]json$", "", basename(stored))))]
    if (length(orphans) > 0) cat(sprintf("\nEntries without an export (to delete): %s\n", paste(orphans, collapse = ", ")))
}
unchecked <- unique(unchecked)
cat(sprintf("\nStan export check: %d failure(s); %d model(s) compared, %d not checked, %d sampled; %.0f s\n", failures,
            n_compared, length(unchecked), n_sampled, proc.time()[["elapsed"]] - t_start))
if (length(unchecked) > 0) cat("Models not checked: run check_export_bayes.R --sample to sample them with Stan.\n")
quit(save = "no", status = if (failures > 0) 1L else 0L)
