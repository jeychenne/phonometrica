# =====================================================================
# gen_reference_inla_gitbook.R — references of test_inla_gitbook.phon:
# models from Gómez-Rubio (2020), "Bayesian Inference with INLA", with the
# data of test/data/inla_gitbook (written by gen_data_inla_gitbook.R).
#
#   Rscript --vanilla gen_reference_inla_gitbook.R [model...]
#
# About 8 minutes for all the models, 4 processes at a time (GITBOOK_CORES).
# With names of models, only these are replaced in the JSON file. No part of
# Phonometrica is used, nor R-INLA, which is less accurate on some of these
# models. Three methods, according to the model ("method" in the JSON file):
#
#   exact       Gaussian models. Given the SDs, the coefficients and the random
#               effects are normal. The SDs are integrated on a grid of their
#               logarithms (1 or 2 SDs) or by importance sampling (3 or 4).
#   quadrature  Poisson models with at most one random intercept: its effects
#               are integrated by adaptive Gauss-Hermite quadrature, the
#               coefficients and the SD by importance sampling.
#   stan        Poisson models with two random terms, or two correlated effects.
#
# LOO-IC is exact: for the Gaussian models from the leave-one-out density
# given the SDs, for the quadrature models from the marginal likelihoods with
# and without each observation.
#
# Priors: normal(0, b0) for the intercept, normal(0, b) for the other
# coefficients, PC(u, 0.01), i.e. exponential with the rate -log(0.01) / u, or
# half-normal(u), for the SDs of the random effects (sd) and the residual (res).
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(parallel); library(Matrix) })
here <- dirname(normalizePath(sub("--file=", "", grep("--file=", commandArgs(), value = TRUE)[1])))
data_dir <- file.path(here, "..", "..", "data", "inla_gitbook")
json_file <- file.path(here, "reference_inla_gitbook.json")
cores <- as.integer(Sys.getenv("GITBOOK_CORES", "4"))

B <- 31.6227766016838    # SD of the coefficients in R-INLA (precision 0.001)
spec <- function(data, family, response, fixed, random = "", sd = NULL, res = NULL, b0 = 1000, b = B)
    list(data = data, family = family, response = response, fixed = fixed, random = random, sd = sd, res = res, b0 = b0, b = b)
pc <- function(u) list(type = "pc", u = u)
hn <- function(u) list(type = "half_normal", u = u)
models <- list(
    cement       = spec("cement", "gaussian", "y", "x1 + x2 + x3 + x4", res = pc(45)),
    cement_a     = spec("cement", "gaussian", "y", "0 + five + a1 + a2 + a3 + a4", res = pc(45)),
    airp_month   = spec("airp", "gaussian", "logairp", "0 + year", "month", pc(1), pc(1)),
    penicillin   = spec("penicillin", "gaussian", "yield", "treat", "blend", pc(15), pc(15)),
    eggs         = spec("eggs", "gaussian", "Fat", "1", "Lab Lab:Technician Lab:Technician:Sample", pc(0.5), pc(0.5)),
    sleep_int    = spec("sleep", "gaussian", "Reaction", "Days", "Subject", pc(0.2), pc(0.2)),
    sleep_slope  = spec("sleep", "gaussian", "Reaction", "1", "Days|Subject", pc(0.2), pc(0.2)),
    abrasion     = spec("abrasion", "gaussian", "wear", "0 + material", "position run", pc(50), pc(50), b = 1000),
    boston       = spec("boston", "gaussian", "logCMEDV", "CRIM + ZN + INDUS + CHAS + NOX2 + RM2 + AGE + logDIS + logRAD + TAX + PTRATIO + B + logLSTAT", res = pc(1)),
    lidar_poly   = spec("lidar", "gaussian", "logratio", "range + range2 + range3", res = pc(1)),
    lidar_ns     = spec("lidar", "gaussian", "logratio", paste(sprintf("n%02d", 1:10), collapse = " + "), res = pc(1)),
    lidar_bs     = spec("lidar", "gaussian", "logratio", paste(sprintf("b%02d", 1:34), collapse = " + "), res = pc(1)),
    prothro      = spec("prothro", "gaussian", "logpro", "time + treat", "id", pc(1), pc(1)),
    height       = spec("fdgs", "gaussian", "hgt", "age + sex", res = pc(100)),
    weight       = spec("fdgs", "gaussian", "wgt", "age + sex", res = pc(100)),
    height_wgt   = spec("fdgs", "gaussian", "hgt", "age + sex + wgt", res = pc(100)),
    nhanes       = spec("nhanes2", "gaussian", "chl", "bmi + age", res = pc(150)),
    geyser_short = spec("geyser", "gaussian", "short", "1", res = pc(3)),
    geyser_long  = spec("geyser", "gaussian", "long", "1", res = pc(3)),
    geyser       = spec("geyser", "gaussian", "duration", "1", res = pc(3)),
    sids_fixed   = spec("sids", "poisson", "SID74", "NWPROP74 + offset(logE)"),
    sids_over    = spec("sids", "poisson", "SID74", "NWPROP74 + offset(logE)", "ID", pc(1)),
    sids_iid     = spec("sids", "poisson", "SID74", "1 + offset(logE)", "ID", pc(1)),
    sids_iid_hn  = spec("sids", "poisson", "SID74", "1 + offset(logE)", "ID", hn(1)),
    bei_fixed    = spec("bei", "poisson", "Ntrees", "elev + grad"),
    bei_iid      = spec("bei", "poisson", "Ntrees", "elev + grad", "ID", pc(3)),
    vet_exp      = spec("veteran", "poisson", "status", "1 + offset(logt)"),
    vet_cox      = spec("veteran_cox", "poisson", "status", "celltype + trt + offset(logt)", "interval", pc(1)),
    sids_2d      = spec("sids2", "poisson", "SID", "0 + PERIOD + offset(logE)", "0+PERIOD|ID", hn(1)),
    brain        = spec("brain", "poisson", "Observed", "1 + offset(logE)", "county year", pc(1)))

