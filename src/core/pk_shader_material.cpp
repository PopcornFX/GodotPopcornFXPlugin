//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_shader_material.h"

#include "godot_cpp/classes/engine.hpp"
#include "godot_cpp/classes/node.hpp"
#include "godot_cpp/classes/project_settings.hpp"
#include "godot_cpp/classes/rendering_server.hpp"
#include "godot_cpp/classes/resource_loader.hpp"
#include "godot_cpp/classes/shader_material.hpp"

#include "integration/engine/pk_file_system_controller.h"
#include "integration/engine/render/pk_renderer_cache.h"
#include "integration/internal/pk_resource_handler_mesh.h"
#include "integration/pk_plugin.h"
#include "integration/pk_plugin_types.h"

#include <pk_particles/include/Renderers/ps_renderer_base.h>
#include <pk_render_helpers/include/render_features/rh_features_basic.h>

using RS = RenderingServer;

static String virtual_to_resource_path(const CString &p_pk_path) {
	CString clean_path = p_pk_path;
	CFilePath::Purify(clean_path);
	return PKFileSystemController::get_default()->sanitize_path(clean_path, true);
}

static Ref<Texture2D> load_texture_pk(const CString &p_pk_path) {
	if (p_pk_path.Empty()) {
		return nullptr;
	}

	return ResourceLoader::get_singleton()->load(virtual_to_resource_path(p_pk_path), "Texture2D");
}

static Ref<Mesh> load_mesh_pk(const CString &p_pk_path) {
	if (p_pk_path.Empty()) {
		return nullptr;
	}
	const String path = virtual_to_resource_path(p_pk_path);

	RenderingServer::get_singleton()->force_sync(); // Needed to avoid cyclic load errors.
	Ref<godot::Resource> resource = ResourceLoader::get_singleton()->load(path);
	if (resource.is_null()) {
		return nullptr;
	}

	return PKResourceHandlerMesh::gd_merge_packed_scene_mesh(resource);
}

String PKShaderMaterial::get_renderer_class_name(ERendererClass p_renderer_class) {
	switch (p_renderer_class) {
		case Renderer_Billboard:
			return "BILLBOARD";
		case Renderer_Ribbon:
			return "RIBBON";
		case Renderer_Mesh:
			return "MESH";
		case Renderer_Triangle:
			return "TRIANGLE";
		case Renderer_Decal:
			return "DECAL";
		case Renderer_Light:
			return "LIGHT";
		case Renderer_Sound:
			return "SOUND";
		default:
			PK_ASSERT_NOT_IMPLEMENTED();
			return "NOTIMPLEMENTED";
	}
}

String PKShaderMaterial::get_blend_mode_name(BlendMode p_mode) {
	switch (p_mode) {
		case BlendMode::OPAQUE:
			return "OPAQUE";
		case BlendMode::MASKED:
			return "MASKED";
		case BlendMode::ADDITIVE:
			return "ADDITIVE";
		case BlendMode::ADDITIVE_NO_ALPHA:
			return "ADDITIVE_NO_ALPHA";
		case BlendMode::ALPHA_BLEND:
			return "ALPHA";
		case BlendMode::PREMUL_ALPHA:
			return "PREMUL_ALPHA";
		default:
			return "";
	}
}

