//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_export_plugin.h"

#ifdef TOOLS_ENABLED
#include "godot_cpp/classes/dir_access.hpp"
#include "godot_cpp/classes/file_access.hpp"
#include "godot_cpp/classes/project_settings.hpp"
#include "godot_cpp/classes/resource_loader.hpp"

#include "integration/pk_plugin.h"

namespace godot {

namespace {
// Dependencies can be formatted "uid://...::Type::res://path".
String dependency_path(const String &p_dependency) {
	const int slice_count = p_dependency.get_slice_count("::");
	return slice_count > 1 ? p_dependency.get_slice("::", slice_count - 1) : p_dependency;
}
} // namespace

void PKExportPlugin::_export_begin(const PackedStringArray &p_features, bool p_is_debug, const String &p_path, uint32_t p_flags) {
	raw_export = ProjectSettings::get_singleton()->get_setting("popcornfx/export/raw_export_dependencies", true);
	added_files.clear();
	godot_exported_files.clear();
}

void PKExportPlugin::_export_end() {
	added_files.clear();
	godot_exported_files.clear();
}

void PKExportPlugin::_export_file(const String &p_path, const String &p_type, const PackedStringArray &p_features) {
	if (p_path.ends_with(".pkma")) {
		skip();
		return;
	}
	if (p_path.ends_with(".pkat")) {
		_copy_file(p_path);
		skip();
		return;
	}
	// Imported files always go through Godot, which exports their remapped data.
	if (!FileAccess::file_exists(p_path + String(".import"))) {
		if (added_files.has(p_path)) {
			skip(); // Already added as an effect dependency
			return;
		}
		godot_exported_files.insert(p_path);
	}

	if (p_path.ends_with(".pkfx")) {
		_export_effect_dependencies(p_path);
	} else if (p_path == PKPlugin::get_singleton()->get_addon_path("popcornfx.gdextension")) {
		_copy_from_recursive(PKPlugin::get_singleton()->get_addon_path("assets"));
	}
}

void PKExportPlugin::_export_effect_dependencies(const String &p_effect_path) {
	// Godot doesn't export non-imported dependencies (.pkb.cfg, .pkat, curves, vector fields, .gdignore'd Library...),
	// which PopcornFX reads through FileAccess. Raw export also adds the sources of imported ones.
	const PackedStringArray deps = ResourceLoader::get_singleton()->get_dependencies(p_effect_path);
	const String gdextension_path = PKPlugin::get_singleton()->get_addon_path("popcornfx.gdextension");
	for (const String &dep : deps) {
		const String path = dependency_path(dep);
		if (path.is_empty() || path == gdextension_path || path.ends_with(".pkma")) {
			continue;
		}
		if (!raw_export && FileAccess::file_exists(path + String(".import"))) {
			continue;
		}
		_copy_file(path);
	}
}

void PKExportPlugin::_copy_from_recursive(const String &p_path) {
	const PackedStringArray files = DirAccess::get_files_at(p_path);
	for (const String &file : files) {
		_copy_file(p_path.path_join(file));
	}

	const PackedStringArray dirs = DirAccess::get_directories_at(p_path);
	for (const String &dir : dirs) {
		_copy_from_recursive(p_path.path_join(dir));
	}
}

void PKExportPlugin::_copy_file(const String &p_path) {
	if (added_files.has(p_path) || godot_exported_files.has(p_path)) {
		return;
	}
	const Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ);
	if (file.is_valid()) {
		add_file(p_path, file->get_buffer(file->get_length()), false);
		added_files.insert(p_path);
	} else {
		WARN_PRINT(vformat("PopcornFX export: could not open dependency '%s', it won't be exported.", p_path));
	}
}
} //namespace godot

#endif // TOOLS_ENABLED
