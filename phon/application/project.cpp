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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <phon/regex.hpp>
#include <phon/runtime.hpp>
#include <set>
#include <phon/application/transcriber.hpp>
#include <phon/application/project.hpp>
#include <phon/application/signal_functions.hpp>
#include <phon/application/conc/column_import.hpp>
#include <phon/application/relink.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/property.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/application/constants.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/text.hpp>

#include <phon/application/conc/formant_query.hpp>
#include <phon/application/conc/pitch_query.hpp>
#include <phon/application/conc/intensity_query.hpp>
#include <phon/application/conc/spectral_moments_query.hpp>
#include <phon/application/conc/voice_quality_query.hpp>
#include <phon/application/spectrum.hpp>
#include <phon/application/protocol_file.hpp>
#include <phon/application/process.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/script_events.hpp>
#include <phon/application/layer_agreement.hpp>
#include <phon/application/protocol_apply.hpp>
#include <phon/application/plugin_resources.hpp>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/phonetizer.hpp>
#include <phon/application/tagger.hpp>
#include <phon/analysis/model.hpp>
#include <phon/analysis/formula.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/func_document.hpp>

namespace phonometrica {

std::unique_ptr<Project> Project::instance;

static String emit_name("emit");
static String annotation_imported("__SIGNAL_ANNOTATION_IMPORTED");
static String sound_imported("__SIGNAL_SOUND_IMPORTED");
static String annotation_loaded("__SIGNAL_ANNOTATION_LOADED");
static String sound_loaded("__SIGNAL_SOUND_LOADED");
static String script_loaded("__SIGNAL_SCRIPT_LOADED");
static String dataset_loaded("__SIGNAL_DATASET_LOADED");
static String project_loaded("__SIGNAL_PROJECT_LOADED");
// application variables
static const std::string_view VAR_APPDIR("$PHON_APPDIR");
static const std::string_view VAR_HOME("$HOME");
static const std::string_view VAR_PROJECT("$PHON_PROJECT");


void Project::open(String path)
{
    close();
    set_path(std::move(path));
    load();
}

Project::Project(Runtime &rt, String path) :
		rt(rt),
		m_corpus(Handle<Directory>::make(nullptr, "Corpus")),
		m_bookmarks(Handle<Directory>::make(nullptr, "Bookmarks")),
		m_scripts(Handle<Directory>::make(nullptr, "Scripts")),
        m_data(Handle<Directory>::make(nullptr, "Data tables")),
		m_analyses(Handle<Directory>::make(nullptr, "Analyses")),
		m_queries(Handle<Directory>::make(nullptr, "Queries")),
		m_notes(Handle<Directory>::make(nullptr, "Notes"))
{
	if (path.empty())
	{
		create_uuid();
	}
	else
	{
		set_path(std::move(path));
		load();
	}

	initialized();
}

Project::~Project()
{
}

Project *Project::get()
{
	return instance.get();
}

void Project::destroy()
{
	instance.reset();
}

bool Project::modified() const
{
	return m_modified || m_corpus->modified() || m_scripts->modified() || m_bookmarks->modified() || m_data->modified() || m_queries->modified() || m_notes->modified();
}

const String &Project::path() const
{
	return m_path;
}

bool Project::has_path() const
{
	return !m_path.empty();
}

void Project::set_path(String value)
{
	value = filesystem::nativize(value);
	m_directory = filesystem::directory_name(value);
	m_path = std::move(value);
}

void Project::save(String path)
{
	// If the project cannot be saved under its new name, it keeps the old one.
	String old_path = m_path;
	set_path(std::move(path));
	try
	{
		save();
	}
	catch (...)
	{
		if (old_path.empty())
		{
			m_path = String();
			m_directory = String();
		}
		else
		{
			set_path(std::move(old_path));
		}
		throw;
	}
}

void Project::save()
{
	// A dataset that cannot be saved in its file (see Dataset::can_save_in_place()) stops here, before anything is written:
	// writing the project would discard its modifications.
	for (auto &ds : get_datasets())
	{
		if (ds->has_path() && ds->data_modified() && !ds->can_save_in_place())
			throw ds->save_in_place_error();
	}

	start_activity();
	m_saving = true;
	m_metadata_failures.clear();
	try
	{
		// TextGrids that must contain their metadata and do not yet, such as those of a project made before the user
		// chose it in the preferences.
		for (auto &annot : get_files<Annotation>(*m_corpus))
			annot->require_metadata_tier();

		// Save content before writing the project, because write() will reset modifications on all VFiles.
		m_corpus->save_content();
		m_scripts->save_content();
		m_data->save_content();
		m_queries->save_content();
		m_notes->save_content();

		write();
	}
	catch (...)
	{
		// The project stays modified: the error is reported by the caller.
		m_saving = false;
		notify_update();
		stop_activity();
		throw;
	}

	m_modified = false;
	m_saving = false;

	notify_update();
	stop_activity();

	if (!m_metadata_failures.empty())
	{
		// The list is capped, as in bind_annotations().
		const size_t limit = 10;
		auto count = m_metadata_failures.size();
		std::string msg = utils::format("The metadata of % TextGrid(s) could not be stored in the file. It is still stored in "
		                                "the project.\n", (intptr_t) count);
		for (size_t i = 0; i < std::min(count, limit); i++)
			msg += "\n  - " + m_metadata_failures[i];
		if (count > limit)
			msg += utils::format("\n\n... and % more.", (intptr_t) (count - limit));
		m_metadata_failures.clear();
		notify_error(msg);
	}
}

bool Project::report_metadata_failure(const String &path, const char *reason)
{
	if (!m_saving)
		return false;
	std::string line(path.data(), size_t(path.size()));
	m_metadata_failures.push_back(line + ": " + reason);
	return true;
}

void Project::load()
{
	try
	{
		assert(!m_path.empty());
		assert(m_accumulator.empty());
		start_activity();

		xml_document doc;
		xml_node root = read_xml(doc, m_path);

		static const std::string_view project_tag("Phonometrica");
		static const std::string_view class_tag("Project");
		static const std::string_view corpus_tag("Corpus");
		static const std::string_view meta_tag("Metadata");
		static const std::string_view queries_tag("Queries");
		static const std::string_view scripts_tag("Scripts");
		static const std::string_view bookmarks_tag("Bookmarks");
		static const std::string_view data_tag("Data");
		static const std::string_view analyses_tag("Analyses");
		static const std::string_view notes_tag("Notes");

		if (root.name() != project_tag) {
			throw error("[Input/Output] Invalid XML project root");
		}

		auto attr = root.attribute("class");

		if (!attr || attr.as_string() != class_tag) {
			throw error("[Input/Output] Expected a Project file, got a % file instead", attr.as_string());
		}

		attr = root.attribute("label");
		if (attr) {
			m_label = attr.value();
		}

		// Read first: the other sections are read more leniently in a project saved by a version older than 0.9.
		parse_program_version(root);

		for (auto node = root.first_child(); node; node = node.next_sibling())
		{
			if (node.name() == corpus_tag)
			{
				parse_corpus(node, m_corpus.get());
			}
			else if (node.name() == meta_tag)
			{
				parse_metadata(node);
			}
			else if (node.name() == queries_tag)
			{
				parse_queries(node, m_queries.get());
			}
			else if (node.name() == scripts_tag)
			{
				parse_scripts(node, m_scripts.get());
			}
			else if (node.name() == bookmarks_tag)
			{
				parse_bookmarks(node, m_bookmarks.get());
			}
			else if (node.name() == data_tag)
			{
				parse_data(node, m_data.get());
			}
			else if (node.name() == analyses_tag)
			{
				parse_data(node, m_analyses.get());
			}
			else if (node.name() == notes_tag)
			{
				parse_notes(node, m_notes.get());
			}
		}

		bind_annotations();
		notify_update();
		stop_activity();

		// The files are announced once the project is complete: their properties are known, the annotations have their
		// sound, and a function connected to the signal can use the project. A copy, since it may also change the project.
		std::vector<Handle<Document>> files;
		for (auto &entry : m_files) files.push_back(entry.second);
		for (auto &file : files)
		{
			try {
				emit_loaded(file);
			}
			catch (std::exception &e) {
				notify_error(e.what());
			}
		}
        emit_signal(project_loaded);

		// First, since it explains the problems that may follow.
		if (m_legacy)
			legacy_project_loaded();

		if (!missing_files().empty())
			missing_files_found();

		if (!m_skipped_bookmarks.empty())
		{
			std::string msg = utils::format("% bookmark(s) could not be read:", (intptr_t) m_skipped_bookmarks.size());
			for (auto &reason : m_skipped_bookmarks)
			{
				msg += "\n  - ";
				msg += reason.data();
			}
			m_skipped_bookmarks.clear();
			notify_error(msg);
		}
	}
	catch (std::exception &e)
	{
		close();
		notify_error(e.what());
		throw;
	}
}

const Handle<Directory> & Project::corpus() const
{
	return m_corpus;
}

const Handle<Directory> & Project::bookmarks() const
{
	return m_bookmarks;
}

const Handle<Directory> & Project::scripts() const
{
	return m_scripts;
}

void Project::parse_corpus(xml_node root, Directory *folder)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Directory") || node.name() == str("VFolder"))
		{
			String label;
			auto attr = node.attribute("label");
			if (attr) label = attr.value();
			auto subfolder = Handle<Directory>::make(folder, std::move(label));
			auto sub = subfolder.get();
			folder->append(std::move(subfolder), false);

			parse_corpus(node, sub);
		}
		// Versions older than 0.9 wrote <VFile> nodes, and both wrote the path as the node's text instead of a <Path>
		// child (their metadata was stored in a separate database, which is not read).
		else if (node.name() == str("Document") || node.name() == str("VFile"))
		{
			auto attr = node.attribute("class");
			if (!attr) throw error("Invalid Document node: missing class attribute");
			std::string_view cls(attr.value());

			auto path_node = node.child("Path");
			String path(path_node ? path_node.text().get() : node.text().get());
			interpolate(path, m_directory);

			// Not found: kept as a missing file, to be located later.
			if (add_missing_file(node, folder, path))
				continue;

			try
			{
				Handle<Document> vfile;

				if (cls == "Annotation")
				{
					auto annot = Handle<Annotation>::make(folder, std::move(path));
					vfile = handle_cast<Document>(annot);
				}
				else if (cls == "Sound")
				{
					auto sound = Handle<Sound>::make(folder, std::move(path));
					vfile = handle_cast<Document>(sound);
				}
				else
				{
					throw error("Invalid Document type: %", cls);
				}

				// Read inline metadata from the project file. A native annotation keeps its metadata in its own file
				// (read when it was created): projects written before 1.0 stored it here too, and what is only here
				// moves to the annotation file at the next save. A TextGrid can also contain its metadata.
				auto meta_child = node.child("Metadata");
				if (meta_child)
				{
					auto *annot = dynamic_cast<Annotation *>(vfile.get());
					if (annot)
						annot->merge_project_metadata(meta_child);
					else
						vfile->metadata_from_xml(meta_child);
				}

				register_file(vfile->path(), vfile);
				folder->append(vfile, false);
			}
			catch (std::exception &e)
			{
				auto msg = String::format("Skipping missing or unreadable file: %s", e.what());
				notify_error(msg);
			}
		}
		else
		{
			throw error("Invalid file system node in project");
		}
	}
}

void Project::register_file(const String &path, Handle<Document> file)
{
	if (m_files.find(path) == m_files.end())
	{
		m_files.emplace(path, std::move(file));
	}
}

void Project::document_moved(const String &old_path, const Handle<Document> &file)
{
	auto it = m_files.find(old_path);
	if (it != m_files.end() && it->second.get() == file.get())
	{
		m_files.erase(old_path);
		m_relinked[old_path] = file->path();
	}
	m_relinked.erase(file->path());
	register_file(file->path(), file);
	m_modified = true;
}

