# =====================================================================
# gen_reference_formula_parser.R — formulas that R reads in a way the
# parser used to read differently, against R's terms.formula.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_formula_parser.R
#
# Regression test for audit findings A2-F4 and A3a-F10 (methods-paper
# audit, 2026-12-11). The parser expanded a chain of '*' and ':' as if
# every operator were '*' (x * z:s became the full crossing of x, z and
# s), compared terms as ordered lists (a:b and b:a were two terms, x:x
# was x squared), accepted any integer and ignored it (y ~ 2 + x), did
# not let '+ 1' restore the intercept after '- 1' or '0 +', and accepted
# the response as a predictor of itself. In a random term, numbers other
# than 0 and 1 were ignored, '||' was refused with a message about the
# grouping variable, and parentheses around fixed terms gave a message
# about random effects.
#
# Each case is either a formula R fits (reference: lm(), its rank, its
# residual sum of squares and its fitted values) or one that must be
# refused (reference: fragments the error message must contain). The 17
# formulas are the rows of the audit's check_formula whose verdict was
# not "ok" (f11-f13, f23-f26, f28-f32, f64, f65, f79-f81); the other
# cases are A3a-F10's and the parentheses.
#
# Data: the audit's check_formula table (set.seed(2001), n = 96), with a
# grouping variable g (8 levels) for the random-term cases.
#
# Writes test/data/formula_parser/data.csv and
# reference_formula_parser.json.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "formula_parser")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

set.seed(2001)
n <- 96
d <- data.frame(x = round(rnorm(n), 3), z = round(runif(n, 1, 5), 3),
                a = rep(c("k", "p", "t"), length.out = n), b = rep(c("f", "m"), each = n / 2), c = rep(rep(c("u", "v"), each = 12), 4),
                s = round(rnorm(n), 3), stringsAsFactors = FALSE)
d$y <- round(10 + 2 * d$x - d$z + (d$a == "p") + 2 * (d$b == "m") * (d$a == "t") + (d$c == "v") * d$x + rnorm(n), 4)
d$g <- sprintf("g%d", rep(1:8, length.out = n))
write.table(d, file.path(data_dir, "data.csv"), sep = "\t", quote = FALSE, row.names = FALSE)

fitted_case <- function(phon, rform) {
    m <- lm(as.formula(rform), d)
    stopifnot(!anyNA(coef(m)))
    list(formula = phon, r_formula = rform, ncol = m$rank, rss = sum(residuals(m)^2), fitted = unname(fitted(m)))
}
refused <- function(phon, ...) list(formula = phon, error = as.list(c(...)))

NUM <- "the only numbers allowed in a formula are 0 and 1"
cases <- list(
    # R reads each of these formulas itself (the reference is lm() on the
    # same string).
    f11 = fitted_case("y ~ a + b + a:b + b:a", "y ~ a + b + a:b + b:a"),
    f12 = fitted_case("y ~ x + x:x", "y ~ x + x:x"),
    f13 = fitted_case("y ~ a + a:a", "y ~ a + a:a"),
    f23 = fitted_case("y ~ -1 + x", "y ~ -1 + x"),
    f24 = fitted_case("y ~ x - 1 + 1", "y ~ x - 1 + 1"),
    f25 = fitted_case("y ~ 0 + x + 1", "y ~ 0 + x + 1"),
    f26 = fitted_case("y ~ x - 0", "y ~ x - 0"),
    f28 = refused("y ~ 2 + x", "'2'", NUM),
    f29 = refused("y ~ x + 5", "'5'", NUM),
    f30 = refused("y ~ 10 + x", "'10'", NUM),
    f31 = refused("y ~ 7", "'7'", NUM),
    f32 = refused("y ~ 00 + x", "'00'", NUM),
    f64 = refused("y ~ y", "response 'y' also appears on the right-hand side"),
    f65 = refused("y ~ x + y", "response 'y' also appears on the right-hand side"),
    f79 = fitted_case("y ~ x * z:s", "y ~ x * z:s"),
    f80 = fitted_case("y ~ x:z * s", "y ~ x:z * s"),
    f81 = fitted_case("y ~ x + z + s + x:z*s", "y ~ x + z + s + x:z*s"),
    # More of the same algebra.
    p01 = fitted_case("y ~ 0 + b:a + a:b", "y ~ 0 + b:a + a:b"),   # one term
    p02 = fitted_case("y ~ x*x", "y ~ x*x"),
    p03 = fitted_case("y ~ 1 + x + 0", "y ~ 1 + x + 0"),
    p04 = fitted_case("y ~ a*b*c", "y ~ a*b*c"),
    p05 = fitted_case("y ~ c + a*c:x", "y ~ c + a*c:x"),
    p06 = refused("y ~ x + 1:a", "cannot be part of an interaction"),
    p07 = refused("y ~ x - z", "Removing a term with '-' is not supported"),
    p08 = refused("y ~ log(z)", "Functions such as log() are not supported"),
    p09 = refused("y ~ a/b", "'/' (nesting) is not supported"),
    # Parentheses (A3a-F10, A2-F13 item 3).
    q01 = refused("y ~ (a + b) * c", "Parentheses are only used for random-effects terms"),
    q02 = refused("y ~ (a + b)", "Parentheses are only used for random-effects terms"),
    q03 = refused("y ~ a + (b)", "Parentheses are only used for random-effects terms"),
    q04 = refused("y ~ x + (1 | g) * a", "cannot be part of an interaction"),
    # Random terms (A3a-F10).
    r01 = refused("y ~ x + (2 | g)", "may contain 0, 1 and variable names; found '2'"),
    r02 = refused("y ~ x + (1 + 2 + x | g)", "may contain 0, 1 and variable names; found '2'"),
    r03 = refused("y ~ x + (1 + x || g)", "'||'", "If the slopes are numeric", "(1 | g) + (0 + x | g)", "not suitable for a factor"),
    r04 = refused("y ~ x + (1 x | g)", "separated by '+'"),
    r05 = refused("y ~ x + (1 + y | g)", "response 'y' also appears on the right-hand side")
)

ref <- list(generated = format(Sys.time(), "%Y-%m-%d"), r_version = R.version.string,
            data = "formula_parser/data.csv", cases = cases)
out <- file.path(self_dir, "reference_formula_parser.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, null = "null", pretty = TRUE), out)
cat("wrote", out, "\n")
