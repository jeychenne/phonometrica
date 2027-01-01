// Phonometrica — document-level natives shared by Project::initialize: the doc.path/label/length fields and the
// polymorphic load() (import-or-retrieve by path).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Header-only; included by project.cpp.

#ifndef PHONOMETRICA_FUNC_DOCUMENT_HPP
#define PHONOMETRICA_FUNC_DOCUMENT_HPP

#include <phon/runtime.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/project.hpp>
#include <phon/application/vfs.hpp>
#include <phon/application/data_table.hpp>
#include <phon/application/dataset.hpp>
#include <phon/utils/xlsx.hpp>

namespace phonometrica {

// ── Field access (doc.path, doc.label, doc.length) + load(path) ───────────────
//
// Fields registered on Document resolve for every subclass via the engine's
// base-chain lookup; a subclass's own field (e.g. Annotation's "path") wins.

inline void initialize_document_natives(Runtime &rt)
{
	using namespace bindings;

	rt.add_field<Document>("path", [](const Document &doc) -> String {
		return doc.path();
	});
	rt.add_field<Document>("label", [](const Document &doc) -> String {
		return doc.label();
	});
	// Every document has a description (the Properties panel's), not only datasets and concordances.
	rt.add_field<Document>("description", [](const Document &doc) -> String {
		return doc.description();
	});
	rt.add_function("set_description", [](Isolate &iso, Document &doc, const String &text) {
		guarded(iso, [&] { doc.set_description(text); return 0; });
	});
	rt.add_field<Document>("length", [](Isolate &iso, const Document &doc) -> intptr_t {
		// For DataTable subclasses (Dataset, Concordance), return row count.
		auto *dt = dynamic_cast<const DataTable*>(&doc);
		if (dt) return dt->row_count();
		iso.raise(String::format("[Index error] Document type \"%s\" has no member \"length\"",
		                         doc.class_name().data()), 0);
	});

	// load(path) -> Document: if the file is already in the project, return it;
	// otherwise import it into the project first, then return it. The return is
	// polymorphic (the dynamic class of the stored document).
	// `sheet` is the sheet of an XLSX file, or null. These files are read at once: the user must know at this point about the
	// cells that could not be read as expected.
	auto load_document = [](Isolate &iso, const String &path_arg, const String *sheet) -> Handle<Document> {
		return guarded(iso, [&] {
			auto *project = Project::get();
			if (!project) {
				throw error("No project is currently open");
			}

			String path = project->resolve_script_path(path_arg, "load");

			String sheet_name;
			if (sheet)
			{
				if (!DataTable::is_xlsx_file(path)) throw error("load: only an XLSX file has sheets");
				utils::XlsxReader reader(path);
				intptr_t index = 0;
				try { index = reader.sheet_index(*sheet); }
				catch (std::exception &e) { throw error("load: \"%\": %", path, e.what()); }
				sheet_name = reader.sheets()[size_t(index)].name;
			}

			auto &files = project->files();
			if (!files.contains(path))
			{
				project->import_file(path);
			}

			auto it = files.find(path);
			if (it == files.end()) {
				throw error("Could not load file \"%\"", path);
			}

			Handle<Document> doc = it->second;
			if (doc->is<Dataset>() && DataTable::is_xlsx_file(path))
			{
				auto *ds = static_cast<Dataset *>(doc.get());
				bool changed = false;
				if (sheet && !(ds->loaded() ? ds->loaded_sheet() == sheet_name : ds->sheet() == sheet_name))
				{
					// A file is a single dataset in a project: the latter now represents the other sheet.
					if (ds->loaded() && ds->data_modified())
						throw error("load: the dataset \"%\" represents another sheet of this file and has modifications that are "
						            "not saved", ds->label());
					ds->set_sheet(sheet_name);
					project->modify();
					changed = true;
				}
				if (!ds->loaded())
				{
					ds->open();
					if (!ds->reading_notes().empty())
						iso.write_error_output(utils::format("Warning: %:\n%\n", ds->label(), ds->reading_notes()));
				}
				if (changed) Project::updated();
			}

			return doc;
		});
	};
	rt.add_function("load", [load_document](Isolate &iso, const String &path) -> Handle<Document> {
		return load_document(iso, path, nullptr);
	});
	rt.add_function("load", [load_document](Isolate &iso, const String &path, const Table &options) -> Handle<Document> {
		String sheet;
		bool has_sheet = false;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			auto v = options.get(k);
			String key = k.is<String>() ? k.to<String>() : String("?");
			if (key != "sheet")
				iso.raise(String::format("[Value error] load options: unknown key \"%s\". Supported key: \"sheet\".", key.data()), 0);
			if (!v.is<String>() || v.to<String>().empty())
				iso.raise(String("[Type error] load: \"sheet\" must be the name of a sheet"), 0);
			sheet = v.to<String>();
			has_sheet = true;
		}
		return load_document(iso, path, has_sheet ? &sheet : nullptr);
	});

	// sheet_names(path) -> List: the sheets of an XLSX file, in the order of the tabs, including those that are hidden.
	rt.add_function("sheet_names", [](Isolate &iso, const String &path_arg) -> List {
		return guarded(iso, [&] {
			auto path = Project::get()->resolve_script_path(path_arg, "sheet_names");
			utils::XlsxReader reader(path);
			List names;
			for (auto &sheet : reader.sheets()) names.append(Variant::make(sheet.name));
			return names;
		});
	});
}

} // namespace phonometrica

#endif // PHONOMETRICA_FUNC_DOCUMENT_HPP