void Project::parse_metadata(xml_node root)
{
	static const std::string_view changelog_tag("Changelog");
	static const std::string_view bookmarks_tag("Bookmarks");
	static const std::string_view uuid_tag("UUID");

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == changelog_tag)
		{
			parse_changelog(node);
		}
			// Projects in version 1.x put the bookmarks in the metadata, so we must remain backward-compatible.
		else if (node.name() == bookmarks_tag)
		{
			parse_bookmarks(node, m_bookmarks.get());
		}
		else if (node.name() == std::string_view("Relinked"))
		{
			for (auto file = node.child("File"); file; file = file.next_sibling("File"))
			{
				String from = file.attribute("from").as_string(), to = file.attribute("to").as_string();
				interpolate(from, m_directory);
				interpolate(to, m_directory);
				if (!from.empty() && !to.empty())
					m_relinked[from] = to;
			}
		}
		else if (node.name() == uuid_tag)
		{
			// Restore the project's UUID.
			String id = node.text().get();

			if (!id.empty())
			{
				m_uuid = std::move(id);
			}
		}

		// The program version is read before anything else, by parse_program_version().
	}
}

void Project::parse_scripts(xml_node root, Directory *folder)
{
	using str = std::string_view;
	static const std::string_view script_tag("Script");

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Directory") || node.name() == str("VFolder"))
		{
			String label;
			auto attr = node.attribute("label");
			if (attr) label = attr.value();
			auto subfolder = Handle<Directory>::make(folder, std::move(label));
			auto sub = subfolder.get();
			folder->append(std::move(subfolder), false);

			parse_scripts(node, sub);
		}
		else if (node.name() == str("Document") || node.name() == str("VFile"))
		{
			auto attr = node.attribute("class");
			if (!attr) throw error("Invalid VFile node");
			std::string_view cls(attr.value());

			// Read the file path from the <Path> child node (same format as parse_corpus).
			// Fall back to node.text() for backward compatibility with older project files.
			String path;
			auto path_node = node.child("Path");
			if (path_node) {
				path = path_node.text().get();
			}
			else {
				path = node.text().get();
			}
			interpolate(path, m_directory);

			// Not found: kept as a missing file, to be located later.
			if (add_missing_file(node, folder, path))
				continue;

			try
			{
				if (cls == script_tag)
				{
					// A script keeps its metadata in its text (read when it was created). Versions before 1.0 stored it here.
					auto script = Handle<Script>::make(folder, std::move(path));
					if (auto meta_child = node.child("Metadata"))
						script->merge_project_metadata(meta_child);
					folder->append(script, false);
					register_file(script->path(), script);
				}
				else
				{
					throw error("Invalid class \"%\" in VFile XML entry", node.name());
				}
			}
			catch (std::exception &e)
			{
				auto msg = String::format("Skipping missing or unreadable file: %s", e.what());
				notify_error(msg);
			}
		}
	}
}

void Project::parse_queries(xml_node root, Directory *folder)
{
	using str = std::string_view;
	static const std::string_view text_query_tag("Query");
	static const std::string_view formant_query_tag("FormantQuery");
	static const std::string_view pitch_query_tag("PitchQuery");
	static const std::string_view intensity_query_tag("IntensityQuery");
	static const std::string_view spectral_moments_query_tag("SpectralMomentsQuery");
	static const std::string_view voice_quality_query_tag("VoiceQualityQuery");
	static const std::string_view protocol_tag("CodingProtocol");

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Directory") || node.name() == str("VFolder"))
		{
			String label;
			auto attr = node.attribute("label");
			if (attr) label = attr.value();
			auto subfolder = Handle<Directory>::make(folder, std::move(label));
			auto sub = subfolder.get();
			folder->append(std::move(subfolder), false);

			parse_queries(node, sub);
		}
		else if (node.name() == str("Document") || node.name() == str("VFile"))
		{
			auto attr = node.attribute("class");
			if (!attr) throw error("Invalid VFile node");
			std::string_view cls(attr.value());

			// Read the file path from the <Path> child node (same format as parse_corpus).
			// Fall back to node.text() for backward compatibility with older project files.
			String path;
			auto path_node = node.child("Path");
			if (path_node) {
				path = path_node.text().get();
			}
			else {
				path = node.text().get();
			}
			interpolate(path, m_directory);

			// Not found: kept as a missing file, to be located later.
			if (add_missing_file(node, folder, path))
				continue;

			try
			{
				if (cls == text_query_tag)
				{
					auto query = Handle<Query>::make(folder, std::move(path));

					// Read inline metadata from the project file.
					auto meta_child = node.child("Metadata");
					if (meta_child) {
						query->metadata_from_xml(meta_child);
					}

					folder->append(query, false);
					register_file(query->path(), query);
				}
				else if (cls == formant_query_tag)
				{
					auto query = Handle<FormantQuery>::make(folder, std::move(path));

					auto meta_child = node.child("Metadata");
					if (meta_child) {
						query->metadata_from_xml(meta_child);
					}

					folder->append(query, false);
					register_file(query->path(), query);
				}
				else if (cls == pitch_query_tag)
				{
					auto query = Handle<PitchQuery>::make(folder, std::move(path));

					auto meta_child = node.child("Metadata");
					if (meta_child) {
						query->metadata_from_xml(meta_child);
					}

					folder->append(query, false);
					register_file(query->path(), query);
				}
				else if (cls == intensity_query_tag)
				{
					auto query = Handle<IntensityQuery>::make(folder, std::move(path));

					auto meta_child = node.child("Metadata");
					if (meta_child) {
						query->metadata_from_xml(meta_child);
					}

					folder->append(query, false);
					register_file(query->path(), query);
				}
				else if (cls == spectral_moments_query_tag)
				{
					auto query = Handle<SpectralMomentsQuery>::make(folder, std::move(path));

					auto meta_child = node.child("Metadata");
					if (meta_child) {
						query->metadata_from_xml(meta_child);
					}

					folder->append(query, false);
					register_file(query->path(), query);
				}
				else if (cls == voice_quality_query_tag)
				{
					auto query = Handle<VoiceQualityQuery>::make(folder, std::move(path));

					auto meta_child = node.child("Metadata");
					if (meta_child) {
						query->metadata_from_xml(meta_child);
					}

					folder->append(query, false);
					register_file(query->path(), query);
				}
				else if (cls == protocol_tag)
				{
					auto protocol = Handle<ProtocolFile>::make(folder, std::move(path));

					auto meta_child = node.child("Metadata");
					if (meta_child) {
						protocol->metadata_from_xml(meta_child);
					}

					folder->append(protocol, false);
					register_file(protocol->path(), protocol);
				}
				else
				{
					throw error("Invalid query type \"%\" in VFile XML entry", cls);
				}
			}
			catch (std::exception &e)
			{
				auto msg = String::format("Skipping missing or unreadable file: %s", e.what());
				notify_error(msg);
			}
		}
	}

}

void Project::parse_data(xml_node root, Directory *folder)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Directory") || node.name() == str("VFolder"))
		{
			String label;
			auto attr = node.attribute("label");
			if (attr) label = attr.value();
			auto subfolder = Handle<Directory>::make(folder, std::move(label));
			auto sub = subfolder.get();
			folder->append(std::move(subfolder), false);

			parse_data(node, sub);
		}
		else if (node.name() == str("Document") || node.name() == str("VFile"))
		{
			auto attr = node.attribute("class");
			if (!attr) throw error("Invalid VFile node");
			std::string_view cls(attr.value());

			// Read the file path from the <Path> child node (same format as parse_corpus).
			// Fall back to node.text() for backward compatibility with older project files.
			String path;
			auto path_node = node.child("Path");
			if (path_node) {
				path = path_node.text().get();
			}
			else {
				path = node.text().get();
			}
			interpolate(path, m_directory);

			// Not found: kept as a missing file, to be located later.
			if (add_missing_file(node, folder, path))
				continue;

			try
			{
				if (cls == str("Dataset"))
				{
					auto dataset = Handle<Dataset>::make(folder, std::move(path));
					dataset->from_xml(node, m_directory);
					folder->append(dataset, false);
					register_file(dataset->path(), dataset);
				}
				else if (cls == std::string_view("Concordance"))
				{
					auto conc = Handle<Concordance>::make(folder, std::move(path));
					conc->from_xml(node, m_directory);
					folder->append(conc, false);
					register_file(conc->path(), conc);
				}
				else if (cls == std::string_view("Analysis"))
				{
					auto analysis = Handle<Analysis>::make(folder, std::move(path));
					folder->append(analysis, false);
					register_file(analysis->path(), analysis);
				}
				else
				{
					throw error("Invalid class \"%\" in Document XML entry", cls);
				}
			}
			catch (std::exception &e)
			{
				auto msg = String::format("Skipping missing or unreadable file: %s", e.what());
				notify_error(msg);
			}
		}
	}
}

void Project::parse_notes(xml_node root, Directory *folder)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Directory") || node.name() == str("VFolder"))
		{
			String label;
			auto attr = node.attribute("label");
			if (attr) label = attr.value();
			auto subfolder = Handle<Directory>::make(folder, std::move(label));
			auto sub = subfolder.get();
			folder->append(std::move(subfolder), false);

			parse_notes(node, sub);
		}
		else if (node.name() == str("Document") || node.name() == str("VFile"))
		{
			String path;
			auto path_node = node.child("Path");
			if (path_node) {
				path = path_node.text().get();
			}
			else {
				path = node.text().get();
			}
			interpolate(path, m_directory);

			// Not found: kept as a missing file, to be located later.
			if (add_missing_file(node, folder, path))
				continue;

			try
			{
				// A note keeps its metadata in its front matter (read when it was created). Projects written before 1.0
				// stored it here: it moves to the note at the next save.
				auto note = Handle<Note>::make(folder, std::move(path));
				if (auto meta_child = node.child("Metadata"))
					note->merge_project_metadata(meta_child);
				folder->append(note, false);
				register_file(note->path(), note);
			}
			catch (std::exception &e)
			{
				auto msg = String::format("Skipping missing or unreadable file: %s", e.what());
				notify_error(msg);
			}
		}
	}
}

void Project::parse_bookmarks(xml_node root, Directory *folder)
{
	using str = std::string_view;
	static const std::string_view bookmark_tag("Bookmark");

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Directory") || node.name() == str("VFolder"))
		{
			String label;
			auto attr = node.attribute("label");
			if (attr) label = attr.value();
			auto subfolder = Handle<Directory>::make(folder, std::move(label));
			auto sub = subfolder.get();
			folder->append(std::move(subfolder), false);

			parse_bookmarks(node, sub);
		}
		else if (node.name() == bookmark_tag)
		{
			// A bookmark that can't be read is skipped in a project saved by a version older than 0.9, so that the rest
			// of the project can still be loaded.
			try
			{
				auto attr = node.attribute("type");

				// Phonomotrica < 0.8 used AnnotationStamp instead of TimeStamp
				std::string_view type(attr ? attr.value() : "");

				if (type == std::string_view("TimeStamp") || type == std::string_view("AnnotationStamp"))
				{
					auto title_node = node.child("Title");
					auto notes_node = node.child("Notes");
					auto match_node = node.child("Match");
					auto left_node  = node.child("LeftContext");
					auto right_node = node.child("RightContext");
					auto file_node  = node.child("Annotation");
					auto start_node = node.child("Start");
					auto end_node   = node.child("End");

					auto layer_node = node.child("Layer");
					// Dolmen 1 used Tier instead of Layer.
					if (!layer_node) layer_node = node.child("Tier");

					// Note: Left and right are optional.
					if (!title_node || !notes_node || !match_node || !file_node || !start_node || !end_node ||
					    !layer_node) {
						throw error("Invalid annotation stamp");
					}

					String title(title_node.text().get());
					String notes(notes_node.text().get());
					String path(file_node.text().get());
					String match(match_node.text().get());

					String left, right;
					if (left_node) left = left_node.text().get();
					if (right_node) right = right_node.text().get();

					size_t layer = layer_node.text().as_uint();
					double start = start_node.text().as_double();
					double end = end_node.text().as_double();

					interpolate(path, directory());
					auto file = get_file_handle(path, "needed by bookmark");

					if (file->is<Annotation>())
					{
						auto annot = handle_cast<Annotation>(file);
						auto bookmark = Handle<TimeStamp>::make(folder, title, std::move(annot), layer, start, end,
						        match, std::make_pair(std::move(left), std::move(right)));
						bookmark->set_notes(notes, false);
						folder->append(std::move(bookmark), false);
					}
					else
					{
						throw error("Invalid file type in Bookmark \"%\": expected Annotation, got %", title,
						            file->class_name());
					}
				}
				else
				{
					throw error("Invalid bookmark type");
				}
			}
			catch (std::exception &e)
			{
				if (!m_legacy) throw;
				m_skipped_bookmarks.emplace_back(e.what());
			}
		}
	}
}

