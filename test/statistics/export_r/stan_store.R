# =====================================================================
# stan_store.R -- the stored Stan results of the "Export to R" self-test.
#
# Sourced by check_export_bayes.R and test_stan_store.R. Needs jsonlite
# only (rstan is used by the caller, to sample).
#
# An entry, stan_store/<export>/<model>.json, holds the summaries of one
# Stan run on one exported model, and the key that says when they are
# still valid:
#   program   MD5 of model.stan without its comments and blank lines (the
#             comments hold the date and the formula, and Stan ignores them);
#   data      the fingerprint of data.json (see below);
#   sampler   chains, warmup and sampling iterations, adapt_delta, maximum
#             tree depth, seed;
#   script    only for the exports without the comparison, whose run tests
#             the output of fit_bayes.R: MD5 of that script without comments.
# The versions of R, rstan and Stan are recorded, and are not in the key.
#
# Fingerprint of the data. The last digits of data.json depend on the
# compiler and on the processor (bases of smooths, scales of the priors), so
# the file is not hashed: scalars and short arrays (up to 12 values) are
# stored in full, and a longer array as its dimensions, sum, sum of squares
# and three projections on fixed random weights. The columns of a matrix are
# divided by their root mean squares before the projections, and a projection
# of the logarithms of these is stored too: a change in a column of small
# numbers is then seen next to a column of large ones. Two fingerprints are
# equal within a relative tolerance of 1e-9.
# =====================================================================

FP_TOL <- 1e-9
FP_FULL <- 12L     # arrays of up to this many values are stored in full

md5_text <- function(text) {
    f <- tempfile()
    on.exit(unlink(f))
    writeBin(charToRaw(enc2utf8(text)), f)
    unname(tools::md5sum(f))
}

read_text <- function(file) paste(readLines(file, encoding = "UTF-8", warn = FALSE), collapse = "\n")

# The same text as the key of the compiled programs in fit_bayes.R.
program_hash <- function(file) {
    lines <- strsplit(gsub("[ \t]*//[^\n]*", "", read_text(file)), "\n", fixed = TRUE)[[1]]
    md5_text(paste(lines[grepl("[^ \t]", lines)], collapse = "\n"))
}

script_hash <- function(file) {
    lines <- strsplit(read_text(file), "\n", fixed = TRUE)[[1]]
    md5_text(paste(lines[!grepl("^[ \t]*(#|$)", lines)], collapse = "\n"))
}

# Weights in [-1.5, -0.5] and [0.5, 1.5], the same on every machine: none is near 0.
fp_weights <- function(n, r) {
    old <- if (exists(".Random.seed", globalenv())) get(".Random.seed", globalenv())
    on.exit(if (is.null(old)) rm(".Random.seed", envir = globalenv()) else assign(".Random.seed", old, globalenv()))
    set.seed(r, kind = "Mersenne-Twister", normal.kind = "Inversion", sample.kind = "Rejection")
    u <- runif(n, -1, 1)
    u + 0.5 * sign(u)
}

fingerprint_array <- function(x, dim) {
    if (length(x) <= FP_FULL) return(list(dim = dim, values = x))
    m <- matrix(x, dim[1])   # a vector is a matrix with one column
    rms <- sqrt(colMeans(m^2))
    rms <- pmax(rms, 1e-9 * max(rms))   # columns of rounding errors only
    rms[rms == 0] <- 1
    z <- as.vector(sweep(m, 2, rms, "/"))
    list(dim = dim, sum = sum(x), sum_sq = sum(x^2), log_rms = sum(fp_weights(ncol(m), 1) * log(rms)),
         proj = vapply(1:3, function(r) sum(fp_weights(length(z), 1 + r) * z), 0))
}

# `file`: a data.json. Its matrices are arrays of rows.
fingerprint <- function(file) {
    j <- jsonlite::fromJSON(file, simplifyVector = FALSE)
    out <- lapply(j, function(x) {
        if (!is.list(x)) return(list(dim = integer(0), values = as.numeric(x)))
        v <- as.numeric(unlist(x))
        if (length(x) > 0 && is.list(x[[1]])) {
            m <- matrix(v, nrow = length(x), byrow = TRUE)
            fingerprint_array(as.vector(m), dim(m))
        } else fingerprint_array(v, length(v))
    })
    out[order(names(out), method = "radix")]
}

