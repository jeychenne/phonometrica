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
 * Purpose: a project stores a collection of files and metadata. There is only one project open at any given time.     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PROJECT_HPP
#define PHONOMETRICA_PROJECT_HPP

#include <functional>
#include <map>
#include <phon/application/sound.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/script.hpp>
#include <phon/application/note.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/metadata.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/utils/signal.hpp>
#include <phon/error.hpp>
#include <phon/dictionary.hpp>

namespace phonometrica {

class Runtime;
class ProtocolFile;


class Project final
{
public:

	// This must not be called directly. It is only public for the benefit of std::make_unique<Project>().
	Project(Runtime &rt, String path);

	~Project();

	static void create(Runtime &rt);

	static void preinitialize(Runtime &rt);

	static void initialize(Runtime &rt);

	static Project* get();

	// Destroy the singleton. MUST be called before the Runtime is destroyed:
	// the project holds engine Handles (m_files & co.), and disposing their
	// cells needs the engine alive. Left to the static destructor, they die
	// in atexit handlers after the Runtime — a use-after-free.
	static void destroy();

	Project(const Project &) = delete;
	Project(Project &&) = delete;


	void open(String path);

	static void close();

	bool modified() const;

	void modify();

	// Called by an annotation whose metadata could not be added to its TextGrid. While the project is being saved, the
	// failure is reported at the end; otherwise, nothing is done and the result is false.
	bool report_metadata_failure(const String &path, const char *reason);

	const String &path() const;

	void set_path(String value);

	bool has_path() const;

	/// Access to the scripting runtime, needed by consumers that load Protocol or other script-parsed
	/// resources (e.g. coding protocols from the concordance/dataset context menus).
	Runtime &runtime() { return rt; }

	void save();

	void save(String path);

	const Handle<Directory> & corpus() const;

	const Handle<Directory> & bookmarks() const;

	const Handle<Directory> & scripts() const;

	const Handle<Directory> & data() const;

	const Handle<Directory> & analyses() const;

	const Handle<Directory> & queries() const;

	const Handle<Directory> & notes() const;

	const String &directory() const;

	void import_directory(String path);

	String import_file(String path);

	// The path of a file that a script names (load, bind_to_sound, phon.project.add_file): variables such as
	// $PROJECT and a leading ~ are expanded, and a relative path is joined to the folder of the project (the current
	// folder if the project has never been saved), so that the project stores an absolute path. Throws if the file is neither in the project nor on disk: without this
	// check, the project would hold a document for a file that does not exist (a sound of duration NaN).
	String resolve_script_path(String path, const char *function) const;

	void add_query(Handle<Query> query);

	// The coding protocols listed with the queries (.phon-protocol files), sorted by path.
	Array<Handle<ProtocolFile>> protocols() const;

	void remove(DocList &files);

	void remove(ElementList &files);

	void remove(const Handle<Bookmark> &bookmark);

	void remove(const Handle<Document> &folder);

	void remove(const Handle<Directory> &folder);

	bool has_uuid() const;

	const String &uuid() const;

	static std::set<Property> get_shared_properties(const DocList &files);

	void remove_empty_script();

	DocList get_corpus_files() const;

	void clear();

	String label() const;

	void set_label(const String &value);

	Handle<Document> get(const String &path);

    void register_file(const String &path, Handle<Document> file);

	// A document of the project was saved to another file, which it now represents: it is found by its new path, and the
	// files that refer to the old one (analyses) find it too.
	void document_moved(const String &old_path, const Handle<Document> &file);

	// Access the file registry (for looking up files by path during loading).
	const Dictionary<Handle<Document>> &files() const { return m_files; }

	// Defer annotation-to-sound binding until the entire corpus is loaded.
	void defer_annotation_binding(Annotation *annot, const String &sound_path);

	// Files of the project that were not found when it was opened (see MissingFile), in the order of the project tree.
	Array<Handle<MissingFile>> missing_files() const;

	// Version of Phonometrica that last saved the project, as "major.minor.micro" (empty if the file doesn't say).
	String program_version() const;

	// True if the project was last saved by a version older than 0.9: the format has changed since (the files'
	// metadata used to be stored in a separate database), so not everything could be read.
	bool is_legacy() const;