const Handle<Document> & Project::get_file_handle(const String &path, std::string_view msg)
{
	auto it = m_files.find(path);

	if (it == m_files.end()) {
		throw error("File \"%\" does not belong to the project: %", path, msg);
	}

	return it->second;
}

void Project::parse_program_version(xml_node root)
{
	m_program_version[0] = -1;
	m_program_version[1] = m_program_version[2] = 0;

	auto node = root.child("Metadata").child("ProgramVersion");

	if (node)
	{
		m_program_version[0] = node.attribute("major").as_int(-1);
		m_program_version[1] = node.attribute("minor").as_int(0);
		m_program_version[2] = node.attribute("micro").as_int(0);
	}

	// A file that doesn't say which version saved it (one written by hand, say) is read as a current one.
	auto major = m_program_version[0], minor = m_program_version[1];
	m_legacy = (major == 0 && minor < 9);
}

String Project::program_version() const
{
	if (m_program_version[0] < 0)
		return String();

	return String::format("%d.%d.%d", m_program_version[0], m_program_version[1], m_program_version[2]);
}

bool Project::is_legacy() const
{
	return m_legacy;
}

void Project::parse_changelog(xml_node root)
{
	m_changelog.from_xml(root);
}

const String &Project::directory() const
{
	return m_directory;
}

void Project::write_corpus(xml_node root)
{
	auto attr = root.append_attribute("size");
	attr.set_value(m_corpus->size());

	for (auto &file : *m_corpus) {
		file->to_xml(root);
	}
}

void Project::write_metadata(xml_node root)
{
	auto id_node = root.append_child("UUID");
	auto data = id_node.append_child(node_pcdata);
	data.set_value(uuid().data());

	auto version_node = root.append_child("ProgramVersion");
	auto major_attr = version_node.append_attribute("major");
	major_attr.set_value((int)PHON_VERSION_MAJOR);
	auto minor_attr = version_node.append_attribute("minor");
	minor_attr.set_value((int)PHON_VERSION_MINOR);
	auto micro_attr = version_node.append_attribute("micro");
	micro_attr.set_value((int)PHON_VERSION_MICRO);

	m_changelog.to_xml(root);

	// Files that were moved and found again: other files (concordances, analyses) may refer to their old path.
	if (!m_relinked.empty())
	{
		auto relinked = root.append_child("Relinked");
		for (auto &move : m_relinked)
		{
			String from = move.first, to = move.second;
			compress(from, m_directory);
			compress(to, m_directory);
			auto file = relinked.append_child("File");
			file.append_attribute("from").set_value(from.data());
			file.append_attribute("to").set_value(to.data());
		}
	}
}

void Project::write_bookmarks(xml_node root)
{
	for (auto &file : *m_bookmarks) {
		file->to_xml(root);
	}
}

void Project::write_scripts(xml_node root)
{
	for (auto &file : *m_scripts) {
		file->to_xml(root);
	}
}

void Project::write_data(xml_node root)
{
	for (auto &file : *m_data) {
		file->to_xml(root);
	}
}

void Project::write_analyses(xml_node root)
{
	for (auto &file : *m_analyses) {
		file->to_xml(root);
	}
}

void Project::write_queries(xml_node root)
{
	for (auto &file : *m_queries) {
		file->to_xml(root);
	}
}

void Project::write_notes(xml_node root)
{
	for (auto &file : *m_notes) {
		file->to_xml(root);
	}
}

void Project::write()
{
	assert(has_path());
	xml_document doc;
	auto root = doc.append_child("Phonometrica");
	root.append_attribute("class").set_value("Project");
    if (!m_label.empty()) {
    	root.append_attribute("label").set_value(m_label.data());
    }

	// Metadata must come first, so that we can get the metadata file's UUID.
	auto meta_node = root.append_child("Metadata");
	write_metadata(meta_node);

	auto fs_node = root.append_child("Corpus");
	write_corpus(fs_node);

	auto queries_node = root.append_child("Queries");
	write_queries(queries_node);

	auto scripts_node = root.append_child("Scripts");
	write_scripts(scripts_node);

	auto data_node = root.append_child("Data");
	write_data(data_node);

	auto analyses_node = root.append_child("Analyses");
	write_analyses(analyses_node);

	auto bookmarks_node = root.append_child("Bookmarks");
	write_bookmarks(bookmarks_node);

	auto notes_node = root.append_child("Notes");
	write_notes(notes_node);

	// Saved atomically: if this throws, the previous project file is intact and nothing below runs, so the
	// project and its folders stay marked as modified.
	write_xml(doc, m_path);

	m_changelog.reset_modifications();
	m_corpus->discard_changes();
	m_queries->discard_changes();
	m_scripts->discard_changes();
	m_data->discard_changes();
	m_analyses->discard_changes();
	m_bookmarks->discard_changes();
	m_notes->discard_changes();
}

bool Project::add_file(String path, const Handle<Directory> &parent, FileType type, bool importing)
{
	if (m_files.find(path) != m_files.end())
	{
		return set_import_flag();
	}

	auto ext = filesystem::ext(path, true);

	Handle<Document> vfile;

	if ((ext == PHON_EXT_ANNOTATION || ext == ".textgrid") && (static_cast<int>(type)&static_cast<int>(FileType::Annotation)))
	{
	    auto annot = Handle<Annotation>::make(parent.get(), std::move(path));
		vfile = handle_cast<Document>(annot);
		parent->append(vfile);
	}
	else if (Sound::supports_format(ext) && (static_cast<int>(type)&static_cast<int>(FileType::Sound)))
	{
	    auto sound = Handle<Sound>::make(parent.get(), std::move(path));
		vfile = handle_cast<Document>(sound);
		parent->append(vfile);
	}
	else if (ext == PHON_EXT_QUERY)
	{
		Directory *p = m_queries.get();
		Handle<Query> query;

		if (static_cast<int>(type) & static_cast<int>(FileType::Query))
		{
			if (parent->toplevel() == p) {
				p = parent.get();
			}
		}
		else
		{
			return set_import_flag();
		}

		auto query_type = get_query_type(path);
		if (query_type == Query::Type::Text)
		{
			query = Handle<Query>::make(p, std::move(path));
		}
		else if (query_type == Query::Type::Formant)
		{
			query = Handle<FormantQuery>::make(p, std::move(path));
		}
		else if (query_type == Query::Type::Pitch)
		{
			query = Handle<PitchQuery>::make(p, std::move(path));
		}
		else if (query_type == Query::Type::Intensity)
		{
			query = Handle<IntensityQuery>::make(p, std::move(path));
		}
		else if (query_type == Query::Type::SpectralMoments)
		{
			query = Handle<SpectralMomentsQuery>::make(p, std::move(path));
		}
		else if (query_type == Query::Type::VoiceQuality)
		{
			query = Handle<VoiceQualityQuery>::make(p, std::move(path));
		}
		else
		{
			throw error("Cannot parse query file: unsupported query type");
		}

		vfile = handle_cast<Document>(query);
		p->append(vfile);
	}
	else if (ext == PHON_EXT_PROTOCOL)
	{
		// A coding protocol is listed with the queries.
		Directory *p = m_queries.get();

		if (static_cast<int>(type) & static_cast<int>(FileType::Query))
		{
			if (parent->toplevel() == p) {
				p = parent.get();
			}
		}
		else
		{
			return set_import_flag();
		}

		auto protocol = Handle<ProtocolFile>::make(p, std::move(path));
		vfile = handle_cast<Document>(protocol);
		p->append(vfile);
	}
	else if (ext == PHON_EXT_CONCORDANCE)
	{
		Directory *p = m_data.get();

		if (static_cast<int>(type) & static_cast<int>(FileType::Dataset))
		{
			if (parent->toplevel() == p) {
				p = parent.get();
			}
		}
		else
		{
			return set_import_flag();
		}

		auto conc = Handle<Concordance>::make(p, std::move(path));
		vfile = handle_cast<Document>(conc);
		p->append(vfile);
	}
	else if (ext == ".csv" || ext == ".tsv" || ext == ".xlsx")
	{
		Directory *p = m_data.get();

		if (static_cast<int>(type) & static_cast<int>(FileType::Dataset))
		{
			if (parent->toplevel() == p) {
				p = parent.get();
			}
		}
		else
		{
			return set_import_flag();
		}

		auto dataset = Handle<Dataset>::make(p, std::move(path));
		vfile = handle_cast<Document>(dataset);
		p->append(vfile);
	}
	else if (ext == PHON_EXT_ANALYSIS)
	{
		Directory *p = m_analyses.get();
		auto analysis = Handle<Analysis>::make(p, std::move(path));
		vfile = handle_cast<Document>(analysis);
		p->append(vfile);
	}
	else if ((ext == PHON_EXT_SCRIPT || ext == ".phon-script"))
	{
		Directory *p = m_scripts.get();

		if (static_cast<int>(type) & static_cast<int>(FileType::Script))
		{
			if (parent->toplevel() == p) {
				p = parent.get();
			}
		}
		else
		{
			return set_import_flag();
		}

        auto script = Handle<Script>::make(p, std::move(path));
		vfile = handle_cast<Document>(script);
		p->append(vfile);
	}
	else if (ext == PHON_EXT_NOTE || ext == PHON_EXT_MARKDOWN)
	{
		Directory *p = m_notes.get();

		if (static_cast<int>(type) & static_cast<int>(FileType::Note))
		{
			if (parent->toplevel() == p) {
				p = parent.get();
			}
		}
		else
		{
			return set_import_flag();
		}

		auto note = Handle<Note>::make(p, std::move(path));
		vfile = handle_cast<Document>(note);
		p->append(vfile);
	}
	else
	{
		return set_import_flag(); // Ignore unknown files

	}
	register_file(vfile->path(), vfile);
	emit_loaded(vfile);
	if (importing) emit_imported(vfile);

	return true;
}

// The folders that lead to a file, from the root of the disk, without the separators and the references to "." and "..".
static std::vector<std::string> disk_folders(const String &path)
{
	const auto generic = filesystem::genericize(filesystem::directory_name(path));
	std::vector<std::string> result;
	std::string_view rest(generic.data(), size_t(generic.size()));
	while (!rest.empty())
	{
		auto end = rest.find('/');
		auto name = rest.substr(0, end);
		if (name == "..") {
			if (!result.empty()) result.pop_back();
		}
		else if (!name.empty() && name != ".") {
			result.emplace_back(name);
		}
		rest = (end == std::string_view::npos) ? std::string_view() : rest.substr(end + 1);
	}
	return result;
}

static bool is_named(const Directory &folder, const std::string &name)
{
	auto label = folder.label();
	return std::string_view(label.data(), size_t(label.size())) == name;
}

// Among the subfolders of `parent`, at any depth, the one that lists the most files of the disk folder `location`.
static void find_folder_of(const Directory &parent, const std::vector<std::string> &location, Directory *&best, int &best_count)
{
	for (auto &elem : parent)
	{
		auto *folder = dynamic_cast<Directory *>(elem.get());
		if (!folder)
			continue;
		int count = 0;
		for (auto &child : *folder)
		{
			auto *doc = dynamic_cast<Document *>(child.get());
			if (doc && doc->has_path() && disk_folders(doc->path()) == location) count++;
		}
		if (count > best_count)
		{
			best = folder;
			best_count = count;
		}
		find_folder_of(*folder, location, best, best_count);
	}
}

