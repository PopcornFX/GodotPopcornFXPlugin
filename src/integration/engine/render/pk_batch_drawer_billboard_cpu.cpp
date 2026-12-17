//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_batch_drawer_billboard_cpu.h"

#include "integration/pk_sdk.h"

#include "godot_cpp/classes/project_settings.hpp"
#include "godot_cpp/classes/rendering_server.hpp"
#include "godot_cpp/classes/resource_loader.hpp"
#include "godot_cpp/classes/shader_material.hpp"

#include "integration/engine/render/pk_frame_collector_types.h"
#include "integration/engine/render/pk_render_utils.h"
#include "integration/engine/render/pk_renderer_cache.h"
#include "integration/internal/pk_scene.h"
#include "integration/pk_plugin.h"
#include "pk_manager.h"

#include <pk_maths/include/pk_maths_simd_vector.h>
#include <pk_render_helpers/include/render_features/rh_features_basic.h>

using RS = RenderingServer;

bool PKBatchDrawerBillboardCPU::Setup(const CRendererDataBase *p_renderer, const CParticleRenderMedium *p_owner, const CFrameCollector *p_fc, const CStringId &p_storage_class) {
	if (!Super::Setup(p_renderer, p_owner, p_fc, p_storage_class)) {
		return false;
	}

	if (render_mode == PKRender::RENDER_MODE_3D) {
		owner_scene = PKPlugin::get_singleton()->get_scene_3d();
	} else {
		owner_scene = PKPlugin::get_singleton()->get_scene_2d();
	}

	if (!PKGD_VERIFY(owner_scene != nullptr)) {
		return false;
	}

	RS *rs = RS::get_singleton();
#if GODOT_VERSION_MAJOR > 4 || (GODOT_VERSION_MAJOR == 4 && GODOT_VERSION_MINOR >= 8)
	has_rd = (rs->get_rendering_device() != nullptr);
#else
	has_rd = false;
#endif

	// Init mesh, then create and link with visual instance or canvas item
	mesh.instantiate();
	const RID mesh_rid = mesh->get_rid();
	shader_mat = &owner_scene->get_or_create_shader_material(p_renderer);

	if (render_mode == PKRender::RENDER_MODE_3D) {
		const RID instance = owner_scene->get_or_create_render_state_3d(mesh_rid).visual_instance;
		rs->instance_set_base(instance, mesh_rid);
		shader_mat->apply_to_visual_instance(instance);
	}

	if (render_mode == PKRender::RENDER_MODE_2D) {
		const RID canvas_item = owner_scene->get_or_create_render_state_2d(mesh_rid).canvas_item;
		rs->canvas_item_add_mesh(canvas_item, mesh_rid);
		rs->canvas_item_set_material(canvas_item, shader_mat->material->get_rid());
	}

	// Init constant fields of the mesh surface dict
	surface["primitive"] = ArrayMesh::PRIMITIVE_TRIANGLES;
	surface["uv_scale"] = Vector4(0.0, 0.0, 0.0, 0.0);
	if (render_mode == PKRender::RENDER_MODE_3D) {
		surface["material"] = shader_mat->material->get_rid();
	}

#ifdef PK_DEBUG_AABB
	aabb_debug.init(owner_scene);
#endif

	sim_data.init();
	return true;
}

void PKBatchDrawerBillboardCPU::Destroy() {
	if (owner_scene != nullptr) {
		if (render_mode == PKRender::RENDER_MODE_3D) {
			owner_scene->clear_render_state_3d(mesh->get_rid());
		} else {
			owner_scene->clear_render_state_2d(mesh->get_rid());
		}
#ifdef PK_DEBUG_AABB
		aabb_debug.destroy(owner_scene);
#endif
	}

	sim_data.destroy();
}

bool PKBatchDrawerBillboardCPU::AreRenderersCompatible(const CRendererDataBase *p_renderer_a, const CRendererDataBase *p_renderer_b) const {
	if (!Super::AreRenderersCompatible(p_renderer_a, p_renderer_b)) {
		return false;
	}

	if (render_mode == PKRender::RENDER_MODE_2D) {
		const PKRendererCache *renderer_cache_a = static_cast<PKRendererCache *>(p_renderer_a->m_RendererCache.Get());
		const int z_index_a = PKManager::get_singleton()->get_effect_z_index(renderer_cache_a->get_effect_path());
		const PKRendererCache *renderer_cache_b = static_cast<PKRendererCache *>(p_renderer_b->m_RendererCache.Get());
		const int z_index_b = PKManager::get_singleton()->get_effect_z_index(renderer_cache_b->get_effect_path());
		if (z_index_a != z_index_b) {
			return false;
		}
	}

	const PKShaderMaterial &shader_a = owner_scene->get_or_create_shader_material(p_renderer_a);
	const PKShaderMaterial &shader_b = owner_scene->get_or_create_shader_material(p_renderer_b);
	return shader_a == shader_b;
}

bool PKBatchDrawerBillboardCPU::CanRender(SRenderContext &p_ctx) const {
	if (!Super::CanRender(p_ctx)) {
		return false;
	}

	// TODO: Remove the variation flag check once distortion billboards are implemented
	return shader_mat != nullptr && !shader_mat->has_variation_flag(PKShaderMaterial::VariationFlags::DISTORTION);
}

