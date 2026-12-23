# =====================================================================
# test_stan_store.R -- checks of stan_store.R (the stored Stan results).
#
#     Rscript test_stan_store.R
#
# Needs jsonlite only, takes a second. On a simulated data.json and its
# program: the fingerprint ignores differences in the last digits and
# detects each kind of real change; an entry read back from its file holds
# until its program, data, sampler settings or script change; the summaries
# survive the round trip.
# =====================================================================

here <- dirname(normalizePath(sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))))
source(file.path(here, "stan_store.R"))

failures <- 0L
passed <- 0L
expect <- function(name, ok) {
    if (isTRUE(ok)) passed <<- passed + 1L else { failures <<- failures + 1L; cat("FAIL ", name, "\n", sep = "") }
}

dir <- tempfile("store")
dir.create(file.path(dir, "stan", "m2"), recursive = TRUE)
on_disk <- function(j) {
    f <- tempfile(tmpdir = dir)
    jsonlite::write_json(j, f, auto_unbox = TRUE, digits = NA, matrix = "rowmajor")
    f
}
set.seed(1)
N <- 5000
X <- cbind(1, rep(0:1, N / 2), 1950 + runif(N, 0, 60), rnorm(N) * 1e-5)
base <- list(N = N, K = 4, X = X, y = 6000 + 300 * rnorm(N), idx_1 = I(rep(1:20, N / 20)), eta_offset = I(rep(0, N)),
             prior_sd = c(750.123456789, 1500.5, 12.25, 1e6 / 3), sd_1_rate = I(0.015), S_1 = crossprod(matrix(rnorm(80), 10)))
fp <- fingerprint(on_disk(base))
same <- function(j) identical(fingerprint_diff(fp, fingerprint(on_disk(j))), "")
differs <- function(j, name) identical(fingerprint_diff(fp, fingerprint(on_disk(j))), name)
changed <- function(name, edit) { j <- base; j[[name]] <- edit(j[[name]]); j }

expect("identical data", same(base))
noise <- function(x) if (is.numeric(x)) x * (1 + runif(length(x), -1, 1) * 1e-13) else x
expect("noise in the last digits is ignored", same(modifyList(base, lapply(base[c("X", "y", "prior_sd", "S_1", "sd_1_rate")], noise))))
expect("one cell of an indicator", differs(changed("X", function(x) { x[17, 2] <- 1 - x[17, 2]; x }), "X"))
expect("one cell of a column of small numbers", differs(changed("X", function(x) { x[17, 4] <- x[17, 4] * 1.01; x }), "X"))
expect("one cell, sixth digit", differs(changed("X", function(x) { x[17, 3] <- x[17, 3] * (1 + 1e-5); x }), "X"))
expect("one value of the response", differs(changed("y", function(x) { x[N] <- x[N] + 0.1; x }), "y"))
expect("shifted column", differs(changed("X", function(x) { x[, 2] <- x[c(N, 1:(N - 1)), 2]; x }), "X"))
expect("shifted column of small numbers", differs(changed("X", function(x) { x[, 4] <- x[c(N, 1:(N - 1)), 4]; x }), "X"))
expect("rescaled column", differs(changed("X", function(x) { x[, 4] <- x[, 4] * 1.0001; x }), "X"))
expect("exchanged columns", differs(changed("X", function(x) x[, c(1, 3, 2, 4)]), "X"))
expect("exchanged rows", differs(changed("X", function(x) x[c(2, 1, 3:N), ]), "X"))
expect("one group index", differs(changed("idx_1", function(x) { x[1] <- 2L; x }), "idx_1"))
expect("one offset", differs(changed("eta_offset", function(x) { x[3] <- 1e-6; x }), "eta_offset"))
expect("one prior SD", differs(changed("prior_sd", function(x) { x[3] <- x[3] * 1.000001; x }), "prior_sd"))
expect("one entry of a penalty", differs(changed("S_1", function(x) { x[2, 3] <- x[2, 3] * 1.0001; x }), "S_1"))
expect("fewer rows", differs(c(list(X = X[-1, ]), base[names(base) != "X"]), "X"))
expect("an additional array", differs(c(base, list(lkj_eta = 1)), "lkj_eta"))

# The parts of the fingerprint that differ, in the message on a stale entry.
details <- function(j) fingerprint_diff(fp, fingerprint(on_disk(j)), details = TRUE)
part <- "[0-9.e+]+ times the tolerance"
expect("details: no difference", identical(details(base), ""))
expect("details: the sign of a column", grepl(sprintf("^X \\(sum off by %s, proj off by %s; sum_sq, log_rms equal\\)$", part, part),
                                              details(changed("X", function(x) { x[, 3] <- -x[, 3]; x }))))
expect("details: exchanged rows", grepl(sprintf("^X \\(proj off by %s; sum, sum_sq, log_rms equal\\)$", part),
                                        details(changed("X", function(x) x[c(2, 1, 3:N), ]))))
