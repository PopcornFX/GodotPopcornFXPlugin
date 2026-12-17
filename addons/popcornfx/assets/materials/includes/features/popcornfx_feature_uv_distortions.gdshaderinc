#ifdef PK_HAS_UV_DISTORTIONS
// Uniforms
uniform uint in_offset_uv_distortions_1_animation_cursor;
uniform uint in_offset_uv_distortions_2_animation_cursor;

uniform float in_uv_distortions_1_intensity;
uniform vec2 in_uv_distortions_1_scale;
uniform float in_uv_distortions_1_rotation_speed;
uniform vec2 in_uv_distortions_1_translation_speed;

uniform float in_uv_distortions_2_intensity;
uniform vec2 in_uv_distortions_2_scale;
uniform float in_uv_distortions_2_rotation_speed;
uniform vec2 in_uv_distortions_2_translation_speed;

uniform sampler2D in_uv_distortions_1_map : repeat_enable;
uniform sampler2D in_uv_distortions_2_map : repeat_enable;

varying float var_uv_distortions_animation_cursor_1;
varying float var_uv_distortions_animation_cursor_2;

// Vertex shader code
float pk_vert_uv_distortions_animation_cursor_1(uint p_particle_id) {
    if (in_offset_uv_distortions_1_animation_cursor != -1u)
        return texbuf_load_f(p_particle_id, in_offset_uv_distortions_1_animation_cursor, in_tex_sim_data);
    return 0.0;
}

float pk_vert_uv_distortions_animation_cursor_2(uint p_particle_id) {
    if (in_offset_uv_distortions_2_animation_cursor != -1u)
        return texbuf_load_f(p_particle_id, in_offset_uv_distortions_2_animation_cursor, in_tex_sim_data);
    return 0.0;
}

// Fragment shader code
void pk_frag_uv_distortions(inout FragSamplingParams r_params) {
    float angle_1 = -in_uv_distortions_1_rotation_speed * var_uv_distortions_animation_cursor_1;
    float sin_1 = sin(angle_1);
    float cos_1 = cos(angle_1);

    mat2 uv_rotation_1 = mat2(vec2(cos_1, sin_1), vec2(-sin_1, cos_1));
    vec2 translation_1 = in_uv_distortions_1_translation_speed * var_uv_distortions_animation_cursor_1;
    vec2 scale_1 = in_uv_distortions_1_scale;

    vec2 uv_1 = transform_uv(r_params.raw_uv - 0.5, scale_1, uv_rotation_1, translation_1 + scale_1 * 0.5);
    r_params.uv_distortions_1 = texture(in_uv_distortions_1_map, uv_1).rg * in_uv_distortions_1_intensity - 0.5;

    float angle_2 = -in_uv_distortions_2_rotation_speed * var_uv_distortions_animation_cursor_2;
    float sin_2 = sin(angle_2);
    float cos_2 = cos(angle_2);

    mat2 uv_rotation_2 = mat2(vec2(cos_2, sin_2), vec2(-sin_2, cos_2));
    vec2 translation_2 = in_uv_distortions_2_translation_speed * var_uv_distortions_animation_cursor_2;
    vec2 scale_2 = in_uv_distortions_2_scale;

    vec2 uv_2 = transform_uv(r_params.raw_uv - 0.5, scale_2, uv_rotation_2, translation_2 + scale_2 * 0.5);
    r_params.uv_distortions_2 = texture(in_uv_distortions_2_map, uv_2).rg * in_uv_distortions_2_intensity - 0.5;
}
#endif