# The parts of the fingerprints `x` and `y` of one array, compared: for each part, the largest
# difference divided by the tolerance (above 1: the part differs), or a text if the arrays do
# not have the same form.
compare_arrays <- function(x, y) {
    if (is.null(x)) return("not in the entry")
    if (is.null(y)) return("no longer in the data")
    size <- function(a) if (length(a$dim) == 0) "a number" else paste(a$dim, collapse = " x ")
    if (length(x$dim) != length(y$dim) || !all(x$dim == y$dim))
        return(sprintf("dimensions: %s in the entry, %s now", size(x), size(y)))
    if (!setequal(names(x), names(y)) || length(x$values) != length(y$values)) return("other parts")
    excess <- function(u, v, scale) {
        r <- abs(u - v) / (FP_TOL * scale)
        r[u == v] <- 0   # also when the scale is 0
        max(r)
    }
    if (!is.null(x$values))
        return(c(values = if (length(x$values) == 0) 0 else
            excess(x$values, y$values, pmax(abs(x$values), abs(y$values), 1e-6 * max(abs(x$values), 0)))))
    n <- prod(x$dim)
    c(sum = excess(x$sum, y$sum, sqrt(n * x$sum_sq)), sum_sq = excess(x$sum_sq, y$sum_sq, x$sum_sq),
      log_rms = excess(x$log_rms, y$log_rms, max(1, abs(x$log_rms))), proj = excess(x$proj, y$proj, sqrt(n)))
}

# The arrays that differ between two fingerprints, `a` that of the entry, "" if none. With
# `details`, the parts that differ are given for each, with the size of the difference relative to
# the tolerance, and those that do not. The parts tell the kinds of change apart: with sum_sq and
# log_rms equal, the columns have the same sizes, as when signs change or rows are exchanged (sum
# is also equal if the columns concerned are centered); with every part a few times the tolerance,
# rounding is more likely than a change of the model.
fingerprint_diff <- function(a, b, details = FALSE) {
    out <- character(0)
    for (name in sort(union(names(a), names(b)), method = "radix")) {
        r <- compare_arrays(a[[name]], b[[name]])
        if (is.character(r)) {
            out <- c(out, if (details) sprintf("%s (%s)", name, r) else name)
            next
        }
        bad <- is.na(r) | r > 1
        if (!any(bad)) next
        if (details) {
            text <- paste(sprintf("%s off by %.2g times the tolerance", names(r)[bad], r[bad]), collapse = ", ")
            if (!all(bad)) text <- paste0(text, "; ", paste(names(r)[!bad], collapse = ", "), " equal")
            name <- sprintf("%s (%s)", name, text)
        }
        out <- c(out, name)
    }
    paste(out, collapse = ", ")
}

# The sampler settings of the models `ids` of an export, from the "Settings" of its script
# and the environment (which overrides them, as in the script). `iter`: sampling iterations.
sampler_settings <- function(script, ids, iter) {
    text <- read_text(script)
    setting <- function(name) {
        env <- Sys.getenv(paste0("PHON_STAN_", toupper(name)))
        if (nzchar(env)) return(as.numeric(env))
        m <- regmatches(text, regexec(paste0("\\.setting\\(\"", name, "\", ([0-9.]+)L?\\)"), text))[[1]]
        if (length(m) != 2) stop("no setting \"", name, "\" in ", script)
        as.numeric(m[2])
    }
    base <- list(adapt_delta = setting("adapt_delta"), chains = setting("chains"), iter = iter,
                 max_treedepth = 10,   # Stan's default: the script does not set it
                 seed = setting("seed"), warmup = setting("warmup"))
    lapply(setNames(ids, ids), function(id) modifyList(base, list(seed = base$seed + as.numeric(sub("^m", "", id)))))
}

