# Phonometrica

**An open-source software platform for the annotation and analysis of speech corpora.**

Phonometrica provides an integrated environment for managing, annotating, querying, and statistically analyzing spoken language data. It is designed for phoneticians, phonologists, and anyone working with time-aligned speech corpora.

## Features

- **Project management**: organize files into projects with extensible metadata (typed properties).
- **Sound visualization**: waveforms, spectrograms, pitch tracks, formant tracks, intensity curves, and spectral slices.
- **Annotation**: create and edit multi-layer annotations based on annotation graphs; seamless import/export of Praat TextGrids.
- **Queries**: search for text patterns across annotation layers using simple or complex multi-constraint queries (alignment, dominance, precedence, and more); extract formant, pitch, and intensity measurements.
- **Concordance and dataset views**: browse, filter, recode, transform, and merge query results; toggle wide/long formats; perform set operations.
- **Statistical modeling**: fit linear, logistic, Poisson, negative binomial, beta and robust Student *t* regression models with fixed and random effects (LMM/GLMM); post-hoc testing (estimated marginal means); model comparison with LRT and information criteria; diagnostic plots and exploratory visualizations. The frequentist models are validated continuously against reference implementations in R, and any analysis's frequentist models can be exported as a ready-to-run R script that compares both sets of estimates. Generalized additive models (GAMs), including AR(1) residuals for trajectory data, are validated against R's mgcv and can be exported to R as well. Bayesian estimation uses fast deterministic approximations (Laplace/INLA) rather than MCMC sampling; please report any discrepancy.
- **Scripting**: extend Phonometrica with a built-in scripting language and JSON-based plugins.
- **Cross-platform**: runs on Windows, macOS, and Linux.

## Download

Pre-built binaries are available from the [releases page](https://github.com/jeychenne/phonometrica/releases) and from the [project website](https://www.phonometrica-ling.org).

## Building from source

Phonometrica is written in C++ (C++20) and uses Qt 6 for its graphical interface. You need:

- A C++20-compliant compiler (GCC 11+, Clang 14+, or MSVC 2022+)
- CMake 3.20 or later
- Qt 6.5 or later on Windows and Linux; Qt 6.11 or later on macOS (Widgets, Svg, PrintSupport and Network modules)
- QScintilla for Qt 6
- [Boost](https://www.boost.org/) (for Boost.Math)
- [libsndfile](https://libsndfile.github.io/libsndfile/)

All other dependencies (Eigen, PCRE2, pocketfft, CppAD, etc.) are bundled in the source tree. See [BUILD.md](BUILD.md) for detailed instructions.

```
git clone https://github.com/jeychenne/phonometrica.git
cd phonometrica
mkdir build && cd build
cmake ..
cmake --build .
```

## Documentation

The documentation is available online at [phonometrica-ling.org](https://www.phonometrica-ling.org) and is also accessible from within the application via the Help buttons.

## How to cite

If you use Phonometrica in your research, please cite:

> Eychenne, Julien & Léa Courdès-Murphy (2025). Annotation et analyse de données sociophonologiques sur grands corpus : présentation de la plateforme Phonometrica. In Wim Remysen & Hélène Blondeau (eds.) *(Re)donner la parole aux corpus montréalais : Regards rétrospectifs et prospectifs*. Montreal: Presses Universitaires de Montréal, pp. 255–270.

## License

Phonometrica is free software distributed under the terms of the [GNU General Public License (version 3)](LICENSE).

## Contact

For questions, bug reports, or feature requests: julien.eychenne@usherbrooke.ca