Directory *Project::find_matching_folder(const String &path, const Document &source) const
{
	const auto target = disk_folders(path);

	// A folder of the project that already lists files of the same disk folder.
	Directory *folder = nullptr;
	int count = 0;
	find_folder_of(*m_corpus, target, folder, count);
	if (folder)
		return folder;

	// Otherwise, a folder with the same name and the same position relative to the source, even if it is empty: go up
	// from the folder of the source as long as the project has the same structure as the disk, then down.
	auto current = disk_folders(source.path());
	folder = source.parent();
	auto is_ancestor = [&] {
		return current.size() <= target.size() && std::equal(current.begin(), current.end(), target.begin());
	};
	while (folder && !is_ancestor())
	{
		if (folder == m_corpus.get() || !is_named(*folder, current.back()))
			return nullptr;
		current.pop_back();
		folder = folder->parent();
	}
	for (size_t i = current.size(); folder && i < target.size(); i++)
	{
		Directory *next = nullptr;
		for (auto &elem : *folder)
		{
			auto *child = dynamic_cast<Directory *>(elem.get());
			if (child && is_named(*child, target[i]))
			{
				next = child;
				break;
			}
		}
		folder = next;
	}
	return folder;
}

Handle<Document> Project::add_derived_file(const String &path, const Document &source)
{
	const bool same_location = disk_folders(path) == disk_folders(source.path());
	Directory *folder = same_location ? source.parent() : find_matching_folder(path, source);
	Handle<Directory> dir(folder ? folder : m_corpus.get());
	if (!add_file(path, dir, FileType::CorpusFile, true))
		return {};

	auto doc = m_files.find(path)->second;
	for (intptr_t i = 0; same_location && i < dir->size(); i++)
	{
		if (dir->get(i).get() == &source)
		{
			// The new file is at the end of the folder: taking it out does not move the source.
			dir->insert(i + 1, handle_cast<Element>(doc));
			break;
		}
	}
	return doc;
}

bool Project::has_uuid() const
{
	return !m_uuid.empty();
}

const String &Project::uuid() const
{
	return m_uuid;
}

void Project::import_directory(String path)
{
	path = filesystem::nativize(path);
	add_folder(std::move(path), m_corpus, true);
	bind_annotations();
	// Try to find a sound that matches the annotation's name.
	set_default_bindings();
	m_modified = true;
}

String Project::resolve_script_path(String path, const char *function) const
{
	interpolate(path, directory());
	if (!path.empty() && path.data()[0] == '~')
		path = filesystem::full_path(path); // expands ~ only (no realpath on that branch)

	auto is_absolute = [](const String &p) {
		if (p.empty()) return false;
		char c = p.data()[0];
		if (c == '/' || c == '\\') return true; // POSIX root, or a Windows root or UNC path
		return p.size() > 2 && p.data()[1] == ':' && (p.data()[2] == '/' || p.data()[2] == '\\'); // C:\...
	};
	// A relative path starts from the folder of the project, so that a script finds the same files wherever the
	// application was started; a project that has never been saved has no folder, and the current folder is used.
	// Joined rather than made canonical (realpath would resolve symbolic links, and the same file would then have
	// another path than the one that the file dialogs give).
	if (!is_absolute(path))
		path = filesystem::join(m_directory.empty() ? filesystem::current_directory() : m_directory, path);
	path = filesystem::nativize(path);

	if (m_files.find(path) == m_files.end() && !filesystem::is_file(path))
		throw error("%: the file \"%\" does not exist", function, path);

	return path;
}

String Project::import_file(String path)
{
	interpolate(path, directory());
	path = filesystem::nativize(path);

	// Assume that the file will be added to the corpus. add_file() will change the parent if necessary.
	if (add_file(path, m_corpus, FileType::Any, true))
        m_modified = true;
	// Try to find a sound that matches the annotation's name.
	set_default_bindings();

	return path;
}

void Project::add_folder(String path, const Handle<Directory> &parent, bool importing)
{
	auto content = filesystem::list_directory(path);
	auto count = content.size();

	for (intptr_t counter = 0; counter < count; ++counter)
	{
		auto &name = content[counter];
		auto file = filesystem::join(path, name);

		// The hidden file that Excel creates next to a workbook while it is open.
		if (name.starts_with("~$"))
			continue;

		if (filesystem::is_directory(file))
		{
			auto subfolder = Handle<Directory>::make(parent.get(), name);
			parent->append(subfolder);
			add_folder(file, subfolder, importing);
		}
		else
		{
			add_file(file, parent, FileType::Any, importing);
		}
	}
}

std::set<Property> Project::get_shared_properties(const DocList &files)
{
	auto properties = files.front()->properties();
	auto count = files.size();

	for (intptr_t i = 1; i < count; ++i)
	{
		std::set<Property> temp_result;
		auto &file_properties = files[i]->properties();
		std::set_intersection(properties.begin(), properties.end(), file_properties.begin(), file_properties.end(),
							  std::inserter(temp_result, temp_result.end()));
		properties.swap(temp_result);
	}

	return properties;
}

void Project::remove(DocList &files)
{
	for (auto &file : files)
	{
        remove(file);
	}
}

void Project::remove(ElementList &files)
{
	for (auto &file : files)
	{
		if (file->is<Directory>())
		{
			remove(handle_cast<Directory>(file));
		}
		else
		{
			remove(handle_cast<Document>(file));
		}
	}
}

const Handle<Directory> & Project::data() const
{
	return m_data;
}

const Handle<Directory> & Project::analyses() const
{
	return m_analyses;
}

const Handle<Directory> &Project::queries() const
{
	return m_queries;
}

const Handle<Directory> &Project::notes() const
{
	return m_notes;
}


void Project::create_uuid()
{
	if (! has_uuid()) {
		m_uuid = utils::new_uuid();
	}
}

void Project::bind_annotation(const Handle<Annotation> &annot, const String &sound_file)
{
	// The actual binding will occur in bind_annotations(), which is called once the project is loaded.
	m_accumulator.emplace_back(annot.get(), sound_file);
}

void Project::defer_annotation_binding(Annotation *annot, const String &sound_path)
{
	m_accumulator.emplace_back(annot, sound_path);
}

void Project::bind_annotations()
{
	// Collect every binding that cannot be resolved so we can report them in a single
	// warning instead of raising one dialog per file (a project with many unbound
	// annotations previously produced one modal warning per annotation).
	std::vector<String> unresolved;

	// Sounds that are missing: their annotations wait for them (see relink) and are not reported.
	std::set<String> missing;
	if (!m_accumulator.empty())
	{
		for (auto &file : missing_files())
			missing.insert(file->path());
	}

	for (auto &pair : m_accumulator)
	{
		auto annot = pair.first;
		auto &sound_path = pair.second;

		// An empty path means the annotation has no associated sound: skip it silently,
		// this is a valid state and not a binding error.
		if (sound_path.empty())
			continue;

		auto it = m_files.find(sound_path);

		if (it != m_files.end())
		{
			auto snd = handle_cast<Sound>(it->second);
			// This method is only called when a project is loading, so we don't mutate the annotation
			annot->set_sound(snd, false);
		}
		else if (auto snd = find_sound(sound_path))
		{
			// The sound was missing and was found elsewhere: the annotation now refers to its new path.
			annot->set_sound(snd, true);
		}
		else if (missing.count(sound_path))
		{
			m_waiting_bindings.emplace_back(Handle<Annotation>(annot), sound_path);
		}
		else
		{
			unresolved.push_back(annot->path());
		}
	}

	m_accumulator.clear();

	if (!unresolved.empty())
	{
		// Cap the list so the message stays readable when many files are affected.
		const size_t limit = 10;
		size_t shown = std::min(unresolved.size(), limit);

		std::string msg = utils::format("% annotation(s) could not be linked to a sound file "
				"because the referenced sound is not part of the project:", (intptr_t) unresolved.size());

		for (size_t i = 0; i < shown; i++)
		{
			msg += "\n  - ";
			msg += unresolved[i].data();
		}
		if (unresolved.size() > shown)
		{
			msg += utils::format("\n\n... and % more.", (intptr_t) (unresolved.size() - shown));
		}

		notify_error(msg);
	}
}

bool Project::add_missing_file(xml_node node, Directory *folder, const String &path)
{
	if (path.empty() || filesystem::exists(path))
		return false;

	String kind = node.attribute("class").as_string();
	if (kind.empty() && folder && folder->toplevel() == m_notes.get())
		kind = "Note";
	folder->append(Handle<MissingFile>::make(folder, std::move(kind), path, node), false);
	return true;
}

Array<Handle<MissingFile>> Project::missing_files() const
{
	Array<Handle<MissingFile>> result;
	std::function<void(const Directory &)> collect = [&](const Directory &dir) {
		for (auto &child : dir)
		{
			if (auto *sub = dynamic_cast<const Directory *>(child.get()))
				collect(*sub);
			else if (child->is<MissingFile>())
				result.append(handle_cast<MissingFile>(child));
		}
	};
	for (auto *root : { m_corpus.get(), m_queries.get(), m_scripts.get(), m_data.get(), m_analyses.get(), m_notes.get() })
		collect(*root);
	return result;
}

Handle<Sound> Project::find_sound(const String &path) const
{
	auto doc = const_cast<Project *>(this)->get(path);
	return doc ? handle_cast<Sound>(doc) : Handle<Sound>();
}

void Project::bind_waiting_annotations()
{
	for (auto it = m_waiting_bindings.begin(); it != m_waiting_bindings.end();)
	{
		if (auto snd = find_sound(it->second))
		{
			it->first->set_sound(snd, true);
			it = m_waiting_bindings.erase(it);
		}
		else
		{
			++it;
		}
	}
}

intptr_t Project::relink(const std::function<String(const String &)> &locate)
{
	intptr_t found = 0;

	for (auto &missing : missing_files())
	{
		String new_path = locate(missing->path());
		if (new_path.empty() || !filesystem::is_file(new_path))
			continue;
		new_path = filesystem::nativize(new_path);

		auto *folder = missing->parent();
		if (!folder)
			continue;
		intptr_t position = 0;
		while (position < folder->size() && folder->get(position).get() != missing.get())
			position++;
		auto placeholder = handle_cast<Element>(missing);
		folder->remove(placeholder, false);

		// Located twice, or added to the project since: the placeholder is no longer needed.
		if (m_files.find(new_path) != m_files.end())
		{
			m_relinked[missing->path()] = new_path;
			found++;
			continue;
		}

		// The project file's entry, with the new path (stored relative to the project when it is inside it), and for
		// an annotation, its sound's path moved too if that sound is missing.
		xml_document doc;
		auto root = doc.append_child("Relink");
		auto entry = root.append_copy(missing->entry());
		String stored = new_path;
		compress(stored, m_directory);
		entry.child("Path").text().set(stored.data());
		if (auto sound = entry.child("Metadata").child("Sound"))
		{
			String sound_path = sound.text().get();
			interpolate(sound_path, m_directory);
			if (!sound_path.empty() && m_files.find(sound_path) == m_files.end())
			{
				String moved = locate(sound_path);
				if (!moved.empty() && filesystem::is_file(moved))
				{
					moved = filesystem::nativize(moved);
					compress(moved, m_directory);
					sound.text().set(moved.data());
				}
			}
		}

		// Read it as when the project is loaded, then put it in the placeholder's place.
		intptr_t before = folder->size();
		auto top = folder->toplevel();
		if (top == m_corpus.get())
			parse_corpus(root, folder);
		else if (top == m_scripts.get())
			parse_scripts(root, folder);
		else if (top == m_queries.get())
			parse_queries(root, folder);
		else if (top == m_data.get() || top == m_analyses.get())
			parse_data(root, folder);
		else if (top == m_notes.get())
			parse_notes(root, folder);

		if (folder->size() > before)
		{
			Handle<Element> element = folder->get(folder->size() - 1);
			folder->remove(element, false);
			folder->insert(std::min(position, folder->size()), element);
			m_relinked[missing->path()] = new_path;
			found++;
		}
		else
		{
			// It could not be read (reported by the parser): the placeholder stays.
			folder->insert(std::min(position, folder->size()), placeholder);
		}
	}

	if (found > 0)
	{
		bind_annotations();
		bind_waiting_annotations();
		m_modified = true;
		notify_update();
	}
	return found;
}

void Project::remove_missing_file(const Handle<MissingFile> &file)
{
	if (auto *folder = file->parent())
	{
		folder->remove(handle_cast<Element>(file), false);
		m_modified = true;
		notify_update();
	}
}