# The current key of model `id` of the export in `dir`.
store_key <- function(dir, id, sampler, with_script = FALSE) {
    key <- list(data = fingerprint(file.path(dir, "stan", id, "data.json")),
                program = program_hash(file.path(dir, "stan", id, "model.stan")), sampler = sampler)
    if (with_script) key$script <- script_hash(file.path(dir, "fit_bayes.R"))
    key
}

# The reason why an entry no longer holds, "" if it does.
stale_reason <- function(entry, key) {
    why <- character(0)
    if (!identical(entry$key$program, key$program)) why <- c(why, "program changed")
    d <- fingerprint_diff(entry$key$data, key$data, details = TRUE)
    if (nzchar(d)) why <- c(why, paste("data changed:", d))
    s <- names(key$sampler)
    s <- s[!vapply(s, function(n) isTRUE(entry$key$sampler[[n]] == key$sampler[[n]]), NA)]
    if (length(s) > 0) why <- c(why, paste("sampler settings changed:", paste(s, collapse = ", ")))
    if (!identical(entry$key$script, key$script)) why <- c(why, "script changed")
    paste(why, collapse = "; ")
}

# ── Files ────────────────────────────────────────────────────────────

# The layout is fixed, so that the changes of an entry are readable in git: keys in sorted
# order, one array of the data per line, and for each parameter (in the order of the model)
# one line for its diagnostics, one for its Monte Carlo errors and one for its summaries.
json_string <- function(x) {
    x <- gsub("\"", "\\\"", gsub("\\", "\\\\", enc2utf8(x), fixed = TRUE), fixed = TRUE)
    paste0("\"", x, "\"")
}
json_number <- function(x, digits) {
    out <- sprintf(paste0("%.", digits, "g"), x)
    out[!is.finite(x)] <- "null"
    out
}
# One line: a list of scalars, strings and numeric vectors; `digits` per name, or one for all.
json_line <- function(x, digits = 8) {
    x <- x[order(names(x), method = "radix")]
    v <- vapply(x, function(e) {
        e_txt <- if (is.character(e)) json_string(e) else json_number(e, digits)
        # The dimensions and the values of an array stay arrays, whatever their length.
        if (length(e) == 1 && !isTRUE(attr(e, "array"))) e_txt else paste0("[", paste(e_txt, collapse = ", "), "]")
    }, "")
    paste0("{", paste0(json_string(names(x)), ": ", v, collapse = ", "), "}")
}

write_entry <- function(file, entry) {
    as_array <- function(x) lapply(x, function(a) {
        for (n in intersect(names(a), c("dim", "proj", "values"))) attr(a[[n]], "array") <- TRUE
        a
    })
    data <- as_array(entry$key$data)
    lines <- c("{", paste0("  \"date\": ", json_string(entry$date), ","))
    if (!is.null(entry$diagnostics))
        lines <- c(lines, paste0("  \"diagnostics\": ", json_line(entry$diagnostics, 5), ","))
    lines <- c(lines, paste0("  \"export\": ", json_string(entry$export), ","), "  \"key\": {", "    \"data\": {",
               paste0("      ", json_string(names(data)), ": ", vapply(data, json_line, "", digits = 13),
                      c(rep(",", length(data) - 1), "")),
               "    },", paste0("    \"program\": ", json_string(entry$key$program), ","),
               paste0("    \"sampler\": ", json_line(entry$key$sampler, 12), if (!is.null(entry$key$script)) ","),
               if (!is.null(entry$key$script)) paste0("    \"script\": ", json_string(entry$key$script)),
               "  },", paste0("  \"model\": ", json_string(entry$model), ","))
    if (!is.null(entry$parameters)) {
        p <- entry$parameters
        block <- vapply(seq_along(p), function(i) {
            q <- p[[i]]
            paste0("    {\"diagnostics\": ", json_line(q$diagnostics, 5), ",\n     \"mcse\": ", json_line(q$mcse, 4),
                   ",\n     \"parameter\": ", json_string(q$parameter), ", \"stan\": ", json_string(q$stan),
                   ",\n     \"summary\": ", json_line(q$summary, 9), "}", if (i < length(p)) ",")
        }, "")
        lines <- c(lines, "  \"parameters\": [", block, "  ],")
    }
    lines <- c(lines, paste0("  \"versions\": ", json_line(entry$versions)), "}")
    dir.create(dirname(file), recursive = TRUE, showWarnings = FALSE)
    con <- file(file, "wb")
    on.exit(close(con))
    writeLines(enc2utf8(lines), con, useBytes = TRUE)
}

