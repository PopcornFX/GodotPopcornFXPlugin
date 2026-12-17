//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "godot_cpp/classes/array_mesh.hpp"
#include "godot_cpp/classes/mesh_instance3d.hpp"
#include "godot_cpp/classes/resource.hpp"

#include "pk_attribute_sampler.h"

#include <pk_geometrics/include/ge_coordinate_frame.h>
#include <pk_geometrics/include/ge_mesh_resource.h>
#include <pk_particles/include/ps_effect.h> // SSpawnTransformsPack
#include <pk_particles/include/ps_samplers_shape.h>

namespace godot {

class PKAttributeSamplerShape : public PKAttributeSampler {
	GDCLASS(PKAttributeSamplerShape, PKAttributeSampler);

public:
	enum TransformMode {
		TRANSFORM_NONE,
		TRANSFORM_PARENT,
		TRANSFORM_NODE,
	};

	enum SampleMode {
		SAMPLE_SHAPE,
		SAMPLE_NODE,
	};

	PKAttributeSamplerShape() = default;
	virtual ~PKAttributeSamplerShape();

	virtual void set_emitter(Node *p_emitter) override;
	void update_transforms();

	Ref<Resource> get_shape() const { return shape; }
	void set_shape(Ref<Resource> p_shape);
	NodePath get_node_path() const {
		if (node != nullptr) {
			ERR_FAIL_NULL_V(parent, "");
			return parent->get_path_to(node);
		}
		return "";
	}
	void set_node_path(NodePath p_node_path);
	TransformMode get_transform_mode() const { return transform_mode; }
	void set_transform_mode(TransformMode p_transform_mode);
	SampleMode get_sample_mode() const { return sample_mode; }
	void set_sample_mode(SampleMode p_sample_mode);

	PShapeDescriptor shape_desc = nullptr;

protected:
	static void _bind_methods();
	void _get_property_list(List<PropertyInfo> *p_list) const;
	void _changed();
	void _disconnect_changed();
	virtual void _physics_process() override;
	virtual void _ready() override;
	void _update_node();
	void _set_node(MeshInstance3D *p_new_node);
	void _setup_mesh_runtime_structs(CShapeDescriptor_Mesh *p_desc);
	void _clear_mesh_runtime_structs();
	SSpawnTransformsPack _get_parent_transforms_pack() const;

	bool ready = false;
	Ref<Resource> shape;
	MeshInstance3D *node = nullptr;
	NodePath node_path;
	SampleMode sample_mode = SAMPLE_SHAPE;

	TransformMode transform_mode = TRANSFORM_NONE;
	CFloat4x4 local_transform = CFloat4x4::IDENTITY;
	SSpawnTransformsPack parent_transforms_pack;
	CFloat4x4 global_transform_previous = CFloat4x4::IDENTITY;
	CFloat4x4 global_transform = CFloat4x4::IDENTITY;

	PackedVector3Array mesh_vertices;
	PackedInt32Array mesh_indices;

	PResourceMesh mesh_resource;

	CMeshSurfaceSamplerStructuresRandom *mesh_surface_sampling_struct = nullptr;
	CMeshKdTree *mesh_kd_tree = nullptr;
	CMeshProjection *mesh_projection = nullptr;
};

} // namespace godot
