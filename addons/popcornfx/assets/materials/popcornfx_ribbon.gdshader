#ifdef PK_IS_3D
	shader_type spatial;
	render_mode cull_disabled;
#elif defined(PK_IS_2D)
	shader_type canvas_item;
#endif

#include "includes/popcornfx_utility_defines.gdshaderinc"

#if defined(PK_BLEND_PREMUL_ALPHA)
	render_mode blend_premul_alpha;
#elif defined(PK_BLEND_ADDITIVE) || defined(PK_BLEND_ADDITIVE_NO_ALPHA)
	render_mode blend_add;
#else
	render_mode blend_mix;
#endif

#if !defined(PK_HAS_ANY_LIGHTING)
	render_mode unshaded;
#endif

#include "includes/popcornfx_common.gdshaderinc"
#include "includes/features/popcornfx_feature_alpha_masks.gdshaderinc"
#include "includes/features/popcornfx_feature_alpha_remap.gdshaderinc"
#include "includes/features/popcornfx_feature_atlas_billboard.gdshaderinc"
#include "includes/features/popcornfx_feature_diffuse.gdshaderinc"
#include "includes/features/popcornfx_feature_dissolve.gdshaderinc"
#include "includes/features/popcornfx_feature_emissive.gdshaderinc"
#include "includes/features/popcornfx_feature_lighting.gdshaderinc"
#include "includes/features/popcornfx_feature_transform_uvs.gdshaderinc"
#include "includes/features/popcornfx_feature_uv_distortions.gdshaderinc"

#if defined(PK_IS_3D)
	#include "includes/features/popcornfx_feature_soft_particles.gdshaderinc"
#endif

#ifdef PK_BLEND_MASKED
	uniform float in_mask_threshold;
#endif

#ifdef PK_IS_2D
	uniform float in_unit_pixel_size = 1.0;
	varying vec2 uv2;
#endif

#ifdef PK_HAS_ATLAS
	varying vec2 raw_uv;
#endif

uniform uint in_total_vertex_count = 0;
uniform uint in_vpp = 0;
uniform uint in_tubes_planes_offset = 0;

void vertex() {
	if (uint(VERTEX_ID) < in_total_vertex_count) { // Would prefer discard or return but both are unavailable
#ifdef PK_IS_2D
		VERTEX = VERTEX * in_unit_pixel_size;
		VERTEX.y = -VERTEX.y;
		uv2 = CUSTOM0.xy;
#endif

		uint particle_id = 0u;
		if (uint(VERTEX_ID) < in_tubes_planes_offset * 4u) {
			particle_id = min(uint(VERTEX_ID / 4 + clamp(VERTEX_ID % 4 - 1, 0, 1)), in_total_vertex_count - 1u);
		}
		else {
			uint vpp_half = in_vpp / 2u - 1u;
			particle_id = min(in_tubes_planes_offset + (uint(VERTEX_ID) - (in_tubes_planes_offset * 4u)) / in_vpp +
							clamp(uint(VERTEX_ID) % in_vpp - vpp_half, 0u, 1u), in_total_vertex_count - 1u);
		}

#ifdef PK_HAS_ATLAS
	#if defined(PK_IS_2D) && defined(PK_HAS_ATLAS_BLEND)
		raw_uv = CUSTOM0.zw;
	#else
		raw_uv = CUSTOM0.xy;
	#endif
#endif
	
#ifdef PK_HAS_UV_DISTORTIONS
		var_uv_distortions_animation_cursor_1 = pk_vert_uv_distortions_animation_cursor_1(particle_id);
		var_uv_distortions_animation_cursor_2 = pk_vert_uv_distortions_animation_cursor_2(particle_id);
#endif

#ifdef PK_HAS_DIFFUSE
		var_diffuse_color = pk_vert_diffuse(particle_id);
#endif
#ifdef PK_HAS_EMISSIVE
		var_emissive_color = pk_vert_emissive(particle_id);
#endif
#ifdef PK_HAS_EMISSIVE_RAMP
		var_emissive_ramp_v_axis = pk_vert_emissive_ramp_v_axis(particle_id);
#endif
#ifdef PK_HAS_ALPHA_REMAP
		var_alpha_cursor = pk_vert_alpha_remap(particle_id);
#endif
#ifdef PK_HAS_ALPHA_MASKS
		var_alpha_mask_1_animation_cursor = pk_vert_alpha_masks_animation_cursor_1(particle_id);
		var_alpha_mask_2_animation_cursor = pk_vert_alpha_masks_animation_cursor_2(particle_id);
#endif
#ifdef PK_HAS_ATLAS
		var_texture_id = pk_vert_atlas(particle_id);
#endif
#ifdef PK_HAS_TRANSFORM_UVS
		var_uv_offset = pk_vert_transform_uvs_offset(particle_id);
		var_uv_rotation = pk_vert_transform_uvs_rotation(particle_id);
		var_uv_scale = pk_vert_transform_uvs_scale(particle_id);
#endif
#ifdef PK_HAS_DISSOLVE
		var_dissolve_animation_cursor = pk_vert_dissolve(particle_id);
#endif
	}
}

