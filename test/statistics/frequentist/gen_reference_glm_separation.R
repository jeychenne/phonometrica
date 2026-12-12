# =====================================================================
# gen_reference_glm_separation.R — separated data and constant responses
# in binomial, Poisson and negative binomial models.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_glm_separation.R
#
# Regression test for audit finding A2-F7 (methods-paper audit,
# 2026-12-11). With complete or quasi-complete separation the
# maximum-likelihood estimate does not exist (Albert & Anderson 1984):
# some coefficients go to ±∞ while the likelihood increases towards a
# finite supremum; the same holds for a count model where every response
# of a level is 0. Phonometrica returned these fits with an empty
# `warning` (binomial and Poisson flagged as not converged after 200
# iterations; the negative binomial reported as converged with a
# coefficient of −28.9), and a constant response was fitted with an
# intercept of ±35 and no message.
#
# Expected now: a warning that says the data are separated and names
# the coefficients that cannot be estimated; the other coefficients are
# those of the fit without the separated rows (their limit), which is
# the reference here (R's glm / MASS::glm.nb on the remaining rows, the
# separated term then absent). A constant response is an error. A data
# set that is only nearly separated (one misclassified point, the MLE
# exists) has no warning and R's estimates.
#
# Data: the audit's check_separation (set.seed(2009), n = 240).
# Writes test/data/glm_separation/*.csv and reference_glm_separation.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(MASS) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "glm_separation")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}

# ── The audit's data (check_separation.R), unchanged ────────────────
set.seed(2009)
n <- 240; x <- round(rnorm(n), 3); g <- rep(c("k", "p", "t"), length.out = n); h <- rep(c("f", "m"), each = n / 2)
yb <- rbinom(n, 1, plogis(0.3 + 0.8 * x))
K <- list()
add <- function(name, fam, d, f, ...) K[[name]] <<- c(list(family = fam, d = d, formula = f), list(...))
add("bin_complete", "binomial", data.frame(y = as.numeric(x > 0), x), "y ~ x",
    sep = c("Intercept", "x"), all = TRUE)
xq <- x; xq[1:6] <- 0
add("bin_quasi", "binomial", data.frame(y = c(0, 1, 0, 1, 0, 1, as.numeric(xq[-(1:6)] > 0)), x = xq), "y ~ x",
    sep = "x", keep = "Intercept", rows = function(d) d$x == 0, rf = y ~ 1)
y3 <- yb; y3[g == "t"] <- 1
add("bin_level", "binomial", data.frame(y = y3, x, g, stringsAsFactors = FALSE), "y ~ x + g",
    sep = "g[t]", keep = c("Intercept", "x", "g[p]"), rows = function(d) d$g != "t", rf = y ~ x + g)
y4 <- yb; y4[g == "t" & h == "m"] <- 0
add("bin_cell", "binomial", data.frame(y = y4, x, g, h, stringsAsFactors = FALSE), "y ~ x + g * h",
    sep = "g[t]:h[m]", keep = c("Intercept", "x", "g[p]", "g[t]", "h[m]", "g[p]:h[m]"),
    rows = function(d) !(d$g == "t" & d$h == "m"), rf = y ~ x + g + h + g:h)
add("bin_all_one", "binomial", data.frame(y = 1, x), "y ~ x", error = "is constant")
add("bin_all_zero_int", "binomial", data.frame(y = 0, x), "y ~ 1", error = "is constant")
y9 <- as.numeric(x > 0); y9[which.max(x)] <- 0
add("bin_one_miss", "binomial", data.frame(y = y9, x), "y ~ x", keep = c("Intercept", "x"),
    rows = function(d) rep(TRUE, nrow(d)), rf = y ~ x, nowarn = TRUE)
yp <- rpois(n, exp(0.5 + 0.4 * x)); yp5 <- yp; yp5[g == "t"] <- 0
add("pois_zero_level", "poisson", data.frame(y = yp5, x, g, stringsAsFactors = FALSE), "y ~ x + g",
    sep = "g[t]", keep = c("Intercept", "x", "g[p]"), rows = function(d) d$g != "t", rf = y ~ x + g)
add("pois_all_zero", "poisson", data.frame(y = 0, x), "y ~ x", error = "is 0 in every one")
ynb <- rnbinom(n, size = 1.5, mu = exp(1 + 0.4 * x)); ynb[g == "t"] <- 0
add("negbin_zero_level", "negbin", data.frame(y = ynb, x, g, stringsAsFactors = FALSE), "y ~ x + g",
    sep = "g[t]", keep = c("Intercept", "x", "g[p]"), rows = function(d) d$g != "t", rf = y ~ x + g)
# Added after the audit's draws.
add("negbin_all_zero", "negbin", data.frame(y = 0, x), "y ~ x", error = "is 0 in every one")

phon_name <- function(nm) {
    nm <- sub("^\\(Intercept\\)$", "Intercept", nm)
    nm <- gsub("\\bg([kpt])\\b", "g[\\1]", nm, perl = TRUE)
    gsub("\\bh([fm])\\b", "h[\\1]", nm, perl = TRUE)
}

ref <- list()
for (nm in names(K)) {
    k <- K[[nm]]
    d <- write_csv17(k$d, paste0(nm, ".csv"))
    r <- list(family = k$family, formula = k$formula, data = paste0("glm_separation/", nm, ".csv"))
    if (!is.null(k$error)) r$error <- k$error
    if (!is.null(k$sep)) r$separated <- I(k$sep)
    r$all <- isTRUE(k$all)
    r$nowarn <- isTRUE(k$nowarn)
    if (!is.null(k$keep)) {
        dd <- d[k$rows(d), , drop = FALSE]
        fr <- withCallingHandlers(switch(k$family,
                     binomial = glm(k$rf, binomial, dd, control = glm.control(epsilon = 1e-10, maxit = 100)),
                     poisson = glm(k$rf, poisson, dd, control = glm.control(epsilon = 1e-10, maxit = 100)),
                     negbin = glm.nb(k$rf, dd, control = glm.control(epsilon = 1e-12, maxit = 100))),
                                 warning = function(w) stop(nm, ": the reference fit warns: ", conditionMessage(w)))
        s <- coef(summary(fr))
        # Standard errors from the weights at R's final estimate (summary.glm uses those of
        # the previous iterate, accurate only to about the convergence tolerance).
        X <- model.matrix(fr)[, !is.na(coef(fr)), drop = FALSE]; mu <- fitted(fr)
        w <- switch(k$family, binomial = mu * (1 - mu), poisson = mu, negbin = mu / (1 + mu / fr$theta))
        s[, 2] <- sqrt(diag(solve(crossprod(X * sqrt(w)))))
        names_r <- phon_name(rownames(s))
        stopifnot(setequal(names_r, k$keep))
        r$keep <- I(names_r)
        r$coef <- I(unname(s[, 1])); r$se <- I(unname(s[, 2]))
        if (k$family == "negbin") r$theta <- fr$theta
    }
    ref[[nm]] <- r
}

out <- file.path(self_dir, "reference_glm_separation.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
