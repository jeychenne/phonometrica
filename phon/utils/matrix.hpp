// Phonometrica — matrix type built on top of Eigen.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_MATRIX_HPP
#define PHONOMETRICA_MATRIX_HPP

#include <functional>
#include <phon/array.hpp>
#include <phon/third_party/Eigen/Dense>

namespace phonometrica {

template <typename T>
using Matrix = Eigen::Matrix<T, Eigen::Dynamic, Eigen::Dynamic, Eigen::ColMajor>;

// Named ColVector (not Vector) because the engine's core container is phonometrica::Vector<T>.
template <typename T>
using ColVector = Eigen::Matrix<T, Eigen::Dynamic, 1, Eigen::ColMajor>;

// Convert an input matrix element-wise using formula.
Array<double> apply(const Array<double> &X, const std::function<double(double)> &formula);

Array<double> transpose(const Array<double> &X);

Array<double> mul(const Array<double> &X, const Array<double> &Y);

Array<double> mul(const Array<double> &X, double n);

Array<double> div(const Array<double> &X, double n);

Array<double> add(const Array<double> &X, double n);

Array<double> sub(const Array<double> &X, double n);

Array<double> operator-(const Array<double> &x, const Array<double> &y);

} // namespace phonometrica

#endif // PHONOMETRICA_MATRIX_HPP