# --- Data, design and priors ------------------------------------------

setup <- function(name) {
    m <- models[[name]]
    d <- read.delim(file.path(data_dir, paste0(m$data, ".tsv")), stringsAsFactors = FALSE)
    f <- as.formula(paste("~", m$fixed))
    d <- d[complete.cases(d[c(m$response, all.vars(f))]), , drop = FALSE]
    d[] <- lapply(d, function(x) if (is.character(x)) factor(x, sort(unique(x), method = "radix")) else x)
    mf <- model.frame(f, d)
    X <- model.matrix(f, mf)
    off <- model.offset(mf)
    names <- colnames(X)
    names[names == "(Intercept)"] <- "Intercept"
    for (v in names(d)) if (is.factor(d[[v]])) for (l in levels(d[[v]])) names[names == paste0(v, l)] <- sprintf("%s[%s]", v, l)
    random <- lapply(strsplit(m$random, " ")[[1]], function(s) {
        p <- strsplit(s, "|", fixed = TRUE)[[1]]
        if (length(p) == 1) list(name = sprintf("sd(Intercept|%s)", s), g = as.integer(factor(do.call(paste, d[strsplit(s, ":")[[1]]]))), w = rep(1, nrow(d)))
        else if (p[1] == "0+PERIOD") list(name = "", g = as.integer(d$ID), w = rep(1, nrow(d)))
        else list(name = sprintf("sd(%s|%s)", p[1], p[2]), g = as.integer(d[[p[2]]]), w = d[[p[1]]])
    })
    c(m, list(X = X, y = d[[m$response]], off = if (is.null(off)) rep(0, nrow(d)) else off, names = names, terms = random, d = d, bsd = ifelse(names == "Intercept", m$b0, m$b)))
}
log_prior_sd <- function(p, s) if (p$type == "pc") { r <- -log(0.01) / p$u; log(r) - r * s } else log(2) + dnorm(s, 0, p$u, log = TRUE)
log_mean_exp <- function(M, w) { top <- apply(M, 2, max); top + log(colSums(w * exp(sweep(M, 2, top)))) }
random_part <- function(r) {
    if (r == "") return("")
    t <- strsplit(r, " ")[[1]]
    paste0(" + ", sub("+", " + ", ifelse(grepl("|", t, fixed = TRUE), sprintf("(%s)", sub("|", " | ", ifelse(grepl("^0", t), t, paste0("0+", t)), fixed = TRUE)), sprintf("(1 | %s)", t)), fixed = TRUE), collapse = "")
}
result <- function(s, method, coef, hyper, fit) list(method = method, data = s$data, family = s$family, formula = paste0(s$response, " ~ ", s$fixed, random_part(s$random)),
    b0 = s$b0, b = s$b, sd = s$sd, res = s$res, nobs = length(s$y), coef = coef, hyper = hyper, fit = fit)