bool PKBatchDrawerBillboardCPU::AllocBuffers(SRenderContext &p_ctx) {
	if (!PKGD_VERIFY(m_DrawPass != nullptr)) {
		return false;
	}

	PKGD_ASSERT(m_DrawPass->m_TotalParticleCount == m_BB_Billboard.TotalParticleCount());
	particle_count = m_DrawPass->m_TotalParticleCount;
	idx_count_prev = idx_count;
	idx_count = m_BB_Billboard.TotalIndexCount();
	vtx_count = m_BB_Billboard.TotalVertexCount();
	const RS *rs = RS::get_singleton();

	const uint64_t prev_mesh_format = mesh_format;
	mesh_format = 0;

#if GODOT_VERSION_MAJOR > 4 || (GODOT_VERSION_MAJOR == 4 && GODOT_VERSION_MINOR >= 8)
	if (has_rd) {
		mesh_format |= RS::ARRAY_FLAG_USE_STORAGE_BUFFER;
	}
#endif

	// -----------------------------------------
	// View independent inputs:
	// Data required for particle rendering that does not vary per view
	// -----------------------------------------
	if (_should_gen_input(Drawers::GenInput_Indices)) {
		mesh_format |= RS::ARRAY_FORMAT_INDEX;
	}
	if (_should_gen_input(Drawers::GenInput_Position)) {
		mesh_format |= RS::ARRAY_FORMAT_VERTEX;
	}
	if (_should_gen_input(Drawers::GenInput_Normal)) {
		mesh_format |= RS::ARRAY_FORMAT_NORMAL;
	}
	if (_should_gen_input(Drawers::GenInput_Tangent)) {
		mesh_format |= RS::ARRAY_FORMAT_TANGENT;
	}
	if (_should_gen_input(Drawers::GenInput_UV0)) {
		mesh_format |= RS::ARRAY_FORMAT_TEX_UV;
	}
	const bool needs_uv1 = _should_gen_input(Drawers::GenInput_UV1);
	const bool needs_custom0_uv1 = needs_uv1 && render_mode == PKRender::RENDER_MODE_2D;
	const bool needs_rawuv0 = _should_gen_input(Drawers::GenInput_RawUV0);
	const bool needs_custom0 = needs_rawuv0 || needs_custom0_uv1;
	if (needs_uv1 && render_mode == PKRender::RENDER_MODE_3D) {
		// No UV2 in canvas_item shaders.
		mesh_format |= RS::ARRAY_FORMAT_TEX_UV2;
	}
	if (needs_custom0) {
		mesh_format |= RS::ARRAY_FORMAT_CUSTOM0;
		// In 2D, CUSTOM0 holds UV1 in .xy and RawUV0 in .zw when both are needed, otherwise only the needed one in .xy
		if (needs_custom0_uv1 && needs_rawuv0) {
			mesh_format |= RS::ARRAY_CUSTOM_RGBA_FLOAT << RS::ARRAY_FORMAT_CUSTOM0_SHIFT;
		} else {
			mesh_format |= RS::ARRAY_CUSTOM_RG_FLOAT << RS::ARRAY_FORMAT_CUSTOM0_SHIFT;
		}
	}

	// -----------------------------------------
	// View dependent inputs:
	// Data required for particle rendering that varies per view (for example, view aligned quads have view dependent positions)
	// Note: the difference between view dependent and view independent data is an optimization to avoid re-generating the same data for each view when not necessary.
	// -----------------------------------------
	const uint32_t view_count = m_DrawPass->m_ToGenerate.m_PerViewGeneratedInputs.Count();
	if (view_count > 1) {
		return false;
	}
	if (view_count == 0) {
		return true;
	}

	// If indices are view dependent, it means particles need to be sorted per view
	if (_should_gen_input(Drawers::GenInput_Indices, 0)) {
		mesh_format |= RS::ARRAY_FORMAT_INDEX;
	}
	// If positions/normals/tangents are view dependent, it means the particles have a BillboardingMode different from PlaneAligned: its geometry changes per view
	if (_should_gen_input(Drawers::GenInput_Position, 0)) {
		mesh_format |= RS::ARRAY_FORMAT_VERTEX;
	}
	if (_should_gen_input(Drawers::GenInput_Normal, 0)) {
		mesh_format |= RS::ARRAY_FORMAT_NORMAL;
	}
	if (_should_gen_input(Drawers::GenInput_Tangent, 0)) {
		mesh_format |= RS::ARRAY_FORMAT_TANGENT;
	}

	// Allocate more elements than necessary to realloc less often
	uint32_t idx_count_padded = idx_count;
	uint32_t vtx_count_padded = vtx_count;
	if (has_rd) {
		PKBufferAllocationPolicy policy;
		const uint32_t idx_level = policy.size_to_level(idx_count);
		const uint32_t vtx_level = policy.size_to_level(vtx_count);
		idx_count_padded = policy.level_to_size(CLAMP(idx_level, 0, policy.level_count - 1));
		vtx_count_padded = policy.level_to_size(CLAMP(vtx_level, 0, policy.level_count - 1));
	} else {
		idx_count_padded = Mem::Align(idx_count, mesh_buffers_padding);
		vtx_count_padded = Mem::Align(vtx_count, mesh_buffers_padding);
	}
	// Align indices on 3 because using PRIMITIVE_TRIANGLES requires 3 elements per primitive
	idx_count_padded = Mem::Align(idx_count_padded, 3);

	// If RenderingDevice is available, never shrink allocated sizes
	realloc_surface = (mesh_format != prev_mesh_format) ||
			(has_rd ? idx_count_alloc < idx_count_padded : idx_count_alloc != idx_count_padded) ||
			(has_rd ? vtx_count_alloc < vtx_count_padded : vtx_count_alloc != vtx_count_padded);

	if (realloc_surface) {
		idx_count_alloc = idx_count_padded;
		vtx_count_alloc = vtx_count_padded;

		// Get element strides
		idx_stride = rs->mesh_surface_get_format_index_stride(mesh_format, vtx_count_alloc);
		atb_stride = rs->mesh_surface_get_format_attribute_stride(mesh_format, vtx_count_alloc);
		vtx_stride = rs->mesh_surface_get_format_vertex_stride(mesh_format, vtx_count_alloc);
		nrm_tan_stride = rs->mesh_surface_get_format_normal_tangent_stride(mesh_format, vtx_count_alloc);
		vnt_stride = vtx_stride + nrm_tan_stride;
		large_indices = (idx_stride == sizeof(uint32_t));

		// Resize index, UV0/UV1, and vertex/normal/tangent arrays
		if (idx_array.size() != idx_count_alloc * idx_stride) {
			idx_array.resize(idx_count_alloc * idx_stride);
			idx_array.clear_slack_data(idx_count * idx_stride);
		}
		if (_should_gen_input(Drawers::GenInput_UV0)) {
			texcoords.Resize(vtx_count_alloc);
		}
		if (_should_gen_input(Drawers::GenInput_UV1)) {
			texcoords2.Resize(vtx_count_alloc);
		}
		if (_should_gen_input(Drawers::GenInput_RawUV0)) {
			rawtexcoords.Resize(vtx_count_alloc);
		}
		atb_array.resize(vtx_count_alloc * atb_stride);
		vtx_array.resize(vtx_count_alloc * (has_rd ? vtx_stride : vnt_stride));

		// Resize intermediary buffer of non-packed float4 normals and tangents
		if (nrm_tan_stride > 0) {
			nrm_tan_array.resize(vtx_count_alloc * sizeof(CFloat4) * 2);
		}
	}

	// -----------------------------------------
	// Additional inputs:
	// Per-particle data sent to shaders (AlphaRemapCursor, Colors, ..)
	// -----------------------------------------
	if (m_DrawPass->m_IsNewFrame) {
		const uint32_t add_input_count = m_DrawPass->m_ToGenerate.m_AdditionalGeneratedInputs.Count();

		_clear_stream_offsets();
		additional_inputs.Clear();
		if (!PKGD_VERIFY(additional_inputs.Reserve(add_input_count))) { // Max possible additional input count
			return false;
		}

		uint32_t sim_data_size_bytes = 0;
		for (uint32_t i_input = 0; i_input < add_input_count; ++i_input) {
			const SRendererFeatureFieldDefinition &additional_input = m_DrawPass->m_ToGenerate.m_AdditionalGeneratedInputs[i_input];

			const uint32_t type_size = CBaseTypeTraits::Traits(additional_input.m_Type).Size;
			AdditionalStreamOffsets stream_offset_type = AdditionalStreamOffsets::STREAM_OFFSET_MAX;

			if (!_is_additional_input_supported(additional_input.m_Name, additional_input.m_Type, stream_offset_type)) {
				continue; // Unsupported shader input, discard
			}
			PKGD_ASSERT(stream_offset_type < AdditionalStreamOffsets::STREAM_OFFSET_MAX);

			if (!PKGD_VERIFY(additional_inputs.PushBack().Valid())) {
				return false;
			}
			PKAdditionalInput &new_add_input = additional_inputs.Last();
			new_add_input.additional_input_index = i_input;
			new_add_input.buffer_offset = sim_data_size_bytes;
			new_add_input.byte_size = type_size;
			additional_stream_offsets[stream_offset_type] = sim_data_size_bytes;

			sim_data_size_bytes += Mem::Align(type_size * particle_count, 8);
		}

		if (sim_data_size_bytes == 0) {
			sim_data_size_bytes = sizeof(float);
		}
		sim_data.resize(sim_data_size_bytes);
	}

	return true;
}

