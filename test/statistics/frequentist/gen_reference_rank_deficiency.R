# =====================================================================
# gen_reference_rank_deficiency.R — rank-deficient designs are refused
# with an error that names the aliased columns.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_rank_deficiency.R
#
# Regression test for audit finding A2-F2 (methods-paper audit,
# 2026-12-11). Nothing checked the rank of the design matrix: a
# duplicate column, an exact linear combination, a constant column, an
# empty cell of a * b or a factor nested in another stopped the fit with
# the text of a Boost exception about a NaN, or came back as a converged
# fit with standard errors of 1e6. The author's decision: a
# rank-deficient design stops with an error that names the aliased
# columns and suggests the likely cause; no column is dropped.
#
# Data and formulas: the audit's check_rank (set.seed(2004), n = 150,
# six families). The aliased columns expected are those R's lm() reports
# as NA (the design matrix is the same for every family). For each case
# the reference lists fragments the error must contain: the name of
# every aliased column and the cause. Added: the same problems in the
# fixed part of a mixed model and of a GAM, a random term whose columns
# are dependent, and a nearly collinear design that is not rank
# deficient (x1 + 1e-4 noise), which must be fitted as lm() fits it.
#
# Writes test/data/rank_deficiency/<family>.csv and
# reference_rank_deficiency.json.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "rank_deficiency")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

# ── The audit's data (check_rank.R), unchanged ───────────────────────
set.seed(2004)
n <- 150
x1 <- round(rnorm(n), 3); x2 <- round(rnorm(n), 3)
A <- sample(c("k", "p", "t"), n, TRUE); B <- sample(c("f", "m"), n, TRUE)
eta <- 0.4 + 0.6 * x1 - 0.3 * x2 + 0.5 * (A == "p")
base <- data.frame(x1, x2, a = A, b = B, dup = x1, lin = 2 * x1 + 3, sum12 = x1 + x2, const = 5, zero = 0,
                   near = x1 + 1e-9 * rnorm(n), g = paste0(A, sample(1:2, n, TRUE)), stringsAsFactors = FALSE)
base$b_empty <- base$b; base$b_empty[base$a == "t"] <- "f"                     # cell (t, m) empty
resp <- list(gaussian = round(10 + 3 * eta + rnorm(n), 4), binomial = rbinom(n, 1, plogis(eta)), poisson = rpois(n, exp(1 + eta)),
             negbin = rnbinom(n, size = 2, mu = exp(1 + eta)), beta = round(rbeta(n, plogis(eta) * 8, (1 - plogis(eta)) * 8), 5),
             student = round(10 + 3 * eta + rt(n, 4), 4))
# Added after the audit's draws, so that the columns above are unchanged.
base$near4 <- round(x1 + 1e-4 * rnorm(n), 9)
base$s <- sprintf("s%02d", rep(1:15, length.out = n))
for (f in names(resp)) {
    d <- base; d$y <- resp[[f]]
    # 17 significant digits, as the audit's write_tsv: 'near' differs from x1 by 1e-9.
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, paste0(f, ".csv")), sep = "\t", quote = FALSE, row.names = FALSE)
}

forms <- c(dup = "y ~ x1 + dup", lin = "y ~ x1 + lin", sum = "y ~ x1 + x2 + sum12", const = "y ~ x1 + const",
           zero = "y ~ x1 + zero", empty_cell = "y ~ a * b_empty", nested = "y ~ a + g", near = "y ~ x1 + near",
           order = "y ~ dup + x1")
cause <- c(dup = "carry the same information", lin = "'lin' = 3*Intercept + 2*x1", sum = "'sum12' = x1 + x2",
           const = "has the same value (5) in every row used", zero = "'zero' is 0 in every row used",
           empty_cell = "cell of a x b_empty has no observation (a = t, b_empty = m)",
           nested = "'g' is nested in 'a'", near = "'near' = ", order = "carry the same information")
fams <- names(resp)
grid <- expand.grid(form = names(forms), fam = fams, stringsAsFactors = FALSE)
grid <- grid[grid$fam %in% c("gaussian", "binomial", "poisson") | grid$form %in% c("dup", "empty_cell"), ]

phon_name <- function(r) {
    parts <- strsplit(r, ":", fixed = TRUE)[[1]]
    parts <- vapply(parts, function(p) {
        for (v in c("a", "b_empty", "g")) {
            lv <- sort(unique(base[[v]]))
            if (startsWith(p, v) && substring(p, nchar(v) + 1) %in% lv) return(paste0(v, "[", substring(p, nchar(v) + 1), "]"))
        }
        p
    }, "")
    paste(parts, collapse = ":")
}
aliased <- function(form) {
    d <- base; d$y <- resp$gaussian
    m <- lm(as.formula(form), d)
    vapply(names(coef(m))[is.na(coef(m))], phon_name, "", USE.NAMES = FALSE)
}

cases <- list()
for (i in seq_len(nrow(grid))) {
    f <- forms[[grid$form[i]]]
    al <- aliased(f)
    cases[[paste(grid$fam[i], grid$form[i], sep = "_")]] <-
        list(formula = f, family = grid$fam[i], data = paste0("rank_deficiency/", grid$fam[i], ".csv"),
             aliased = as.list(al), error = as.list(c("cannot all be estimated", paste0("'", al, "'"), cause[[grid$form[i]]])))
}
cases$mixed_dup <- list(formula = "y ~ x1 + dup + (1 | s)", family = "gaussian", data = "rank_deficiency/gaussian.csv",
                        aliased = list("dup"), error = list("cannot all be estimated", "'dup'", "carry the same information"))
cases$mixed_empty <- list(formula = "y ~ a * b_empty + (1 | s)", family = "poisson", data = "rank_deficiency/poisson.csv",
                          aliased = list("a[t]:b_empty[m]"), error = list("cannot all be estimated", "'a[t]:b_empty[m]'", cause[["empty_cell"]]))
cases$gam_nested <- list(formula = "y ~ a + g + s(x2)", family = "gaussian", data = "rank_deficiency/gaussian.csv",
                         aliased = as.list(aliased("y ~ a + g")), error = as.list(c("cannot all be estimated", paste0("'", aliased("y ~ a + g"), "'"), cause[["nested"]])))
cases$random_dup <- list(formula = "y ~ x1 + (1 + x1 + dup | s)", family = "gaussian", data = "rank_deficiency/gaussian.csv",
                         aliased = list("dup"), error = list("In the random-effects term", "'dup'"))

# Nearly collinear but of full rank (kappa of the scaled X about 2e4): fitted as lm() fits it.
d <- base; d$y <- resp$gaussian
m <- lm(y ~ x1 + near4, d)
stopifnot(!anyNA(coef(m)))
ok <- list(formula = "y ~ x1 + near4", family = "gaussian", data = "rank_deficiency/gaussian.csv",
           coef = unname(coef(m)), se = unname(summary(m)$coefficients[, 2]),
           kappa = kappa(scale(model.matrix(m), center = FALSE, scale = sqrt(colSums(model.matrix(m)^2))), exact = TRUE))

ref <- list(generated = format(Sys.time(), "%Y-%m-%d"), r_version = R.version.string, cases = cases, near_ok = ok)
out <- file.path(self_dir, "reference_rank_deficiency.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, null = "null", pretty = TRUE), out)
cat("wrote", out, "\n")
