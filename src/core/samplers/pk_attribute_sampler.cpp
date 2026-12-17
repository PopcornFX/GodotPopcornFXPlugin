//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_attribute_sampler.h"

#include "scene/pk_emitter_2d.h"
#include "scene/pk_emitter_3d.h"
#include "scene/pk_emitter_control.h"

namespace godot {

PKEmitter3D *PKAttributeSampler::get_parent_3d() const {
	return cast_to<PKEmitter3D>(parent);
}

PKEmitter2D *PKAttributeSampler::get_parent_2d() const {
	return cast_to<PKEmitter2D>(parent);
}

PKEmitterControl *PKAttributeSampler::get_parent_control() const {
	return cast_to<PKEmitterControl>(parent);
}

} // namespace godot
