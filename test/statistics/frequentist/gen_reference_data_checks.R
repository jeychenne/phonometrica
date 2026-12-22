# =====================================================================
# gen_reference_data_checks.R — missing-value tokens, columns that are
# numeric but for a few cells, reference levels and offsets.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_data_checks.R
#
# Regression test for audit findings A2-F5, A2-F8 and A2-F11
# (methods-paper audit, 2026-12-11):
#   A2-F5  a numeric predictor containing a token the fitting code did not
#          know as missing (Praat's --undefined--, undefined, n/a, inf ...)
#          silently became a factor, the token sometimes its reference
#          level. Now the missing-value tokens are one list shared with
#          the table (empty, NA, nan, NaN, undefined, --undefined--); a
#          non-finite number is an error naming the column and the count
#          of rows; and a column that is categorical only because a few
#          cells (at most 10%) are not numbers is an error listing them,
#          unless a reference level is given for it (then it is a factor).
#   A2-F8  reference_levels entries that matched no variable or no level
#          were ignored; now an error.
#   A2-F11 an offset-only model lost its offset in the stored formula,
#          and a text column was accepted as offset until a Boost error.
#
# Data: the audit's check_data tables (set.seed(2003), n = 84), plus a
# factor with numeric labels and one text label. References: lm() on the
# table read as documented (na.omit for the missing tokens, factor() for
# the categorical columns, levels in byte order), or the fragments the
# error must contain.
#
# Writes test/data/data_checks/<case>.csv and reference_data_checks.json.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "data_checks")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

set.seed(2003)
n <- 84
x <- round(rnorm(n), 3)
mk <- function(g, eff = NULL) { g <- as.character(g); u <- unique(g[!is.na(g)]); if (is.null(eff)) eff <- setNames(seq_along(u), u)
  round(3 + 1.5 * x + ifelse(is.na(g), 0, eff[g]) + rnorm(n, 0, 0.7), 4) }
Cs <- function(v) factor(v, levels = sort(unique(v), method = "radix"))     # byte (C-locale) order

write_case <- function(name, d) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) ifelse(is.na(v), "", trimws(formatC(v, digits = 17, format = "g"))) else ifelse(is.na(v), "", v))
    write.table(d, file.path(data_dir, paste0(name, ".csv")), sep = "\t", quote = FALSE, row.names = FALSE)
    paste0("data_checks/", name, ".csv")
}
cases <- list()
fitted_case <- function(name, d, formula, rfit, refs = NULL, family = "gaussian") {
    cf <- coef(summary(rfit))
    cases[[name]] <<- list(data = write_case(name, d), formula = formula, family = family, refs = refs,
                           nobs = nobs(rfit), coef = as.list(unname(cf[, 1])), se = as.list(unname(cf[, 2])))
}
error_case <- function(name, d, formula, fragments, refs = NULL) {
    cases[[name]] <<- list(data = write_case(name, d), formula = formula, family = "gaussian", refs = refs,
                           error = as.list(fragments))
}

