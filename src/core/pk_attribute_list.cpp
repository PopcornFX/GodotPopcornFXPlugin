//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_attribute_list.h"

#include "integration/pk_error_handling.h"

#include <pk_particles/include/ps_attributes.h>

namespace godot {

PKAttributeDesc::PKAttributeDesc() :
		// Explicit initializer list because Godot skips default values when (de)serialising, leading to garbage values.
		name(""), index(0), type(0), semantic(0), uid(CGuid::INVALID), default_value(PackedByteArray()) {
	set_local_to_scene(true);
}

PKAttributeDesc *PKAttributeDesc::from_declaration(const CParticleAttributeDeclaration *p_declaration, int p_index) {
	PKAttributeDesc *desc = memnew(PKAttributeDesc);
	desc->set_name(p_declaration->ExportedName().Data());
	desc->set_type(p_declaration->ExportedType());
	desc->set_semantic(p_declaration->GetEffectiveDataSemantic());
	desc->set_uid(p_declaration->UID());
	desc->set_index(p_index);

	const SAttributesContainer_SAttrib default_value = p_declaration->GetDefaultValue();
	const int byte_count = sizeof(default_value);
	desc->default_value.resize(byte_count);
	memcpy(desc->default_value.ptrw(), &default_value, byte_count);

	return desc;
}

SAttributesContainer_SAttrib PKAttributeDesc::default_value_as_attrib() const {
	SAttributesContainer_SAttrib attrib;
	memcpy(&attrib, default_value.ptr(), sizeof(attrib));
	return attrib;
}

void PKAttributeDesc::_bind_methods() {
	BIND_BASIC_PROPERTY(PKAttributeDesc, INT, type, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeDesc, INT, semantic, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeDesc, INT, index, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeDesc, INT, uid, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeDesc, STRING, name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeDesc, PACKED_BYTE_ARRAY, default_value, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
}

PKAttributeSamplerDesc::PKAttributeSamplerDesc() :
		// Explicit initializer list because Godot skips default values when (de)serialising, leading to garbage values.
		type(0), index(0), uid(CGuid::INVALID), name("") {
	set_local_to_scene(true);
}

PKAttributeSamplerDesc *PKAttributeSamplerDesc::from_declaration(const CParticleAttributeSamplerDeclaration *p_declaration, int p_index) {
	PKAttributeSamplerDesc *desc = memnew(PKAttributeSamplerDesc);
	desc->set_name(p_declaration->ExportedName().Data());
	desc->set_type(p_declaration->ExportedType());
	desc->set_uid(p_declaration->UID());
	desc->set_index(p_index);

	return desc;
}

void PKAttributeSamplerDesc::_bind_methods() {
	BIND_BASIC_PROPERTY(PKAttributeSamplerDesc, INT, type, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeSamplerDesc, INT, index, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeSamplerDesc, INT, uid, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeSamplerDesc, STRING, name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
}

PKAttributeList::PKAttributeList() {
	set_local_to_scene(true);
}

void PKAttributeList::_bind_methods() {
	BIND_BASIC_PROPERTY(PKAttributeList, OBJECT, effect, PROPERTY_HINT_RESOURCE_TYPE, "PKEffect", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeList, ARRAY, attribute_descs, PROPERTY_HINT_ARRAY_TYPE, "PKAttributeDesc", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeList, PACKED_BYTE_ARRAY, attribute_data, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeList, ARRAY, attribute_sampler_descs, PROPERTY_HINT_ARRAY_TYPE, "PKAttributeSamplerDesc", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeList, ARRAY, attribute_samplers, PROPERTY_HINT_ARRAY_TYPE, "PKAttributeSampler", PROPERTY_USAGE_STORAGE);
}

void PKAttributeList::_setup_local_to_scene() {
	Resource::_setup_local_to_scene();
	// Godot does not deep-duplicate arrays of local-to-scene resources. Do it here so that each instance of a legacy scene
	// migrates its own copy of the descriptors and samplers instead of sharing them between emitters.
	attribute_descs = attribute_descs.duplicate_deep();
	attribute_sampler_descs = attribute_sampler_descs.duplicate_deep();
	attribute_samplers = attribute_samplers.duplicate_deep();
}

} // namespace godot