String PKShaderMaterial::get_variation_flag_name(VariationFlags p_flag) {
	switch (p_flag) {
		case VariationFlags::LIGHTING:
			return "LIGHTING";
		case VariationFlags::LIGHTING_LEGACY:
			return "LIGHTING_LEGACY";
		case VariationFlags::DOUBLE_SIDED:
			return "DOUBLE_SIDED";
		case VariationFlags::DIFFUSE:
			return "DIFFUSE";
		case VariationFlags::DIFFUSE_RAMP:
			return "DIFFUSE_RAMP";
		case VariationFlags::EMISSIVE:
			return "EMISSIVE";
		case VariationFlags::EMISSIVE_RAMP:
			return "EMISSIVE_RAMP";
		case VariationFlags::ALPHA_REMAP:
			return "ALPHA_REMAP";
		case VariationFlags::ALPHA_MASKS:
			return "ALPHA_MASKS";
		case VariationFlags::SIZE_2D:
			return "SIZE2D";
		case VariationFlags::ATLAS:
			return "ATLAS";
		case VariationFlags::ATLAS_BLEND_SOFT:
			return "ATLAS_BLEND_SOFT";
		case VariationFlags::ATLAS_BLEND_MV:
			return "ATLAS_BLEND_MV";
		case VariationFlags::TRANSFORM_UVS:
			return "TRANSFORM_UVS";
		case VariationFlags::SOFT_PARTICLES:
			return "SOFT_PARTICLES";
		case VariationFlags::CORRECT_DEFORMATION:
			return "CORRECT_DEFORMATION";
		case VariationFlags::DISTORTION:
			return "DISTORTION";
		case VariationFlags::UV_DISTORTIONS:
			return "UV_DISTORTIONS";
		case VariationFlags::DISSOLVE:
			return "DISSOLVE";
		case VariationFlags::VAT_FLUID:
			return "VAT_FLUID";
		case VariationFlags::VAT_SOFT:
			return "VAT_SOFT";
		case VariationFlags::VAT_RIGID:
			return "VAT_RIGID";
		case VariationFlags::SKELETAL_ANIM:
			return "SKELETAL_ANIM";
		case VariationFlags::SKELETAL_INTERPOL:
			return "SKELETAL_INTERPOL";
		case VariationFlags::SKELETAL_TRACK_INTERPOL:
			return "SKELETAL_TRACK_INTERPOL";
		case VariationFlags::BILLBOARD_PLANE_ALIGNED:
			return "BILLBOARD_PLANE_ALIGNED";
		case VariationFlags::BILLBOARD_AXIS_ALIGNED:
			return "BILLBOARD_AXIS_ALIGNED";
		case VariationFlags::BILLBOARD_CAPSULE:
			return "BILLBOARD_CAPSULE";
		case VariationFlags::USE_VERTEX_COLOR:
			return "USE_VERTEX_COLOR";
		default:
			return "";
	}
}

