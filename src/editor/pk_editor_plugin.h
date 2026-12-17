//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#ifdef TOOLS_ENABLED

#include "godot_cpp/classes/editor_file_system_directory.hpp"
#include "godot_cpp/classes/editor_plugin.hpp"

#include "export/pk_export_plugin.h"
#include "gizmo/pk_emitter_3d_gizmo_plugin.h"
#include "import/pk_effect_importer.h"
#include "inspect/pk_inspector_plugin.h"

namespace godot {

class PKEditorPlugin : public EditorPlugin {
	GDCLASS(PKEditorPlugin, EditorPlugin);

public:
	virtual void _enter_tree() override;
	virtual void _exit_tree() override;

	PKEditorPlugin() = default;

protected:
	static void _bind_methods() {}

	Ref<PKExportPlugin> export_plugin;
	Ref<PKEffectImporter> effect_importer;
	Ref<PKInspectorPlugin> inspector_plugin;
	Ref<PKEmitter3DGizmoPlugin> pk_emitter_3d_gizmo_plugin;

private:
	void _on_scan_finished(bool p_sources_changed);
	void _update_after_scan();
	void _try_auto_detect_source_pack();
	void _reimport_all_effects();
	static void _find_popcornfx_projects(EditorFileSystemDirectory *p_dir, const String &p_addon_dir, PackedStringArray &r_projects);
	static void _find_effects(EditorFileSystemDirectory *p_dir, PackedStringArray &r_effects);

	bool update_queued = false;
	bool effect_reimport_pending = false;

	static void _add_editor_setting_ifn(Variant::Type p_type, const String &p_name, PropertyHint p_hint, const char *p_hint_string, Variant p_default_value);
};

} // namespace godot
#endif