block <- function(names, mean, sd, lower, upper) list(names = as.list(names), mean = signif(unname(mean), 10), sd = signif(unname(sd), 8), lower = signif(unname(lower), 10), upper = signif(unname(upper), 10))

# --- Gaussian models --------------------------------------------------

fit_gaussian <- function(s) {
    X <- s$X; n <- nrow(X); p <- ncol(X); y <- s$y; R <- s$terms; K <- length(R); dim <- K + 1
    # Coefficients beta = C b, with the columns of X C orthonormal: no loss of precision with collinear predictors.
    q <- qr(X, LAPACK = FALSE, tol = 0)
    C <- backsolve(qr.R(q), diag(p))[order(q$pivot), , drop = FALSE]
    Q <- X %*% C; PC <- crossprod(C / s$bsd); log_det_C <- -sum(log(abs(diag(qr.R(q)))))
    QQ <- crossprod(Q); Qy <- crossprod(Q, y); yy <- sum(y^2)
    dense <- K > 1 || (K == 1 && n <= 60)
    if (dense) ZZ <- lapply(R, function(r) as.matrix(tcrossprod(sparseMatrix(seq_len(n), r$g, x = r$w))))
    if (K == 1 && !dense) { r1 <- R[[1]]; szz <- rowsum(r1$w^2, r1$g)[, 1]; sQ <- rowsum(Q * r1$w, r1$g); sy <- rowsum(y * r1$w, r1$g)[, 1] }
    # Log posterior density of the log SDs (residual first); with `full`, the moments of the coefficients and the density of each observation too.
    point <- function(t, full = FALSE) {
        sds <- exp(t); s2 <- sds[1]^2
        if (!K) { ld <- n * log(s2); A <- QQ / s2; b <- Qy / s2; c0 <- yy / s2 }
        else if (dense) {
            V <- diag(s2, n); for (k in 1:K) V <- V + sds[k + 1]^2 * ZZ[[k]]
            U <- chol(V); ld <- 2 * sum(log(diag(U))); W <- backsolve(U, cbind(Q, y), transpose = TRUE)
            A <- crossprod(W[, 1:p, drop = FALSE]); b <- crossprod(W[, 1:p, drop = FALSE], W[, p + 1]); c0 <- sum(W[, p + 1]^2)
        } else {
            k <- sds[2]^2 / (s2 * (s2 + sds[2]^2 * szz)); ld <- n * log(s2) + sum(log1p(sds[2]^2 * szz / s2))
            A <- QQ / s2 - crossprod(sQ, k * sQ); b <- Qy / s2 - crossprod(sQ, k * sy); c0 <- yy / s2 - sum(k * sy^2)
        }
        L <- chol(A + PC); z <- backsolve(L, b, transpose = TRUE)
        lp <- -n / 2 * log(2 * pi) - ld / 2 - c0 / 2 + sum(z^2) / 2 - sum(log(diag(L))) + log_det_C - sum(log(s$bsd)) + sum(t) + log_prior_sd(s$res, sds[1])
        for (i in seq_len(K)) lp <- lp + log_prior_sd(s$sd, sds[i + 1])
        if (!full) return(lp)
        beta <- drop(C %*% backsolve(L, z)); se <- sqrt(rowSums((C %*% backsolve(L, diag(p)))^2)); r <- drop(y - X %*% beta); G <- Q %*% backsolve(L, diag(p))
        # Omega: inverse of the marginal covariance matrix of y; Or = Omega (y - mean), Od = its diagonal
        if (!K) { Or <- r / s2; Od <- 1 / s2 - rowSums(G^2) / s2^2 }
        else if (dense) { Vi <- chol2inv(U); Or <- drop(Vi %*% r); Od <- diag(Vi) - rowSums((Vi %*% G)^2) }
        else { Vm <- function(M) M / s2 - (rowsum(M * r1$w, r1$g) * k)[r1$g, , drop = FALSE] * r1$w; Or <- drop(Vm(cbind(r))); Od <- 1 / s2 - k[r1$g] * r1$w^2 - rowSums(Vm(G)^2) }
        v <- pmax(s2 - s2^2 * Od, 0); mu <- y - s2 * Or
        list(beta = beta, se = se, loo = dnorm(Or / Od, 0, 1 / sqrt(Od), log = TRUE), dens = dnorm(y, mu, sqrt(s2 + v), log = TRUE),
            m1 = -log(2 * pi * s2) / 2 - ((y - mu)^2 + v) / (2 * s2), v1 = (2 * v^2 + 4 * v * (y - mu)^2) / (4 * s2^2))
    }
    o <- optim(c(log(sd(y)) - 1, rep(log(sd(y)) - 1.5, K)), function(t) -point(t), method = "Nelder-Mead", control = list(maxit = 4000, reltol = 1e-12))
    set.seed(1)
    if (dim <= 2) {
        profile <- function(i, u) { t <- o$par; t[i] <- u; if (dim == 2) t[3 - i] <- optimize(function(v) { z <- t; z[3 - i] <- v; point(z) }, o$par[3 - i] + c(-4, 4), maximum = TRUE)$maximum; point(t) }
        axis <- function(i) { top <- profile(i, o$par[i]); lim <- sapply(c(-1, 1), function(h) { u <- o$par[i]; while (abs(u - o$par[i]) < 20 && profile(i, u) > top - 16) u <- u + h / 4; u }); seq(lim[1], lim[2], length.out = c(121, 161)[if (dim == 1) 2 else i]) }
        ax <- lapply(1:dim, axis); pts <- as.matrix(expand.grid(ax)); lw <- apply(pts, 1, point) + sum(log(sapply(ax, function(x) x[2] - x[1])))
    } else {
        # Four rounds of importance sampling from a t distribution, each with the moments of the previous one
        ev <- eigen(optimHess(o$par, function(t) -point(t))); mu <- o$par; S <- ev$vectors %*% (t(ev$vectors) / pmax(ev$values, 0.05)); df <- 5
        for (N in c(4000, 4000, 4000, 40000)) {
            L <- t(chol(S)); z <- L %*% matrix(rnorm(N * dim), dim) / rep(sqrt(rchisq(N, df) / df), each = dim); pts <- t(mu + z); q2 <- colSums(forwardsolve(L, z)^2)
            lw <- apply(pts, 1, point) - log(N) - (lgamma((df + dim) / 2) - lgamma(df / 2) - dim / 2 * log(df * pi) - sum(log(diag(L))) - (df + dim) / 2 * log1p(q2 / df))
            w <- exp(lw - max(lw)); w <- w / sum(w); mu <- colSums(w * pts); S <- crossprod(sqrt(w) * sweep(pts, 2, mu)) * 1.3
        }
    }
    top <- max(lw); w <- exp(lw - top); log_marginal <- top + log(sum(w)); w <- w / sum(w)
    if (dim <= 2) { keep <- which(w > 1e-9); wk <- w[keep] / sum(w[keep]) } else { keep <- sample(length(w), 8000, TRUE, w); wk <- rep(1 / 8000, 8000) }
    P <- lapply(keep, function(i) point(pts[i, ], TRUE)); get <- function(n) do.call(rbind, lapply(P, `[[`, n))
    beta <- get("beta"); se <- get("se"); mu <- colSums(wk * beta); sdb <- sqrt(colSums(wk * (se^2 + sweep(beta, 2, mu)^2)))
    quantile_of <- function(j, pr) uniroot(function(x) sum(wk * pnorm(x, beta[, j], se[, j])) - pr, mu[j] + c(-20, 20) * sdb[j], tol = 1e-10 * sdb[j])$root
    hyper <- sapply(1:dim, function(i) {
        v <- exp(pts[, i]); m <- sum(w * v)
        if (dim <= 2) { x <- ax[[i]]; f <- splinefun(x, log(pmax(tapply(w, match(pts[, i], x), sum), 1e-300))); u <- seq(x[1], x[length(x)], length.out = 20001); F <- cumsum(exp(f(u))); q <- exp(approx(F / F[20001], u, c(.025, .975), ties = "ordered")$y) }
        else { k <- order(v); q <- approx(cumsum(w[k]), v[k], c(.025, .975), ties = "ordered")$y }
        c(m, sqrt(sum(w * (v - m)^2)), q)
    })
    lppd <- log_mean_exp(get("dens"), wk); m1 <- get("m1"); p_waic <- colSums(wk * (get("v1") + sweep(m1, 2, colSums(wk * m1))^2))
    result(s, "exact", block(s$names, mu, sdb, sapply(1:p, quantile_of, .025), sapply(1:p, quantile_of, .975)),
        block(c("sd(residual)", sapply(R, `[[`, "name")), hyper[1, ], hyper[2, ], hyper[3, ], hyper[4, ]),
        list(waic = -2 * sum(lppd - p_waic), loo_ic = 2 * sum(log_mean_exp(-get("loo"), wk)), log_marginal = log_marginal))
}

