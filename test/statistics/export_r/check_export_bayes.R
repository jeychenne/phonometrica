# =====================================================================
# check_export_bayes.R -- Stan half of the "Export to R" self-test.
#
#     Rscript check_export_bayes.R [out-folder [export ...]]
#
# With export names after the folder, only those exports are checked (and
# the mutations only if "mutations" is among them).
#
# Run by run_export_r.sh --bayes (after test_export_r.phon has written
# out/), or by hand on an existing out/ folder. Compiles Stan programs:
# run it alone, under a memory cap (about 2 GB per compilation).
#
# 1. Runs every exported fit_bayes.R as a user would (Rscript fit_bayes.R
#    in the export folder, chains in sequence) and fails unless it exits
#    with status 0, the design check of every model passed, no transition
#    diverged, at most 1% of the transitions reached the maximum tree
#    depth, R-hat <= 1.01, and Stan agrees with Phonometrica within
#    Monte Carlo error. The Gaussian fixed-effects posterior of
#    Phonometrica is exact up to quadrature, so the tolerances come from
#    the Monte Carlo standard errors of Stan's summaries:
#        |mean_P - mean_S|          <= 4 MCSE(mean_S)     + 0.01 SD_S
#        |SD_P - SD_S|              <= 4 MCSE(SD_S)       + 0.01 SD_S
#        |q_P - q_S| (2.5%, 50%, 97.5%) <= 4 MCSE(q_S)    + 0.01 SD_S
#    (the 50% quantile only where Phonometrica stores a median).
# 2. Mutations, on copies of exported folders:
#      - a column of X in data.json shifted by one row: the design check
#        must fail and fit_bayes.R must exit with a non-zero status;
#      - the prior SD of a slope divided by 10 on ten observations with
#        weakly informative priors: the design check passes, and the
#        comparison must fail the tolerances above.
# 3. The export without the comparison (bayes_no_comparison): fit_bayes.R
#    must exit with status 0, pass its design check, print Stan's summary
#    table and write no bayesian_comparison.csv.
# =====================================================================