void PKShaderMaterial::init_from_renderer(const CRendererDataBase &p_renderer, PKRender::RenderMode p_render_mode) {
	const SRendererDeclaration &decl = p_renderer.m_Declaration;
	renderer_type = p_renderer.m_RendererType;
	variation_flags = VariationFlags::NONE;
	cast_shadows = false;
	render_mode = p_render_mode;

	const bool legacy_lit_opaque = decl.IsFeatureEnabled(BasicRendererProperties::SID_LegacyLitOpaque());
	const bool legacy_lit = decl.IsFeatureEnabled(BasicRendererProperties::SID_LegacyLit());
	const bool lit = decl.IsFeatureEnabled(BasicRendererProperties::SID_Lit());

	// Lighting
	if (legacy_lit_opaque) {
		set_variation_flag(VariationFlags::LIGHTING_LEGACY);
		cast_shadows |= decl.GetPropertyValue_B(BasicRendererProperties::SID_LegacyLitOpaque_CastShadows(), false);
		tex_normal = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_LegacyLitOpaque_NormalMap(), CString::EmptyString));
		tex_specular = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_LegacyLitOpaque_SpecularMap(), CString::EmptyString));
	} else if (legacy_lit) {
		set_variation_flag(VariationFlags::LIGHTING_LEGACY);
		cast_shadows |= decl.GetPropertyValue_B(BasicRendererProperties::SID_LegacyLit_CastShadows(), false);
		tex_normal = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_LegacyLit_NormalMap(), CString::EmptyString));
		tex_specular = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_LegacyLit_SpecularMap(), CString::EmptyString));
	} else if (lit) {
		set_variation_flag(VariationFlags::LIGHTING);
		cast_shadows |= decl.GetPropertyValue_B(BasicRendererProperties::SID_Lit_CastShadows(), false);
		tex_normal = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Lit_NormalMap(), CString::EmptyString));
		tex_rough_metal = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Lit_RoughMetalMap(), CString::EmptyString));
		roughness = decl.GetPropertyValue_F1(BasicRendererProperties::SID_Lit_Roughness(), 1.0f);
		metalness = decl.GetPropertyValue_F1(BasicRendererProperties::SID_Lit_Metalness(), 0.0f);
	}

	// Transparency / Opaque
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Transparent())) {
		const SRendererFeaturePropertyValue *transparent_type = decl.FindProperty(BasicRendererProperties::SID_Transparent_Type());
		if (transparent_type != nullptr) {
			switch (transparent_type->ValueI().x()) {
				case BasicRendererProperties::Additive:
					blend_mode = BlendMode::ADDITIVE;
					break;
				case BasicRendererProperties::AdditiveNoAlpha:
					blend_mode = BlendMode::ADDITIVE_NO_ALPHA;
					break;
				case BasicRendererProperties::PremultipliedAlpha:
					blend_mode = BlendMode::PREMUL_ALPHA;
					break;
				default:
					blend_mode = BlendMode::ALPHA_BLEND;
					break;
			}
		} else { // New materials
			blend_mode = BlendMode::PREMUL_ALPHA;
			set_variation_flag(VariationFlags::DOUBLE_SIDED);
		}
		transparent_sort_override = decl.GetPropertyValue_I1(BasicRendererProperties::SID_Transparent_GlobalSortOverride(), 0);
		transparent_sort_offset = decl.GetPropertyValue_F1(BasicRendererProperties::SID_Transparent_CameraSortOffset(), 0);
	} else if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Opaque())) {
		const int opaque_type = decl.GetPropertyValue_I1(BasicRendererProperties::SID_Opaque_Type(), 0);
		if (opaque_type == BasicRendererProperties::Masked) {
			blend_mode = BlendMode::MASKED;
		} else {
			blend_mode = BlendMode::OPAQUE;
		}
		cast_shadows |= decl.GetPropertyValue_B(BasicRendererProperties::SID_Opaque_CastShadows(), false);
		mask_threshold = decl.GetPropertyValue_F1(BasicRendererProperties::SID_Opaque_MaskThreshold(), 0.0f);
	}

	// Diffuse
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Diffuse())) {
		set_variation_flag(VariationFlags::DIFFUSE);
		tex_diffuse = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Diffuse_DiffuseMap(), CString::EmptyString));
		if (decl.IsFeatureEnabled(BasicRendererProperties::SID_DiffuseRamp())) {
			set_variation_flag(VariationFlags::DIFFUSE_RAMP);
			tex_diffuse_ramp = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_DiffuseRamp_RampMap(), CString::EmptyString));
		}
	}

	// Distortion
	else if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Distortion())) {
		set_variation_flag(VariationFlags::DISTORTION);
		tex_diffuse = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Distortion_DistortionMap(), CString::EmptyString));
		// TODO: Warn user if texture isn't loaded as a normal map
	}

	// Emissive
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Emissive())) {
		set_variation_flag(VariationFlags::EMISSIVE);
		tex_emissive = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Emissive_EmissiveMap(), CString::EmptyString));
		if (decl.IsFeatureEnabled(BasicRendererProperties::SID_EmissiveRamp())) {
			set_variation_flag(VariationFlags::EMISSIVE_RAMP);
			tex_emissive_ramp = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_EmissiveRamp_RampMap(), CString::EmptyString));
		}
	}

	// Texture atlas
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Atlas())) {
		set_variation_flag(VariationFlags::ATLAS);
		const BasicRendererProperties::EAtlasBlendingType blending_type = decl.GetPropertyValue_Enum(BasicRendererProperties::SID_Atlas_Blending(), BasicRendererProperties::None);
		if (blending_type == BasicRendererProperties::Linear) {
			set_variation_flag(VariationFlags::ATLAS_BLEND_SOFT);
		} else if (blending_type == BasicRendererProperties::MotionVectors) {
			set_variation_flag(VariationFlags::ATLAS_BLEND_MV);
			tex_motion_vectors = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Atlas_MotionVectorsMap(), CString::EmptyString));

			const CFloat2 distortion_strength = decl.GetPropertyValue_F2(BasicRendererProperties::SID_Atlas_DistortionStrength(), CFloat2::ZERO);
			mv_distortion_strength_columns = distortion_strength.x();
			mv_distortion_strength_rows = distortion_strength.y();
		}
	}

	// Transform UVs
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_TransformUVs())) {
		set_variation_flag(VariationFlags::TRANSFORM_UVS);
		transform_uv_rgb_only = decl.GetPropertyValue_B(BasicRendererProperties::SID_TransformUVs_RGBOnly(), false);
		transform_uv_rotation_center = to_gd(decl.GetPropertyValue_F2(CStringId("TransformUVs.RotationCenter"), CFloat2(0.5f, 0.5f))); // TODO use a proper method from BasicRendererProperties to retrieve the rotation center
	}

	// Alpha remap
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_AlphaRemap())) {
		set_variation_flag(VariationFlags::ALPHA_REMAP);
		tex_alpha_remap = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_AlphaRemap_AlphaMap(), CString::EmptyString));
	}

	// Alpha masks
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_AlphaMasks())) {
		set_variation_flag(VariationFlags::ALPHA_MASKS);

		alpha_mask_1_intensity = decl.GetPropertyValue_F1(BasicRendererProperties::SID_AlphaMasks_Mask1Intensity(), 1.0f);
		alpha_mask_1_weight = decl.GetPropertyValue_F1(BasicRendererProperties::SID_AlphaMasks_Mask1Weight(), 1.0f);
		alpha_mask_1_scale = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_AlphaMasks_Mask1Scale(), CFloat2::ONE));
		alpha_mask_1_rotation_speed = decl.GetPropertyValue_F1(BasicRendererProperties::SID_AlphaMasks_Mask1RotationSpeed(), 0.0f);
		alpha_mask_1_translation_speed = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_AlphaMasks_Mask1TranslationSpeed(), CFloat2::ZERO));

		alpha_mask_2_intensity = decl.GetPropertyValue_F1(BasicRendererProperties::SID_AlphaMasks_Mask2Intensity(), 1.0f);
		alpha_mask_2_weight = decl.GetPropertyValue_F1(BasicRendererProperties::SID_AlphaMasks_Mask2Weight(), 1.0f);
		alpha_mask_2_scale = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_AlphaMasks_Mask2Scale(), CFloat2::ONE));
		alpha_mask_2_rotation_speed = decl.GetPropertyValue_F1(BasicRendererProperties::SID_AlphaMasks_Mask2RotationSpeed(), 0.0f);
		alpha_mask_2_translation_speed = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_AlphaMasks_Mask2TranslationSpeed(), CFloat2::ZERO));

		tex_alpha_mask_1_map = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_AlphaMasks_Mask1Map(), CString::EmptyString));
		tex_alpha_mask_2_map = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_AlphaMasks_Mask2Map(), CString::EmptyString));
	}

	// UV Distortions
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_UVDistortions())) {
		set_variation_flag(VariationFlags::UV_DISTORTIONS);

		uv_distortions_1_intensity = decl.GetPropertyValue_F1(BasicRendererProperties::SID_UVDistortions_Distortion1Intensity(), 1.0f);
		uv_distortions_1_scale = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_UVDistortions_Distortion1Scale(), CFloat2::ONE));
		uv_distortions_1_rotation_speed = decl.GetPropertyValue_F1(BasicRendererProperties::SID_UVDistortions_Distortion1RotationSpeed(), 0.0f);
		uv_distortions_1_translation_speed = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_UVDistortions_Distortion1TranslationSpeed(), CFloat2::ZERO));

		uv_distortions_2_intensity = decl.GetPropertyValue_F1(BasicRendererProperties::SID_UVDistortions_Distortion2Intensity(), 1.0f);
		uv_distortions_2_scale = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_UVDistortions_Distortion2Scale(), CFloat2::ONE));
		uv_distortions_2_rotation_speed = decl.GetPropertyValue_F1(BasicRendererProperties::SID_UVDistortions_Distortion2RotationSpeed(), 0.0f);
		uv_distortions_2_translation_speed = to_gd(decl.GetPropertyValue_F2(BasicRendererProperties::SID_UVDistortions_Distortion2TranslationSpeed(), CFloat2::ZERO));

		tex_uv_distortions_1_map = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_UVDistortions_Distortion1Map(), CString::EmptyString));
		tex_uv_distortions_2_map = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_UVDistortions_Distortion2Map(), CString::EmptyString));
	}

	// Dissolve
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Dissolve())) {
		set_variation_flag(VariationFlags::DISSOLVE);

		dissolve_softness = decl.GetPropertyValue_F1(BasicRendererProperties::SID_Dissolve_DissolveSoftness(), 0.0f);
		tex_dissolve_map = load_texture_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Dissolve_DissolveMap(), CString::EmptyString));
	}

	// Soft particles
	if (decl.IsFeatureEnabled(BasicRendererProperties::SID_SoftParticles())) {
		set_variation_flag(VariationFlags::SOFT_PARTICLES);
		softness_distance = decl.GetPropertyValue_F1(BasicRendererProperties::SID_SoftParticles_SoftnessDistance(), 0.0f);
	}

	switch (renderer_type) {
		case Renderer_Billboard: {
			// Billboarding Mode
			EBillboardMode billboard_mode = decl.GetPropertyValue_Enum(BasicRendererProperties::SID_BillboardingMode(), BillboardMode_ScreenAligned);
			if (billboard_mode == BillboardMode_PlaneAligned) {
				set_variation_flag(VariationFlags::BILLBOARD_PLANE_ALIGNED);
			}
			if (billboard_mode == BillboardMode_AxisAligned || billboard_mode == BillboardMode_AxisAlignedSpheroid || billboard_mode == BillboardMode_AxisAlignedCapsule) {
				set_variation_flag(VariationFlags::BILLBOARD_AXIS_ALIGNED);
			}
			if (decl.GetPropertyValue_Enum(BasicRendererProperties::SID_BillboardingMode(), BillboardMode_ScreenAligned) == BillboardMode_AxisAlignedCapsule) {
				set_variation_flag(VariationFlags::BILLBOARD_CAPSULE);
			}
			break;
		}
		case Renderer_Mesh:
			// Mesh Resource
			mesh = load_mesh_pk(decl.GetPropertyValue_Path(BasicRendererProperties::SID_Mesh(), CString::EmptyString));

			// Double sided
			if (decl.IsFeatureEnabled(BasicRendererProperties::SID_Culling_DoubleSided())) {
				set_variation_flag(VariationFlags::DOUBLE_SIDED);
			}

			// Vertex color
			if (decl.IsFeatureEnabled(BasicRendererProperties::SID_UseVertexColor())) {
				set_variation_flag(VariationFlags::USE_VERTEX_COLOR);
			}
			break;

		default:
			break;
	}
}

