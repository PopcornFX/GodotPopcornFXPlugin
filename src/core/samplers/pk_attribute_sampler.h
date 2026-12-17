//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "godot_cpp/classes/resource.hpp"

#include "integration/pk_sdk.h"
#include "pk_register_types.h"

namespace PopcornFX {
class CResourceDescriptor;
PK_FORWARD_DECLARE(ParticleSamplerDescriptor); // <pk_particles/include/ps_samplers.h>
}

namespace godot {

class PKEmitter2D;
class PKEmitter3D;
class PKEmitterControl;
template <typename Super>
class PKEmitter;

class PKAttributeSampler : public Resource {
	GDCLASS(PKAttributeSampler, Resource);
	template <typename>
	friend class PKEmitter;

public:
	PKAttributeSampler() {
		set_local_to_scene(true);
	}

	virtual const PParticleSamplerDescriptor &get_sampler() { return desc; }
	virtual void set_emitter(Node *p_emitter) { parent = p_emitter; }

protected:
	static void _bind_methods() {}
	virtual void _physics_process() {}
	virtual void _ready() {}
	virtual void _update_from_descriptor(const CResourceDescriptor *p_descriptor) {}
	virtual PackedStringArray _get_configuration_warnings() const { return {}; }

	PParticleSamplerDescriptor desc;

	Node *parent = nullptr;
	PKEmitter3D *get_parent_3d() const;
	PKEmitter2D *get_parent_2d() const;
	PKEmitterControl *get_parent_control() const;
};

} // namespace godot