# --- Poisson models with at most one random intercept -----------------

nodes <- local({ k <- sqrt(1:14); J <- matrix(0, 15, 15); J[cbind(1:14, 2:15)] <- k; J[cbind(2:15, 1:14)] <- k; e <- eigen(J, symmetric = TRUE); list(x = e$values, lw = log(e$vectors[1, ]^2) + e$values^2 / 2 + log(2 * pi) / 2) })
fit_poisson <- function(s) {
    X <- s$X; y <- s$y; off <- s$off; n <- length(y); p <- ncol(X); K <- length(s$terms); q <- p + K; g <- if (K) s$terms[[1]]$g
    # Log posterior of each row of `par` (coefficients, log SD) given the observations `o`; with `full`, the nodes and weights of the effects too
    target <- function(par, o, full = FALSE) {
        b <- par[, 1:p, drop = FALSE]; eta <- sweep(b %*% t(X[o, , drop = FALSE]), 2, off[o], "+"); lp <- colSums(dnorm(t(b), 0, s$bsd, log = TRUE)) + drop(eta %*% y[o]) - sum(lfactorial(y[o]))
        if (!K) return(lp - rowSums(exp(eta)))
        sdv <- exp(par[, q]); h <- as.integer(factor(g[o])); Z <- matrix(0, length(o), max(h)); Z[cbind(seq_along(o), h)] <- 1; S <- exp(eta) %*% Z; yg <- drop(y[o] %*% Z)
        u <- pmin(log(sweep(1 / S, 2, yg + 0.5, "*")), 5 * sdv)
        for (i in 1:12) { E <- S * exp(u); u <- u + pmax(pmin((sweep(-E, 2, yg, "+") - u / sdv^2) / (E + 1 / sdv^2), 2), -2) }
        scale <- 1 / sqrt(S * exp(u) + 1 / sdv^2)
        A <- lapply(1:15, function(k) { v <- u + scale * nodes$x[k]; sweep(v, 2, yg, "*") - S * exp(v) - v^2 / (2 * sdv^2) + nodes$lw[k] })
        top <- do.call(pmax, A); I <- top + log(Reduce(`+`, lapply(A, function(a) exp(a - top))))
        if (full) return(list(eta = eta, u = u, scale = scale, weights = lapply(A, function(a) exp(a - I)), h = h))
        lp + rowSums(I + log(scale) - log(sdv)) - max(h) * log(2 * pi) / 2 + log_prior_sd(s$sd, sdv) + par[, q]
    }
    start <- suppressWarnings(glm.fit(X, y, offset = off, family = poisson())); V <- chol2inv(qr.R(start$qr)); V[start$qr$pivot, start$qr$pivot] <- V; C <- t(chol(V * (if (K) 4 else 1)))
    par_of <- function(z) { b <- sweep(z[, 1:p, drop = FALSE] %*% t(C), 2, start$coefficients, "+"); if (K) cbind(b, z[, q]) else b }
    # Integral over the observations `o`, from a t distribution (df) with the given center and scale matrix, or those of the mode
    sample_from <- function(o, center, L, N, seed, df) {
        set.seed(seed); z <- matrix(rnorm(N * q), q); r <- sqrt(rchisq(N, df) / df); t <- t(L %*% z / rep(r, each = q) + center); q2 <- colSums(z^2) / r^2
        list(t = t, lw = target(par_of(t), o) - (lgamma((df + q) / 2) - lgamma(df / 2) - q / 2 * log(df * pi) - sum(log(diag(L))) - (df + q) / 2 * log1p(q2 / df)))
    }
    at_mode <- function(o, z0) {
        f <- function(z) target(par_of(matrix(z, ncol = q)), o)
        mode <- optim(z0, function(z) -f(z), method = "BFGS", control = list(maxit = 300, reltol = 1e-11))$par; h <- 1e-3; E <- diag(h, q); pts <- NULL
        for (i in 1:q) for (j in 1:i) pts <- rbind(pts, mode + E[i, ] + E[j, ], mode + E[i, ] - E[j, ], mode - E[i, ] + E[j, ], mode - E[i, ] - E[j, ])
        v <- matrix(f(pts), 4); H <- matrix(0, q, q); H[upper.tri(H, TRUE)] <- -(v[1, ] - v[2, ] - v[3, ] + v[4, ]) / (4 * h^2); H[lower.tri(H)] <- t(H)[lower.tri(H)]
        list(mode = mode, L = t(chol(solve(H))) * 1.1)
    }
    log_z <- function(lw) { top <- max(lw); top + log(mean(exp(lw - top))) + sum(log(diag(C))) }
    # Posterior distribution: three rounds to adapt the proposal to the moments of the posterior, then ten blocks of 8000 draws. On the scale of
    # log(SD), the posterior of an SD close to zero has a long lower tail, which the curvature at the mode does not show.
    full <- at_mode(1:n, c(rep(0, p), if (K) -0.5)); center <- full$mode; L <- full$L
    for (round in 1:3) { x <- sample_from(1:n, center, L, 8000, round, 5); w <- exp(x$lw - max(x$lw)); w <- w / sum(w); center <- colSums(w * x$t); L <- t(chol(crossprod(sqrt(w) * sweep(x$t, 2, center)))) * 1.1 }
    draws <- mclapply(1:10, function(b) sample_from(1:n, center, L, 8000, 100 + b, 5), mc.cores = cores); T <- do.call(rbind, lapply(draws, `[[`, "t")); lw <- unlist(lapply(draws, `[[`, "lw"))
    w <- exp(lw - max(lw)); w <- w / sum(w); cat(sprintf("  effective size: %d of %d\n", round(1 / sum(w^2)), length(w))); stopifnot(1 / sum(w^2) > 20000)
    par <- par_of(T); if (K) par[, q] <- exp(par[, q])
    summary_of <- function(v) { m <- sum(w * v); k <- order(v); c(m, sqrt(sum(w * (v - m)^2)), approx(cumsum(w[k]) - w[k] / 2, v[k], c(.025, .975), ties = "ordered")$y) }
    S <- apply(par, 2, summary_of)
    # LOO-IC: the same seed with and without each observation
    z_at <- function(o) { m <- at_mode(o, full$mode); log_z(sample_from(o, m$mode, m$L, 4000, 1, 8)$lw) }
    loo <- z_at(1:n) - unlist(mclapply(1:n, function(i) z_at((1:n)[-i]), mc.cores = cores))
    # WAIC: density of each observation given its random effect, summed over the draws by blocks
    sums <- mclapply(split(seq_along(w), rep(1:20, each = 4000)), function(k) {
        k <- k[w[k] > 1e-14 * max(w)]   # the log densities are bounded too: draws and nodes without weight can give 0 * infinity
        M <- par_of(T[k, , drop = FALSE]); wk <- w[k]; lf <- rep(lfactorial(y), each = length(k))
        if (!K) { e <- sweep(M %*% t(X), 2, off, "+"); l <- pmax(sweep(e, 2, y, "*") - exp(e) - lf, -700); return(cbind(colSums(wk * exp(l)), colSums(wk * l), colSums(wk * l^2))) }
        a <- target(M, 1:n, TRUE); out <- 0
        for (j in 1:15) { e <- a$eta + (a$u + a$scale * nodes$x[j])[, a$h]; l <- pmax(sweep(e, 2, y, "*") - exp(e) - lf, -700); W <- a$weights[[j]][, a$h] * wk; out <- out + cbind(colSums(W * exp(l)), colSums(W * l), colSums(W * l^2)) }
        out
    }, mc.cores = min(cores, 4)); E <- Reduce(`+`, sums)
    waic <- -2 * sum(log(E[, 1]) - (E[, 3] - E[, 2]^2))
    result(s, "quadrature", block(s$names, S[1, 1:p], S[2, 1:p], S[3, 1:p], S[4, 1:p]), if (K) block(s$terms[[1]]$name, S[1, q], S[2, q], S[3, q], S[4, q]),
        list(waic = waic, loo_ic = -2 * sum(loo), log_marginal = log_z(lw)))
}