bool PKBatchDrawerBillboardCPU::MapBuffers(SRenderContext &p_ctx) {
	(void)p_ctx;
	PKGD_ASSERT(m_DrawPass != nullptr);

	// -----------------------------------------
	// View independent
	// -----------------------------------------
	if (_should_gen_input(Drawers::GenInput_Indices)) {
		m_BBJobs_Billboard.m_Exec_Indices.m_IndexStream.Setup(idx_array.ptrw(), idx_count, large_indices);
	}
	if (_should_gen_input(Drawers::GenInput_Position)) {
		void *positions_mapped = vtx_array.ptrw();
		TStridedMemoryView<CFloat3> positions_view(static_cast<CFloat3 *>(positions_mapped), vtx_count);
		m_BBJobs_Billboard.m_Exec_PNT.m_Positions = positions_view;
	}
	if (_should_gen_input(Drawers::GenInput_Normal)) {
		void *normals_mapped = nrm_tan_array.ptrw();
		TStridedMemoryView<CFloat3, 0x10> normals_view(static_cast<CFloat3 *>(normals_mapped), vtx_count, 0x10);
		m_BBJobs_Billboard.m_Exec_PNT.m_Normals = normals_view;
	}
	if (_should_gen_input(Drawers::GenInput_Tangent)) {
		void *tangents_mapped = nrm_tan_array.ptrw() + sizeof(CFloat4) * vtx_count_alloc;
		TStridedMemoryView<CFloat4, 0x10> tangents_view(static_cast<CFloat4 *>(tangents_mapped), vtx_count, 0x10);
		m_BBJobs_Billboard.m_Exec_PNT.m_Tangents = tangents_view;
	}
	if (_should_gen_input(Drawers::GenInput_UV0)) {
		m_BBJobs_Billboard.m_Exec_Texcoords.m_Texcoords = texcoords;
	}
	if (_should_gen_input(Drawers::GenInput_UV1)) {
		m_BBJobs_Billboard.m_Exec_Texcoords.m_Texcoords2 = texcoords2;
	}
	if (_should_gen_input(Drawers::GenInput_RawUV0)) {
		m_BBJobs_Billboard.m_Exec_Texcoords.m_RawTexcoords = rawtexcoords;
	}

	// -----------------------------------------
	// View dependent
	// -----------------------------------------
	const uint32_t view_count = m_DrawPass->m_ToGenerate.m_PerViewGeneratedInputs.Count();
	if (view_count > 1) {
		return false;
	}
	if (view_count == 0) {
		return true;
	}

	SBillboardBatchJobs::SPerView &cur_view_jobs = m_BBJobs_Billboard.m_PerView[0];
	if (_should_gen_input(Drawers::GenInput_Indices, 0)) {
		cur_view_jobs.m_Exec_Indices.m_IndexStream.Setup(idx_array.ptrw(), idx_count, large_indices);
	}
	if (_should_gen_input(Drawers::GenInput_Position, 0)) {
		void *positions_mapped = vtx_array.ptrw();
		TStridedMemoryView<CFloat3> positions_view(static_cast<CFloat3 *>(positions_mapped), vtx_count);
		cur_view_jobs.m_Exec_PNT.m_Positions = positions_view;
	}
	if (_should_gen_input(Drawers::GenInput_Normal, 0)) {
		void *normals_mapped = nrm_tan_array.ptrw();
		TStridedMemoryView<CFloat3, 0x10> normals_view(static_cast<CFloat3 *>(normals_mapped), vtx_count, 0x10);
		cur_view_jobs.m_Exec_PNT.m_Normals = normals_view;
	}
	if (_should_gen_input(Drawers::GenInput_Tangent, 0)) {
		void *tangents_mapped = nrm_tan_array.ptrw() + sizeof(CFloat4) * vtx_count_alloc;
		TStridedMemoryView<CFloat4, 0x10> tangents_view(static_cast<CFloat4 *>(tangents_mapped), vtx_count, 0x10);
		cur_view_jobs.m_Exec_PNT.m_Tangents = tangents_view;
	}

	// -----------------------------------------
	// Additional inputs
	// -----------------------------------------
	if (!m_DrawPass->m_ToGenerate.m_AdditionalGeneratedInputs.Empty()) {
		const uint32_t add_input_count = additional_inputs.Count();

		uint8_t *sim_data_ptr = sim_data.map();

		if (sim_data_ptr == nullptr) {
			return false;
		}

		if (!PKGD_VERIFY(additional_inputs_mapped.Resize(add_input_count))) {
			return false;
		}
		for (uint32_t i_input = 0; i_input < add_input_count; ++i_input) {
			PKAdditionalInput &input = additional_inputs[i_input];
			Drawers::SCopyFieldDesc &desc = additional_inputs_mapped[i_input];

			desc.m_Storage.m_Count = particle_count;
			desc.m_Storage.m_RawDataPtr = Mem::AdvanceRawPointer(sim_data_ptr, input.buffer_offset);
			desc.m_Storage.m_Stride = input.byte_size;
			desc.m_AdditionalInputIndex = input.additional_input_index;
		}

		m_BBJobs_Billboard.m_Exec_CopyField.m_FieldsToCopy = additional_inputs_mapped.View();
		m_BBJobs_Billboard.m_Exec_CopyField.m_PerVertex = false;
	}

	if (render_mode == PKRender::RENDER_MODE_2D) {
		for (auto request : m_DrawPass->m_DrawRequests) {
			Drawers::SBillboard_DrawRequest *dr = static_cast<Drawers::SBillboard_DrawRequest *>(request);
			Drawers::SBillboard_BillboardingRequest &bbRequest = dr->m_BB;
			switch (bbRequest.m_Mode) {
				case BillboardMode_AxisAligned:
				case BillboardMode_AxisAlignedSpheroid:
				case BillboardMode_AxisAlignedCapsule:
					bbRequest.m_Flags.m_FlipU = !bbRequest.m_Flags.m_FlipU;
					break;
				case BillboardMode_ScreenAligned:
				case BillboardMode_ViewposAligned:
				case BillboardMode_PlaneAligned:
					break;
			}
		}
	}

	return true;
}

