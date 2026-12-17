//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_renderer_cache.h"

#include "godot_cpp/classes/project_settings.hpp"

#include "integration/internal/pk_scene.h"
#include "integration/pk_plugin.h"
#include "pk_manager.h"

#include <pk_render_helpers/include/render_features/rh_features_basic.h>

PKRendererCache::~PKRendererCache() {
	atlas_rects.destroy();
}

void PKRendererCache::UpdateThread_BuildBillboardingFlags(const PRendererDataBase &p_renderer) {
	// Here we define which geometry we need to render this material.
	// m_Flags is used to tell PopcornFX what it needs to generate

	PKGD_ASSERT(p_renderer != nullptr);

	PKShaderMaterial shader_mat;
	shader_mat.init_from_renderer(*p_renderer, PKRender::RENDER_MODE_3D);

	m_Flags.m_HasRawUV0 = false;
	m_Flags.m_HasUV = true;
	m_Flags.m_FlipU = false;
	m_Flags.m_FlipV = false;
	m_Flags.m_RotateTexture = false;
	m_Flags.m_HasRibbonCorrectDeformation = false;
	m_Flags.m_HasAtlasBlending = shader_mat.has_atlas_blending();
	m_Flags.m_NeedSort = shader_mat.needs_depth_sorting();
	m_Flags.m_HasNormal = shader_mat.has_lighting();
	m_Flags.m_HasTangent = m_Flags.m_HasNormal;
	m_Flags.m_Slicable = false; // TODO

	if (p_renderer->m_RendererType == PopcornFX::Renderer_Billboard) {
		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_AlphaMasks()) ||
				p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_UVDistortions())) {
			m_Flags.m_HasRawUV0 = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_FlipUVs())) { // Legacy
			m_Flags.m_FlipU = false;
			m_Flags.m_FlipV = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_FlipU())) {
			m_Flags.m_FlipU = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_FlipV())) {
			m_Flags.m_FlipV = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_RotateUV())) {
			m_Flags.m_RotateTexture = true;
		}
	}

	else if (p_renderer->m_RendererType == PopcornFX::Renderer_Ribbon) {
		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_AlphaMasks()) ||
				p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_UVDistortions())) {
			m_Flags.m_HasRawUV0 = true;
		}

		if (p_renderer->m_Declaration.GetPropertyValue_B(PopcornFX::BasicRendererProperties::SID_TextureUVs_FlipU(), false) ||
				p_renderer->m_Declaration.GetPropertyValue_B(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_FlipU(), false)) {
			m_Flags.m_FlipU = true;
		}

		if (p_renderer->m_Declaration.GetPropertyValue_B(PopcornFX::BasicRendererProperties::SID_TextureUVs_FlipV(), false) ||
				p_renderer->m_Declaration.GetPropertyValue_B(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_FlipV(), false)) {
			m_Flags.m_FlipV = true;
		}

		if (p_renderer->m_Declaration.GetPropertyValue_B(PopcornFX::BasicRendererProperties::SID_TextureUVs_RotateTexture(), false) ||
				p_renderer->m_Declaration.GetPropertyValue_B(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_RotateUV(), false)) {
			m_Flags.m_RotateTexture = true;
		}

		m_Flags.m_HasRibbonCorrectDeformation = p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_CorrectDeformation());
	}

	else if (p_renderer->m_RendererType == PopcornFX::Renderer_Triangle) {
		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_AlphaMasks()) ||
				p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_UVDistortions())) {
			m_Flags.m_HasRawUV0 = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_FlipU())) {
			m_Flags.m_FlipU = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_FlipV())) {
			m_Flags.m_FlipV = true;
		}

		if (p_renderer->m_Declaration.IsFeatureEnabled(PopcornFX::BasicRendererProperties::SID_BasicTransformUVs_RotateUV())) {
			m_Flags.m_RotateTexture = true;
		}
	}

	else if (p_renderer->m_RendererType == PopcornFX::Renderer_Mesh) {
		if (shader_mat.mesh.is_valid()) {
			m_PerLODMeshCount.Resize(1);
			m_PerLODMeshCount[0] = 1;

			m_GlobalMeshBounds = to_pk(shader_mat.mesh->get_aabb());
		}
	}
}