# --- Poisson models with two terms, or two correlated effects (Stan) ---

stan_code <- "
data {
  int n, J1, J2, corr; array[n] int y, g1, g2, f; vector[n] off; int p; matrix[n, p] X; vector[p] bsd; int half_normal; real u;
}
parameters { vector[p] b; vector[J1] z1; vector[J2] z2; array[2] real<lower=0> s; array[corr] real<lower=-1, upper=1> rho; }
model {
  vector[n] eta = off + X * b;
  if (corr) { for (i in 1:n) eta[i] += f[i] == 1 ? s[1] * z1[g1[i]] : s[2] * (rho[1] * z1[g1[i]] + sqrt(1 - square(rho[1])) * z2[g1[i]]); }
  else eta += s[1] * z1[g1] + s[2] * z2[g2];
  b ~ normal(0, bsd); z1 ~ std_normal(); z2 ~ std_normal(); if (half_normal) s ~ normal(0, u); else s ~ exponential(-log(0.01) / u);
  y ~ poisson_log(eta);
}"
fit_two_terms <- function(s, compiled) {
    corr <- length(s$terms) == 1; g1 <- s$terms[[1]]$g; g2 <- if (corr) g1 else s$terms[[2]]$g
    dat <- list(n = length(s$y), J1 = max(g1), J2 = max(g2), corr = as.integer(corr), y = s$y, g1 = g1, g2 = g2, f = if (corr) as.integer(s$d$PERIOD) else g1, off = s$off,
        p = ncol(s$X), X = s$X, bsd = as.array(s$bsd), half_normal = as.integer(s$sd$type == "half_normal"), u = s$sd$u)
    fit <- rstan::sampling(compiled, dat, chains = 4, iter = 6000, warmup = 1000, cores = cores, seed = 1, control = list(adapt_delta = 0.95), refresh = 0)
    T <- rstan::summary(fit, pars = c("b", "s", if (corr) "rho"), probs = c(.025, .975))$summary; stopifnot(T[, "Rhat"] < 1.01, rstan::get_num_divergent(fit) == 0)
    cat(sprintf("  smallest effective size: %d\n", round(min(T[, "n_eff"])))); i <- seq_len(ncol(s$X)); c4 <- c("mean", "sd", "2.5%", "97.5%"); cb <- T[i, c4, drop = FALSE]; h <- T[-i, c4]
    names <- if (corr) c("sd(PERIOD[p74]|ID)", "sd(PERIOD[p79]|ID)", "cor(PERIOD[p74],PERIOD[p79]|ID)") else sapply(s$terms, `[[`, "name")
    result(s, "stan", block(s$names, cb[, 1], cb[, 2], cb[, 3], cb[, 4]), block(names, h[, 1], h[, 2], h[, 3], h[, 4]), NULL)
}

