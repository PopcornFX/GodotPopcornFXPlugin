//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "godot_cpp/classes/resource.hpp"
#include "godot_cpp/core/object.hpp"

#include "core/pk_effect.h"
#include "core/samplers/pk_attribute_sampler.h"
#include "integration/pk_sdk.h"
#include "pk_register_types.h"

#include <pk_particles/include/ps_attributes.h>

namespace godot {

class PKAttributeDesc : public Resource {
	GDCLASS(PKAttributeDesc, Resource);

public:
	PKAttributeDesc();

	DEFINE_BASIC_PROPERTY(String, name)
	DEFINE_BASIC_PROPERTY(int, index)
	DEFINE_BASIC_PROPERTY(int, type)
	DEFINE_BASIC_PROPERTY(int, semantic)
	DEFINE_BASIC_PROPERTY(int, uid)
	DEFINE_BASIC_PROPERTY(PackedByteArray, default_value)

	static PKAttributeDesc *from_declaration(const CParticleAttributeDeclaration *p_declaration, int p_index);
	SAttributesContainer_SAttrib default_value_as_attrib() const;

protected:
	static void _bind_methods();
};

class PKAttributeSamplerDesc : public Resource {
	GDCLASS(PKAttributeSamplerDesc, Resource);

public:
	PKAttributeSamplerDesc();

	DEFINE_BASIC_PROPERTY(String, name)
	DEFINE_BASIC_PROPERTY(int, index)
	DEFINE_BASIC_PROPERTY(int, type)
	DEFINE_BASIC_PROPERTY(int, uid)

	static PKAttributeSamplerDesc *from_declaration(const CParticleAttributeSamplerDeclaration *p_declaration, int p_index);

protected:
	static void _bind_methods();
};

// Legacy: attributes used to be stored in this resource, assigned to PKEmitter's "attribute_list" property.
// They now live directly on PKEmitter. This class is only kept registered so that scenes saved with older
// versions can still be parsed; PKEmitter migrates its content on load (see PKEmitter::_migrate_attribute_list)
// and never saves it again. Do not add behaviour here.
class PKAttributeList : public Resource {
	GDCLASS(PKAttributeList, Resource);

public:
	PKAttributeList();

	DEFINE_BASIC_PROPERTY(Ref<PKEffect>, effect)
	DEFINE_BASIC_PROPERTY(TypedArray<PKAttributeDesc>, attribute_descs)
	DEFINE_BASIC_PROPERTY(PackedByteArray, attribute_data)
	DEFINE_BASIC_PROPERTY(TypedArray<PKAttributeSamplerDesc>, attribute_sampler_descs)
	DEFINE_BASIC_PROPERTY(TypedArray<PKAttributeSampler>, attribute_samplers)

	virtual void _setup_local_to_scene() override;

protected:
	static void _bind_methods();
};

} // namespace godot
