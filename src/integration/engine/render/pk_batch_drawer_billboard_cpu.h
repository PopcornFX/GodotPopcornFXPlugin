//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "godot_cpp/classes/array_mesh.hpp"

#include "integration/pk_sdk.h"

#include "core/pk_buffer.h"
#include "core/pk_packed_byte_array.h"
#include "core/pk_shader_material.h"
#include "integration/engine/render/pk_render_type_policies.h"
#include "integration/engine/render/pk_render_utils.h"
#include "pk_render.h"

#include <pk_render_helpers/include/batch_jobs/rh_batch_jobs_billboard_cpu.h>
#include <pk_render_helpers/include/draw_requests/rh_draw_requests.h>

using namespace godot;

class PKScene;

class PKBatchDrawerBillboardCPU : public CRendererBatchJobs_Billboard_CPUBB {
public:
	typedef CRendererBatchJobs_Billboard_CPUBB Super;

	PKBatchDrawerBillboardCPU(PKRender::RenderMode p_render_mode) : render_mode(p_render_mode) {}

	virtual bool Setup(const CRendererDataBase *p_renderer, const CParticleRenderMedium *p_owner, const CFrameCollector *p_fc, const CStringId &p_storage_class) override;
	virtual void Destroy() override;
	virtual bool AreRenderersCompatible(const CRendererDataBase *p_renderer_a, const CRendererDataBase *p_renderer_b) const override;

	virtual bool CanRender(SRenderContext &p_ctx) const override;
	virtual bool AllocBuffers(SRenderContext &p_ctx) override;
	virtual bool MapBuffers(SRenderContext &p_ctx) override;
	virtual bool UnmapBuffers(SRenderContext &p_ctx) override;
	virtual bool EmitDrawCall(SRenderContext &p_ctx, const SDrawCallDesc &p_to_emit) override;

private:
	enum AdditionalStreamOffsets {
		STREAM_OFFSET_COLORS = 0,
		STREAM_OFFSET_EMISSIVE_COLORS3,
		STREAM_OFFSET_EMISSIVE_COLORS4,
		STREAM_OFFSET_ALPHA_CURSORS,
		STREAM_OFFSET_ATLAS_TEXTURE_IDS,
		STREAM_OFFSET_TRANSFORM_UVS_OFFSETS,
		STREAM_OFFSET_TRANSFORM_UVS_ROTATES,
		STREAM_OFFSET_TRANSFORM_UVS_SCALES,
		STREAM_OFFSET_ALPHA_MASKS_ANIMATION_CURSOR1,
		STREAM_OFFSET_ALPHA_MASKS_ANIMATION_CURSOR2,
		STREAM_OFFSET_UV_DISTORTIONS_ANIMATION_CURSOR1,
		STREAM_OFFSET_UV_DISTORTIONS_ANIMATION_CURSOR2,
		STREAM_OFFSET_DISSOLVE_ANIMATION_CURSOR,
		STREAM_OFFSET_EMISSIVE_RAMP_V_AXIS,
		STREAM_OFFSET_MAX
	};

	// Returns the name of the given additional stream offset
	static String _get_additional_stream_offset_name(AdditionalStreamOffsets p_stream);

	bool _should_gen_input(Drawers::EGeneratedInput p_input) const;
	bool _should_gen_input(Drawers::EGeneratedInput p_input, uint32_t p_view_idx) const;

	bool _is_additional_input_supported(const CStringId &p_input_name, EBaseTypeID p_input_type, AdditionalStreamOffsets &r_stream_offset_type) const;
	void _clear_stream_offsets();

	PKRender::RenderMode render_mode;
	bool has_rd;

	const uint32_t mesh_buffers_padding = 1024;

	uint32_t particle_count = 0; // Total number of billboarded particles
	uint32_t idx_count = 0; // Total number of billboarded indices
	uint32_t vtx_count = 0; // Total number of billboarded vertices
	uint32_t idx_count_alloc = 0; // Total number of indices allocated in the index buffer
	uint32_t vtx_count_alloc = 0; // Total number of vertices allocated in the vertex buffer
	uint32_t idx_count_prev = 0; // Total number of billboarded indices last frame

	uint64_t mesh_format = 0;
	uint32_t idx_stride = 0; // Byte size of an index
	uint32_t atb_stride = 0; // Byte size of an attribute (texture coords)
	uint32_t vtx_stride = 0; // Byte size of a vertex
	uint32_t nrm_tan_stride = 0; // Byte size of a normal and a tangent combined
	uint32_t vnt_stride = 0; // Byte size of a vertex, a normal and a tangent combined

	bool large_indices = false;
	bool realloc_surface = false; // Reset every frame, used to choose whether to update surface data or realloc it entirely

	PKScene *owner_scene = nullptr;
	PKShaderMaterial *shader_mat = nullptr;
	Ref<ArrayMesh> mesh;
	Dictionary surface;

#ifdef PK_DEBUG_AABB
	PKRenderDebugAABB aabb_debug;
#endif

	PKPackedByteArray idx_array; // CPU index array
	TArray<CFloat2, TArrayAligned16> texcoords; // CPU texcoords. Copied to atb_array in UnmapBuffers to give an aligned buffer to popcorn as the billboarding slow path is unmaintained.
	TArray<CFloat2, TArrayAligned16> texcoords2; // CPU texcoords2. Copied to atb_array in UnmapBuffers to give an aligned buffer to popcorn as the billboarding slow path is unmaintained.
	TArray<CFloat2, TArrayAligned16> rawtexcoords; // CPU rawtexcoords. Copied to atb_array in UnmapBuffers to give an aligned buffer to popcorn as the billboarding slow path is unmaintained.
	PKPackedByteArray atb_array; // CPU attribute array (texture coords)
	PKPackedByteArray vtx_array; // CPU vertex array (contains packed normals/tangents if !has_rd)
	PKPackedByteArray nrm_tan_array; // CPU normal/tangent array (used for billboarding non-packed vectors, overwritten with packed normals/tangents if has_rd)

	PKBuffer sim_data;
	TArray<PKAdditionalInput> additional_inputs;
	TArray<Drawers::SCopyFieldDesc> additional_inputs_mapped;
	TStaticArray<PKStreamOffset, STREAM_OFFSET_MAX> additional_stream_offsets;
};