# An entry as written by write_entry(), NULL if the file does not exist.
read_entry <- function(file) {
    if (!file.exists(file)) return(NULL)
    e <- jsonlite::fromJSON(file, simplifyVector = FALSE)
    num <- function(x) if (is.null(x)) NA_real_ else as.numeric(x)
    flat <- function(x) vapply(x, num, 0)
    e$key$data <- lapply(e$key$data, function(a) lapply(a, flat))
    e$key$sampler <- lapply(e$key$sampler, num)
    e$diagnostics <- lapply(e$diagnostics, num)
    e$parameters <- lapply(e$parameters, function(p) {
        for (n in c("diagnostics", "mcse", "summary")) p[[n]] <- flat(p[[n]])
        p
    })
    e
}

QUANTILES <- c(q2.5 = "lower", q5 = "q5", q25 = "q25", q50 = "median", q75 = "q75", q95 = "q95", q97.5 = "upper")

# The entry of model `id` from the rows of bayesian_comparison.csv.
entry_from_csv <- function(tag, id, key, cmp, versions) {
    x <- cmp[cmp$model == id, ]
    row <- function(i) {
        pick <- function(prefix) {
            v <- c(x[[paste0(prefix, "mean")]][i], x[[paste0(prefix, "sd")]][i],
                   vapply(QUANTILES, function(q) x[[paste0(prefix, q)]][i], 0))
            setNames(v, c("mean", "sd", names(QUANTILES)))
        }
        list(parameter = x$parameter[i], stan = x$stan[i],
             diagnostics = c(ess_bulk = x$ess_bulk[i], ess_tail = x$ess_tail[i], rhat = x$rhat[i]),
             mcse = pick("mcse_"), summary = pick("stan_"))
    }
    list(export = tag, model = id, key = key, date = format(Sys.Date()), versions = versions,
         diagnostics = list(divergences = x$divergences[1], max_rhat = max(x$rhat),
                            max_treedepth_hits = x$max_treedepth[1], min_ess_bulk = min(x$ess_bulk),
                            min_ess_tail = min(x$ess_tail)),
         parameters = lapply(seq_len(nrow(x)), row))
}

# The comparison table of one model, with the columns of bayesian_comparison.csv that the
# checks use: Phonometrica's summaries (the rows `est` of bayesian_estimates.csv) against the
# entry. NULL if the entry does not have every parameter.
table_from_entry <- function(entry, est) {
    i <- match(est$stan, vapply(entry$parameters, `[[`, "", "stan"))
    if (anyNA(i)) return(NULL)
    p <- entry$parameters[i]
    s <- function(part, name) vapply(p, function(q) q[[part]][[name]], 0)
    out <- data.frame(model = entry$model, parameter = est$parameter, stan = est$stan)
    phon <- c(mean = "mean", sd = "sd", median = "median", lower = "lower", upper = "upper")
    key <- c(mean = "mean", sd = "sd", median = "q50", lower = "q2.5", upper = "q97.5")
    for (n in names(phon)) {
        out[[paste0("phon_", n)]] <- est[[phon[[n]]]]
        out[[paste0("stan_", n)]] <- s("summary", key[[n]])
        out[[paste0("mcse_", n)]] <- s("mcse", key[[n]])
    }
    out$d <- (out$phon_mean - out$stan_mean) / out$stan_sd
    out$r <- out$phon_sd / out$stan_sd
    out$u <- out$mcse_mean / out$stan_sd
    for (n in c("rhat", "ess_bulk", "ess_tail")) out[[n]] <- s("diagnostics", n)
    out$divergences <- entry$diagnostics$divergences
    out$max_treedepth <- entry$diagnostics$max_treedepth_hits
    out$n_trans <- entry$key$sampler$chains * entry$key$sampler$iter
    out
}
