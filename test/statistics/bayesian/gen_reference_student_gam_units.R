# =====================================================================
# gen_reference_student_gam_units.R — a Bayesian Student-t GAM in Hz,
# sampled by Stan (fix batch 19, audit A5a-F4).
# =====================================================================
# Run:    PHON_BAYES_CORES=1 LC_ALL=C Rscript gen_reference_student_gam_units.R
#         (about 5 minutes; data: test/data/student_gam_units/cog.tsv)
#
# The model is Phonometrica's, written out in Stan by gam_reference() of
# gen_reference_gam.R (see there for the parameterisation and the
# priors), on the response in Hz with the default priors:
#   y_hz ~ s(time) + s(spk, bs=re), Student t.
# The data are the audit's reproducer of A5a-F4 (centre of gravity of a
# fricative, 30 tokens x 11 points, 10 speakers who differ by 700 Hz,
# t_3 errors of scale 450 Hz). Before fix batch 19 Phonometrica fitted
# this model in Hz with the smoothing parameter of the speakers on the
# bound of its search (log10 lambda = -5), and gave an intercept SD of 105
# where the same model in kHz gave 256. test_student_gam_units.phon
# checks the fit in Hz against this reference, and the fits in the other
# units against the one in Hz.
# Nothing comes from Phonometrica.
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})

# gam_reference() and the Stan model, from gen_reference_gam.R: its
# top-level expressions up to that function's definition (the rest of
# the file runs its own models).
local({
    exprs <- parse(file.path(.script_dir, "gen_reference_gam.R"), keep.source = FALSE)
    for (e in exprs) {
        eval(e, envir = globalenv())
        if (exists("gam_reference", envir = globalenv(), inherits = FALSE)) break
    }
})
stopifnot(exists("gam_reference"))

d <- read.delim(file.path(DATA_DIR, "student_gam_units", "cog.tsv"), stringsAsFactors = TRUE)
models <- list(
    A_hz = gam_reference("A_hz", "y_hz ~ s(time) + s(spk, bs=re)",
                         y_hz ~ s(time, bs = "cr") + s(spk, bs = "re"), d, "student")
)
models$A_hz$file <- "student_gam_units/cog.tsv"

out <- list(engine = "stan", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"),
            R_version = R.version.string, rstan_version = as.character(packageVersion("rstan")),
            mgcv_version = as.character(packageVersion("mgcv")),
            sampling = list(chains = .PHON_BAYES_CHAINS, iter = .ITER, warmup = .WARMUP, seed = .PHON_BAYES_SEED),
            prior_spec = "Phonometrica default priors (fix batch 16): intercept N(mean(y), 2.5 sd(y)); PC(2.5 sd(y), 0.05) on every smooth SD and on sigma; nu ~ Gamma(2, 0.1) on [2, 1000]",
            models = models)
json_path <- file.path(.script_dir, "reference_student_gam_units.json")
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE), json_path)
cat("\nWrote reference_student_gam_units.json\n")