bool PKBatchDrawerBillboardCPU::UnmapBuffers(SRenderContext &p_ctx) {
	// Clear unused indices at the end of the index buffer
	if (idx_count_prev > idx_count) {
		const uint32_t idx_bytes = idx_count * idx_stride;
		const uint32_t idx_bytes_prev = idx_count_prev * idx_stride;
		idx_array.clear_slack_data(idx_bytes, idx_bytes_prev - idx_bytes);
	}

	// Write normals and tangents at the end of the vertex buffer
	if (nrm_tan_stride > 0) {
		const uint32_t write_offset = vtx_count_alloc * vtx_stride;
		const uint32_t tangent_offset = vtx_count_alloc * sizeof(CFloat4);

		// Same packing as in RenderingServer::_surface_set_data
		for (uint32_t i = 0; i < vtx_count; ++i) {
			const uint32_t read_offset = i * sizeof(CFloat4);

			// Not sure why normals need to be flipped...
			const Vector3 normal = -nrm_tan_array.decode_vector3(read_offset);
			const Vector3 tangent = nrm_tan_array.decode_vector3(tangent_offset + read_offset);
			const float tan_sign = nrm_tan_array.decode_float(tangent_offset + read_offset + sizeof(CFloat3));

			const Vector2 normal_encoded = normal.octahedron_encode();
			const Vector2 tangent_encoded = tangent.octahedron_tangent_encode(tan_sign);

			uint16_t packed[4] = {
				(uint16_t)CLAMP(normal_encoded.x * 65535, 0, 65535),
				(uint16_t)CLAMP(normal_encoded.y * 65535, 0, 65535),
				(uint16_t)CLAMP(tangent_encoded.x * 65535, 0, 65535),
				(uint16_t)CLAMP(tangent_encoded.y * 65535, 0, 65535),
			};

			// Necessary to sanitize tangents here:
			// (1, 1) and (0, 1) decode to the same value, but (0, 1) messes with godot's compression detection
			if (packed[2] == 0 && packed[3] == 65535) {
				packed[2] = 65535;
			}

			if (has_rd) {
				// Overwrite the start of the normal/tangent array with the packed data
				memcpy(&nrm_tan_array[i * nrm_tan_stride], packed, 8);
			} else {
				// Version < 4.8 or compatibility or headless: write packed normals/tangents at the end of the vertex array
				memcpy(&vtx_array[write_offset + i * nrm_tan_stride], packed, 8);
			}
		}
	}

	const bool needs_uv1 = _should_gen_input(Drawers::GenInput_UV1);
	const bool needs_rawuv0 = _should_gen_input(Drawers::GenInput_RawUV0);

	// Per-vertex attribute layout (Godot attribute stream order is TEX_UV, TEX_UV2, CUSTOM0):
	// - 3D: UV0 (TEX_UV), [UV1 (TEX_UV2)], [RawUV0 (CUSTOM0.xy)]
	// - 2D: UV0 (TEX_UV), [UV1 (CUSTOM0.xy)], [RawUV0 (CUSTOM0.zw if UV1, else CUSTOM0.xy)]
	if (atb_stride > 0) {
		CFloat2 *dest = reinterpret_cast<CFloat2 *>(atb_array.ptrw());
		constexpr int float4_size = sizeof(SIMD::Float4);
		const CFloat2 *uv0_data = texcoords.RawDataPointer();
		const CFloat2 *uv1_data = texcoords2.RawDataPointer();
		const CFloat2 *rawuv0_data = rawtexcoords.RawDataPointer();
		const int vertices_left = vtx_count % 2;
		const int global_offset = (vtx_count - vertices_left);

		if (!needs_uv1 && !needs_rawuv0) {
			// Only UV0 was requested, can raw copy the data.
			memcpy(dest, uv0_data, vtx_count * atb_stride);
		} else if (!needs_uv1 || !needs_rawuv0) {
			// Two streams: UV0, UV1 or UV0, RawUV0
			const CFloat2 *second_data = needs_rawuv0 ? rawuv0_data : uv1_data;
			for (int i = 0; i < vtx_count / 2; ++i) {
				const SIMD::Float4 uv0 = SIMD::Float4::LoadAligned16(uv0_data, i * float4_size); // a0 a1
				const SIMD::Float4 second = SIMD::Float4::LoadAligned16(second_data, i * float4_size); // b0 b1
				const SIMD::Float4 lo = SIMD::MoveLoHi(uv0, second); // a0 b0
				const SIMD::Float4 hi = SIMD::MoveHiLo(second, uv0); // a1 b1
				lo.StoreUnaligned(dest, 2 * i * float4_size);
				hi.StoreUnaligned(dest, 2 * i * float4_size + float4_size);
			}
			for (int i = 0; i < vertices_left; ++i) {
				const int offset = global_offset + i;
				dest[offset * 2 + 0] = uv0_data[offset];
				dest[offset * 2 + 1] = second_data[offset];
			}
		} else {
			// Three streams: UV0, UV1, RawUV0
			for (int i = 0; i < vtx_count / 2; ++i) {
				const SIMD::Float4 uv0 = SIMD::Float4::LoadAligned16(uv0_data, i * float4_size); // a0 a1
				const SIMD::Float4 uv1 = SIMD::Float4::LoadAligned16(uv1_data, i * float4_size); // b0 b1
				const SIMD::Float4 rawuv0 = SIMD::Float4::LoadAligned16(rawuv0_data, i * float4_size); // c0 c1
				const SIMD::Float4 out0 = SIMD::MoveLoHi(uv0, uv1); // a0 b0
				const SIMD::Float4 out1 = SIMD::MoveLoHi(rawuv0, SIMD::MoveHiLo(uv0, uv0)); // c0 a1
				const SIMD::Float4 out2 = SIMD::MoveHiLo(rawuv0, uv1); // b1 c1
				out0.StoreUnaligned(dest, 3 * i * float4_size);
				out1.StoreUnaligned(dest, 3 * i * float4_size + float4_size);
				out2.StoreUnaligned(dest, 3 * i * float4_size + 2 * float4_size);
			}
			for (int i = 0; i < vertices_left; ++i) {
				const int offset = global_offset + i;
				dest[offset * 3 + 0] = uv0_data[offset];
				dest[offset * 3 + 1] = uv1_data[offset];
				dest[offset * 3 + 2] = rawuv0_data[offset];
			}
		}
	}

	sim_data.unmap();
	return true;
}