args <- commandArgs(trailingOnly = TRUE)
here <- local({
    f <- sub("^--file=", "", grep("^--file=", commandArgs(trailingOnly = FALSE), value = TRUE))
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
out_dir <- normalizePath(if (length(args) >= 1) args[[1]] else file.path(here, "out"))
only <- if (length(args) >= 2) args[-1] else NULL
selected <- function(name) is.null(only) || name %in% only
for (p in c("rstan", "posterior", "jsonlite"))
    if (!requireNamespace(p, quietly = TRUE)) stop("check_export_bayes.R needs the R package ", p)

TOL_MC <- 4       # in Monte Carlo standard errors
TOL_FLOOR <- 0.01 # in posterior SDs

# Run fit_bayes.R in `dir` with chains in sequence; returns the exit status
# and the output, which is also kept in fit_bayes.log.
run_fit_bayes <- function(dir) {
    old <- setwd(dir)
    on.exit(setwd(old))
    t0 <- proc.time()[["elapsed"]]
    unlink("bayesian_comparison.csv")
    out <- suppressWarnings(system2("Rscript", "fit_bayes.R", stdout = TRUE, stderr = TRUE,
                                    env = "PHON_STAN_CORES=1"))
    status <- attr(out, "status")
    writeLines(out, "fit_bayes.log")
    list(status = if (is.null(status)) 0L else as.integer(status), out = out,
         secs = proc.time()[["elapsed"]] - t0,
         cmp = if (file.exists("bayesian_comparison.csv"))
                   read.csv("bayesian_comparison.csv", check.names = FALSE, fileEncoding = "UTF-8") else NULL,
         n_models = if (file.exists("bayesian_estimates.csv"))
                        length(unique(read.csv("bayesian_estimates.csv", colClasses = "character")$model)) else NA)
}

# The rows of a comparison table outside the Monte Carlo tolerances, with the
# reason.
outside <- function(cmp) {
    sd_s <- cmp$stan_sd
    lim <- function(mcse) TOL_MC * mcse + TOL_FLOOR * sd_s
    why <- character(nrow(cmp))
    add <- function(bad, what) why[bad] <<- paste0(why[bad], ifelse(nzchar(why[bad]), "; ", ""), what)
    add(abs(cmp$phon_mean - cmp$stan_mean) > lim(cmp$mcse_mean), "mean")
    add(abs(cmp$phon_sd - cmp$stan_sd) > lim(cmp$mcse_sd), "sd")
    add(abs(cmp$phon_lower - cmp$stan_lower) > lim(cmp$mcse_lower), "2.5%")
    add(abs(cmp$phon_upper - cmp$stan_upper) > lim(cmp$mcse_upper), "97.5%")
    med <- !is.na(cmp$phon_median)
    add(med & abs(cmp$phon_median - cmp$stan_median) > lim(cmp$mcse_median), "median")
    why
}

show <- function(cmp) {
    x <- data.frame(model = cmp$model, parameter = cmp$parameter, d = cmp$d, u = cmp$u, r = cmp$r,
                    `r.mcse` = cmp$mcse_sd / cmp$stan_sd, rhat = cmp$rhat, ess.bulk = cmp$ess_bulk,
                    ess.tail = cmp$ess_tail, check.names = FALSE)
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
if (length(dirs) == 0 && is.null(only)) stop("no exported folder with fit_bayes.R in ", out_dir)

# ── 1. Every export ──────────────────────────────────────────────────
cat("== Stan: run each generated fit_bayes.R and compare\n")
for (dir in dirs) {
    tag <- basename(dir)
    r <- run_fit_bayes(dir)
    n_passed <- sum(grepl("^Design check: passed", r$out))
    if (r$status != 0) { fail(tag, sprintf("fit_bayes.R exited with status %d (see fit_bayes.log)", r$status)); next }
    if (n_passed != r$n_models) { fail(tag, sprintf("design check passed for %d of %d models", n_passed, r$n_models)); next }
    if (is.null(r$cmp)) { fail(tag, "no bayesian_comparison.csv"); next }
    cmp <- r$cmp
    bad <- character(0)
    if (any(cmp$divergences > 0)) bad <- c(bad, sprintf("%d divergent transitions", max(cmp$divergences)))
    if (any(cmp$rhat > 1.01)) bad <- c(bad, sprintf("R-hat %.3f", max(cmp$rhat)))
    n_trans <- as.numeric(Sys.getenv("PHON_STAN_CHAINS", "4")) * as.numeric(Sys.getenv("PHON_STAN_ITER", "2000"))
    if (any(cmp$max_treedepth > 0.01 * n_trans))
        bad <- c(bad, sprintf("%d of %.0f transitions at the maximum tree depth", max(cmp$max_treedepth), n_trans))
    why <- outside(cmp)
    if (any(nzchar(why)))
        bad <- c(bad, paste0("outside Monte Carlo error: ",
                             paste0(cmp$parameter[nzchar(why)], " (", why[nzchar(why)], ")", collapse = ", ")))
    if (length(bad) > 0) {
        fail(tag, paste(bad, collapse = "; "))
        show(cmp)
        next
    }
    i <- which.max(abs(cmp$d))
    cat(sprintf(paste0("ok   %-28s %d model(s), %d parameters, tree depth hits %d, min ESS %.0f, ",
                       "max |d| = %.3f (u = %.3f), max |r - 1| = %.3f, %.0f s\n"),
                tag, r$n_models, nrow(cmp), max(cmp$max_treedepth), min(cmp$ess_bulk, cmp$ess_tail),
                abs(cmp$d[i]), cmp$u[i], max(abs(cmp$r - 1)), r$secs))
    show(cmp)
}

# ── 2. Mutations ─────────────────────────────────────────────────────
mutate <- function(from, to, edit) {
    src <- file.path(out_dir, from)
    dst <- file.path(out_dir, to)
    unlink(dst, recursive = TRUE)
    dir.create(dst)
    file.copy(list.files(src, full.names = TRUE), dst, recursive = TRUE)
    unlink(file.path(dst, c("fit_bayes.log", "bayesian_comparison.csv")))
    for (json in list.files(file.path(dst, "stan"), pattern = "^data\\.json$", recursive = TRUE, full.names = TRUE)) {
        j <- jsonlite::fromJSON(json, simplifyVector = FALSE)
        j <- edit(j)
        jsonlite::write_json(j, json, auto_unbox = TRUE, digits = NA, pretty = TRUE)
    }
    dst
}

if (selected("mutations")) {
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
    why <- if (!is.null(r$cmp)) outside(r$cmp) else character(0)
    if (r$status == 0 && passed && any(nzchar(why))) {
        cat(sprintf("ok   %-28s design check passed; outside Monte Carlo error: %s\n", "mutation_prior_sd",
                    paste0(r$cmp$parameter[nzchar(why)], " (", why[nzchar(why)], ")", collapse = ", ")))
        show(r$cmp)
    } else {
        fail("mutation_prior_sd", "the changed prior SD was not detected by the comparison")
        if (!is.null(r$cmp)) show(r$cmp)
    }
} else fail("mutation_prior_sd", "no bayes_small export")
}

# ── 3. Without the comparison ────────────────────────────────────────
if (selected("bayes_no_comparison")) {
    cat("\n== Export without the comparison\n")
    dir <- file.path(out_dir, "bayes_no_comparison")
    if (!dir.exists(dir)) {
        fail("bayes_no_comparison", "no such export")
    } else {
        r <- run_fit_bayes(dir)
        line <- grep("^Design check:", r$out, value = TRUE)
        table_head <- grep("^ *parameter +mean +sd +lower +upper +Rhat +ESS.bulk +ESS.tail", r$out)
        bad <- character(0)
        if (r$status != 0) bad <- c(bad, sprintf("exit status %d", r$status))
        if (length(line) != 1 || !grepl("^Design check: passed", line)) bad <- c(bad, "design check not passed")
        if (file.exists(file.path(dir, "bayesian_comparison.csv"))) bad <- c(bad, "bayesian_comparison.csv written")
        if (length(table_head) != 1) bad <- c(bad, "no table of Stan's summaries in the output")
        if (length(bad) > 0) fail("bayes_no_comparison", paste(bad, collapse = "; "))
        else {
            cat(sprintf("ok   %-28s %s; no bayesian_comparison.csv; %.0f s\n", "bayes_no_comparison", line, r$secs))
            cat(r$out[table_head:(table_head + 5)], sep = "\n")
        }
    }
}

cat(sprintf("\nStan export check: %d failure(s), %.0f s\n", failures, proc.time()[["elapsed"]] - t_start))
quit(save = "no", status = if (failures > 0) 1L else 0L)
