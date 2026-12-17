uniform sampler2D in_tex_sim_data;

#ifdef PK_IS_3D
#define PK_ALBEDO ALBEDO
#define PK_ALPHA ALPHA
#elif defined(PK_IS_2D)
#define PK_ALBEDO COLOR.rgb
#define PK_ALPHA COLOR.a
#endif

uint texbuf_width(sampler2D p_texbuf) {
	return uint(textureSize(p_texbuf, 0).x);
}

ivec2 index_to_texcoord(uint p_index, sampler2D p_texbuf) {
	return ivec2(
		int(p_index % texbuf_width(p_texbuf)),
		int(p_index / texbuf_width(p_texbuf))
	);
}

uint texbuf_load_u(uint p_id, uint p_offset, sampler2D p_texbuf) {
	return floatBitsToUint(texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id, p_texbuf), 0).r);
}

float texbuf_load_f(uint p_id, uint p_offset, sampler2D p_texbuf) {
	return texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id, p_texbuf), 0).r;
}

vec2 texbuf_load_2f(uint p_id, uint p_offset, sampler2D p_texbuf) {
	return vec2(
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 2u + 0u, p_texbuf), 0).r,
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 2u + 1u, p_texbuf), 0).r
	);
}

vec3 texbuf_load_3f(uint p_id, uint p_offset, sampler2D p_texbuf) {
	return vec3(
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 3u + 0u, p_texbuf), 0).r,
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 3u + 1u, p_texbuf), 0).r,
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 3u + 2u, p_texbuf), 0).r
	);
}

vec4 texbuf_load_4f(uint p_id, uint p_offset, sampler2D p_texbuf) {
	return vec4(
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 4u + 0u, p_texbuf), 0).r,
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 4u + 1u, p_texbuf), 0).r,
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 4u + 2u, p_texbuf), 0).r,
		texelFetch(p_texbuf, index_to_texcoord(p_offset + p_id * 4u + 3u, p_texbuf), 0).r
	);
}

vec4 sample_distorted_texture_rgb_4f(sampler2D p_texture, FragSamplingParams p_params, vec2 p_distortion) {
	#ifdef PK_HAS_TRANSFORM_UVS
		vec4 tex_val = textureGrad(p_texture, p_params.uv + p_distortion, p_params.dUVdx, p_params.dUVdy);
        if (p_params.transform_uv_rgb_only) {
            tex_val.a = texture(p_texture, p_params.old_uv).a;
        }
	#else
		vec4 tex_val = texture(p_texture, p_params.uv + p_distortion);
	#endif

	return tex_val;
}

vec4 sample_texture_rgb_4f(sampler2D p_texture, FragSamplingParams p_params) {
	#ifdef PK_HAS_TRANSFORM_UVS
		vec4 tex_val = textureGrad(p_texture, p_params.uv, p_params.dUVdx, p_params.dUVdy);
        if (p_params.transform_uv_rgb_only) {
            tex_val.a = texture(p_texture, p_params.old_uv).a;
        }
	#else
		vec4 tex_val = texture(p_texture, p_params.uv);
	#endif

	return tex_val;
}

vec4 sample_distorted_texture_4f(sampler2D p_texture, FragSamplingParams p_params, vec2 p_distortion) {
	#ifdef PK_HAS_TRANSFORM_UVS
		vec4 tex_val = textureGrad(p_texture, p_params.uv + p_distortion, p_params.dUVdx, p_params.dUVdy);
	#else
		vec4 tex_val = texture(p_texture, p_params.uv + p_distortion);
	#endif

	return tex_val;
}

vec4 sample_texture_4f(sampler2D p_texture, FragSamplingParams p_params) {
	#ifdef PK_HAS_TRANSFORM_UVS
		vec4 tex_val = textureGrad(p_texture, p_params.uv, p_params.dUVdx, p_params.dUVdy);
	#else
		vec4 tex_val = texture(p_texture, p_params.uv);
	#endif

	return tex_val;
}

vec2 transform_uv(vec2 p_uv, vec2 p_scale, mat2 p_rotation, vec2 p_offset)
{
    return p_rotation * (p_uv * p_scale) + p_offset;
}