bool PKBatchDrawerBillboardCPU::EmitDrawCall(SRenderContext &p_ctx, const SDrawCallDesc &p_to_emit) {
	if (owner_scene == nullptr) {
		return false;
	}

	const PKRenderContext &render_context = static_cast<PKRenderContext &>(p_ctx);
	const PKRendererCache *renderer_cache = static_cast<PKRendererCache *>(p_to_emit.m_RendererCaches.First().Get());
	if (!PKGD_VERIFY(renderer_cache != nullptr)) {
		return true;
	}

	RS *rs = RS::get_singleton();

	const RID mesh_rid = mesh->get_rid();
	AABB mesh_bbox = to_gd(p_to_emit.m_BBox);
	if (render_mode == PKRender::RENDER_MODE_2D) {
		// Resize mesh bbox & convert position
		const float unit_pixel_size = PKPlugin::get_singleton()->get_project_settings()->unit_pixel_size();
		mesh_bbox = to_gd(p_to_emit.m_BBox * unit_pixel_size);
		mesh_bbox.position.y = -mesh_bbox.position.y - mesh_bbox.size.y;

		// Apply bbox as a custom rect directly
		const RID canvas_item = owner_scene->get_or_create_render_state_2d(mesh_rid).canvas_item;
		rs->canvas_item_set_custom_rect(canvas_item, true, Rect2(Vector2(mesh_bbox.position.x, mesh_bbox.position.y), Vector2(mesh_bbox.size.x, mesh_bbox.size.y)));

		// Compute z-index
		int z_index = PKManager::get_singleton()->get_effect_z_index(renderer_cache->get_effect_path());
		z_index += shader_mat->transparent_sort_override;
		rs->canvas_item_set_z_index(canvas_item, z_index);
	}

	mesh->set_custom_aabb(mesh_bbox);

	// Realloc surface if buffer sizes changed, otherwise update data
	if (realloc_surface) {
		surface["format"] = apply_mesh_format_version(mesh_format);
		surface["index_count"] = idx_count_alloc;
		surface["vertex_count"] = vtx_count_alloc;
		surface["index_data"] = idx_array;
		surface["attribute_data"] = atb_array;
		if (has_rd && nrm_tan_stride > 0) {
			// Horrible disgusting triple-copy... If only we had array views :sob:
			// Somewhat okay because we don't realloc too often with RenderingDevice
			PackedByteArray tmp_array(vtx_array);
			tmp_array.append_array(nrm_tan_array.slice(0, vtx_count_alloc * nrm_tan_stride));
			surface["vertex_data"] = tmp_array;
		} else {
			surface["vertex_data"] = vtx_array;
		}
		surface["aabb"] = mesh_bbox;

		mesh->clear_surfaces();
		rs->mesh_add_surface(mesh_rid, surface);
	} else {
		const bool has_views = !m_DrawPass->m_Views.Empty();

		const bool update_indices = _should_gen_input(Drawers::GenInput_Indices) || (has_views && _should_gen_input(Drawers::GenInput_Indices, 0));

		const bool update_vertices =
				_should_gen_input(Drawers::GenInput_Position) || (has_views && _should_gen_input(Drawers::GenInput_Position, 0)) ||
				_should_gen_input(Drawers::GenInput_Normal) || (has_views && _should_gen_input(Drawers::GenInput_Normal, 0)) ||
				_should_gen_input(Drawers::GenInput_Tangent) || (has_views && _should_gen_input(Drawers::GenInput_Tangent, 0));

		const bool update_attributes = _should_gen_input(Drawers::GenInput_UV0) || _should_gen_input(Drawers::GenInput_UV1) || _should_gen_input(Drawers::GenInput_RawUV0);

#if GODOT_VERSION_MAJOR > 4 || (GODOT_VERSION_MAJOR == 4 && GODOT_VERSION_MINOR >= 8)
		if (has_rd) {
			// Partially update mesh buffers with currently active data
			RenderingDevice *rd = rs->get_rendering_device();
			if (update_indices) {
				const RID index_buffer = rs->mesh_surface_get_index_buffer_rd_rid(mesh_rid, 0);
				rd->buffer_update(index_buffer, 0, MAX(idx_count, idx_count_prev) * idx_stride, idx_array);
			}
			if (update_vertices) {
				const RID vertex_buffer = rs->mesh_surface_get_vertex_buffer_rd_rid(mesh_rid, 0);
				rd->buffer_update(vertex_buffer, 0, vtx_count * vtx_stride, vtx_array);
				if (nrm_tan_stride > 0) {
					rd->buffer_update(vertex_buffer, vtx_count_alloc * vtx_stride, vtx_count * nrm_tan_stride, nrm_tan_array);
				}
			}
			if (update_attributes) {
				const RID attribute_buffer = rs->mesh_surface_get_attribute_buffer_rd_rid(mesh_rid, 0);
				rd->buffer_update(attribute_buffer, 0, vtx_count * atb_stride, atb_array);
			}
		} else
#endif
		{
			// Version < 4.8 or compatibility or headless: have to write the whole buffer width
			if (update_indices) {
				rs->mesh_surface_update_index_region(mesh_rid, 0, 0, idx_array);
			}
			if (update_vertices) {
				rs->mesh_surface_update_vertex_region(mesh_rid, 0, 0, vtx_array);
			}
			if (update_attributes) {
				rs->mesh_surface_update_attribute_region(mesh_rid, 0, 0, atb_array);
			}
		}
	}

	// Set shader parameters
	shader_mat->bind_material_properties(renderer_cache);
	shader_mat->material->set_shader_parameter("in_total_vertex_count", vtx_count);
	shader_mat->material->set_shader_parameter("in_tex_sim_data", sim_data.get_srv());
	for (uint32_t i_input = 0; i_input < STREAM_OFFSET_MAX; ++i_input) {
		const String name = "in_offset_" + _get_additional_stream_offset_name((AdditionalStreamOffsets)i_input);
		const uint32_t offset = additional_stream_offsets[i_input].offset_for_shader_constant();
		shader_mat->material->set_shader_parameter(name, offset);
	}

	// Request the rendering of our mesh
	if (render_mode == PKRender::RENDER_MODE_3D) {
		PKRenderState3D &render_state = owner_scene->get_or_create_render_state_3d(mesh_rid);
		if (render_state.scenario_id != render_context.scenario_id) {
			render_state.scenario_id = render_context.scenario_id;
			rs->instance_set_scenario(render_state.visual_instance, render_state.scenario_id);
		}
		render_state.rendered_this_frame = true;
	} else {
		PKRenderState2D &render_state = owner_scene->get_or_create_render_state_2d(mesh_rid);
		if (render_state.canvas_id != render_context.canvas_id) {
			render_state.canvas_id = render_context.canvas_id;
			rs->canvas_item_set_parent(render_state.canvas_item, render_state.canvas_id);
		}
		render_state.rendered_this_frame = true;
	}

#ifdef PK_DEBUG_AABB
	aabb_debug.update(mesh_bbox);
	aabb_debug.render(owner_scene, render_context.scenario_id);
#endif

	return true;
}

