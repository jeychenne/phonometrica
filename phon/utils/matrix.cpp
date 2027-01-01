// Phonometrica — implementation of matrix.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/utils/matrix.hpp>

namespace phonometrica {

Array<double> apply(const Array<double> &X, const std::function<double(double)> &formula)
{
	if (X.ndim() == 1)
	{
		Array<double> Y(X.size(), 0.0);

		for (intptr_t i = 0; i < X.size(); i++) {
			Y[i] = formula(X[i]);
		}

		return Y;
	}
	else
	{
		Array<double> Y(X.nrow(), X.ncol());

		for (intptr_t i = 0; i < X.size(); i++) {
			Y[i] = formula(X[i]);
		}

		return Y;
	}
}

Array<double> transpose(const Array<double> &X)
{
	if (X.ndim() != 2) {
		throw error("Cannot transpose array with % dimensions", X.ndim());
	}
	Array<double> Y(X.ncol(), X.nrow());
	Eigen::Map<Matrix<double>> X1(const_cast<double*>(X.data()), X.nrow(), X.ncol());
	Eigen::Map<Matrix<double>> Y1(const_cast<double*>(Y.data()), Y.nrow(), Y.ncol());
	Y1 = X1.transpose();

	return Y;
}

Array<double> mul(const Array<double> &X, const Array<double> &Y)
{
	Array<double> Z(X.nrow(), Y.ncol());
	Eigen::Map<Matrix<double>> X1(const_cast<double*>(X.data()), X.nrow(), X.ncol());
	Eigen::Map<Matrix<double>> Y1(const_cast<double*>(Y.data()), Y.nrow(), Y.ncol());
	Eigen::Map<Matrix<double>> Z1(const_cast<double*>(Z.data()), Z.nrow(), Z.ncol());
	Z1 = X1 * Y1;

	return Z;
}

Array<double> mul(const Array<double> &X, double n)
{
	Array<double> Y(X.nrow(), X.ncol());

	for (intptr_t i = 0; i < X.size(); i++) {
		Y[i] = X[i] * n;
	}

	return Y;
}

Array<double> div(const Array<double> &X, double n)
{
	Array<double> Y(X.nrow(), X.ncol());

	for (intptr_t i = 0; i < X.size(); i++) {
		Y[i] = X[i] / n;
	}

	return Y;
}

Array<double> add(const Array<double> &X, double n)
{
	Array<double> Y(X.nrow(), X.ncol());

	for (intptr_t i = 0; i < X.size(); i++) {
		Y[i] = X[i] + n;
	}

	return Y;
}

Array<double> sub(const Array<double> &X, double n)
{
	Array<double> Y(X.nrow(), X.ncol());

	for (intptr_t i = 0; i < X.size(); i++) {
		Y[i] = X[i] - n;
	}

	return Y;
}

Array<double> operator-(const Array<double> &x, const Array<double> &y)
{
	x.check_dim(y);
	Array<double> z(x);
	auto it1 = x.begin();
	auto it2 = y.begin();
	auto it3 = z.begin();

	while (it1 != x.end()) {
		*it3++ = *it1++ - *it2++;
	}

	return z;
}

} // namespace phonometrica