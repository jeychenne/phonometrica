# =====================================================================
# gen_reference_response_support.R — responses outside the support of
# the binomial, Poisson, negative binomial and beta families.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_response_support.R
#
# Regression test for audit finding A1-F4 (methods-paper audit,
# 2026-12-10; fix batch 5). A numeric binomial response was used as it
# was, whatever its values (0/1/2: log-likelihood +158, converged = false;
# 0/0.5/1: the quasi-binomial fit, converged = true), and Poisson and
# negative binomial responses could be negative (log-likelihood −Inf, or
# −1e30 with converged = true) or fractional (fitted through lgamma), all
# without a message.
#
# The rule now (fit(), every engine: fixed effects, random effects,
# smooths, frequentist and Bayesian):
#   * binomial: 0 or 1 (a text response with two values keeps working);
#     anything else is an error that says proportions and aggregated
#     counts are not supported;
#   * Poisson, negative binomial: non-negative integers (a value within
#     1e-7 of an integer, R's tolerance, is that integer); negative or
#     non-integer values are an error (R refuses negative values and only
#     warns for non-integers: the stricter rule is deliberate);
#   * beta: strictly between 0 and 1 (unchanged; the message is now in the
#     same form).
# Each error names the column, the number of offending rows and the first
# offending value (and its row). R's own reaction (glm, glm.nb, glmmTMB
# beta_family) is recorded in the reference for the record.
#
# Writes test/data/response_support/*.csv and reference_response_support.json.
# =====================================================================

Sys.setenv(LANGUAGE = "en"); invisible(Sys.setlocale("LC_MESSAGES", "C"))
suppressPackageStartupMessages({ library(jsonlite); library(MASS) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "response_support")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}

# How R reacts (first error, or the number of warnings and the first one).
r_reaction <- function(expr) {
    w <- character(0)
    res <- tryCatch(withCallingHandlers(expr, warning = function(c) { w <<- c(w, conditionMessage(c)); invokeRestart("muffleWarning") }),
                    error = function(e) paste("error:", conditionMessage(e)))
    if (is.character(res)) return(res)
    if (length(w)) return(sprintf("fits with %d warning(s), the first: %s", length(w), w[1]))
    "fits without a warning"
}

set.seed(4401)
n <- 300
x <- round(rnorm(n), 4)
g <- rep(sprintf("g%02d", 1:15), length.out = n)
yb <- rbinom(n, 1, plogis(0.2 + 0.8 * x))
yc <- rpois(n, exp(1 + 0.4 * x))
mu <- plogis(-0.5 + 0.6 * x); yt <- rbeta(n, mu * 8, (1 - mu) * 8)

cases <- list()
add <- function(name, family, score, n_bad, first_row, rule, r_expr) {
    d <- write_csv17(data.frame(score = score, x = x, g = g, stringsAsFactors = FALSE), paste0(name, ".csv"))
    first <- trimws(formatC(d$score[first_row], digits = 15, format = "g"))
    cases[[name]] <<- list(data = paste0("response_support/", name, ".csv"), family = family, rule = rule,
                           n_bad = n_bad, first = first, row = first_row, R = r_expr(d))
}
s <- yb; s[c(7, 30, 31)] <- 2
add("bin_012", "binomial", s, 3, 7, "must be 0 or 1", function(d) r_reaction(glm(score ~ x, binomial, d)))
s <- yb; s[seq(5, n, by = 10)] <- 0.5
add("bin_fractions", "binomial", s, 30, 5, "must be 0 or 1", function(d) r_reaction(glm(score ~ x, binomial, d)))
s <- yc; s[c(12, 200)] <- c(-1, -3)
add("pois_negative", "poisson", s, 2, 12, "must be a count", function(d) r_reaction(glm(score ~ x, poisson, d)))
s <- yc; s[c(3, 4, 99)] <- s[c(3, 4, 99)] + 0.5
add("pois_noninteger", "poisson", s, 3, 3, "must be a count", function(d) r_reaction(glm(score ~ x, poisson, d)))
s <- yc; s[c(40)] <- -2
add("negbin_negative", "negbin", s, 1, 40, "must be a count", function(d) r_reaction(glm.nb(score ~ x, d)))
s <- yc + 0.25
add("negbin_noninteger", "negbin", s, n, 1, "must be a count", function(d) r_reaction(glm.nb(score ~ x, d)))
s <- yt; s[c(8, 9)] <- c(0, 1)
add("beta_bounds", "beta", s, 2, 8, "strictly between 0 and 1",
    function(d) r_reaction(glmmTMB::glmmTMB(score ~ x, d, family = glmmTMB::beta_family())))

# Valid responses that must keep working: a two-level text response of a
# binomial model (the same fit as its 0/1 coding), and counts recorded
# within 1e-9 of an integer (taken as that integer, as R does).
d <- write_csv17(data.frame(score = ifelse(yb == 1, "yes", "no"), x = x, g = g, stringsAsFactors = FALSE), "bin_text.csv")
m <- glm(I(score == "yes") ~ x, binomial, d, control = glm.control(epsilon = 1e-14))
valid <- list(bin_text = list(data = "response_support/bin_text.csv", family = "binomial", coef = I(unname(coef(m))),
                              loglik = as.numeric(logLik(m))))
s <- yc + ifelse(yc > 0, c(1e-9, -1e-9), 1e-9)   # never below 0: a negative value is refused
d <- write_csv17(data.frame(score = s, x = x, g = g), "pois_near_integer.csv")
m <- glm(round(score) ~ x, poisson, d, control = glm.control(epsilon = 1e-14))
valid$pois_near_integer <- list(data = "response_support/pois_near_integer.csv", family = "poisson",
                                coef = I(unname(coef(m))), loglik = as.numeric(logLik(m)))

ref <- list(cases = cases, valid = valid,
            formulas = list(fixed = "score ~ x", mixed = "score ~ x + (1|g)", gam = "score ~ s(x, bs=cr, k=5)"),
            meta = list(R_version = R.version$version.string, generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z")))
out <- file.path(self_dir, "reference_response_support.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
