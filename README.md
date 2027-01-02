# Phonometrica

![Phonometrica — an amber speech waveform and a blue spectrogram with formant tracks](docs/img/phonometrica-banner.png)

[![Statistics](https://github.com/jeychenne/phonometrica/actions/workflows/stats.yml/badge.svg?branch=main)](https://github.com/jeychenne/phonometrica/actions/workflows/stats.yml)
[![Scripting engine](https://github.com/jeychenne/phonometrica/actions/workflows/engine.yml/badge.svg?branch=main)](https://github.com/jeychenne/phonometrica/actions/workflows/engine.yml)
[![Documentation](https://github.com/jeychenne/phonometrica/actions/workflows/docs.yml/badge.svg?branch=main)](https://github.com/jeychenne/phonometrica/actions/workflows/docs.yml)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25868879.svg)](https://doi.org/10.5281/zenodo.25868879)

**An open platform for annotating and analyzing speech corpora.**

Phonometrica offers a user-friendly interface to manage, annotate, analyze and query language corpora. It is particularly well suited for dealing with time-aligned data, and integrates corpus management, acoustic analysis, and statistical modeling into a single workflow.

## Features

- **Everything in one project**: keep sounds, annotations, queries, data tables, statistical analyses, scripts and research notes together, and describe your files with metadata (speaker, task, session...) that you can use to filter queries.
- **Sound visualization and analysis**: waveforms, spectrograms, pitch, formant and intensity tracks, glottal pulses and spectral slices, with live measurements of the current selection and a voice report. Recordings can be resampled, filtered and converted, one at a time or in batches.
- **Annotation**: multi-layer, time-aligned annotation, with native support for Praat TextGrids and partial support for ELAN files (import and export of labels and times).
- **Speech tools**: go from a recording to an aligned annotation with automatic tools. Detect pauses, transcribe speech (with a layer for each speaker in conversations), convert transcriptions to IPA, align words and phones with the signal, tag parts of speech (French), and anonymize recordings before sharing them. All processing runs on your own computer.
- **Queries and measurements**: search your annotations with simple or multi-constraint queries, and extract durations, formants, pitch, intensity, voice quality and spectral shape for every match.
- **Data tables**: browse, filter, recode and transform your results, normalize vowels, and combine datasets, with units carried through to your analyses.
- **Statistics built in**: linear, logistic, count, beta and robust regression, mixed-effects models and generalized additive models (GAMs), estimated by maximum likelihood (or REML) or by approximate Bayesian inference (INLA-style, without MCMC), with post-hoc tests, model comparison, diagnostics and effect plots. Models are validated against R and Stan, and analyses can be exported to R (with Stan for Bayesian models) to verify them.
- **Plots and figures**: draw vowel charts (with ellipses, density contours or the movement of diphthongs), pitch and formant trajectories, distributions, means and rates by speaker, heatmaps, and the predictions of your models. Export them at print size as PDF, SVG, PNG or TIFF, along with waveforms, spectrograms and their annotations, or combine several figures on a page.
- **A modern interface**: light and dark themes, an inspector that shows the details and measurements of what you select, a command palette (`Ctrl+K`) to reach any command or file in a few keystrokes, and keyboard shortcuts throughout.
- **Extensibility**: automate your work and add your own tools with an easy-to-learn scripting language, plugins and coding protocols.
- **Cross-platform**: runs on Windows, macOS and GNU/Linux.

## Download

Pre-built binaries are available from the [releases page](https://github.com/jeychenne/phonometrica/releases) and from the [project website](https://www.phonometrica-ling.org).

## Project history

Phonometrica has been under development since 2019. Earlier versions of the software are preserved in the 
[original repository](https://github.com/phonometrica/phonometrica/), which is now archived. This repository is the continuation of the project and is the home of all ongoing development.

Phonometrica is the evolution of [Dolmen](https://github.com/jeychenne/dolmen-qt), a concordancer for time-aligned speech corpora. 

## Building from source

Phonometrica is written in C++ (C++20) and uses Qt 6 for its graphical interface. You need:

- A C++20-compliant compiler (GCC 11+, Clang 14+, or MSVC 2022+)
- CMake 3.20 or later
- Qt 6.5 or later on Windows and Linux; Qt 6.11 or later on macOS (Widgets, Svg, PrintSupport and Network modules; the Qt Image Formats plugins are needed to write TIFF files)
- QScintilla for Qt 6
- [Boost](https://www.boost.org/) (for Boost.Math)
- [libsndfile](https://libsndfile.github.io/libsndfile/)

All other dependencies (Eigen, PCRE2, pocketfft, CppAD, etc.) are bundled in the source tree. See [BUILD.md](BUILD.md) for the options of the build and for detailed instructions on macOS.

```
git clone https://github.com/jeychenne/phonometrica.git
cd phonometrica
mkdir build && cd build
cmake ..
cmake --build .
```

## Documentation

The documentation is available online at [phonometrica-ling.org](https://www.phonometrica-ling.org) and is also accessible from within the application via the Help buttons.

## Citation

If you use Phonometrica in your research, please cite both the chapter and the software:

> Eychenne, Julien & Léa Courdès-Murphy (2025). Annotation et analyse de données sociophonologiques sur grands corpus : présentation de la plateforme Phonometrica. In Wim Remysen & Hélène Blondeau (eds.) *(Re)donner la parole aux corpus montréalais : Regards rétrospectifs et prospectifs*. Montreal: Presses Universitaires de Montréal, pp. 255–270.

> Eychenne, Julien & Léa Courdès-Murphy (2027). *Phonometrica* (version X.Y.Z) [Computer software]. Zenodo. https://doi.org/10.5281/zenodo.25868879. Available at https://www.phonometrica-ling.org/

Replace X.Y.Z with the version that you used. If you can only cite one reference, please cite the chapter, and give the version and the address of the website in the text or in a footnote.

## License

Phonometrica is free software distributed under the terms of the [GNU General Public License](LICENSE), version 3 or later.

## Contact

For questions, bug reports, or feature requests: julien.eychenne@usherbrooke.ca