	// Look for the missing files again. `locate` returns where a missing file (given its expected path) is now, or an
	// empty string. Each file found is read again from its entry in the project file, with its new path, in place of
	// its placeholder: properties, description and folder are kept, and an annotation's sound is looked up with
	// `locate` too if it was missing. Annotations whose sound is found are bound to it. Returns the number of files
	// found.
	intptr_t relink(const std::function<String(const String &)> &locate);

	// Remove a missing file from the project (the project then needs to be saved).
	void remove_missing_file(const Handle<MissingFile> &file);

    static void updated();

    bool is_root(const Directory *folder) const;

    // Set the properties, sounds and descriptions of the files from a text file or an XLSX file, according to the extension.
    // `separator` only applies to a text file, and `sheet` to an XLSX file (by default, the first sheet that is not hidden).
    // Returns what the user must know about the file that was read (see Dataset::reading_notes()).
    String import_metadata(const String &path, const String &separator, const String &sheet = String());

    // The reverse. `separator` only applies to a text file.
    void export_metadata(const String &path, const String &separator);

    bool empty() const;

    Array<Handle<Sound>> get_sounds() const;

    Array<Handle<Annotation>> get_annotations() const;

    // Categories of the properties of the annotations, and the values of one of them. Queries only search annotations:
    // the properties that only other files have (scripts, sounds, notes...) are of no use to them. Property's own
    // functions cover all files.
    std::set<String> get_annotation_categories() const;

    std::set<String> get_annotation_values(const String &category) const;

    Array<Handle<Concordance>> get_concordances() const;

    Array<Handle<Dataset>> get_datasets() const;

    Array<Handle<Query>> get_queries() const;

    // The scripts of the project that have a file, sorted by path.
    Array<Handle<Script>> get_scripts() const;

    void add_bookmark(Handle<Bookmark> bookmark);

	static void interpolate(String &path, std::string_view project_dir);

	static void compress(String &path, std::string_view project_dir);

	void bind_annotation(const Handle<Annotation> &annot, const String &sound_file);

	bool add_file(String path, const Handle<Directory> &parent, FileType type, bool importing);

	// Import a corpus file made from `source`. If both are in the same folder on disk, it is listed right after `source`.
	// Otherwise, it is at the end of the folder of the project that matches its folder on disk, or of the corpus if there
	// is none. Returns the new document, or null if nothing was added: the path is already in the project, or the file is
	// not a corpus file.
	Handle<Document> add_derived_file(const String &path, const Document &source);

	void clear_import_flag() { m_import_flag = false; }

	bool import_flag() const { return m_import_flag; }

	Dictionary<int> get_statistics() const;

	void add_temp_concordance(const Handle<Concordance> &conc);
	void remove_temp_concordance(const Handle<Concordance> &conc);
	// Whether a document is a concordance of the project that was never saved: it is in no folder.
	bool is_temp_concordance(const Document &doc) const;

	// Some tasks such as saving the project can take time. Let the user know about it.
	Signal<> start_activity, stop_activity;

	// Inform the UI that the project has been modified.
	Signal<> notify_update;

	// Lightweight signal: the modification flag has changed (no full refresh).
	Signal<> modification_changed;

	// Inform the viewer that the views need to be saved
	Signal<> about_to_close;

	// Inform the project manager that the project has been closed.
	Signal<> notify_closed;

	// Send when only the metadata has been changed.
	Signal<> metadata_updated;

	// Inform the UI that an error occurred.
	Signal<const String &> notify_error;

	// Emitted at the end of loading a project when some of its files were not found (see missing_files()).
	Signal<> missing_files_found;

	// Emitted at the end of loading a project saved by a version older than 0.9 (see is_legacy()).
	Signal<> legacy_project_loaded;

	Signal<> initialized;

private:

    void load();
	void write();

	void parse_corpus(xml_node root, Directory *folder);
	void parse_metadata(xml_node root);
	void parse_program_version(xml_node root);
	void parse_scripts(xml_node root, Directory *folder);
	void parse_queries(xml_node root, Directory *folder);
	void parse_bookmarks(xml_node root, Directory *folder);
	void parse_changelog(xml_node root);
	void parse_data(xml_node root, Directory *folder);

	void parse_notes(xml_node root, Directory *folder);

	void write_corpus(xml_node root);
	void write_metadata(xml_node root);
	void write_bookmarks(xml_node root);
	void write_scripts(xml_node root);
	void write_data(xml_node root);
	void write_analyses(xml_node root);
	void write_queries(xml_node root);
	void write_notes(xml_node root);

	void add_folder(String path, const Handle<Directory> &parent, bool importing);