void PKShaderMaterial::create_material_instance() {
	// Load the material and create a new instance
	Ref<Shader> shader;
	{
		ResourceLoader *loader = ResourceLoader::get_singleton();
		const Ref<Shader> loaded_shader = loader->load(_get_shader_path(), "Shader");
		if (PKGD_VERIFY(loaded_shader.is_valid())) {
			shader = loaded_shader->duplicate_deep();
		}
	}

	// Nothing to do if the shader isn't loaded or there are no variations
	if (shader.is_null() || variation_flags == VariationFlags::NONE) {
		return;
	}

	// Add all shader defines to a string
	String shader_defines;
	if (render_mode == PKRender::RENDER_MODE_3D) {
		shader_defines += "#define PK_IS_3D\n";
	} else if (render_mode == PKRender::RENDER_MODE_2D) {
		shader_defines += "#define PK_IS_2D\n";
	}
	shader_defines += "#define PK_RENDERER_" + get_renderer_class_name(renderer_type) + "\n";
	shader_defines += "#define PK_BLEND_" + get_blend_mode_name(blend_mode) + "\n";
	for (uint32_t i = 0; i < (uint32_t)VariationFlags::MAX; ++i) {
		const VariationFlags cur_flag = (VariationFlags)(1 << i);
		if (!has_variation_flag(cur_flag)) {
			continue;
		}

		String flag_name = get_variation_flag_name(cur_flag);
		if (flag_name == "") {
			continue;
		}

		shader_defines += "#define PK_HAS_" + flag_name + "\n";
	}

	// Add constant defines at the start of the material's shader code
	String shader_code = shader->get_code();
	shader_code = shader_code.insert(0, shader_defines);

	Dictionary version_info = Engine::get_singleton()->get_version_info();

	// TODO: 4.8: clean this up, call set_include_path directly
	if (shader->has_method("set_include_path")) {
		shader->call("set_include_path", PKPlugin::get_singleton()->get_addon_path("assets/materials/"));
	} else {
		// Godot <4.8 doesn't expose Shader::set_include_path to GDExtensions and Shader uses asset path as the include path when it has one
		// Using set_path then clearing after loading the code breaks 2D particle material loading, but take_over_path might cause wrong reimports in the same situation.
		// Tested using different feature sets in different emitters and saw no issues, but to monitor. - Arthur
		shader->take_over_path(PKPlugin::get_singleton()->get_addon_path("assets/materials/"));
	}
	shader->set_code(shader_code);

	// Create the material instance and set its shader
	material.instantiate();
	material->set_shader(shader);

	// If a mesh has been loaded, set its material for every surface
	if (mesh.is_valid()) {
		const uint32_t surface_count = mesh->get_surface_count();
		for (uint32_t i = 0; i < surface_count; ++i) {
			mesh->surface_set_material(i, material);
		}
	}
}