# --- All the models ---------------------------------------------------

wanted <- commandArgs(TRUE); if (!length(wanted)) wanted <- names(models)
stopifnot(wanted %in% names(models))
S <- lapply(setNames(wanted, wanted), setup)
kind <- sapply(S, function(s) if (s$family == "gaussian") "exact" else if (s$random %in% c("county year", "0+PERIOD|ID")) "stan" else "quadrature")
out <- if (file.exists(json_file)) fromJSON(json_file, simplifyVector = FALSE)$models else list()
E1 <- names(kind)[kind == "exact"]; out[E1] <- mclapply(S[E1], fit_gaussian, mc.cores = cores, mc.preschedule = FALSE)
for (n in names(kind)[kind == "quadrature"]) { cat(n, "\n"); out[[n]] <- fit_poisson(S[[n]]) }
if (any(kind == "stan")) { compiled <- rstan::stan_model(model_code = stan_code); for (n in names(kind)[kind == "stan"]) { cat(n, "\n"); out[[n]] <- fit_two_terms(S[[n]], compiled) } }
failed <- names(out)[sapply(out, inherits, "try-error")]; if (length(failed)) stop("failed: ", paste(failed, collapse = ", "))
# Lists, so that a block with one parameter is an array too
for (n in names(out)) for (b in c("coef", "hyper")) if (!is.null(out[[n]][[b]])) out[[n]][[b]] <- lapply(out[[n]][[b]], as.list)
for (n in names(out)) stopifnot(is.finite(unlist(out[[n]]$fit)))
writeLines(toJSON(list(source = "gen_reference_inla_gitbook.R", r = R.version.string, models = out[intersect(names(models), names(out))]), auto_unbox = TRUE, digits = NA, pretty = TRUE, null = "null"), json_file)