bool PKRendererCache::UpdateThread_LoadRendererAtlas(const PRendererDataBase &p_renderer, CResourceManager *p_resource_manager) {
	if (!CRendererCacheBase::UpdateThread_LoadRendererAtlas(p_renderer, p_resource_manager)) {
		return false;
	}
	if (m_Atlas == nullptr) {
		return false;
	}

	const TMemoryView<const CFloat4> rects = m_Atlas->m_RectsFp32.View();
	const uint32_t rect_count = m_Atlas->AtlasRectCount();
	atlas_rects.init();
	atlas_rects.resize(sizeof(uint32_t) + rects.CoveredBytes());
	uint8_t *mapped_rects = atlas_rects.map();
	memcpy(mapped_rects, &rect_count, sizeof(uint32_t));
	memcpy(mapped_rects + sizeof(uint32_t), rects.Data(), rects.CoveredBytes());
	atlas_rects.unmap();
	return true;
}

RID PKRendererCache::get_atlas_rects_srv() const {
	return atlas_rects.get_srv();
}

bool PKRendererCacheAudio::setup_renderer_sound(const CRendererDataSound *p_renderer) {
	return PKGD_VERIFY(material_desc_sound.init_from_renderer(*p_renderer));
}

bool PKRendererCacheAudio::operator==(const PKRendererCacheAudio &p_other) const {
	return material_desc_sound == p_other.material_desc_sound;
}

PKRendererCacheAudio::~PKRendererCacheAudio() {
	PKScene *scene_3d = PKPlugin::get_singleton()->get_scene_3d();
	if (scene_3d != nullptr) { // when shutting down, the scene is destroyed before the renderer caches
		scene_3d->clear_sound_instance_3d(&material_desc_sound.pool_3d);
	}
	PKScene *scene_2d = PKPlugin::get_singleton()->get_scene_2d();
	if (scene_2d != nullptr) { // when shutting down, the scene is destroyed before the renderer caches
		scene_2d->clear_sound_instance_2d(&material_desc_sound.pool_2d);
	}
}

void PKRendererCacheAudio::UpdateThread_BuildBillboardingFlags(const PRendererDataBase &p_renderer) {
}

bool PKRendererCache::operator==(const PKRendererCache &p_other) const {
	return true;
}

bool PKParticleMaterialDescSound::init_from_renderer(const CRendererDataSound &p_renderer) {
	PKGD_ASSERT(p_renderer.m_RendererType == Renderer_Sound);
	const ProjectSettings *settings = ProjectSettings::get_singleton();
	PKManager *manager = PKManager::get_singleton();

	const SRendererFeaturePropertyValue *renderer_sound_data_path = p_renderer.m_Declaration.FindProperty(BasicRendererProperties::SID_Sound_SoundData());
	if (renderer_sound_data_path != null && !renderer_sound_data_path->ValuePath().Empty()) {
		sound_path = String(renderer_sound_data_path->ValuePath().Data());
	}
	const uint32_t max_audio_source_count = settings->get_setting("popcornfx/runtime/max_audio_sources_count_per_clip");
	pool_3d.resize(max_audio_source_count);
	pool_2d.resize(max_audio_source_count);

	pool_3d.set_sources_parent(manager->find_suitable_parent_for_audio_pool_sources());
	pool_2d.set_sources_parent(manager->find_suitable_parent_for_audio_pool_sources());

	return true;
}

bool PKParticleMaterialDescSound::operator==(const PKParticleMaterialDescSound &p_other) const {
	return sound_path == p_other.sound_path;
}
