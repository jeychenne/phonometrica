// Phonometrica engine — numeric NumArray standard library (architecture §12).
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// Constructors (zeros/ones), reductions (sum/mean/min/max), shape queries, in-place
// clear, and elementwise math over arrays. The elementwise functions overload the
// same generics as the scalar math module (`sqrt`, `sin`, …): a Number argument takes
// the scalar method, a NumArray argument this one — type-based dispatch selecting the
// right kernel, exactly as the old engine's math_array_func overloads did. Indexing
// and slicing are language-level (opcodes), so they are not library functions.

#include <phon/engine/lib/lib.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/vm/function.hpp> // deref
#include <phon/engine/vm/isolate.hpp> // Isolate::raise

#include <cmath>

namespace phonometrica {

double round_to(double x, int64_t ndigits); // math.cpp

namespace {

// The values of an array that is read: after packed(), they are flat at values() over size() entries. The functions
// below only read their arguments, so a view that is packed in the middle of a buffer (a column of a matrix, a range of
// a signal) is read where it is, without a copy.
const double *origin(const NumArray &a) { return a.values(); }

NumArray filled_1d(intptr_t n, double val)
{
	NumArray a = NumArray::make_1d(n);
	if (val != 0.0)
	{
		double *d = a.detach();
		for (intptr_t i = 0; i < n; ++i)
			d[i] = val;
	}
	return a;
}

NumArray filled_2d(intptr_t nrow, intptr_t ncol, double val)
{
	NumArray a = NumArray::make_2d(nrow, ncol);
	if (val != 0.0)
	{
		double *d = a.detach();
		intptr_t n = a.size();
		for (intptr_t i = 0; i < n; ++i)
			d[i] = val;
	}
	return a;
}

double reduce_sum(const NumArray &a)
{
	NumArray c = a.packed();
	const double *d = origin(c);
	intptr_t n = c.size();
	double s = 0.0;
	for (intptr_t i = 0; i < n; ++i)
		s += d[i];
	return s;
}

bool is_list(Value v) noexcept { return class_of(v) == CID_LIST; }

// The number that an item of a List gives in an Array: null is a missing value (NaN).
double number_of(Isolate &iso, const Variant &item, intptr_t position)
{
	Value v = deref(item.value());
	if (v.is_null())
		return std::nan("");
	if (v.is_int())
		return static_cast<double>(v.as_int());
	if (v.is_double())
		return v.as_double();
	iso.raise(String("[Type error] an Array contains numbers: item ") + String::convert(position).view() +
	              " of the List is of type " + String(get_class(class_of(v))->name).view(),
	          0);
}

NumArray array_from_list(Isolate &iso, const List &items)
{
	const intptr_t n = items.size();
	if (n == 0 || !is_list(deref(items.get(1).value())))
	{
		NumArray a = NumArray::make_1d(n);
		double *d = a.detach();
		for (intptr_t i = 1; i <= n; ++i)
			d[i - 1] = number_of(iso, items.get(i), i);
		return a;
	}
	// A list of lists: one row each, as in `@[1, 2; 3, 4]`.
	const intptr_t ncol = List::from_value(deref(items.get(1).value())).size();
	NumArray a = NumArray::make_2d(n, ncol);
	double *d = a.detach(); // column-major
	for (intptr_t i = 1; i <= n; ++i)
	{
		Variant item = items.get(i);
		Value row = deref(item.value());
		if (!is_list(row) || List::from_value(row).size() != ncol)
			iso.raise(String("[Value error] the rows of an Array must be Lists of the same length: see row ") +
			              String::convert(i).view(),
			          0);
		List cells = List::from_value(row);
		for (intptr_t j = 1; j <= ncol; ++j)
			d[(j - 1) * n + i - 1] = number_of(iso, cells.get(j), j);
	}
	return a;
}

// Apply `f` elementwise, returning a fresh contiguous array of the same shape.
template<typename F>
NumArray map(const NumArray &a, F f)
{
	NumArray src = a.packed();
	int rank = src.rank();
	intptr_t dims[PHON_MAX_RANK];
	for (int k = 0; k < rank; ++k)
		dims[k] = src.dim(k);
	NumArray out = NumArray::make(rank, dims);
	const double *s = origin(src);
	double *d = out.detach();
	intptr_t n = out.size();
	for (intptr_t i = 0; i < n; ++i)
		d[i] = f(s[i]);
	return out;
}

// Differences between successive values: the rows of a 2-D array are successive, so each column gives one.
NumArray differences(Isolate &iso, const NumArray &a)
{
	NumArray src = a.packed();
	const intptr_t m = src.dim(0);
	const intptr_t n = src.rank() >= 2 ? src.dim(1) : 1;
	if (m == 0)
		iso.raise(String("[Value error] 'diff' of an empty Array"), 0);
	NumArray out = src.rank() >= 2 ? NumArray::make_2d(m - 1, n) : NumArray::make_1d(m - 1);
	const double *s = origin(src);
	double *d = out.detach();
	for (intptr_t j = 0; j < n; ++j)
		for (intptr_t i = 0; i < m - 1; ++i)
			d[j * (m - 1) + i] = s[j * m + i + 1] - s[j * m + i];
	return out;
}

// The rows become the columns. A 1-D array, which acts as one column, gives one row.
NumArray transposed(const NumArray &a)
{
	NumArray src = a.packed();
	const intptr_t m = src.dim(0);
	const intptr_t n = src.rank() >= 2 ? src.dim(1) : 1;
	NumArray out = NumArray::make_2d(n, m);
	const double *s = origin(src);
	double *d = out.detach();
	for (intptr_t j = 0; j < n; ++j)
		for (intptr_t i = 0; i < m; ++i)
			d[i * n + j] = s[j * m + i];
	return out;
}

} // namespace

void register_array_lib()
{
	// --- constructors ---
	register_function("Array", [](Isolate &iso, const List &items) { return array_from_list(iso, items); });
	register_function("Array", [](const NumArray &a) { return a; });
	register_function("zeros", [](Isolate &iso, int64_t n) {
		if (n < 0)
			iso.raise(String("[Value error] array size must be non-negative"), 0);
		return filled_1d(n, 0.0);
	});
	register_function("zeros", [](Isolate &iso, int64_t nrow, int64_t ncol) {
		if (nrow < 0 || ncol < 0)
			iso.raise(String("[Value error] array size must be non-negative"), 0);
		return filled_2d(nrow, ncol, 0.0);
	});
	register_function("ones", [](Isolate &iso, int64_t n) {
		if (n < 0)
			iso.raise(String("[Value error] array size must be non-negative"), 0);
		return filled_1d(n, 1.0);
	});
	register_function("ones", [](Isolate &iso, int64_t nrow, int64_t ncol) {
		if (nrow < 0 || ncol < 0)
			iso.raise(String("[Value error] array size must be non-negative"), 0);
		return filled_2d(nrow, ncol, 1.0);
	});

	// linspace(first, last, n): n equally spaced values, both ends included and exact.
	register_function("linspace", [](Isolate &iso, double first, double last, int64_t n) {
		if (n < 2)
			iso.raise(String("[Value error] linspace: the number of values must be at least 2"), 0);
		NumArray a = NumArray::make_1d(n);
		double *d = a.detach();
		const double span = last - first;
		if (std::isfinite(span) || !std::isfinite(first) || !std::isfinite(last))
		{
			const double step = span / static_cast<double>(n - 1);
			for (int64_t i = 0; i < n; ++i)
				d[i] = first + static_cast<double>(i) * step;
		}
		else
		{
			// Two finite ends whose difference is not (-1e308 and 1e308): the step would be infinite, and the values
			// between the ends infinite or nan. Each value is taken between the ends without their difference.
			for (int64_t i = 1; i < n - 1; ++i)
				d[i] = std::lerp(first, last, static_cast<double>(i) / static_cast<double>(n - 1));
		}
		// Both ends are exact, whatever the step (the first one was first + 0 * step, which is nan for an infinite step).
		d[0] = first;
		d[n - 1] = last;
		return a;
	});
	register_function("diff", [](Isolate &iso, const NumArray &a) { return differences(iso, a); });
	register_function("transpose", [](const NumArray &a) { return transposed(a); });

	// --- shape ---
	register_function("nrow", [](const NumArray &a) { return a.dim(0); });
	register_function("ncol", [](const NumArray &a) { return a.rank() >= 2 ? a.dim(1) : intptr_t(1); });
	register_function("ndim", [](const NumArray &a) { return static_cast<int64_t>(a.rank()); });

	// --- reductions ---
	register_function("sum", [](const NumArray &a) { return reduce_sum(a); });
	register_function("mean", [](Isolate &iso, const NumArray &a) {
		intptr_t n = a.size();
		if (n == 0)
			iso.raise(String("[Value error] 'mean' of an empty Array"), 0);
		return reduce_sum(a) / static_cast<double>(n);
	});
	// Missing values (NaN) are left out; NaN if every value is missing.
	register_function("min", [](Isolate &iso, const NumArray &a) {
		NumArray c = a.packed();
		intptr_t n = c.size();
		if (n == 0)
			iso.raise(String("[Value error] 'min' of an empty Array"), 0);
		const double *d = origin(c);
		double m = std::nan("");
		for (intptr_t i = 0; i < n; ++i)
			if (!std::isnan(d[i]) && (std::isnan(m) || d[i] < m))
				m = d[i];
		return m;
	});
	// Missing values (NaN) are left out; NaN if every value is missing.
	register_function("max", [](Isolate &iso, const NumArray &a) {
		NumArray c = a.packed();
		intptr_t n = c.size();
		if (n == 0)
			iso.raise(String("[Value error] 'max' of an empty Array"), 0);
		const double *d = origin(c);
		double m = std::nan("");
		for (intptr_t i = 0; i < n; ++i)
			if (!std::isnan(d[i]) && (std::isnan(m) || d[i] > m))
				m = d[i];
		return m;
	});

	// --- in-place ---
	register_function("clear", [](NumArray &a) {
		double *d = a.detach();
		intptr_t n = a.size();
		for (intptr_t i = 0; i < n; ++i)
			d[i] = 0.0;
	});

	// --- elementwise math (overloads of the scalar math generics) ---
	register_function("abs", [](const NumArray &a) { return map(a, [](double x) { return std::fabs(x); }); });
	register_function("sqrt", [](const NumArray &a) { return map(a, [](double x) { return std::sqrt(x); }); });
	register_function("exp", [](const NumArray &a) { return map(a, [](double x) { return std::exp(x); }); });
	register_function("log", [](const NumArray &a) { return map(a, [](double x) { return std::log(x); }); });
	register_function("sin", [](const NumArray &a) { return map(a, [](double x) { return std::sin(x); }); });
	register_function("cos", [](const NumArray &a) { return map(a, [](double x) { return std::cos(x); }); });
	register_function("log2", [](const NumArray &a) { return map(a, [](double x) { return std::log2(x); }); });
	register_function("log10", [](const NumArray &a) { return map(a, [](double x) { return std::log10(x); }); });
	register_function("tan", [](const NumArray &a) { return map(a, [](double x) { return std::tan(x); }); });
	register_function("asin", [](const NumArray &a) { return map(a, [](double x) { return std::asin(x); }); });
	register_function("acos", [](const NumArray &a) { return map(a, [](double x) { return std::acos(x); }); });
	register_function("atan", [](const NumArray &a) { return map(a, [](double x) { return std::atan(x); }); });
	register_function("round", [](const NumArray &a) { return map(a, [](double x) { return std::round(x); }); });
	register_function("round", [](const NumArray &a, int64_t ndigits) {
		return map(a, [ndigits](double x) { return round_to(x, ndigits); });
	});
	register_function("floor", [](const NumArray &a) { return map(a, [](double x) { return std::floor(x); }); });
	register_function("ceil", [](const NumArray &a) { return map(a, [](double x) { return std::ceil(x); }); });
}

} // namespace phonometrica