void Project::close()
{
	instance->about_to_close();
	instance->clear();
	instance->create_uuid();
	instance->notify_closed();
}

DocList Project::get_corpus_files() const
{
	DocList files;
	files.reserve(m_files.size());

	for (auto &entry : m_files) {
		files.push_back(entry.second);
	}

	return files;
}

void Project::remove_empty_script()
{
	for (intptr_t i = m_scripts->size() - 1; i >= 0; i--)
	{
		auto &node = m_scripts->get(i);

		if (node->is<Script>())
		{
			auto script = static_cast<Script*>(node.get());

			if (!script->has_path()) {
				m_scripts->remove(node);
			}
		}
	}
}

void Project::initialize(Runtime &rt)
{
	using namespace bindings;

	Annotation::initialize(rt);
	initialize_script_events(rt); // get_events(), get_next(), get_match(), add_columns()...
	ForcedAligner::initialize(rt);
	Phonetizer::initialize(rt);
	initialize_plugin_resource_natives(rt); // get_dictionaries(), get_tagging_models()
	Tagger::initialize(rt);
	Transcriber::initialize(rt); // transcribe(), find_silences()
	initialize_process_natives(rt); // run_process()
	Sound::initialize(rt);
	Spectrum::initialize(rt);
	initialize_signal_functions(rt); // fft(), write_sound()...
	DataTable::initialize(rt);
	Dataset::initialize(rt);
	Document::initialize(rt);
	TimeStamp::initialize(rt);
	Script::initialize(rt);
	Query::initialize(rt);

	// ── Project content accessors ───────────────────────────────

	rt.add_function("get_annotations", []() -> List {
		List result;
		for (auto &annot : instance->get_annotations()) {
			result.append(Variant::make(annot));
		}
		return result;
	});
	rt.add_function("get_annotation", [](Isolate &iso, const String &path) -> Variant {
		auto &files = Project::get()->m_files;
		auto file = files.find(path);
		if (file == files.end()) {
			return Variant();
		}
		if (file->second->is<Annotation>()) {
			return Variant::make(handle_cast<Annotation>(file->second));
		}
		iso.raise(String::format("File \"%s\" is not an annotation", path.data()), 0);
	});
	rt.add_function("get_sounds", []() -> List {
		List result;
		for (auto &sound : instance->get_sounds()) {
			result.append(Variant::make(sound));
		}
		return result;
	});
	rt.add_function("get_sound", [](Isolate &iso, const String &path) -> Variant {
		auto &files = Project::get()->m_files;
		auto file = files.find(path);
		if (file == files.end()) {
			return Variant();
		}
		if (file->second->is<Sound>()) {
			return Variant::make(handle_cast<Sound>(file->second));
		}
		iso.raise(String::format("File \"%s\" is not a sound", path.data()), 0);
	});
	rt.add_function("get_concordances", []() -> List {
		List result;
		for (auto &conc : instance->get_concordances()) {
			result.append(Variant::make(conc));
		}
		return result;
	});
	rt.add_function("get_concordance", [](Isolate &iso, const String &path) -> Variant {
		auto &files = Project::get()->m_files;
		auto file = files.find(path);
		if (file == files.end()) {
			return Variant();
		}
		if (file->second->is<Concordance>()) {
			return Variant::make(handle_cast<Concordance>(file->second));
		}
		iso.raise(String::format("File \"%s\" is not a concordance", path.data()), 0);
	});
	rt.add_function("get_datasets", []() -> List {
		List result;
		for (auto &ds : instance->get_datasets()) {
			result.append(Variant::make(ds));
		}
		return result;
	});
	rt.add_function("get_dataset", [](Isolate &iso, const String &path) -> Variant {
		auto &files = Project::get()->m_files;
		auto file = files.find(path);
		if (file == files.end()) {
			return Variant();
		}
		if (file->second->is<Dataset>()) {
			return Variant::make(handle_cast<Dataset>(file->second));
		}
		iso.raise(String::format("File \"%s\" is not a dataset", path.data()), 0);
	});

	// ── Analyses (M6) ───────────────────────────────────────────

	rt.add_function("get_analyses", []() -> List {
		List result;
		auto project = Project::get();
		for (auto &a : project->get_files<Analysis>(*project->analyses())) result.append(Variant::make(a));
		return result;
	});
	// get_models(analysis): the models of an analysis, in order, as Model values (copies: changing the analysis later
	// does not change them).
	rt.add_function("get_models", [](Isolate &iso, Analysis &analysis) -> List {
		return guarded(iso, [&] {
			analysis.open();
			List result;
			for (int i = 0; i < analysis.model_count(); i++) result.append(Variant::make(Handle<stats::Model>::make(analysis.model(i))));
			return result;
		});
	});
	// create_analysis(data, models, path): an analysis of data with models fitted on it, written to path (extension
	// .phon-analysis) and added to the project, as saving a new analysis in its view. Returns it.
	auto create_analysis = [](DataTable &data, const List &models, String path) -> Handle<Analysis> {
		data.open();
		if (data.path().empty()) throw error("create_analysis: the data has no file: save it first (an analysis refers to its data by path)");
		if (models.size() == 0) throw error("create_analysis: no model");
		if (path.empty()) throw error("create_analysis: the path is empty");
		if (!path.ends_with(".phon-analysis")) path.append(".phon-analysis");
		path = filesystem::nativize(path);
		auto project = Project::get();
		if (project->get(path)) throw error("create_analysis: the project already has a document \"%\"", path);
		auto analysis = Handle<Analysis>::make(nullptr, Handle<DataTable>(&data));
		for (intptr_t i = 1; i <= models.size(); i++)
		{
			auto v = models.get(i);
			if (!v.is<Handle<stats::Model>>()) throw error("create_analysis: item % of the models is not a Model", i);
			auto &model = *v.to<Handle<stats::Model>>();
			// Every variable of the formula (the response included, which variable_info leaves out).
			for (auto &name : stats::Formula::parse(model.formula).all_variables())
				if (data.find_column(name) < 0)
					throw error("create_analysis: model % was not fitted on this data: it has no column \"%\"", i, name);
			if (model.has_source_rows() && !model.source_rows.empty()
			    && *std::max_element(model.source_rows.begin(), model.source_rows.end()) >= data.row_count())
				throw error("create_analysis: model % was not fitted on this data: it has fewer rows than the model", i);
			analysis->add_model(model);
		}
		analysis->set_path(path, false);
		analysis->save();
		project->analyses()->append(handle_cast<Element>(analysis), false);
		project->register_file(analysis->path(), handle_cast<Document>(analysis));
		project->modify();
		Project::updated();
		return analysis;
	};
	rt.add_function("create_analysis", [create_analysis](Isolate &iso, DataTable &data, const List &models, const String &path) -> Handle<Analysis> {
		return guarded(iso, [&] { return create_analysis(data, models, path); });
	});
	rt.add_function("create_analysis", [create_analysis](Isolate &iso, DataTable &data, const Handle<stats::Model> &model, const String &path) -> Handle<Analysis> {
		return guarded(iso, [&] { List l; l.append(Variant::make(model)); return create_analysis(data, l, path); });
	});

	// ── Coding protocols (M1) ───────────────────────────────────
	//
	// A protocol is given as a CodingProtocol document of the project (get_protocol, get_protocols) or as the path of
	// a .phon-protocol file (for instance one that a plugin provides).

	rt.add_function("get_protocols", []() -> List {
		List result;
		for (auto &p : Project::get()->protocols()) result.append(Variant::make(p));
		return result;
	});
	rt.add_function("get_protocol", [](Isolate &iso, const String &path) -> Variant {
		auto doc = Project::get()->get(path);
		if (!doc) return Variant();
		if (doc->is<ProtocolFile>()) return Variant::make(handle_cast<ProtocolFile>(doc));
		iso.raise(String::format("get_protocol: \"%s\" is not a coding protocol", path.data()), 0);
	});
	auto read_protocol = [](const Variant &protocol, const char *fn) {
		String path;
		if (protocol.is<String>()) path = protocol.to<String>();
		else if (protocol.is<Handle<ProtocolFile>>()) path = protocol.to<Handle<ProtocolFile>>()->path();
		else throw error("%: the protocol must be a CodingProtocol or the path of a protocol file", fn);
		if (!filesystem::is_file(path)) throw error("%: the protocol file \"%\" does not exist", fn, path);
		return std::make_shared<Protocol>(Project::get()->runtime(), path);
	};

	// validate_layer(annot, layer, protocol): the labels of a layer that do not follow a protocol, used as a controlled
	// vocabulary, as Validate layer. Returns a Table: "checked" (labels checked; empty ones are skipped) and
	// "mismatches", a List of Tables with "event" (number from 1), "start", "end" and "text".
	rt.add_function("validate_layer", [read_protocol](Isolate &iso, Annotation &annot, const Variant &layer, const Variant &protocol) -> Table {
		annot.open();
		auto k = script_layer_index(iso, annot, layer);
		return guarded(iso, [&] {
			auto proto = read_protocol(protocol, "validate_layer");
			auto v = validate_layer(annot.get_layer_events(k), *proto);
			auto key = [](const char *name) { return Variant::make(String(name)); };
			List mismatches;
			for (auto &m : v.mismatches)
			{
				Table t;
				t.set(key("event"), Variant::make(intptr_t(m.event + 1)));
				t.set(key("start"), Variant::make(m.start));
				t.set(key("end"), Variant::make(m.end));
				t.set(key("text"), Variant::make(m.text));
				mismatches.append(Variant::make(t));
			}
			Table out;
			out.set(key("checked"), Variant::make(v.checked));
			out.set(key("mismatches"), Variant::make(mismatches));
			return out;
		});
	});

	// compare_layers(annot | annotations, layer1, layer2 [, options]): agreement between two layers, as Compare layers.
	// With a list of annotations, the events of all of them are pooled. Options: "pairing" ("automatic", "overlap" or
	// "order"), "tolerance" (instants, in seconds) and "protocol". Times are in seconds; a measure that has no value is
	// null.
	auto compare = [read_protocol](Isolate &iso, const std::vector<Handle<Annotation>> &annotations, const Variant &layer1,
	                               const Variant &layer2, const Table *options) -> Table {
		std::vector<std::pair<intptr_t, intptr_t>> indices;
		for (auto &annot : annotations)
		{
			annot->open();
			auto i = script_layer_index(iso, *annot, layer1);
			auto j = script_layer_index(iso, *annot, layer2);
			indices.emplace_back(i, j);
		}
		return guarded(iso, [&] {
			AgreementOptions opts;
			std::shared_ptr<Protocol> proto;
			if (options)
			{
				List keys = options->keys();
				for (intptr_t n = 1; n <= keys.size(); n++)
				{
					auto k = keys.get(n);
					String name = k.is<String>() ? k.to<String>() : String("?");
					auto v = options->get(k);
					if (name == "pairing")
					{
						String rule = v.is<String>() ? v.to<String>() : String();
						if (rule == "automatic") opts.pairing = PairingRule::Automatic;
						else if (rule == "overlap") opts.pairing = PairingRule::Overlap;
						else if (rule == "order") opts.pairing = PairingRule::Order;
						else throw error("compare_layers: \"pairing\" must be \"automatic\", \"overlap\" or \"order\"");
					}
					else if (name == "tolerance")
					{
						opts.instant_tolerance = v.is_number() ? v.to<double>() : -1;
						if (!(opts.instant_tolerance >= 0)) throw error("compare_layers: \"tolerance\" must be a number of seconds, 0 or more");
					}
					else if (name == "protocol")
					{
						proto = read_protocol(v, "compare_layers");
						opts.protocol = proto.get();
					}
					else throw error("compare_layers options: unknown key \"%\". Supported keys: \"pairing\", \"tolerance\", "
					                 "\"protocol\".", name);
				}
			}

			std::vector<LayerPair> pairs;
			for (size_t k = 0; k < annotations.size(); k++)
			{
				auto [i, j] = indices[k];
				if (i == j) throw error("compare_layers: the two layers are the same");
				auto &layers = annotations[k]->layers();
				pairs.push_back({ &layers[i], &layers[j], String("compare_layers: ") + annotations[k]->label() });
			}
			auto r = compare_layers(pairs, opts);

			auto set = [](Table &t, const char *name, Variant v) { t.set(Variant::make(String(name)), std::move(v)); };
			auto number = [](double x) { return std::isnan(x) ? Variant() : Variant::make(x); };
			auto set_labels = [&](Table &t, const LabelAgreement &a) {
				set(t, "agreement", number(a.kappa.agreement));
				set(t, "kappa", number(a.kappa.kappa));
				set(t, "kappa_se", number(a.kappa.se));
				set(t, "kappa_low", number(a.kappa_low()));
				set(t, "kappa_high", number(a.kappa_high()));
			};

			Table out;
			set(out, "pairing", Variant::make(String(r.pairing == PairingRule::Order ? "order" : "overlap")));
			set(out, "count1", Variant::make(r.count1));
			set(out, "count2", Variant::make(r.count2));
			set(out, "paired", Variant::make(r.paired));
			set(out, "event_agreement", number(r.event_agreement));
			set_labels(out, r.labels);

			List confusions;
			for (auto &[cell, count] : r.labels.confusions())
			{
				Table t;
				set(t, "text1", Variant::make(r.labels.categories[cell.first]));
				set(t, "text2", Variant::make(r.labels.categories[cell.second]));
				set(t, "count", Variant::make(count));
				confusions.append(Variant::make(t));
			}
			set(out, "confusions", Variant::make(confusions));

			List fields;
			for (auto &field : r.fields)
			{
				Table t;
				set(t, "name", Variant::make(field.name));
				set(t, "count", Variant::make(field.kappa.n));
				set_labels(t, field);
				fields.append(Variant::make(t));
			}
			set(out, "fields", Variant::make(fields));
			set(out, "invalid_pairs", Variant::make(r.invalid_pairs));

			Table boundaries;
			auto set_boundary = [&](const char *name, const BoundaryAgreement &b) {
				const double none = std::nan("");
				Table t;
				set(t, "median", number(b.count ? b.median : none));
				set(t, "median_absolute", number(b.count ? b.median_absolute : none));
				set(t, "within_10ms", number(b.count ? b.within[0] : none));
				set(t, "within_20ms", number(b.count ? b.within[1] : none));
				set(t, "within_50ms", number(b.count ? b.within[2] : none));
				set(boundaries, name, Variant::make(t));
			};
			set_boundary(r.instants ? "time" : "start", r.start);
			if (!r.instants) set_boundary("end", r.end);
			set(out, "boundaries", Variant::make(boundaries));

			List disagreements;
			for (auto &e : r.events)
			{
				if (!is_disagreement(e, r, DisagreementOptions())) continue;
				Table t;
				set(t, "annotation", Variant::make(annotations[size_t(e.source)]));
				set(t, "event1", e.first >= 0 ? Variant::make(intptr_t(e.first + 1)) : Variant());
				set(t, "event2", e.second >= 0 ? Variant::make(intptr_t(e.second + 1)) : Variant());
				set(t, "text1", Variant::make(e.label1));
				set(t, "text2", Variant::make(e.label2));
				auto &event = e.first >= 0 ? pairs[size_t(e.source)].first->events[e.first]
				                           : pairs[size_t(e.source)].second->events[e.second];
				set(t, "start", Variant::make(event.start));
				set(t, "end", Variant::make(event.end));
				disagreements.append(Variant::make(t));
			}
			set(out, "disagreements", Variant::make(disagreements));

			return out;
		});
	};
	auto annotation_list = [](Isolate &iso, const List &items) {
		std::vector<Handle<Annotation>> result;
		for (intptr_t i = 1; i <= items.size(); i++)
		{
			auto item = items.get(i);
			if (!item.is<Handle<Annotation>>()) iso.raise(String::format("compare_layers: item %ld is not an Annotation", long(i)), 0);
			result.push_back(item.to<Handle<Annotation>>());
		}
		if (result.empty()) iso.raise("compare_layers: the list of annotations is empty", 0);
		return result;
	};
	rt.add_function("compare_layers", [compare](Isolate &iso, const Handle<Annotation> &annot, const Variant &layer1, const Variant &layer2) -> Table {
		return compare(iso, {annot}, layer1, layer2, nullptr);
	});
	rt.add_function("compare_layers", [compare](Isolate &iso, const Handle<Annotation> &annot, const Variant &layer1, const Variant &layer2,
	                                            const Table &options) -> Table {
		return compare(iso, {annot}, layer1, layer2, &options);
	});
	rt.add_function("compare_layers", [compare, annotation_list](Isolate &iso, const List &annotations, const Variant &layer1, const Variant &layer2) -> Table {
		return compare(iso, annotation_list(iso, annotations), layer1, layer2, nullptr);
	});
	rt.add_function("compare_layers", [compare, annotation_list](Isolate &iso, const List &annotations, const Variant &layer1, const Variant &layer2,
	                                                             const Table &options) -> Table {
		return compare(iso, annotation_list(iso, annotations), layer1, layer2, &options);
	});

	// apply_protocol(conc, column, protocol [, options]): split the codes of a column into one column per field of the
	// protocol, as Apply coding protocol in the concordance view. Option "translate" (true): write each value's text
	// rather than the code. Returns a Table: "columns" (the names of the new columns), "failed_rows" (rows that do
	// not follow the protocol, left empty) and "untranslated_rows" (rows with a value the protocol does not list,
	// kept as it is), numbered from 1.
	auto apply = [read_protocol](Concordance &conc, const Variant &column, const Variant &protocol, const Table *options) -> Table {
		conc.open();
		bool translate = true;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String name = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (name == "translate")
				{
					if (!v.is_bool()) throw error("apply_protocol: \"translate\" must be true or false");
					translate = v.to<bool>();
				}
				else throw error("apply_protocol options: unknown key \"%\". Supported key: \"translate\".", name);
			}
		}
		intptr_t col = -1;
		if (column.is<String>())
		{
			auto name = column.to<String>();
			for (intptr_t j = 0; j < conc.column_count(); j++) if (conc.get_header(j) == name) { col = j; break; }
			if (col < 0) throw error("apply_protocol: no column named \"%\"", name);
		}
		else if (column.is_number())
		{
			auto n = intptr_t(column.to<double>());
			if (n < 1 || n > conc.column_count())
				throw error("apply_protocol: column % does not exist (the table has % columns)", n, conc.column_count());
			col = n - 1;
		}
		else throw error("apply_protocol: the column must be a number or a name");
		auto proto = read_protocol(protocol, "apply_protocol");
		auto r = conc.apply_protocol(col, *proto, translate);
		Document::file_modified();
		auto key = [](const char *name) { return Variant::make(String(name)); };
		auto rows = [](const Array<intptr_t> &v) { List l; for (auto i : v) l.append(Variant::make(intptr_t(i + 1))); return l; };
		List headers;
		for (auto &h : r.headers) headers.append(Variant::make(h));
		Table out;
		out.set(key("columns"), Variant::make(headers));
		out.set(key("failed_rows"), Variant::make(rows(r.failed_rows)));
		out.set(key("untranslated_rows"), Variant::make(rows(r.untranslated_rows)));
		return out;
	};
	rt.add_function("apply_protocol", [apply](Isolate &iso, Concordance &conc, const Variant &column, const Variant &protocol) -> Table {
		return guarded(iso, [&] { return apply(conc, column, protocol, nullptr); });
	});
	rt.add_function("apply_protocol", [apply](Isolate &iso, Concordance &conc, const Variant &column, const Variant &protocol,
	                                          const Table &options) -> Table {
		return guarded(iso, [&] { return apply(conc, column, protocol, &options); });
	});

	// ── phon.project ────────────────────────────────────────────
	//
	// The old engine hung these on a Module; the new `phon` namespace is a Table
	// (roadmap E2), so the members are first-class function values: each native is
	// registered under an internal generic name and its function value stored under
	// the public key (`phon.project.load(...)` chains GETFIELDs then calls).
	//
	// NOTE: the old member name was `open`, a keyword of the new language until
	// 2026-12-21; the member is `load` since A4 (owner decision, 2026-07-22). The global document `load()` generic is
	// unrelated — this is a Table key, not a generic.

	rt.add_function("__project_load", [](Isolate &iso, const String &path) {
		guarded(iso, [&] { Project::get()->open(path); return 0; });
	});
	rt.add_function("__project_close", [](Isolate &iso) {
		guarded(iso, [&] {
			Project::get()->close();
			Project::get()->reinitialize();
			return 0;
		});
	});
	rt.add_function("__project_add_folder", [](Isolate &iso, const String &path) {
		guarded(iso, [&] { Project::get()->import_directory(path); return 0; });
	});
	rt.add_function("__project_add_file", [](Isolate &iso, const String &path) {
		guarded(iso, [&] {
			auto project = Project::get();
			project->import_file(project->resolve_script_path(path, "add_file"));
			return 0;
		});
	});
	rt.add_function("__project_refresh", []() {
		Project::updated();
	});
	rt.add_function("__project_has_path", []() -> bool {
		return Project::get()->has_path();
	});
	rt.add_function("__project_save", [](Isolate &iso) {
		guarded(iso, [&] { Project::get()->save(); return 0; });
	});
	rt.add_function("__project_save", [](Isolate &iso, const String &path) {
		guarded(iso, [&] { Project::get()->save(path); return 0; });
	});
	rt.add_function("__project_is_empty", []() -> bool {
		return Project::get()->empty();
	});

	// A project folder from its path, the labels from a root down: "Corpus/speaker 1". With `create`, the missing
	// folders are created (as "New folder" does in the file manager).
	auto find_folder = [](const String &path, bool create, const char *fn) -> Directory * {
		auto parts = path.split("/");
		Array<String> labels;
		for (auto &p : parts) if (!p.empty()) labels.append(p);
		if (labels.empty()) throw error("%: the folder path is empty", fn);
		auto project = Project::get();
		const Handle<Directory> *roots[] = { &project->corpus(), &project->bookmarks(), &project->scripts(), &project->data(),
		                                     &project->analyses(), &project->queries(), &project->notes() };
		Directory *dir = nullptr;
		for (auto r : roots) if ((*r)->label() == labels[0]) dir = r->get();
		if (!dir) throw error("%: a folder path starts with \"Corpus\", \"Scripts\", \"Data tables\", \"Queries\", \"Analyses\", "
		                      "\"Notes\" or \"Bookmarks\", not \"%\"", fn, labels[0]);
		for (intptr_t i = 1; i < labels.size(); i++)
		{
			Directory *next = nullptr;
			for (intptr_t j = 0; j < dir->size(); j++)
			{
				auto &node = dir->get(j);
				if (node->is<Directory>() && node->label() == labels[i]) { next = static_cast<Directory *>(node.get()); break; }
			}
			if (!next)
			{
				if (!create) throw error("%: the project has no folder \"%\"", fn, path);
				auto folder = Handle<Directory>::make(dir, labels[i]);
				next = folder.get();
				dir->append(std::move(folder));
				project->modify();
			}
			dir = next;
		}
		return dir;
	};
	auto changed = []() { Project::get()->modify(); Project::updated(); };

	rt.add_function("__project_remove", [changed](Isolate &iso, Document &doc) {
		guarded(iso, [&] {
			if (!doc.parent()) throw error("remove: the document is not in the project");
			Project::get()->remove(Handle<Document>(&doc));
			changed();
			return 0;
		});
	});
	rt.add_function("__project_remove", [find_folder, changed](Isolate &iso, const String &folder) {
		guarded(iso, [&] {
			auto dir = find_folder(folder, false, "remove");
			if (!dir->parent()) throw error("remove: \"%\" is a root folder of the project, which cannot be removed", folder);
			Project::get()->remove(Handle<Directory>(dir));
			changed();
			return 0;
		});
	});
	rt.add_function("__project_create_folder", [find_folder](Isolate &iso, const String &path) {
		guarded(iso, [&] { find_folder(path, true, "create_folder"); Project::updated(); return 0; });
	});
	rt.add_function("__project_move", [find_folder, changed](Isolate &iso, Document &doc, const String &folder) {
		guarded(iso, [&] {
			if (!doc.parent()) throw error("move: the document is not in the project");
			auto dir = find_folder(folder, false, "move");
			if (dir->toplevel() != doc.toplevel())
				throw error("move: a document stays under its root folder (\"%\"), not \"%\"", doc.toplevel()->label(), dir->toplevel()->label());
			doc.move_to(dir, -1);
			changed();
			return 0;
		});
	});
	auto import_metadata = [changed](Isolate &iso, const String &path, String separator, const String &sheet) {
		if (!filesystem::exists(path)) throw error("import_metadata: cannot read \"%\"", path);
		const bool xlsx = DataTable::is_xlsx_file(path);
		if (!xlsx && !sheet.empty()) throw error("import_metadata: only an XLSX file has sheets");
		if (!xlsx && separator.empty()) separator = guess_csv_file_separator(path);
		auto notes = Project::get()->import_metadata(path, separator, sheet);
		if (!notes.empty()) iso.write_error_output(utils::format("Warning: import_metadata:\n%\n", notes));
		changed();
		return 0;
	};
	rt.add_function("__project_import_metadata", [import_metadata](Isolate &iso, const String &path) {
		guarded(iso, [&] { return import_metadata(iso, path, String(), String()); });
	});
	rt.add_function("__project_import_metadata", [import_metadata](Isolate &iso, const String &path, const String &separator) {
		guarded(iso, [&] { return import_metadata(iso, path, separator, String()); });
	});
	rt.add_function("__project_import_metadata", [import_metadata](Isolate &iso, const String &path, const Table &options) {
		guarded(iso, [&] {
			String separator, sheet;
			List keys = options.keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				auto v = options.get(k);
				String name = k.is<String>() ? k.to<String>() : String("?");
				if (name != "separator" && name != "sheet")
					throw error("import_metadata options: unknown key \"%\". Supported keys: \"separator\", \"sheet\".", name);
				if (!v.is<String>() || v.to<String>().empty()) throw error("import_metadata: \"%\" must be a string that is not empty", name);
				(name == "sheet" ? sheet : separator) = v.to<String>();
			}
			return import_metadata(iso, path, separator, sheet);
		});
	});
	rt.add_function("__project_export_metadata", [](Isolate &iso, const String &path) {
		guarded(iso, [&] { Project::get()->export_metadata(path, "\t"); return 0; });
	});
	rt.add_function("__project_export_metadata", [](Isolate &iso, const String &path, const String &separator) {
		guarded(iso, [&] { Project::get()->export_metadata(path, separator); return 0; });
	});
	// relink(old_folder, new_folder): the missing files that were under old_folder are looked for under new_folder.
	// relink(folder): each missing file is looked for by name in folder and its subfolders (as "Search in a folder").
	// Both return the number of files found.
	rt.add_function("__project_relink", [changed](Isolate &iso, const String &from, const String &to) -> intptr_t {
		return guarded(iso, [&] {
			FolderMove move{filesystem::nativize(from), filesystem::nativize(to)};
			auto found = Project::get()->relink([&](const String &path) { return apply_folder_move(move, path); });
			if (found > 0) changed();
			return found;
		});
	});
	rt.add_function("__project_relink", [changed](Isolate &iso, const String &folder) -> intptr_t {
		return guarded(iso, [&] {
			if (!filesystem::is_directory(folder)) throw error("relink: \"%\" is not a folder", folder);
			FileIndex index(folder);
			auto found = Project::get()->relink([&](const String &path) { return index.find(path); });
			if (found > 0) changed();
			return found;
		});
	});

	auto key = [](const char *k) { return Variant::make(String(k)); };
	Table proj;
	proj.set(key("load"), rt.get_function("__project_load"));
	proj.set(key("close"), rt.get_function("__project_close"));
	proj.set(key("add_folder"), rt.get_function("__project_add_folder"));
	proj.set(key("add_file"), rt.get_function("__project_add_file"));
	proj.set(key("refresh"), rt.get_function("__project_refresh"));
	proj.set(key("has_path"), rt.get_function("__project_has_path"));
	proj.set(key("save"), rt.get_function("__project_save"));
	proj.set(key("is_empty"), rt.get_function("__project_is_empty"));
	proj.set(key("remove"), rt.get_function("__project_remove"));
	proj.set(key("create_folder"), rt.get_function("__project_create_folder"));
	proj.set(key("move"), rt.get_function("__project_move"));
	proj.set(key("import_metadata"), rt.get_function("__project_import_metadata"));
	proj.set(key("export_metadata"), rt.get_function("__project_export_metadata"));
	proj.set(key("relink"), rt.get_function("__project_relink"));

	auto phon = rt.get_global("phon").to<Table>();
	phon.set(key("project"), Variant::make(proj));
	rt.add_global("phon", Variant::make(phon));

	// Generic document access: doc.path/label/length fields + the polymorphic load().
	initialize_document_natives(rt);
}