# ── Missing-value tokens and non-finite numbers in x and in y ────────
lev7 <- c("b", "A", "a", "B", "é", "Z", "z")
g <- rep(c("k", "p", "t"), length.out = n)
yg <- mk(g)
for (tok in c("NA", "nan", "NaN", "undefined", "--undefined--", "na", "N/A", "NAN", "?", "-", "null", "inf", "-inf", "Inf", "1e999")) {
    # The tag names a file: tags must not differ only by case, or the files overwrite each other on macOS and Windows.
    tag <- switch(tok, "?" = "qmark", "-" = "dash", "na" = "na_lower", "NaN" = "nan_mixed", "NAN" = "nan_upper", "Inf" = "inf_capital",
                  gsub("[^A-Za-z0-9]", "_", tok))
    missing <- tok %in% c("NA", "nan", "NaN", "undefined", "--undefined--")
    nonfinite <- tok %in% c("inf", "-inf", "Inf", "1e999", "NAN")
    dd <- data.frame(y = yg, x = formatC(x, digits = 17, format = "g"), g, stringsAsFactors = FALSE); dd$x[c(4, 30)] <- tok
    if (missing) {
        dr <- dd; dr$x <- suppressWarnings(as.numeric(dr$x))
        fitted_case(paste0("M2_x_", tag), dd, "y ~ x + g", lm(y ~ x + Cs(g), na.omit(dr)))
    } else if (nonfinite) {
        error_case(paste0("M2_x_", tag), dd, "y ~ x + g", c("Column 'x'", "non-finite value", paste0("'", tok, "' (2 rows)"), "in 2 of the rows"))
    } else {
        error_case(paste0("M2_x_", tag), dd, "y ~ x + g", c("Column 'x'", "would be treated as categorical", paste0("'", tok, "' (2 rows)"), "reference level"))
    }
    dd <- data.frame(y = formatC(yg, digits = 17, format = "g"), x, g, stringsAsFactors = FALSE); dd$y[c(4, 30)] <- tok
    if (missing) {
        dr <- dd; dr$y <- suppressWarnings(as.numeric(dr$y))
        fitted_case(paste0("M3_y_", tag), dd, "y ~ x + g", lm(y ~ x + Cs(g), na.omit(dr)))
    } else if (nonfinite) {
        error_case(paste0("M3_y_", tag), dd, "y ~ x + g", c("Column 'y' (the response)", "non-finite value", paste0("'", tok, "' (2 rows)")))
    } else {
        error_case(paste0("M3_y_", tag), dd, "y ~ x + g", c("Column 'y' (the response)", "would be treated as categorical", paste0("'", tok, "' (2 rows)")))
    }
}
# A predictor with 6 distinct values: before the fix the token became a level.
x6 <- rep(1:6, length.out = n)
y6 <- round(3 + 0.8 * x6 + rnorm(n, 0, 0.7), 4)
for (tok in c("undefined", "--undefined--", "inf", "n/a")) {
    tag <- gsub("[^A-Za-z0-9]", "_", tok)
    dd <- data.frame(y = y6, x = as.character(x6), stringsAsFactors = FALSE); dd$x[c(4, 30)] <- tok
    if (tok %in% c("undefined", "--undefined--")) {
        dr <- dd; dr$x <- suppressWarnings(as.numeric(dr$x))
        fitted_case(paste0("M2b_", tag), dd, "y ~ x", lm(y ~ x, na.omit(dr)))
    } else if (tok == "inf") {
        error_case(paste0("M2b_", tag), dd, "y ~ x", c("Column 'x'", "non-finite value"))
    } else {
        error_case(paste0("M2b_", tag), dd, "y ~ x", c("Column 'x'", "would be treated as categorical", "'n/a' (2 rows)"))
    }
}
dd <- data.frame(y = yg, x = sub(".", ",", formatC(x, digits = 6, format = "g"), fixed = TRUE), g, stringsAsFactors = FALSE)
error_case("M4_decimal_comma", dd, "y ~ x + g", c("Column 'x'", "decimal comma"))

# ── Categorical columns with numeric-looking labels ──────────────────
gm <- rep(c("1", "2", "10", "x"), length.out = n); d <- data.frame(y = mk(gm), x, g = gm, stringsAsFactors = FALSE)
fitted_case("L4_mixed_codes", d, "y ~ x + g", lm(y ~ x + Cs(g), d))      # 25% text: a factor, as before
gn <- as.character(rep(1:20, length.out = n)); gn[7] <- "x"
d <- data.frame(y = mk(gn), x, g = gn, stringsAsFactors = FALSE)
error_case("N1_numeric_labels", d, "y ~ x + g", c("Column 'g'", "1 of its 84 non-missing cells are not numbers", "'x' (1 row)", "reference level"))
fitted_case("N1_numeric_labels_ref", d, "y ~ x + g", lm(y ~ x + relevel(Cs(g), "1"), d), refs = list(g = "1"))

# ── Reference levels ────────────────────────────────────────────────
g7 <- rep(lev7, length.out = n); d <- data.frame(y = mk(g7), x, g = g7, stringsAsFactors = FALSE)
fitted_case("L1_ref", d, "y ~ x + g", lm(y ~ x + relevel(Cs(g), "é"), d), refs = list(g = "é"))
error_case("L1_ref_missing", d, "y ~ x + g", c("reference_levels", "'nosuch' is not a level of 'g'", "A, B, Z, a, b, z, é"), refs = list(g = "nosuch"))
error_case("L1_ref_badvar", d, "y ~ x + g", c("reference_levels", "'nosuch' is not a variable of the formula"), refs = list(nosuch = "a"))
error_case("L1_ref_numeric", d, "y ~ x + g", c("reference_levels", "'x' is numeric"), refs = list(x = "1"))
xm <- x; xm[g == "t"][1:20] <- NA; g2 <- g; g2[which(is.na(xm))[1:5]] <- "q"
d <- data.frame(y = mk(g), x = xm, g = g2, stringsAsFactors = FALSE)
error_case("L6_ref_lost", d, "y ~ x + g", c("reference_levels", "'q' is not a level of 'g'", "only in rows that are left out"), refs = list(g = "q"))

# ── Offsets ─────────────────────────────────────────────────────────
o <- round(runif(n, 0.5, 3), 3)
d <- data.frame(y = round(mk(g) + o, 4), x, g, o, stringsAsFactors = FALSE)
fitted_case("O3_offset_only", d, "y ~ offset(o)", lm(y ~ 1 + offset(o), d))
cases$O3_offset_only$stored_formula <- "y ~ 1 + offset(o)"
error_case("O4_text_offset", d, "y ~ x + offset(g)", c("offset 'g' must be a numeric column"))

ref <- list(generated = format(Sys.time(), "%Y-%m-%d"), r_version = R.version.string, cases = cases)
out <- file.path(self_dir, "reference_data_checks.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, null = "null", pretty = TRUE), out)
cat("wrote", out, "\n")
