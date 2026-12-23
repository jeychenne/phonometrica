/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 11/04/2026                                                                                                 *
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: signal processing functions of the script API, which work on arrays of samples (see get_samples() and      *
 * write_sound()): windows, pre-emphasis, linear prediction, Fourier transform, median filter, cross-correlation.      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>
#include <phon/application/annotation_ops.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/project.hpp>
#include <phon/application/signal_functions.hpp>
#include <phon/application/sound.hpp>
#include <phon/analysis/signal_processing.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/third_party/pocketfft-cpp/pocketfft_hdronly.h>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

using namespace bindings;

namespace {

using Complex = std::complex<double>;

Variant key(const char *name) { return Variant::make(String(name)); }

NumArray array_of(const std::vector<double> &v)
{
	NumArray a = NumArray::make_1d(intptr_t(v.size()));
	std::copy(v.begin(), v.end(), a.detach());
	return a;
}

// The values of a one-dimensional array. A matrix is refused, since its channels would be placed one after the other.
Array<double> signal_of(const NumArray &a, const char *fn, bool allow_missing = false)
{
	if (a.rank() != 1) throw error("[Value error] %: expected an array with one dimension, such as m[:, 1]", fn);
	auto v = to_array_double(a);
	for (intptr_t i = 0; !allow_missing && i < v.size(); i++)
	{
		if (!std::isfinite(v[i])) throw error("[Value error] %: value % is not a finite number", fn, i + 1);
	}
	return v;
}

void check_rate(double rate, const char *fn)
{
	if (!(rate > 0) || rate != std::floor(rate) || rate > 1e6)
		throw error("[Argument error] %: the sample rate must be a positive integer, got %", fn, rate);
}

// The first n / 2 + 1 bins of the transform of `x`, followed by zeros up to n values.
std::vector<Complex> forward(const Array<double> &x, size_t n)
{
	std::vector<double> data(n, 0.0);
	std::copy(x.begin(), x.end(), data.begin());
	std::vector<Complex> bins(n / 2 + 1);
	pocketfft::r2c({ n }, { ptrdiff_t(sizeof(double)) }, { ptrdiff_t(sizeof(Complex)) }, { 0 }, true, data.data(),
	               bins.data(), 1.0);
	return bins;
}

// Divided by n, so that inverse(forward(x)) is x.
std::vector<double> inverse(const std::vector<Complex> &bins, size_t n)
{
	std::vector<double> data(n);
	pocketfft::c2r({ n }, { ptrdiff_t(sizeof(Complex)) }, { ptrdiff_t(sizeof(double)) }, { 0 }, false, bins.data(),
	               data.data(), 1.0 / double(n));
	return data;
}

Table fft(const NumArray &samples, intptr_t n)
{
	auto x = signal_of(samples, "fft");
	if (x.size() == 0) throw error("[Value error] fft: the array is empty");
	if (n == 0) n = x.size();
	if (n < x.size()) throw error("[Value error] fft: the length (%) is less than the number of samples (%)", n, x.size());
	auto bins = forward(x, size_t(n));
	std::vector<double> re, im;
	for (auto &z : bins)
	{
		re.push_back(z.real());
		im.push_back(z.imag());
	}
	Table t;
	t.set(key("real"), Variant::make(array_of(re)));
	t.set(key("imag"), Variant::make(array_of(im)));
	t.set(key("length"), Variant::make(n));
	return t;
}

NumArray inverse_fft(const Table &spectrum)
{
	auto part = [&](const char *name) {
		auto v = spectrum.get(key(name));
		if (!v.is<NumArray>()) throw error("[Value error] inverse_fft: the table must contain the array \"%\", as the result of fft", name);
		return signal_of(v.to<NumArray>(), "inverse_fft");
	};
	auto re = part("real"), im = part("imag");
	auto length = spectrum.get(key("length"));
	double n = length.is_number() ? length.to<double>() : 0;
	if (!(n >= 1) || n != std::floor(n)) throw error("[Value error] inverse_fft: \"length\" must be the number of samples");
	const auto count = intptr_t(n) / 2 + 1;
	if (re.size() != count || im.size() != count)
	{
		throw error("[Value error] inverse_fft: % samples need % values in \"real\" and \"imag\", got % and %", intptr_t(n), count,
		            re.size(), im.size());
	}
	std::vector<Complex> bins;
	for (intptr_t i = 0; i < count; i++) bins.emplace_back(re[i], im[i]);
	return array_of(inverse(bins, size_t(n)));
}

// The median of the values around each one. The window is shorter at the ends. Missing values are left out of the
// medians and stay missing: a pitch contour keeps its voiceless stretches.
NumArray median_filter(const NumArray &a, intptr_t n)
{
	if (n < 1 || n % 2 == 0) throw error("[Value error] median_filter: the number of values must be odd, got %", n);
	auto x = signal_of(a, "median_filter", true);
	const intptr_t half = n / 2;
	std::vector<double> out, window;
	for (intptr_t i = 0; i < x.size(); i++)
	{
		if (std::isnan(x[i]))
		{
			out.push_back(x[i]);
			continue;
		}
		window.clear();
		for (intptr_t j = std::max<intptr_t>(0, i - half); j <= std::min(x.size() - 1, i + half); j++)
			if (!std::isnan(x[j])) window.push_back(x[j]);
		auto mid = window.begin() + ptrdiff_t(window.size() / 2);
		std::nth_element(window.begin(), mid, window.end());
		double m = *mid;
		if (window.size() % 2 == 0) m = (m + *std::max_element(window.begin(), mid)) / 2;
		out.push_back(m);
	}
	return array_of(out);
}

// The value at lag k is the sum of x[i + k] * y[i]: a positive lag means that x is late.
Table cross_correlation(Isolate &iso, const NumArray &a, const NumArray &b, const Table *options)
{
	auto x = signal_of(a, "cross_correlation"), y = signal_of(b, "cross_correlation");
	const intptr_t nx = x.size(), ny = y.size();
	if (nx == 0 || ny == 0) throw error("[Value error] cross_correlation: the array is empty");
	bool normalize = true;
	intptr_t max_lag = std::max(nx, ny) - 1;
	if (options)
	{
		List keys = options->keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			auto k = keys.get(i);
			String name = k.is<String>() ? k.to<String>() : String("?");
			auto v = options->get(k);
			if (name == "normalize")
			{
				if (!v.is_bool()) iso.raise(String("[Type error] cross_correlation: \"normalize\" must be true or false"), 0);
				normalize = v.to<bool>();
			}
			else if (name == "max_lag")
			{
				double lag = v.is_number() ? v.to<double>() : -1;
				if (!(lag >= 0) || lag != std::floor(lag))
					iso.raise(String("[Value error] cross_correlation: \"max_lag\" must be a number of samples, 0 or more"), 0);
				max_lag = intptr_t(std::min(lag, double(max_lag)));
			}
			else iso.raise(String::format("[Value error] cross_correlation options: unknown key \"%s\". Supported keys: "
			                              "\"max_lag\", \"normalize\".", name.data()), 0);
		}
	}