String PKBatchDrawerBillboardCPU::_get_additional_stream_offset_name(AdditionalStreamOffsets p_stream) {
	switch (p_stream) {
		case STREAM_OFFSET_COLORS:
			return "colors";
		case STREAM_OFFSET_EMISSIVE_COLORS3:
			return "emissive_colors3";
		case STREAM_OFFSET_EMISSIVE_COLORS4:
			return "emissive_colors4";
		case STREAM_OFFSET_ALPHA_CURSORS:
			return "alpha_cursors";
		case STREAM_OFFSET_ATLAS_TEXTURE_IDS:
			return "texture_ids";
		case STREAM_OFFSET_TRANSFORM_UVS_OFFSETS:
			return "uv_offsets";
		case STREAM_OFFSET_TRANSFORM_UVS_ROTATES:
			return "uv_rotations";
		case STREAM_OFFSET_TRANSFORM_UVS_SCALES:
			return "uv_scales";
		case STREAM_OFFSET_ALPHA_MASKS_ANIMATION_CURSOR1:
			return "alpha_mask_1_animation_cursor";
		case STREAM_OFFSET_ALPHA_MASKS_ANIMATION_CURSOR2:
			return "alpha_mask_2_animation_cursor";
		case STREAM_OFFSET_UV_DISTORTIONS_ANIMATION_CURSOR1:
			return "uv_distortions_1_animation_cursor";
		case STREAM_OFFSET_UV_DISTORTIONS_ANIMATION_CURSOR2:
			return "uv_distortions_2_animation_cursor";
		case STREAM_OFFSET_DISSOLVE_ANIMATION_CURSOR:
			return "dissolve_animation_cursor";
		case STREAM_OFFSET_EMISSIVE_RAMP_V_AXIS:
			return "emissive_ramp_v_axis";
		default:
			return "";
	}
}