void Project::clear()
{
    m_corpus->clear(false);
    m_data->clear(false);
    m_analyses->clear(false);
    m_scripts->clear(false);
    m_bookmarks->clear(false);
    m_queries->clear(false);
    m_notes->clear(false);
	m_uuid.clear();
    m_path = String();
    m_directory = String();
    m_files.clear();
    m_modified = false;
    m_accumulator.clear();
    m_waiting_bindings.clear();
    m_relinked.clear();
    m_program_version[0] = -1;
    m_program_version[1] = m_program_version[2] = 0;
    m_legacy = false;
    m_skipped_bookmarks.clear();
    Property::clear_all();
}

String Project::label() const
{
	using namespace filesystem;

	if (!m_label.empty()) {
		return String::format("Project %s", m_label.data());
	}

    if (m_path.empty())
        return "Project";

    String label("Project ");
    label.append(base_name(strip_ext(path())));

    return label;
}

Handle<Document> Project::get(const String &path)
{
    auto it = m_files.find(path);
    if (it != m_files.end()) {
	    return it->second;
    }

	// A file that was moved and found again (see relink): concordances and analyses may still refer to its old path.
	// A file may have moved more than once.
	String current = path;
	for (int step = 0; step < 16; step++)
	{
		auto moved = m_relinked.find(current);
		if (moved == m_relinked.end())
			break;
		current = moved->second;
		it = m_files.find(current);
		if (it != m_files.end())
			return it->second;
	}

    return Handle<Document>(nullptr);
}