	size_t n = pocketfft::detail::util::good_size_real(size_t(nx + ny - 1));
	auto fx = forward(x, n), fy = forward(y, n);
	for (size_t i = 0; i < fx.size(); i++) fx[i] *= std::conj(fy[i]);
	auto r = inverse(fx, n);
	double factor = 1;
	if (normalize)
	{
		double ex = 0, ey = 0;
		for (double v : x) ex += v * v;
		for (double v : y) ey += v * v;
		factor = (ex > 0 && ey > 0) ? 1 / (std::sqrt(ex) * std::sqrt(ey)) : std::nan("");
	}
	std::vector<double> lags, values;
	for (intptr_t k = -std::min(max_lag, ny - 1); k <= std::min(max_lag, nx - 1); k++)
	{
		lags.push_back(double(k));
		values.push_back(factor * r[size_t(k < 0 ? intptr_t(n) + k : k)]);
	}
	Table t;
	t.set(key("lags"), Variant::make(array_of(lags)));
	t.set(key("values"), Variant::make(array_of(values)));
	return t;
}

Handle<Sound> write_sound(Isolate &iso, const NumArray &samples, double rate, const String &path, const Table *options)
{
	check_rate(rate, "write_sound");
	int bit_depth = 0;
	bool overwrite = false;
	if (options)
	{
		List keys = options->keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			auto k = keys.get(i);
			String name = k.is<String>() ? k.to<String>() : String("?");
			auto v = options->get(k);
			if (name == "bit_depth")
			{
				double x = v.is_number() ? v.to<double>() : 0;
				if (x != 16 && x != 24 && x != 32) iso.raise(String("[Value error] write_sound: \"bit_depth\" must be 16, 24 or 32"), 0);
				bit_depth = int(x);
			}
			else if (name == "overwrite")
			{
				if (!v.is_bool()) iso.raise(String("[Type error] write_sound: \"overwrite\" must be true or false"), 0);
				overwrite = v.to<bool>();
			}
			else iso.raise(String::format("[Value error] write_sound options: unknown key \"%s\". Supported keys: "
			                              "\"bit_depth\", \"overwrite\".", name.data()), 0);
		}
	}
	// The samples may come from any sound, so a file of the project is never replaced by accident.
	auto &files = Project::get()->files();
	if (!overwrite && filesystem::exists(path) &&
	    (files.find(path) != files.end() || files.find(filesystem::full_path(path)) != files.end()))
	{
		throw error("[Argument error] write_sound: \"%\" is a file of the project (use the option \"overwrite\" to replace it)",
		            path);
	}
	SoundProcessingReport report;
	auto sound = write_samples(to_array_double(samples), int(rate), path, sound_format_from_path(path), bit_depth, &report);
	warn_if_clipped(iso, report, path);
	return sound;
}