bool PKBatchDrawerBillboardCPU::_should_gen_input(Drawers::EGeneratedInput p_input) const {
	PKGD_ASSERT(m_DrawPass != nullptr);
	return m_DrawPass->m_ToGenerate.m_GeneratedInputs & p_input;
}

bool PKBatchDrawerBillboardCPU::_should_gen_input(Drawers::EGeneratedInput p_input, uint32_t p_view_idx) const {
	PKGD_ASSERT(m_DrawPass != nullptr);
	PKGD_ASSERT(p_view_idx < m_DrawPass->m_ToGenerate.m_PerViewGeneratedInputs.Count());
	return m_DrawPass->m_ToGenerate.m_PerViewGeneratedInputs[p_view_idx].m_GeneratedInputs & p_input;
}

bool PKBatchDrawerBillboardCPU::_is_additional_input_supported(const CStringId &p_input_name, EBaseTypeID p_input_type, AdditionalStreamOffsets &r_stream_offset_type) const {
	if (p_input_type == BaseType_Float4) {
		if (p_input_name == BasicRendererProperties::SID_Diffuse_Color() || // Legacy
				p_input_name == BasicRendererProperties::SID_Diffuse_DiffuseColor() ||
				p_input_name == BasicRendererProperties::SID_Distortion_Color()) {
			r_stream_offset_type = STREAM_OFFSET_COLORS;
		} else if (p_input_name == BasicRendererProperties::SID_Emissive_EmissiveColor()) {
			r_stream_offset_type = STREAM_OFFSET_EMISSIVE_COLORS4;
		}
	} else if (p_input_type == BaseType_Float3) {
		if (p_input_name == BasicRendererProperties::SID_Emissive_EmissiveColor()) { // Legacy
			r_stream_offset_type = STREAM_OFFSET_EMISSIVE_COLORS3;
		}
	} else if (p_input_type == BaseType_Float2) {
		if (p_input_name == BasicRendererProperties::SID_TransformUVs_UVOffset()) {
			r_stream_offset_type = STREAM_OFFSET_TRANSFORM_UVS_OFFSETS;
		} else if (p_input_name == BasicRendererProperties::SID_TransformUVs_UVScale()) {
			r_stream_offset_type = STREAM_OFFSET_TRANSFORM_UVS_SCALES;
		}
	} else if (p_input_type == BaseType_Float) {
		if (p_input_name == BasicRendererProperties::SID_AlphaRemap_Cursor() ||
				p_input_name == BasicRendererProperties::SID_AlphaRemap_AlphaRemapCursor()) {
			r_stream_offset_type = STREAM_OFFSET_ALPHA_CURSORS;
		} else if (p_input_name == BasicRendererProperties::SID_Atlas_TextureID()) {
			r_stream_offset_type = STREAM_OFFSET_ATLAS_TEXTURE_IDS;
		} else if (p_input_name == BasicRendererProperties::SID_TransformUVs_UVRotate()) {
			r_stream_offset_type = STREAM_OFFSET_TRANSFORM_UVS_ROTATES;
		} else if (p_input_name == BasicRendererProperties::SID_AlphaMasks_Mask1AnimationCursor()) {
			r_stream_offset_type = STREAM_OFFSET_ALPHA_MASKS_ANIMATION_CURSOR1;
		} else if (p_input_name == BasicRendererProperties::SID_AlphaMasks_Mask2AnimationCursor()) {
			r_stream_offset_type = STREAM_OFFSET_ALPHA_MASKS_ANIMATION_CURSOR2;
		} else if (p_input_name == BasicRendererProperties::SID_UVDistortions_Distortion1AnimationCursor()) {
			r_stream_offset_type = STREAM_OFFSET_UV_DISTORTIONS_ANIMATION_CURSOR1;
		} else if (p_input_name == BasicRendererProperties::SID_UVDistortions_Distortion2AnimationCursor()) {
			r_stream_offset_type = STREAM_OFFSET_UV_DISTORTIONS_ANIMATION_CURSOR2;
		} else if (p_input_name == BasicRendererProperties::SID_Dissolve_DissolveAnimationCursor()) {
			r_stream_offset_type = STREAM_OFFSET_DISSOLVE_ANIMATION_CURSOR;
		} else if (p_input_name == CStringId("EmissiveRamp.RampVAxis")) { // TODO use a proper method from BasicRendererProperties to retrieve the emissive ramp v axis
			r_stream_offset_type = STREAM_OFFSET_EMISSIVE_RAMP_V_AXIS;
		}
	}
	return r_stream_offset_type != STREAM_OFFSET_MAX;
}

void PKBatchDrawerBillboardCPU::_clear_stream_offsets() {
	for (u32 i_stream = 0; i_stream < STREAM_OFFSET_MAX; ++i_stream) {
		additional_stream_offsets[i_stream].reset();
	}
}