	// The folder of the corpus that matches the disk folder of `path`, a file made from `source` (see add_derived_file),
	// or null if there is none.
	Directory *find_matching_folder(const String &path, const Document &source) const;

	void bind_annotations();

	// A missing file met while loading (its file does not exist): a placeholder takes its place in `folder`. Returns
	// false if the file exists.
	bool add_missing_file(xml_node node, Directory *folder, const String &path);

	// The sound registered under `path`, or under the path it was found at if it was missing; null if there is none.
	Handle<Sound> find_sound(const String &path) const;

	// Bind the annotations waiting for a sound that was missing to it, once it is found.
	void bind_waiting_annotations();

	void create_uuid();

	void reinitialize();

	const Handle<Document> & get_file_handle(const String &path, std::string_view msg);

    void emit_signal(const String &signal, Variant value);

    void emit_signal(const String &signal);

    // Tell the scripts that a file was read (when the project is opened or when the file is added to it), and that it was
    // added to the project by the user or by a script.
    void emit_loaded(const Handle<Document> &file);
    void emit_imported(const Handle<Document> &file);

    // The type of the property is guessed from the value, unless `is_text` is true or the category already has a type.
    void tag_file(Handle<Document> &file, const String &category, const String &value, bool is_text);

    void set_default_bindings();

    bool set_import_flag() { m_import_flag = true; return false; }

	template<typename T>
	Array<Handle<T>> get_files(const Directory &root) const
	{
		Array<Handle<T>> result;
		find_files<T>(root, result);

		std::sort(result.begin(), result.end(), [](const Handle<T> &f1, const Handle<T> &f2) -> bool {
			return f1->path() < f2->path();
		});

		return result;
	}

	template<typename T>
	void find_files(const Directory &dir, Array<Handle<T>> &files) const
	{
		for (auto &elem : dir)
		{
			if (dynamic_cast<T*>(elem.get())) {
				files.append(handle_cast<T>(elem));
			}
			else if (elem->is<Directory>()) {
				find_files<T>(*handle_cast<Directory>(elem), files);
			}
		}
	}

	void get_statistics(const Directory &dir, Dictionary<int> &stat) const;

    static Query::Type get_query_type(const String &path);

    static std::unique_ptr<Project> instance;

	Runtime &rt;

	// Path on disk.
	String m_path;

	// Base directory for the project.
	String m_directory;

	// Map all registered file paths to a file object. This ensures that we don't create several
	// objects for the same file.
	Dictionary<Handle<Document>> m_files;

	// Concordances don't appear in the tree are not saved unless they are modified, so we store them
	// here when they are created
	Array<Handle<Concordance>> m_temp_conc_list;

	// When loading a project, an annotation may be loaded before the sound file it is bound to,
	// so binding can't happen at that time. Instead, annotations are stored into this accumulator
	// and binding happens once the project is loaded.
	std::vector<std::pair<Annotation*,String>> m_accumulator;

	// Annotations bound to a sound that is missing (by its path): they are bound to it when it is found again.
	std::vector<std::pair<Handle<Annotation>, String>> m_waiting_bindings;

	// Where the missing files that were found are now (old path to new path).
	std::map<String, String> m_relinked;

	Handle<Directory> m_corpus;

	Handle<Directory> m_bookmarks;

	Handle<Directory> m_scripts;

	Handle<Directory> m_data;

	Handle<Directory> m_analyses;

	Handle<Directory> m_queries;

	Handle<Directory> m_notes;

	// UUID for the project.
	String m_uuid;

	// Version of Phonometrica that last saved the project (major, minor, micro), or -1 for major if unknown.
	int m_program_version[3] = { -1, 0, 0 };

	// The project being loaded was saved by a version older than 0.9 (see is_legacy()).
	bool m_legacy = false;

	// Bookmarks of a legacy project that could not be read (reported once the project is loaded).
	std::vector<String> m_skipped_bookmarks;

	// Project metadata.
	Changelog m_changelog;

	// Optional user-defined label for the project
	String m_label;

	// While the project is being saved: the TextGrids that the metadata could not be added to.
	bool m_saving = false;
	std::vector<std::string> m_metadata_failures;

	// Register modifications.
	bool m_modified = false;

	// Used to indicate that some files could not be imported.
	bool m_import_flag = false;

};

} // namespace phonometrica

#endif // PHONOMETRICA_PROJECT_HPP