// One column per channel, from a list of arrays of the same length: write_sound([left, right], ...).
NumArray channels_to_columns(const List &channels)
{
	if (channels.empty()) throw error("[Value error] write_sound: the list of channels is empty");
	intptr_t n = -1;
	NumArray out = NumArray::make_1d(0);
	double *d = nullptr;
	for (intptr_t i = 1; i <= channels.size(); i++)
	{
		auto item = channels.get(i);
		if (!item.is<NumArray>() || item.to<NumArray>().rank() != 1)
			throw error("[Type error] write_sound: channel % is not an array with one dimension", i);
		auto channel = to_array_double(item.to<NumArray>());
		if (n < 0)
		{
			n = channel.size();
			out = NumArray::make_2d(n, channels.size());
			d = out.detach();
		}
		if (channel.size() != n)
			throw error("[Value error] write_sound: the channels must have the same length, but channel % has % samples and the first one %",
			            i, channel.size(), n);
		std::copy(channel.begin(), channel.end(), d + (i - 1) * n);
	}
	return out;
}

} // namespace


void warn_if_clipped(Isolate &iso, const SoundProcessingReport &report, const String &path)
{
	if (report.clipped_samples == 0) return;
	iso.write_error_output(String::format("Warning: %lld sample(s) clipped in \"%s\": the peak is %.1f dB above full scale\n",
	                                      (long long) report.clipped_samples, path.data(), 20 * std::log10(report.peak)));
}