void PKShaderMaterial::apply_to_visual_instance(RID p_instance) const {
	RS *rs = RS::get_singleton();

	rs->instance_geometry_set_cast_shadows_setting(p_instance,
			cast_shadows ? RS::SHADOW_CASTING_SETTING_ON : RS::SHADOW_CASTING_SETTING_OFF);

	if (is_transparent()) {
		rs->instance_set_pivot_data(p_instance, transparent_sort_offset, true);
	}
}

void PKShaderMaterial::bind_material_properties(const PKRendererCache *p_renderer_cache) const {
	if (is_transparent()) {
		material->set_render_priority(CLAMP(transparent_sort_override, -128, 127));
	}
	if (render_mode == PKRender::RENDER_MODE_2D) {
		material->set_shader_parameter("in_unit_pixel_size", PKPlugin::get_singleton()->get_project_settings()->unit_pixel_size());
	}
	if (blend_mode == BlendMode::MASKED) {
		material->set_shader_parameter("in_mask_threshold", mask_threshold);
	}
	if (needs_atlas_rects()) {
		material->set_shader_parameter("in_tex_atlas_rects", p_renderer_cache->get_atlas_rects_srv());
	}
	if (has_variation_flag(VariationFlags::DIFFUSE)) {
		material->set_shader_parameter("in_tex_diffuse", tex_diffuse);
	}
	if (has_variation_flag(VariationFlags::DIFFUSE_RAMP)) {
		material->set_shader_parameter("in_tex_diffuse_ramp", tex_diffuse_ramp);
	}
	if (has_variation_flag(VariationFlags::EMISSIVE)) {
		material->set_shader_parameter("in_tex_emissive", tex_emissive);
	}
	if (has_variation_flag(VariationFlags::EMISSIVE_RAMP)) {
		material->set_shader_parameter("in_tex_emissive_ramp", tex_emissive_ramp);
	}
	if (has_variation_flag(VariationFlags::ALPHA_REMAP)) {
		material->set_shader_parameter("in_tex_alpha_remap", tex_alpha_remap);
	}
	if (has_variation_flag(VariationFlags::ALPHA_MASKS)) {
		material->set_shader_parameter("in_alpha_mask_1_intensity", alpha_mask_1_intensity);
		material->set_shader_parameter("in_alpha_mask_1_weight", alpha_mask_1_weight);
		material->set_shader_parameter("in_alpha_mask_1_scale", alpha_mask_1_scale);
		material->set_shader_parameter("in_alpha_mask_1_rotation_speed", alpha_mask_1_rotation_speed);
		material->set_shader_parameter("in_alpha_mask_1_translation_speed", alpha_mask_1_translation_speed);

		material->set_shader_parameter("in_alpha_mask_2_intensity", alpha_mask_2_intensity);
		material->set_shader_parameter("in_alpha_mask_2_weight", alpha_mask_2_weight);
		material->set_shader_parameter("in_alpha_mask_2_scale", alpha_mask_2_scale);
		material->set_shader_parameter("in_alpha_mask_2_rotation_speed", alpha_mask_2_rotation_speed);
		material->set_shader_parameter("in_alpha_mask_2_translation_speed", alpha_mask_2_translation_speed);

		material->set_shader_parameter("in_tex_alpha_mask_1_map", tex_alpha_mask_1_map);
		material->set_shader_parameter("in_tex_alpha_mask_2_map", tex_alpha_mask_2_map);
	}
	if (has_variation_flag(VariationFlags::UV_DISTORTIONS)) {
		material->set_shader_parameter("in_uv_distortions_1_intensity", uv_distortions_1_intensity);
		material->set_shader_parameter("in_uv_distortions_1_scale", uv_distortions_1_scale);
		material->set_shader_parameter("in_uv_distortions_1_rotation_speed", uv_distortions_1_rotation_speed);
		material->set_shader_parameter("in_uv_distortions_1_translation_speed", uv_distortions_1_translation_speed);

		material->set_shader_parameter("in_uv_distortions_2_intensity", uv_distortions_2_intensity);
		material->set_shader_parameter("in_uv_distortions_2_scale", uv_distortions_2_scale);
		material->set_shader_parameter("in_uv_distortions_2_rotation_speed", uv_distortions_2_rotation_speed);
		material->set_shader_parameter("in_uv_distortions_2_translation_speed", uv_distortions_2_translation_speed);

		material->set_shader_parameter("in_uv_distortions_1_map", tex_uv_distortions_1_map);
		material->set_shader_parameter("in_uv_distortions_2_map", tex_uv_distortions_2_map);
	}
	if (has_variation_flag(VariationFlags::DISSOLVE)) {
		material->set_shader_parameter("in_dissolve_softness", dissolve_softness);
		material->set_shader_parameter("in_tex_dissolve_map", tex_dissolve_map);
	}
	if (has_variation_flag(VariationFlags::LIGHTING)) {
		material->set_shader_parameter("in_roughness", roughness);
		material->set_shader_parameter("in_metalness", metalness);
		material->set_shader_parameter("in_tex_normal", tex_normal);
		material->set_shader_parameter("in_tex_rough_metal", tex_rough_metal);
	}
	if (has_variation_flag(VariationFlags::LIGHTING_LEGACY)) {
		material->set_shader_parameter("in_tex_normal", tex_normal);
		material->set_shader_parameter("in_tex_specular", tex_specular);
	}
	if (has_variation_flag(VariationFlags::ATLAS_BLEND_MV)) {
		material->set_shader_parameter("in_atlas_mv_strength", Vector2(mv_distortion_strength_columns, mv_distortion_strength_rows));
		material->set_shader_parameter("in_tex_atlas_mv", tex_motion_vectors);
	}
	if (has_variation_flag(VariationFlags::TRANSFORM_UVS)) {
		material->set_shader_parameter("in_transform_uv_rgb_only", transform_uv_rgb_only);
		material->set_shader_parameter("in_transform_uv_rotation_center", transform_uv_rotation_center);
	}
	if (has_variation_flag(VariationFlags::SOFT_PARTICLES)) {
		material->set_shader_parameter("in_softness_distance", softness_distance);
	}
}