void Project::modify()
{
	m_modified = true;
	modification_changed();
}

void Project::create(Runtime &rt)
{
	instance = std::make_unique<Project>(rt, String());
	// The project holds engine values (strings, handles to its files): it must be destroyed before the session. Left
	// to the static destructor of `instance`, it would be destroyed at the exit of the process, after the classes of
	// the engine, and the release of its values would read freed memory (an assertion stops a debug build there). The
	// application also calls destroy() itself; a program that does not, such as a test, is covered by this.
	Project *created = instance.get();
	rt.at_shutdown([created] {
		if (instance.get() == created) instance.reset();
	});
}

void Project::updated()
{
	get()->notify_update();
}

void Project::remove(const Handle<Directory> &folder)
{
    for (intptr_t i = folder->size() - 1; i >= 0; i--)
    {
    	auto &node = folder->get(i);
        if (node->is<Document>())
        {
            auto file = handle_cast<Document>(node);
            remove(file);
        }
        else if (node->is<Directory>())
        {
            auto subfolder = handle_cast<Directory>(node);
            remove(subfolder);
        }
        else
        {
            throw std::runtime_error("[Internal error] Unhandled case in Project::remove()");
        }
    }
    folder->detach();
}

void Project::remove(const Handle<Bookmark> &bookmark)
{
	bookmark->detach();
}

void Project::remove(const Handle<Document> &folder)
{
    folder->detach();
    m_files.erase(folder->path());
    m_modified = true;
}

bool Project::is_root(const Directory *folder) const
{
    return folder == m_corpus.get() || folder == m_scripts.get() || folder == m_queries.get() || folder == m_data.get() || folder == m_analyses.get() || folder == m_bookmarks.get() || folder == m_notes.get();
}

void Project::emit_signal(const String &signal, Variant value)
{
	// Dispatch through the script-side signal hub `emit(event, payload)` (roadmap E1:
	// Runtime::call drives a script function value from C++).
	auto fn = rt.get_function(emit_name.data());
	if (fn.is_null())
		return; // signal system not loaded yet (startup scripts not run)
	Variant args[2] = { Variant::make(signal), std::move(value) };
	rt.call(fn, args, 2);
}

void Project::emit_loaded(const Handle<Document> &file)
{
	if (file->is<Annotation>()) emit_signal(annotation_loaded, Variant::make(handle_cast<Annotation>(file)));
	else if (file->is<Sound>()) emit_signal(sound_loaded, Variant::make(handle_cast<Sound>(file)));
	else if (file->is<Dataset>()) emit_signal(dataset_loaded, Variant::make(handle_cast<Dataset>(file)));
	else if (file->is<Script>()) emit_signal(script_loaded, Variant::make(handle_cast<Script>(file)));
}

void Project::emit_imported(const Handle<Document> &file)
{
	if (file->is<Annotation>()) emit_signal(annotation_imported, Variant::make(handle_cast<Annotation>(file)));
	else if (file->is<Sound>()) emit_signal(sound_imported, Variant::make(handle_cast<Sound>(file)));
}

void Project::emit_signal(const String &signal)
{
	auto fn = rt.get_function(emit_name.data());
	if (fn.is_null())
		return;
	Variant arg = Variant::make(signal);
	rt.call(fn, &arg, 1);
}

String Project::import_metadata(const String &path, const String &separator, const String &sheet)
{
	Array<Array<String>> csv;
	String notes;
	Array<String> header;
	std::vector<bool> text_columns; // of an XLSX file: "007" is a text there, whereas a text file does not tell it from 7
	if (DataTable::is_xlsx_file(path))
	{
		auto table = read_xlsx_table(path, sheet, true, &notes);
		header = std::move(table.headers);
		for (intptr_t j = 0; j < header.size(); j++)
			if (!table.named_columns[size_t(j)]) header[j] = String(); // ignored below
		csv = std::move(table.rows);
		text_columns = std::move(table.text_columns);
	}
	else
	{
		csv = utils::parse_csv(path, separator);
		if (!csv.empty()) header = csv.take_first();
	}
	if (header.empty()) throw error("The metadata file \"%\" is empty", path);
	// Versions before 1.0 exported the type of a property with its name ("Age.num"): the values are enough to know it.
	for (auto &category : header)
	{
		for (std::string_view suffix : {".num", ".bool"})
		{
			if (category.ends_with(suffix) && category.size() > intptr_t(suffix.size()))
			{
				category = String(category.data(), category.size() - intptr_t(suffix.size()));
				break;
			}
		}
	}

	// Scan each row
	for (auto &row : csv)
	{
		// Either file name or a regular expression starting with '^' and ending with '$'
		auto &filename = row.first();
		std::unique_ptr<Regex> re;

		if (filename.starts_with('^') && filename.ends_with('$'))
		{
			re = std::make_unique<Regex>(filename);
		}

		// Scan each column
		for (intptr_t j = 1; j < header.size(); j++)
		{
			// Try to match each file
			for (auto &item : m_files)
			{
				auto base = filesystem::base_name(item.first);
				Match m;
				if (re) m = re->match(base);

				if (m || (base == filename))
				{
					auto category = header[j].trim();
					auto value = row[j].trim();

					if (re)
					{
						// $0 is the file name, $1...$9 and ${n} the groups of the pattern, $$ a dollar sign, as in
						// every regex replacement of the application.
						try {
							value = m.expand(value);
						}
						catch (std::exception &e) {
							throw error("Metadata file \"%\", pattern \"%\": %", path, filename, e.what());
						}
					}

					if (!category.empty() && !value.empty()) {
						// The groups of a pattern are pieces of the name of the file, which have no type.
						const bool is_text = !re && size_t(j) < text_columns.size() && text_columns[size_t(j)];
						tag_file(item.second, category, value, is_text);
					}
				}
			}
		}
	}

	bind_annotations();
	metadata_updated();
	return notes;
}