void initialize_signal_functions(Runtime &rt)
{
	rt.add_function("window_function", [](Isolate &iso, const String &type, intptr_t n) -> NumArray {
		return guarded(iso, [&] {
			auto window_type = Sound::get_window_type(type);
			if (n < 1) throw error("[Value error] window_function: the number of values must be at least 1, got %", n);
			if (n == 1) return array_of({ 1.0 });
			return to_numarray(speech::create_window(n, n, window_type));
		});
	});

	rt.add_function("preemphasis", [](Isolate &iso, const NumArray &samples, double rate, double frequency) -> NumArray {
		return guarded(iso, [&] {
			check_rate(rate, "preemphasis");
			if (!(frequency > 0) || frequency > rate / 2)
				throw error("[Value error] preemphasis: the frequency must be between 0 and % Hz, got %", rate / 2, frequency);
			auto x = signal_of(samples, "preemphasis");
			speech::pre_emphasis(x, rate, frequency);
			return to_numarray(x);
		});
	});

	// Burg's method: 1, a1, a2... such that x[i] is predicted by -(a1 * x[i-1] + a2 * x[i-2] + ...).
	rt.add_function("get_lpc_coefficients", [](Isolate &iso, const NumArray &samples, intptr_t order) -> NumArray {
		return guarded(iso, [&] {
			auto x = signal_of(samples, "get_lpc_coefficients");
			if (order < 1 || order > 1000) throw error("[Value error] get_lpc_coefficients: invalid order: %", order);
			if (x.size() <= 2 * order)
				throw error("[Value error] get_lpc_coefficients: order % needs more than % samples, got %", order, 2 * order, x.size());
			auto a = speech::get_lpc_coefficients(x, int(order));
			// The analysis gives up on a signal that is entirely predictable, such as silence.
			if (a[0] != 1) std::fill(a.begin(), a.end(), std::nan(""));
			return array_of(a);
		});
	});

	// The resonances of a filter given by its LPC coefficients, as rows (frequency, bandwidth) by increasing frequency,
	// like get_formants(sound, ...). Real poles, at 0 Hz or at half the sample rate, are not resonances.
	rt.add_function("get_formants", [](Isolate &iso, const NumArray &coefficients, double rate) -> NumArray {
		return guarded(iso, [&] {
			check_rate(rate, "get_formants");
			auto a = signal_of(coefficients, "get_formants");
			if (a.size() < 2 || a[0] != 1)
				throw error("[Value error] get_formants: expected LPC coefficients, whose first value is 1 (see get_lpc_coefficients)");
			std::vector<double> lpc(a.begin(), a.end()), freqs, bandwidths;
			while (lpc.size() > 1 && lpc.back() == 0) lpc.pop_back();
			if (lpc.size() > 1) speech::get_formants(lpc, rate, freqs, bandwidths);
			std::vector<size_t> kept;
			for (size_t i = 0; i < freqs.size(); i++)
				if (freqs[i] > 1e-6 && freqs[i] < rate / 2 - 1e-6) kept.push_back(i);
			Array<double> out(intptr_t(kept.size()), 2, 0.0);
			for (size_t i = 0; i < kept.size(); i++)
			{
				out(intptr_t(i), 0) = freqs[kept[i]];
				out(intptr_t(i), 1) = bandwidths[kept[i]];
			}
			return to_numarray(out);
		});
	});

	rt.add_function("median_filter", [](Isolate &iso, const NumArray &a, intptr_t n) -> NumArray {
		return guarded(iso, [&] { return median_filter(a, n); });
	});

	rt.add_function("fft", [](Isolate &iso, const NumArray &samples) -> Table {
		return guarded(iso, [&] { return fft(samples, 0); });
	});
	rt.add_function("fft", [](Isolate &iso, const NumArray &samples, intptr_t n) -> Table {
		return guarded(iso, [&] {
			if (n < 1) throw error("[Value error] fft: the length must be positive, got %", n);
			return fft(samples, n);
		});
	});
	rt.add_function("inverse_fft", [](Isolate &iso, const Table &spectrum) -> NumArray {
		return guarded(iso, [&] { return inverse_fft(spectrum); });
	});

	rt.add_function("cross_correlation", [](Isolate &iso, const NumArray &x, const NumArray &y) -> Table {
		return guarded(iso, [&] { return cross_correlation(iso, x, y, nullptr); });
	});
	rt.add_function("cross_correlation", [](Isolate &iso, const NumArray &x, const NumArray &y, const Table &options) -> Table {
		return guarded(iso, [&] { return cross_correlation(iso, x, y, &options); });
	});

	rt.add_function("write_sound", [](Isolate &iso, const NumArray &samples, double rate, const String &path) -> Handle<Sound> {
		return guarded(iso, [&] { return write_sound(iso, samples, rate, path, nullptr); });
	});
	rt.add_function("write_sound", [](Isolate &iso, const NumArray &samples, double rate, const String &path,
	                                  const Table &options) -> Handle<Sound> {
		return guarded(iso, [&] { return write_sound(iso, samples, rate, path, &options); });
	});
	rt.add_function("write_sound", [](Isolate &iso, const List &channels, double rate, const String &path) -> Handle<Sound> {
		return guarded(iso, [&] { return write_sound(iso, channels_to_columns(channels), rate, path, nullptr); });
	});
	rt.add_function("write_sound", [](Isolate &iso, const List &channels, double rate, const String &path,
	                                  const Table &options) -> Handle<Sound> {
		return guarded(iso, [&] { return write_sound(iso, channels_to_columns(channels), rate, path, &options); });
	});
}

} // namespace phonometrica