bool PKShaderMaterial::operator==(const PKShaderMaterial &p_other) const {
	return renderer_type == p_other.renderer_type &&
			render_mode == p_other.render_mode &&
			blend_mode == p_other.blend_mode &&
			variation_flags == p_other.variation_flags &&
			transparent_sort_override == p_other.transparent_sort_override &&
			transparent_sort_offset == p_other.transparent_sort_offset &&
			mask_threshold == p_other.mask_threshold &&
			roughness == p_other.roughness &&
			metalness == p_other.metalness &&
			atlas_sub_div_x == p_other.atlas_sub_div_x &&
			atlas_sub_div_y == p_other.atlas_sub_div_y &&
			mv_distortion_strength_columns == p_other.mv_distortion_strength_columns &&
			mv_distortion_strength_rows == p_other.mv_distortion_strength_rows &&
			alpha_mask_1_intensity == p_other.alpha_mask_1_intensity &&
			alpha_mask_1_weight == p_other.alpha_mask_1_weight &&
			alpha_mask_1_scale == p_other.alpha_mask_1_scale &&
			alpha_mask_1_rotation_speed == p_other.alpha_mask_1_rotation_speed &&
			alpha_mask_1_translation_speed == p_other.alpha_mask_1_translation_speed &&
			alpha_mask_2_intensity == p_other.alpha_mask_2_intensity &&
			alpha_mask_2_weight == p_other.alpha_mask_2_weight &&
			alpha_mask_2_scale == p_other.alpha_mask_2_scale &&
			alpha_mask_2_rotation_speed == p_other.alpha_mask_2_rotation_speed &&
			alpha_mask_2_translation_speed == p_other.alpha_mask_2_translation_speed &&
			uv_distortions_1_intensity == p_other.uv_distortions_1_intensity &&
			uv_distortions_1_scale == p_other.uv_distortions_1_scale &&
			uv_distortions_1_rotation_speed == p_other.uv_distortions_1_rotation_speed &&
			uv_distortions_1_translation_speed == p_other.uv_distortions_1_translation_speed &&
			uv_distortions_2_intensity == p_other.uv_distortions_2_intensity &&
			uv_distortions_2_scale == p_other.uv_distortions_2_scale &&
			uv_distortions_2_rotation_speed == p_other.uv_distortions_2_rotation_speed &&
			uv_distortions_2_translation_speed == p_other.uv_distortions_2_translation_speed &&
			dissolve_softness == p_other.dissolve_softness &&
			softness_distance == p_other.softness_distance &&
			transform_uv_rgb_only == p_other.transform_uv_rgb_only &&
			transform_uv_rotation_center == p_other.transform_uv_rotation_center &&
			cast_shadows == p_other.cast_shadows &&
			tex_diffuse == p_other.tex_diffuse &&
			tex_diffuse_ramp == p_other.tex_diffuse_ramp &&
			tex_emissive == p_other.tex_emissive &&
			tex_emissive_ramp == p_other.tex_emissive_ramp &&
			tex_normal == p_other.tex_normal &&
			tex_rough_metal == p_other.tex_rough_metal &&
			tex_specular == p_other.tex_specular &&
			tex_alpha_remap == p_other.tex_alpha_remap &&
			tex_alpha_mask_1_map == p_other.tex_alpha_mask_1_map &&
			tex_alpha_mask_2_map == p_other.tex_alpha_mask_2_map &&
			tex_uv_distortions_1_map == p_other.tex_uv_distortions_1_map &&
			tex_uv_distortions_2_map == p_other.tex_uv_distortions_2_map &&
			tex_dissolve_map == p_other.tex_dissolve_map &&
			tex_motion_vectors == p_other.tex_motion_vectors &&
			mesh == p_other.mesh;
}