expect("details: a rescaled column", grepl("log_rms off by", details(changed("X", function(x) { x[, 4] <- x[, 4] * 1.0001; x }))))
expect("details: the size of the difference",   # one value of four, by 1e-6: 1,000 times 1e-9
       identical(details(changed("prior_sd", function(x) { x[3] <- x[3] * (1 + 1e-6); x })),
                 "prior_sd (values off by 1e+03 times the tolerance)"))
expect("details: dimensions", identical(details(c(list(X = X[-1, ]), base[names(base) != "X"])),
                                        "X (dimensions: 5000 x 4 in the entry, 4999 x 4 now)"))
expect("details: arrays added and removed", identical(details(c(base[names(base) != "y"], list(lkj_eta = 1))),
                                                      "lkj_eta (not in the entry), y (no longer in the data)"))

# An entry: written, read back, and its key against that of the files.
writeLines(c("// Generated on 2026-12-22", "data {", "  int N;   // observations", "}"), file.path(dir, "stan", "m2", "model.stan"))
invisible(file.copy(on_disk(base), file.path(dir, "stan", "m2", "data.json")))
script <- c("# Generated on 2026-12-22", ".chains      <- .setting(\"chains\", 4L)", ".warmup <- .setting(\"warmup\", 2000L)",
            ".adapt_delta <- .setting(\"adapt_delta\", 0.95)", ".seed <- .setting(\"seed\", 20261221L)")
writeLines(script, file.path(dir, "fit_bayes.R"))
Sys.unsetenv(paste0("PHON_STAN_", c("CHAINS", "WARMUP", "ADAPT_DELTA", "SEED")))
key <- function(iter = 2000, with_script = TRUE)
    store_key(dir, "m2", sampler_settings(file.path(dir, "fit_bayes.R"), "m2", iter)$m2, with_script)
expect("sampler settings", identical(unlist(key()$sampler),
       c(adapt_delta = 0.95, chains = 4, iter = 2000, max_treedepth = 10, seed = 20261223, warmup = 2000)))

cols <- c("mean", "sd", unname(QUANTILES))
cmp <- data.frame(model = "m2", parameter = c("Intercept", "x[\u00e9 \"a\\b\"]"), stan = c("beta[1]", "beta[2]"),
                  rhat = c(1.0012, 1.02), ess_bulk = c(4000, 3000), ess_tail = c(3500, 2500), divergences = 1, max_treedepth = 0)
for (i in seq_along(cols)) {
    cmp[[paste0("stan_", cols[i])]] <- c(1234.56789, -0.00123456789) * i
    cmp[[paste0("mcse_", cols[i])]] <- c(1.2345678, 1e-5) * i
}
versions <- list(R = "4.5.2", rstan = "2.32.7", stan = "2.32.2")
entry <- entry_from_csv("some_export", "m2", key(), cmp, versions)
file <- file.path(dir, "entry.json")
write_entry(file, entry)
back <- read_entry(file)
expect("a fresh entry holds", identical(stale_reason(back, key()), ""))
expect("the file is the same when written again", {
    write_entry(file.path(dir, "again.json"), back)
    identical(readLines(file), readLines(file.path(dir, "again.json")))
})
est <- data.frame(model = "m2", parameter = cmp$parameter, stan = cmp$stan, mean = 1, sd = 1, median = NA, lower = 0, upper = 2)
tab <- table_from_entry(back, est[2:1, ])
expect("the summaries are read back", max(abs(tab$stan_mean / rev(cmp$stan_mean) - 1), abs(tab$stan_upper / rev(cmp$stan_upper) - 1),
                                          abs(tab$mcse_lower / rev(cmp$mcse_lower) - 1)) < 1e-3)
expect("the diagnostics are read back", identical(tab$rhat, c(1.02, 1.0012)) && all(tab$divergences == 1) && all(tab$n_trans == 8000))
expect("names with quotes and accents", identical(enc2utf8(back$parameters[[2]]$parameter), enc2utf8(cmp$parameter[2])))
expect("a parameter without an entry", is.null(table_from_entry(back, transform(est, stan = c("beta[1]", "beta[3]")))))

expect("sampler settings changed", identical(stale_reason(back, key(iter = 4000)), "sampler settings changed: iter"))
model <- file.path(dir, "stan", "m2", "model.stan")
text <- readLines(model)
writeLines(c("// Generated on 2027-01-01", text[-1]), model)
expect("comments do not count", identical(stale_reason(back, key()), ""))
writeLines(sub("int N", "int<lower=1> N", text), model)
expect("program changed", identical(stale_reason(back, key()), "program changed"))
writeLines(text, model)
writeLines(c(script, "print(1)"), file.path(dir, "fit_bayes.R"))
expect("script changed", identical(stale_reason(back, key()), "script changed"))
writeLines(script, file.path(dir, "fit_bayes.R"))
invisible(file.copy(on_disk(changed("prior_sd", function(x) x / 10)), file.path(dir, "stan", "m2", "data.json"), overwrite = TRUE))
expect("data changed", grepl("^data changed: prior_sd \\(values off by [0-9.e+]+ times the tolerance\\)$",
                             stale_reason(back, key())))

unlink(dir, recursive = TRUE)
cat(sprintf("Stored results: %d checks passed, %d failed\n", passed, failures))
quit(save = "no", status = if (failures > 0) 1L else 0L)
