// Phonometrica — implementation of zip.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <phon/error.hpp>
#include <phon/utils/zip.hpp>
#include <phon/third_party/zip/zip.h>

namespace phonometrica::utils {

void unzip(const String &archive, const String &dest_dir)
{
	int status = zip_extract(archive.data(), dest_dir.data(), nullptr, nullptr);
	if (status < 0)
	{
		const char *reason = zip_strerror(status);
		throw error("Cannot unpack the archive \"%\": %", archive, reason ? reason : "unknown error");
	}
}

static std::filesystem::path to_path(const String &s)
{
	return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(s.data()), (size_t) s.size()));
}

void zip(const String &archive, const std::vector<ZipEntry> &entries)
{
	auto check = [&archive](int status) {
		if (status < 0)
		{
			const char *reason = zip_strerror(status);
			throw error("Cannot write the archive \"%\": %", archive, reason ? reason : "unknown error");
		}
	};

	int status = 0;
	std::unique_ptr<zip_t, void (*)(zip_t *)> z(zip_openwitherror(archive.data(), ZIP_DEFAULT_COMPRESSION_LEVEL, 'w', &status), zip_close);
	if (!z)
	{
		check(status < 0 ? status : ZIP_EOPNFILE);
		return;
	}

	try
	{
		for (auto &entry : entries)
		{
			// The file is read here rather than by the library, which would copy its permissions: a file that is
			// read-only on the computer of the author would be so for every user.
			std::ifstream in(to_path(entry.path), std::ios::binary);
			if (!in) {
				throw error("Cannot read file \"%\"", entry.path);
			}
			std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			if (in.bad()) {
				throw error("Cannot read file \"%\"", entry.path);
			}
			check(zip_entry_open(z.get(), entry.name.data()));
			check(zip_entry_write(z.get(), content.data(), content.size()));
			check(zip_entry_close(z.get()));
		}
	}
	catch (...)
	{
		z.reset();
		std::error_code ec;
		std::filesystem::remove(to_path(archive), ec);
		throw;
	}
}

} // namespace phonometrica::utils
