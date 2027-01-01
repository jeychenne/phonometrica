// Phonometrica — model summary/comparison printers of the headless statistics host (see printers.cpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_STATS_HOST_PRINTERS_HPP
#define PHONOMETRICA_STATS_HOST_PRINTERS_HPP

#include <phon/statistics/model.hpp>

namespace phonometrica {
class Isolate;
}

namespace phonometrica::stats_host {

// The `summarize(model)` output, as the app's print_model_summary. Output
// goes through the engine's redirectable sink (Isolate::write_output).
void print_model_summary(Isolate &iso, const stats::Model &m);

// The `compare(m1, m2)` output (ANOVA / WAIC / Bayes factors), as the
// app's compare() function. Throws on estimation-method mismatch.
void print_model_comparison(Isolate &iso, const stats::Model &m1, const stats::Model &m2);

} // namespace phonometrica::stats_host

#endif // PHONOMETRICA_STATS_HOST_PRINTERS_HPP