bool PKShaderMaterial::is_transparent() const {
	return blend_mode != BlendMode::OPAQUE &&
			blend_mode != BlendMode::MASKED;
}

bool PKShaderMaterial::needs_depth_sorting() const {
	return blend_mode == BlendMode::ALPHA_BLEND ||
			blend_mode == BlendMode::PREMUL_ALPHA;
}

bool PKShaderMaterial::has_lighting() const {
	return has_variation_flag(VariationFlags::LIGHTING) ||
			has_variation_flag(VariationFlags::LIGHTING_LEGACY);
}

bool PKShaderMaterial::has_atlas_blending() const {
	return has_variation_flag(VariationFlags::ATLAS_BLEND_SOFT) ||
			has_variation_flag(VariationFlags::ATLAS_BLEND_MV);
}

bool PKShaderMaterial::needs_atlas_rects() const {
	return has_variation_flag(VariationFlags::ATLAS) &&
			(renderer_type == Renderer_Mesh || has_variation_flag(VariationFlags::TRANSFORM_UVS));
}

bool PKShaderMaterial::has_variation_flag(VariationFlags p_flag) const {
	return ((uint32_t)variation_flags & (uint32_t)p_flag) == (uint32_t)p_flag;
}

void PKShaderMaterial::set_variation_flag(VariationFlags p_flag) {
	variation_flags = (VariationFlags)((uint32_t)variation_flags | (uint32_t)p_flag);
}

String PKShaderMaterial::_get_shader_path() const {
	// TODO: Hardcoded for now
	const PKPlugin *plugin = PKPlugin::get_singleton();
	switch (renderer_type) {
		case Renderer_Ribbon:
			return plugin->get_addon_path("assets/materials/popcornfx_ribbon.gdshader");
		case Renderer_Mesh:
			return plugin->get_addon_path("assets/materials/popcornfx_mesh.gdshader");
		default:
			return plugin->get_addon_path("assets/materials/popcornfx_billboard.gdshader");
	}
}
