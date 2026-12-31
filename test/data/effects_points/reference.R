# Reference values of tools/test_effects_points.cpp: Rscript reference.R in this folder.
suppressMessages(library(lme4)); set.seed(11); n <- 36
d <- data.frame(x=round(runif(n,2,9),1), g=sample(c("a","b","c"),n,TRUE,c(.5,.3,.2)), u=sprintf("s%d",sample(1:5,n,TRUE)))
re <- c(-20,-8,0,10,22); d$y <- round(400+15*d$x+c(a=0,b=60,c=-40)[d$g]+re[as.integer(factor(d$u))]+rnorm(n,0,12),1)
d$ln <- round(log(sample(20:200,n,TRUE)),3); d$k <- rpois(n,exp(-3+.1*d$x+d$ln)); d$b <- rbinom(n,1,plogis(-2+.35*d$x+.8*(d$g=="b")))
d$x[5] <- NA; d$y[9] <- NA
write.table(d,"data.tsv",sep="\t",row.names=FALSE,quote=FALSE,na="")
o <- function(name,...) cat(name,"\t",paste(format(c(...),digits=12,trim=TRUE),collapse=" "),"\n",sep="")
k <- d[complete.cases(d$x,d$y,d$g,d$u),]; mx <- mean(k$x)
pr <- function(m,nd,...) predict(m,nd,...)
sink("reference.txt")
m <- lm(y~x+g,k)
o("lm_x", pr(m,transform(k,g="a"))+resid(m))
o("lm_g", pr(m,transform(k,x=mx))+resid(m))
q <- lmer(y~x+g+(1|u),k,control=lmerControl(optCtrl=list(ftol_abs=1e-14,xtol_abs=1e-12)))
o("mm_x", pr(q,transform(k,g="a"),re.form=NA)+resid(q))
o("mm_per", (pr(q,transform(k,g="a"))+resid(q))[k$u %in% c("s2","s4")])
kp <- d[complete.cases(d$x),]; o("pois", kp$k*exp(mean(kp$ln)-kp$ln))
o("obs", k$y)
for(l in c("a","b","c")) { s <- kp$b[kp$g==l]; ci <- suppressWarnings(prop.test(sum(s),length(s),correct=FALSE)$conf.int); o(paste0("bin_",l),mean(s),ci) }
for(l in c("a","b","c")) { s <- k[k$g==l,]; o(paste0("means_",l),tapply(s$y,s$u,mean)) }
sink()
