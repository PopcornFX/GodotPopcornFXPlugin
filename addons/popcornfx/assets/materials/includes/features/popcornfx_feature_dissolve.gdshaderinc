#ifdef PK_HAS_DISSOLVE

#define SMOOTHSTEP_EPSILON 1.0e-7f

uniform uint in_offset_dissolve_animation_cursor;

uniform float in_dissolve_softness;

uniform sampler2D in_tex_dissolve_map;

varying float var_dissolve_animation_cursor;

// Vertex shader code
float pk_vert_dissolve(uint p_particle_id) {
    if (in_offset_dissolve_animation_cursor != -1u)
        return texbuf_load_f(p_particle_id, in_offset_dissolve_animation_cursor, in_tex_sim_data);
    return 0.0;
}

// Fragment shader code
#ifdef PK_HAS_EMISSIVE
void pk_frag_dissolve(inout vec4 r_albedo, inout vec3 r_emission, FragSamplingParams p_params)
#else
void pk_frag_dissolve(inout vec4 r_albedo, FragSamplingParams p_params)
#endif
{
    #if defined(PK_HAS_ALPHA_MASKS) || defined(PK_HAS_UV_DISTORTIONS)
        float dissolve = texture(in_tex_dissolve_map, p_params.raw_uv).r;
    #elif defined(PK_HAS_TRANSFORM_UVS)
        float dissolve = texture(in_tex_dissolve_map, p_params.old_uv).r;
    #else
        float dissolve = texture(in_tex_dissolve_map, p_params.uv).r;
    #endif

    dissolve = smoothstep(dissolve, dissolve + in_dissolve_softness + SMOOTHSTEP_EPSILON, var_dissolve_animation_cursor * (1.0f + SMOOTHSTEP_EPSILON));

    #ifdef PK_HAS_DIFFUSE
        #ifdef PK_BLEND_PREMUL_ALPHA
            r_albedo *= dissolve;
        #else
            r_albedo.a *= dissolve;
        #endif
    #endif

    #ifdef PK_HAS_EMISSIVE
        r_emission *= dissolve;
    #endif
}

#endif
