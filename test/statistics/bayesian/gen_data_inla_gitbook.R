# =====================================================================
# gen_data_inla_gitbook.R — data of test_inla_gitbook.phon.
#
#   Rscript --vanilla gen_data_inla_gitbook.R <folder>
#
# Writes ../../data/inla_gitbook/*.tsv from data sets distributed with R
# packages under licences compatible with the GPLv3 (see the README of that
# folder). spData, lme4, MASS, survival, mice and spatstat.data must be
# installed. The data files of four other packages are read from <folder>,
# without installing them: penicillin.rda, eggs.rda and abrasion.rda
# (faraway 1.0.9), prothro.rda and prothros.rda (JMbayes 0.9-0),
# brainNM.RData (DClusterm 1.0-2), lidar.txt.gz (SemiPar 1.0-4.2).
#
# Codes that are numbers become labels, since a column of numbers is a
# numeric variable in Phonometrica. Reference levels that are not the first
# ones in alphabetical order start with 0.
# =====================================================================

suppressWarnings(suppressPackageStartupMessages({ library(splines); library(survival); library(spatstat.geom); library(spatstat.data) }))
here <- dirname(normalizePath(sub("--file=", "", grep("--file=", commandArgs(), value = TRUE)[1])))
src <- normalizePath(commandArgs(TRUE)[1])
out <- file.path(here, "..", "..", "data", "inla_gitbook")
dir.create(out, showWarnings = FALSE)
get_file <- function(f, n) { e <- new.env(); load(file.path(src, f), e); e[[n]] }
get_pkg <- function(n, p) { e <- new.env(); data(list = n, package = p, envir = e); e[[n]] }
put <- function(d, n) {
    d[] <- lapply(d, function(x) if (is.factor(x)) as.character(x) else if (is.double(x)) ifelse(is.na(x), NA, formatC(x, digits = 15, width = 1, format = "g")) else x)
    write.table(d, file.path(out, paste0(n, ".tsv")), sep = "\t", quote = FALSE, row.names = FALSE)
}
id <- function(x, prefix) sprintf("%s%03d", prefix, as.integer(x))

cement <- get_pkg("cement", "MASS")
put(cbind(cement, five = 5, setNames(5 * cement[c("x1", "x2", "x3", "x4")], c("a1", "a2", "a3", "a4"))), "cement")
s <- get_pkg("nc.sids", "spData")
e74 <- sum(s$SID74) / sum(s$BIR74) * s$BIR74
e79 <- sum(s$SID79) / sum(s$BIR79) * s$BIR79
put(data.frame(ID = id(1:100, "c"), SID74 = s$SID74, logE = log(e74), NWPROP74 = s$NWBIR74 / s$BIR74), "sids")
put(data.frame(ID = rep(id(1:100, "c"), 2), PERIOD = rep(c("p74", "p79"), each = 100), SID = c(s$SID74, s$SID79), logE = log(c(e74, e79))), "sids2")
put(data.frame(logairp = log(as.vector(AirPassengers)), year = rep(paste0("y", 1949:1960), each = 12), month = rep(sprintf("m%02d", 1:12), 12)), "airp")
p <- get_file("penicillin.rda", "penicillin")
p$treat <- factor(p$treat, c("D", "A", "B", "C"), c("0D", "A", "B", "C"))
put(p, "penicillin")
put(get_file("eggs.rda", "eggs"), "eggs")
e <- get_pkg("sleepstudy", "lme4")
put(data.frame(Reaction = e$Reaction / 1000, Days = e$Days, Subject = paste0("s", e$Subject)), "sleep")
b <- get_file("abrasion.rda", "abrasion")
put(data.frame(run = paste0("r", b$run), position = paste0("p", b$position), material = b$material, wear = b$wear), "abrasion")
cells <- quadrats(Window(bei), nx = 10, ny = 5)
mean_in <- function(im) sapply(tiles(cells), function(w) mean(im[w], na.rm = TRUE))
put(data.frame(ID = id(1:50, "q"), Ntrees = as.integer(t(quadratcount(bei, tess = cells))), elev = mean_in(bei.extra$elev), grad = mean_in(bei.extra$grad)), "bei")
h <- { k <- new.env(); data("boston", package = "spData", envir = k); k$boston.c }
h <- h[h$CMEDV != 50, ]
put(with(h, data.frame(ID = id(seq_along(CMEDV), "t"), logCMEDV = log(CMEDV), CRIM, ZN, INDUS, CHAS = as.integer(as.character(CHAS)), NOX2 = NOX^2, RM2 = RM^2,
    AGE, logDIS = log(DIS), logRAD = log(RAD), TAX, PTRATIO, B, logLSTAT = log(LSTAT))), "boston")
w <- get_file("brainNM.RData", "brainst")@data
put(data.frame(Observed = w$Observed, logE = log(w$Expected), county = id(as.numeric(as.factor(w$ID)), "c"), year = paste0("y", w$Year)), "brain")
l <- read.table(gzfile(file.path(src, "lidar.txt.gz")), header = TRUE)
x <- l$range
B <- bs(x, knots = seq(400, 700, by = 10)); colnames(B) <- sprintf("b%02d", seq_len(ncol(B)))
N <- ns(x, df = 10); colnames(N) <- sprintf("n%02d", 1:10)
put(data.frame(logratio = l$logratio, range = x, range2 = x^2, range3 = x^3, N, B), "lidar")
v <- survival::veteran
time <- round(v$time / 30, 3)
v <- data.frame(celltype = factor(v$celltype, c("squamous", "smallcell", "adeno", "large"), c("0squamous", "smallcell", "adeno", "large")),
    trt = c("standard", "test")[v$trt], time = time, status = v$status, logt = log(time))
put(v[c("status", "celltype", "trt", "logt")], "veteran")
cox <- survSplit(Surv(time, status) ~ ., v, cut = seq(0, max(v$time), length.out = 16)[2:15], episode = "interval")
cox$logt <- log(cox$time - cox$tstart)
cox$interval <- id(cox$interval, "h")
put(cox[c("status", "celltype", "trt", "interval", "logt")], "veteran_cox")
g <- get_file("prothro.rda", "prothro")
put(data.frame(id = id(g$id, "p"), treat = g$treat, time = g$time, logpro = log(g$pro)), "prothro")
f <- mice::fdgs
missing <- which(is.na(f$wgt) | is.na(f$hgt))
set.seed(1)
f <- f[c(missing, sample((1:nrow(f))[-missing], 1000)), ]
put(data.frame(age = f$age, sex = f$sex, hgt = f$hgt, wgt = f$wgt), "fdgs")
m <- mice::nhanes2
put(data.frame(age = paste0("a", sub("-", "_", m$age)), bmi = m$bmi, chl = m$chl), "nhanes2")
y <- get_pkg("geyser", "MASS")$duration
put(data.frame(duration = y, short = ifelse(y <= 3, y, NA), long = ifelse(y > 3, y, NA)), "geyser")