void fragment() {
#if defined(PK_IS_3D)
	#ifdef PK_HAS_ATLAS
		FragSamplingParams params = build_frag_sampling_params(UV, UV2, raw_uv);
	#else
		FragSamplingParams params = build_frag_sampling_params(UV, UV2, UV);
	#endif
#elif defined(PK_IS_2D)
	#ifdef PK_HAS_ATLAS
		FragSamplingParams params = build_frag_sampling_params(UV, uv2, raw_uv);
	#else
		FragSamplingParams params = build_frag_sampling_params(UV, uv2, UV);
	#endif
#endif

	// Compute each rendering feature
#ifdef PK_HAS_UV_DISTORTIONS
	pk_frag_uv_distortions(params);
#endif
#ifdef PK_HAS_ALPHA_MASKS
	pk_frag_alpha_masks(params);
#endif
#ifdef PK_HAS_ATLAS
	pk_frag_atlas(params);
#endif
#ifdef PK_HAS_TRANSFORM_UVS
	pk_frag_transform_uvs(params);
#endif
	vec4 albedo = vec4(0.0);
#ifdef PK_HAS_DIFFUSE
	pk_frag_diffuse(albedo, params);
#endif
#ifdef PK_HAS_ALPHA_REMAP
	pk_frag_alpha_remap(albedo.a);
#endif
#if defined(PK_HAS_SOFT_PARTICLES) && defined(PK_IS_3D)
	pk_frag_soft_particles(albedo, SCREEN_UV, VERTEX, INV_PROJECTION_MATRIX);
#endif
#ifdef PK_HAS_EMISSIVE
	vec3 emission = vec3(0.0);
	pk_frag_emissive(emission, params);
	#ifdef PK_HAS_ALPHA_MASKS
		pk_frag_apply_final_alpha_masks(albedo, emission, params);
	#endif
	#ifdef PK_HAS_EMISSIVE_RAMP
		pk_frag_apply_emissive_ramp(emission);
	#endif
	#ifdef PK_HAS_DISSOLVE
		pk_frag_dissolve(albedo, emission, params);
	#endif
#else
	#ifdef PK_HAS_ALPHA_MASKS
		pk_frag_apply_final_alpha_masks(albedo, params);
	#endif
	#ifdef PK_HAS_DISSOLVE
		pk_frag_dissolve(albedo, params);
	#endif
#endif

#ifdef PK_HAS_ANY_LIGHTING
	vec3 normal_map = vec3(0.0);
	vec3 rough_metal_specular = vec3(0.0);
	pk_frag_lighting(normal_map, rough_metal_specular, params);
#endif

	// Apply computed albedo and alpha values
	PK_ALBEDO = albedo.rgb;
#if defined(PK_BLEND_ADDITIVE) || defined(PK_BLEND_ALPHA) || defined(PK_BLEND_PREMUL_ALPHA)
	#if defined(PK_HAS_EMISSIVE) && !defined(PK_HAS_DIFFUSE) && !defined(PK_BLEND_PREMUL_ALPHA)
		PK_ALPHA = 1.0;
	#else
		PK_ALPHA = albedo.a;
	#endif
#elif defined(PK_BLEND_MASKED)
	if (albedo.a < in_mask_threshold) {
		discard;
	}
#endif
#if defined(PK_BLEND_PREMUL_ALPHA) && defined(PK_HAS_ANY_LIGHTING) && defined(PK_IS_3D)
	// According to docs, this should only be written to when using a shaded material
	PREMUL_ALPHA_FACTOR = albedo.a;
#endif

	// Apply computed emissive values
#ifdef PK_HAS_EMISSIVE
	#if defined(PK_HAS_ANY_LIGHTING) && defined(PK_IS_3D)
		EMISSION = emission;
	#else
		// 'render_mode unshaded' disables EMISSION, so add emissive to ALBEDO
		PK_ALBEDO += emission;
	#endif
#endif

	// Apply computed lighting values
#ifdef PK_HAS_ANY_LIGHTING
	NORMAL_MAP = normal_map;
#endif
#ifdef PK_IS_3D
	#ifdef PK_HAS_LIGHTING
		ROUGHNESS = rough_metal_specular.x;
		METALLIC = rough_metal_specular.y;
	#endif
	#ifdef PK_HAS_LIGHTING_LEGACY
		SPECULAR = rough_metal_specular.z;
	#endif
#endif
}