void Project::export_metadata(const String &path, const String &separator)
{
	Array<String> paths;
	for (auto &entry : m_files) {
		paths.append(entry.first);
	}
	std::sort(paths.begin(), paths.end());
	auto &categories = Property::get_categories();
	Array<Array<String>> csv;
	Array<String> header;
	header.append("File");
	header.append("%SOUND%");
	header.append("%DESCRIPTION%");

	for (auto &cat : categories) {
		header.append(cat);
	}
	csv.append(std::move(header));

	for (auto &filename : paths)
	{
		auto file = m_files[filename];
		Array<String> row;
		row.append(filesystem::base_name(file->path()));
		if (file->is<Annotation>())
		{
			auto annot = dynamic_cast<Annotation*>(file.get());
			auto snd = annot->has_sound() ? annot->sound()->path() : String();
			row.append(std::move(snd));
		}
		else
		{
			row.append(String());
		}
		row.append(file->description());

		for (auto &cat : categories)
		{
			auto prop = file->get_property(cat);
			if (prop.valid()) {
				row.append(prop.value());
			}
			else {
				row.append(String());
			}
		}

		csv.append(std::move(row));
	}

	if (DataTable::is_xlsx_file(path))
	{
		// A column of numbers or of Booleans is written as such if no value is altered: "007" and "1.50" remain texts, and a
		// column that contains one of them is written as text.
		auto is_number = [](const String &value) {
			bool ok = false;
			double x = String::to_float(value.view(), &ok);
			return ok && std::isfinite(x) && DataTable::exact_number(x) == value;
		};
		auto is_boolean = [](const String &value) { return value == "true" || value == "false"; };
		auto header = csv.take_first();
		std::vector<bool> numeric, boolean;
		for (intptr_t j = 0; j < header.size(); j++)
		{
			bool property = j > 2; // after the file, the sound and the description
			numeric.push_back(property && std::all_of(csv.begin(), csv.end(), [&](auto &row) { return row[j].empty() || is_number(row[j]); }));
			boolean.push_back(property && std::all_of(csv.begin(), csv.end(), [&](auto &row) { return row[j].empty() || is_boolean(row[j]); }));
		}
		utils::write_xlsx(path, "Metadata", std::vector<String>(header.begin(), header.end()), csv.size(), [&](intptr_t i, utils::XlsxRowWriter &row) {
			for (intptr_t j = 0; j < header.size(); j++)
			{
				auto &value = csv[i][j];
				if (value.empty()) row.skip();
				else if (numeric[size_t(j)]) row.number(String::to_float(value.view()));
				else if (boolean[size_t(j)]) row.boolean(value == "true");
				else row.text(value.view());
			}
		});
		return;
	}

	utils::write_csv(path, csv, separator);
}

void Project::tag_file(Handle<Document> &file, const String &category, const String &value, bool is_text)
{

	if (category == "%SOUND%")
	{
		if (filesystem::exists(value) && file->is<Annotation>())
		{
			auto annot = handle_cast<Annotation>(file);
			bind_annotation(annot, value);
		}

	}
	else if (category == "%DESCRIPTION%")
	{
		file->set_description(value);
	}
	else
	{
		// All the values of a category have the same type: a number or a Boolean in a category of texts is a text.
		if (Property::has_category(category)) is_text = Property::is_text(category);
		file->add_property(is_text ? Property(category, value) : Property::from_string(category, value));
	}
}

bool Project::empty() const
{
    return m_corpus->empty() && m_data->empty() && m_scripts->empty() && m_bookmarks->empty() && m_notes->empty();
}

Array<Handle<Sound>> Project::get_sounds() const
{
	return get_files<Sound>(*m_corpus);
}

Array<Handle<Annotation>> Project::get_annotations() const
{
	return get_files<Annotation>(*m_corpus);
}

std::set<String> Project::get_annotation_categories() const
{
	std::set<String> result;
	for (auto &annot : get_annotations())
		for (auto &p : annot->properties())
			result.insert(p.category());

	return result;
}

std::set<String> Project::get_annotation_values(const String &category) const
{
	std::set<String> result;
	for (auto &annot : get_annotations())
	{
		auto p = annot->get_property(category);
		if (p.valid()) result.insert(p.value());
	}

	return result;
}

Array<Handle<Concordance>> Project::get_concordances() const
{
	auto files = get_files<Concordance>(*m_data);
	for (auto &conc : m_temp_conc_list) {
		files.append(conc);
	}

	return files;
}

Array<Handle<Dataset>> Project::get_datasets() const
{
	return get_files<Dataset>(*m_data);
}

Array<Handle<Query>> Project::get_queries() const
{
	return get_files<Query>(*m_queries);
}

Array<Handle<Script>> Project::get_scripts() const
{
	Array<Handle<Script>> result;
	for (auto &script : get_files<Script>(*m_scripts))
		if (script->has_path()) result.append(script);
	return result;
}

void Project::set_default_bindings()
{
	for (auto &item : m_files)
	{
		auto &vf = item.second;

		if (vf->is<Annotation>())
		{
			auto annot = static_cast<Annotation*>(vf.get());
			if (!annot->has_sound())
			{
				for (auto &ext : Sound::common_sound_formats())
				{
					auto path = filesystem::strip_ext(annot->path());
					path.append('.').append(ext);
					if (filesystem::exists(path))
					{
						add_file(path, m_corpus, FileType::Any, false);
						auto sound = handle_cast<Sound>(m_files[path]);
						// Mutate the annotation, so that its metadata are saved.
						annot->set_sound(sound, true);
					}
				}
			}
		}
	}
}

void Project::reinitialize()
{
	create_uuid();
	initialized();
}

void Project::add_bookmark(Handle<Bookmark> bookmark)
{
	bookmark->set_parent(m_bookmarks.get());
	m_bookmarks->append(std::move(bookmark));
	notify_update();
}

void Project::interpolate(String &path, std::string_view project_dir)
{
	// Replace a variable prefix with the corresponding directory, using join()
	// to guarantee a separator between directory and filename. This also handles
	// legacy project files where the separator after the variable was missing.
	auto expand = [&path](std::string_view var, std::string_view dir) -> bool {
		if (!path.starts_with(var)) return false;
		intptr_t skip = (intptr_t)var.size();
		// Skip a following separator if present.
		if (skip < path.size()) {
			char c = path.data()[skip];
			if (c == '/' || c == '\\') skip++;
		}
		String rest(path.data() + skip, path.size() - skip);
		path = rest.empty() ? String(dir) : filesystem::join(dir, rest);
		return true;
	};

	if (!expand(VAR_PROJECT, project_dir))
		if (!expand(VAR_APPDIR, filesystem::application_directory()))
			expand(VAR_HOME, filesystem::user_directory());

	path = filesystem::nativize(path);
}

void Project::compress(String &path, std::string_view project_dir)
{
	// Replace a directory prefix with the corresponding variable, always
	// inserting a '/' separator after the variable. We strip any trailing
	// separator from the prefix so that the result is always $VAR/rest.
	auto compact = [&path](std::string_view dir, std::string_view var) -> bool {
		if (dir.empty() || !path.starts_with(dir)) return false;
		intptr_t skip = (intptr_t)dir.size();
		// Skip a following separator if present.
		if (skip < path.size()) {
			char c = path.data()[skip];
			if (c == '/' || c == '\\') skip++;
		}
		String rest(path.data() + skip, path.size() - skip);
		path = String(var);
		if (!rest.empty()) {
			path.push_back('/');
			path.append(rest);
		}
		return true;
	};

	if (!compact(project_dir, VAR_PROJECT))
		if (!compact(filesystem::application_directory(), VAR_APPDIR))
			compact(filesystem::user_directory(), VAR_HOME);

	path = filesystem::genericize(path);
}

void Project::preinitialize(Runtime &rt)
{
	// Register the VFS hierarchy with the NEW engine (roadmap A2): base-first, the
	// same names the old registrations used — `class_name()` and the project-XML
	// format depend on them. All Reference kind (the old is_clonable<T> : false_type
	// specializations). "PriorSpec" follows the class + Prior() factory idiom (G6b).
	Class *object = rt.get_class("Object");
	Class *elem_type = rt.add_class<Element>("Element", object);
	rt.add_class<Directory>("Directory", elem_type);
	rt.add_class<MissingFile>("MissingFile", elem_type);
	Class *doc_type = rt.add_class<Document>("Document", elem_type);
	rt.add_class<Annotation>("Annotation", doc_type);
	rt.add_class<Sound>("Sound", doc_type);
	rt.add_class<Spectrum>("Spectrum", doc_type);
	Class *dt_type = rt.add_class<DataTable>("DataTable", doc_type);
	rt.add_class<Dataset>("Dataset", dt_type);
	rt.add_class<Concordance>("Concordance", dt_type);
	rt.add_class<Script>("Script", doc_type);
	rt.add_class<Note>("Note", doc_type);
	Class *query_type = rt.add_class<Query>("Query", doc_type);
	rt.add_class<FormantQuery>("FormantQuery", query_type);
	rt.add_class<PitchQuery>("PitchQuery", query_type);
	rt.add_class<IntensityQuery>("IntensityQuery", query_type);
	rt.add_class<SpectralMomentsQuery>("SpectralMomentsQuery", query_type);
	rt.add_class<VoiceQualityQuery>("VoiceQualityQuery", query_type);
	rt.add_class<ProtocolFile>("CodingProtocol", doc_type);
	Class *bookmark_type = rt.add_class<Bookmark>("Bookmark", elem_type);
	rt.add_class<TimeStamp>("TimeStamp", bookmark_type);
	rt.add_class<stats::Model>("Model", object);
	rt.add_class<stats::PriorSpec>("PriorSpec", object);
	rt.add_class<Analysis>("Analysis", doc_type);
	register_script_event_classes(rt); // Event, QueryMatch
}

void Project::add_query(Handle<Query> query)
{
	m_queries->append(std::move(query), true);
}

Array<Handle<ProtocolFile>> Project::protocols() const
{
	return get_files<ProtocolFile>(*m_queries);
}

Query::Type Project::get_query_type(const String &path)
{
	xml_document doc;
	xml_node root;

	try
	{
		root = read_xml(doc, path);
	}
	catch (...)
	{
		throw error("Cannot open text query \"%\"", path);
	}

	if (root.name() != std::string_view("Phonometrica")) {
		throw error("Invalid XML project root in %", path);
	}

	auto attr = root.attribute("class");

	if (!attr) {
		throw error("Missing class attribute in query file");
	}
	String klass = attr.value();

	if (klass == "Query")
		return Query::Type::Text;
	else if (klass == "FormantQuery")
		return Query::Type::Formant;
	else if (klass == "IntensityQuery")
		return Query::Type::Intensity;
	else if (klass == "SpectralMomentsQuery")
		return Query::Type::SpectralMoments;
	else if (klass == "VoiceQualityQuery")
		return Query::Type::VoiceQuality;
	else if (klass == "PitchQuery")
		return Query::Type::Pitch;
	else if (klass == "DurationQuery")
		return Query::Type::Duration;
	else
		throw error("Invalid class attribute in query file: %", klass);
}

void Project::set_label(const String &value)
{
	m_label = value;
	m_modified = true;
}

void Project::add_temp_concordance(const Handle<Concordance> &conc)
{
	m_temp_conc_list.append(conc);
}

void Project::remove_temp_concordance(const Handle<Concordance> &conc)
{
	m_temp_conc_list.remove(conc);
}

bool Project::is_temp_concordance(const Document &doc) const
{
	for (auto &conc : m_temp_conc_list) {
		if (static_cast<const Document *>(conc.get()) == &doc) return true;
	}
	return false;
}

Dictionary<int> Project::get_statistics() const
{
	Dictionary<int> stat;
	get_statistics(*m_corpus, stat);
	get_statistics(*m_queries, stat);
	get_statistics(*m_data, stat);
	get_statistics(*m_scripts, stat);

	return stat;
}

void Project::get_statistics(const Directory &dir, Dictionary<int> &stat) const
{
	for (auto &node : dir)
	{
		if (node->is<Directory>())
		{
			get_statistics(*dynamic_cast<const Directory*>(node.get()), stat);
		}
		else
		{
			String cls = node->class_name();
			auto it = stat.find(cls);

			if (it == stat.end()) {
				stat[cls] = 1;
			}
			else {
				it->second++;
			}
		}
	}
}

} // namespace phonometrica
