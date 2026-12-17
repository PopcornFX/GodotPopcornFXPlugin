//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_editor_plugin.h"

#include "godot_cpp/classes/dir_access.hpp"
#include "godot_cpp/classes/editor_file_system.hpp"
#include "godot_cpp/classes/editor_interface.hpp"
#include "godot_cpp/classes/editor_settings.hpp"
#include "godot_cpp/classes/file_access.hpp"
#include "godot_cpp/classes/project_settings.hpp"
#include "godot_cpp/variant/utility_functions.hpp"

#include "integration/internal/pk_project_settings.h"
#include "integration/pk_plugin.h"
#include "pk_manager.h"

using namespace godot;

namespace {
const char *const SOURCE_PACK_SETTING = "popcornfx/editor/source_pack";
} //namespace

void PKEditorPlugin::_enter_tree() {
	_add_editor_setting_ifn(Variant::BOOL, "popcornfx/emitters/foldable_attributes", PROPERTY_HINT_NONE, "", false);

	export_plugin.instantiate();
	add_export_plugin(export_plugin);

	effect_importer.instantiate();
	add_import_plugin(effect_importer);

	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);

	pk_emitter_3d_gizmo_plugin.instantiate();
	add_node_3d_gizmo_plugin(pk_emitter_3d_gizmo_plugin);

	EditorFileSystem *efs = EditorInterface::get_singleton()->get_resource_filesystem();
	const Callable on_scan_finished = callable_mp(this, &PKEditorPlugin::_on_scan_finished);
	if (!efs->is_connected("sources_changed", on_scan_finished)) {
		efs->connect("sources_changed", on_scan_finished);
	}
	callable_mp(this, &PKEditorPlugin::_update_after_scan).call_deferred();
}

void PKEditorPlugin::_exit_tree() {
	EditorFileSystem *efs = EditorInterface::get_singleton()->get_resource_filesystem();
	const Callable on_scan_finished = callable_mp(this, &PKEditorPlugin::_on_scan_finished);
	if (efs != nullptr && efs->is_connected("sources_changed", on_scan_finished)) {
		efs->disconnect("sources_changed", on_scan_finished);
	}

	remove_export_plugin(export_plugin);
	remove_import_plugin(effect_importer);
	remove_inspector_plugin(inspector_plugin);
	remove_node_3d_gizmo_plugin(pk_emitter_3d_gizmo_plugin);
}

// sources_changed is emitted at the end of every filesystem scan, even when nothing changed (unlike filesystem_changed).
void PKEditorPlugin::_on_scan_finished(bool p_sources_changed) {
	if (!update_queued) {
		update_queued = true;
		callable_mp(this, &PKEditorPlugin::_update_after_scan).call_deferred();
	}
}

void PKEditorPlugin::_update_after_scan() {
	update_queued = false;
	_try_auto_detect_source_pack(); // A PopcornFX project may have been created in the Godot project.
	_reimport_all_effects();
}

void PKEditorPlugin::_try_auto_detect_source_pack() {
	if (!is_inside_tree() || PKPlugin::get_singleton()->get_project_settings()->is_source_pack_found()) {
		return;
	}

	ProjectSettings *settings = ProjectSettings::get_singleton();

	const String current = settings->get_setting(SOURCE_PACK_SETTING, "");
	if (!current.is_empty() && current != "res://" && FileAccess::file_exists(current)) {
		return;
	}

	// The editor's folder tree is incomplete while it scans: retried when the scan is over.
	EditorFileSystem *efs = EditorInterface::get_singleton()->get_resource_filesystem();
	if (efs->is_scanning()) {
		return;
	}

	PackedStringArray projects;
	_find_popcornfx_projects(efs->get_filesystem(), PKPlugin::get_singleton()->get_addon_dir(), projects);

	if (projects.is_empty()) {
		WARN_PRINT_ONCE(vformat("PopcornFX: No PopcornFX project (.pkproj) found. Create one inside this Godot project with the PopcornFX Editor: it will be detected automatically, or set it in Project Settings > %s.", SOURCE_PACK_SETTING));
		return;
	}
	if (projects.size() > 1) {
		WARN_PRINT_ONCE(vformat("PopcornFX: Several PopcornFX projects found, choose the one to use in Project Settings > %s:\n%s", SOURCE_PACK_SETTING, String("\n").join(projects)));
		return;
	}

	const String project = projects[0];
	settings->set_setting(SOURCE_PACK_SETTING, project);
	settings->save();

	PKManager::get_singleton()->update_settings();
	if (!PKPlugin::get_singleton()->get_project_settings()->is_source_pack_found()) {
		return;
	}

	UtilityFunctions::print(vformat("PopcornFX: Using the PopcornFX project \"%s\". Importing its effects.", project));

	effect_reimport_pending = true;
}

void PKEditorPlugin::_reimport_all_effects() {
	if (!effect_reimport_pending || !is_inside_tree()) {
		return;
	}
	EditorFileSystem *efs = EditorInterface::get_singleton()->get_resource_filesystem();
	if (efs->is_scanning()) {
		return; // Retried when the scan is over.
	}
	effect_reimport_pending = false;

	PackedStringArray effects;
	_find_effects(efs->get_filesystem(), effects);
	if (!effects.is_empty()) {
		efs->reimport_files(effects);
	}
}

void PKEditorPlugin::_find_popcornfx_projects(EditorFileSystemDirectory *p_dir, const String &p_addon_dir, PackedStringArray &r_projects) {
	if (p_dir == nullptr) {
		return;
	}
	const String dir_path = p_dir->get_path();
	if (dir_path.trim_suffix("/") == p_addon_dir) {
		return;
	}
	const PackedStringArray files = DirAccess::get_files_at(dir_path);
	for (int64_t i = 0; i < files.size(); ++i) {
		const String &file = files[i];
		if (file.get_extension().to_lower() == "pkproj") {
			r_projects.push_back(dir_path.path_join(file));
		}
	}
	for (int32_t i = 0; i < p_dir->get_subdir_count(); ++i) {
		_find_popcornfx_projects(p_dir->get_subdir(i), p_addon_dir, r_projects);
	}
}

void PKEditorPlugin::_find_effects(EditorFileSystemDirectory *p_dir, PackedStringArray &r_effects) {
	if (p_dir == nullptr) {
		return;
	}
	for (int32_t i = 0; i < p_dir->get_file_count(); ++i) {
		const String path = p_dir->get_file_path(i);
		if (path.get_extension().to_lower() == "pkfx") {
			r_effects.push_back(path);
		}
	}
	for (int32_t i = 0; i < p_dir->get_subdir_count(); ++i) {
		_find_effects(p_dir->get_subdir(i), r_effects);
	}
}

void PKEditorPlugin::_add_editor_setting_ifn(Variant::Type p_type, const String &p_name, PropertyHint p_hint, const char *p_hint_string, Variant p_default_value) {
	const Ref<EditorSettings> e_settings = EditorInterface::get_singleton()->get_editor_settings();
	if (!e_settings->has_setting(p_name)) {
		e_settings->set_setting(p_name, p_default_value);
	}
	Dictionary d;
	d["name"] = p_name;
	d["type"] = p_type;
	d["hint"] = p_hint;
	d["hint_string"] = p_hint_string;
	e_settings->add_property_info(d);
	e_settings->set_initial_value(p_name, p_default_value, false);
}
