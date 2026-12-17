//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_register_types.h"

#include "godot_cpp/classes/audio_server.hpp"
#include "godot_cpp/classes/engine.hpp"
#include "godot_cpp/classes/resource_loader.hpp"
#include "godot_cpp/classes/resource_saver.hpp"
#include "godot_cpp/core/class_db.hpp"
#include "godot_cpp/core/defs.hpp"
#include "godot_cpp/godot.hpp"
#include "godot_cpp/variant/utility_functions.hpp"

#include "core/pk_attribute_list.h"
#include "core/pk_audio_effect_capture.h"
#include "core/pk_effect.h"
#include "core/pk_string_names.h"
#include "core/samplers/pk_attribute_sampler_audio.h"
#include "core/samplers/pk_attribute_sampler_curve.h"
#include "core/samplers/pk_attribute_sampler_image.h"
#include "core/samplers/pk_attribute_sampler_shape.h"
#include "integration/internal/pk_resource_handler_image.h"
#include "integration/internal/pk_resource_handler_mesh.h"
#include "integration/pk_plugin.h"
#include "pk_manager.h"
#include "scene/pk_emitter_2d.h"
#include "scene/pk_emitter_3d.h"
#include "scene/pk_emitter_control.h"

#ifdef TOOLS_ENABLED
#include "editor/inspect/pk_editor_property_bool_array.h"
#include "editor/inspect/pk_inspector_plugin.h"
#include "editor/pk_editor_plugin.h"
#endif // TOOLS_ENABLED

#include <gdextension_interface.h>

using namespace godot;

static PKManager *popcornfx_manager = nullptr;
static ObjectID popcornfx_manager_id;
static Ref<ResourceFormatLoaderPKEffect> popcornfx_effect_loader;
#ifdef TOOLS_ENABLED
static PKEditorPlugin *popcornfx_editor_plugin = nullptr;
static ObjectID popcornfx_editor_plugin_id;
#endif

void initialize_popcornfx_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		PKPlugin::create_singleton();
		PKStringNames::create_singleton();

		ClassDB::register_internal_class<PKResourceMeshEntry>();
		ClassDB::register_internal_class<PKResourceHandlerMesh>();
		ClassDB::register_internal_class<PKResourceImageEntry>();

		ClassDB::register_class<PKAttributeSampler>();
		ClassDB::register_class<PKAttributeSamplerShape>();
		ClassDB::register_class<PKAttributeSamplerImage>();
		ClassDB::register_class<PKAttributeSamplerAudio>();
		ClassDB::register_class<PKAttributeSamplerCurve>();
		ClassDB::register_class<PKAudioEffectCapture>();
		ClassDB::register_class<PKAudioEffectCaptureInstance>();
		ClassDB::register_class<PKAttributeList>();
		ClassDB::register_class<PKAttributeDesc>();
		ClassDB::register_class<PKAttributeSamplerDesc>();
		ClassDB::register_class<PKEmitter3D>();
		ClassDB::register_class<PKEmitter2D>();
		ClassDB::register_class<PKEmitterControl>();

		ClassDB::register_class<ResourceFormatLoaderPKEffect>();
		popcornfx_effect_loader.instantiate();
		ResourceLoader::get_singleton()->add_resource_format_loader(popcornfx_effect_loader);

		ClassDB::register_class<PKEffect>();
		ClassDB::register_internal_class<PKManager>();
		popcornfx_manager = memnew(PKManager);
		popcornfx_manager_id = popcornfx_manager->get_instance_id();
		popcornfx_manager->init();
	}

#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		ClassDB::register_class<PKEffectImporter>();

		if (Engine::get_singleton()->is_editor_hint()) { // Actually in editor, not just embed game.
			ClassDB::register_class<PKExportPlugin>();
			ClassDB::register_class<PKEmitter3DGizmoPlugin>();
			ClassDB::register_class<PKEditorPropertyBoolArray>();
			ClassDB::register_class<PKInspectorPlugin>();
			ClassDB::register_class<PKEditorPlugin>();
			popcornfx_editor_plugin = memnew(PKEditorPlugin);
			popcornfx_editor_plugin_id = popcornfx_editor_plugin->get_instance_id();
			popcornfx_manager->add_child(popcornfx_editor_plugin);
		}
	}
#endif // TOOLS_ENABLED
}

// AudioServer is finished after we're uninstalled. Unregister our effects to avoid an exit crash.
static void remove_popcornfx_bus_effects() {
	AudioServer *audio_server = AudioServer::get_singleton();
	if (audio_server == nullptr) {
		return;
	}
	for (int bus = 0; bus < audio_server->get_bus_count(); ++bus) {
		for (int fx = audio_server->get_bus_effect_count(bus) - 1; fx >= 0; --fx) {
			const Ref<AudioEffect> effect = audio_server->get_bus_effect(bus, fx);
			if (effect.is_valid() && effect->is_class(PKAudioEffectCapture::get_class_static())) {
				audio_server->remove_bus_effect(bus, fx);
			}
		}
	}
}

void uninitialize_popcornfx_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		if (popcornfx_editor_plugin_id.is_valid() && UtilityFunctions::is_instance_id_valid(popcornfx_editor_plugin_id)) {
			memdelete(popcornfx_editor_plugin);
		}
		popcornfx_editor_plugin = nullptr;
		popcornfx_editor_plugin_id = ObjectID();
	}
#endif // TOOLS_ENABLED

	if (p_level == MODULE_INITIALIZATION_LEVEL_SCENE) {
		remove_popcornfx_bus_effects();

		if (popcornfx_manager_id.is_valid() && UtilityFunctions::is_instance_id_valid(popcornfx_manager_id)) {
			memdelete(popcornfx_manager);
		}
		popcornfx_manager = nullptr;
		popcornfx_manager_id = ObjectID();

		ResourceLoader::get_singleton()->remove_resource_format_loader(popcornfx_effect_loader);
		popcornfx_effect_loader.unref();

		PKStringNames::destroy_singleton();
		PKPlugin::destroy_singleton();
	}
}

extern "C" {
// Initialization.
GDExtensionBool GDE_EXPORT popcornfx_init(GDExtensionInterfaceGetProcAddress p_get_proc_address,
		const GDExtensionClassLibraryPtr p_library,
		GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

	init_obj.register_initializer(initialize_popcornfx_module);
	init_obj.register_terminator(uninitialize_popcornfx_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

	return init_obj.init();
}
}
