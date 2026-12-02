//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_attribute_list.h"

#include "integration/pk_error_handling.h"
#include "integration/pk_plugin_types.h"
#include "samplers/pk_attribute_sampler_audio.h"
#include "samplers/pk_attribute_sampler_curve.h"
#include "samplers/pk_attribute_sampler_image.h"
#include "samplers/pk_attribute_sampler_shape.h"

#include <pk_particles/include/ps_attributes.h>

#define CHECK_EFFECT_VALID(return_value) \
	if (!_check_effect_valid())          \
	return return_value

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

void PKAttributeList::set_emitter(Node *p_emitter) {
	emitter = p_emitter;

	for (int i = 0; i < attribute_sampler_descs.size(); i++) {
		const Ref<PKAttributeSampler> sampler = get_attribute_sampler(i);
		if (sampler.is_null()) {
			continue;
		}
		sampler->set_emitter(emitter);
	}
}

void PKAttributeList::set_attribute_samplers(TypedArray<PKAttributeSampler> p_attribute_samplers) {
	ERR_FAIL_COND_MSG(effect.is_null() || effect->get_effect() == nullptr, "Can't set attribute samplers: the PopcornFX effect of this attribute list is missing or failed to load.");
	for (int i = 0; i < attribute_samplers.size(); i++) {
		_disconnect_attribute_sampler(i, attribute_samplers[i]);
	}
	attribute_samplers.resize(effect->get_effect()->GetAttributeSamplerCount());
	int samplers_copy_count = MIN(effect->get_effect()->GetAttributeSamplerCount(), p_attribute_samplers.size());
	for (int i = 0; i < samplers_copy_count; i++) {
		set_attribute_sampler_raw(i, p_attribute_samplers[i]);
	}
}

SAttributesContainer_SAttrib *PKAttributeList::attribute_raw_data() {
	return reinterpret_cast<SAttributesContainer_SAttrib *>(attribute_data.ptrw());
}

const SAttributesContainer_SAttrib *PKAttributeList::attribute_raw_data() const {
	return reinterpret_cast<const SAttributesContainer_SAttrib *>(attribute_data.ptr());
}

PKAttributeList::PKAttributeList() {
	emitter = nullptr;
	attribute_samplers = TypedArray<PKAttributeSampler>();
	set_local_to_scene(true);
}

Ref<PKAttributeList> PKAttributeList::default_for_emitter(Node *p_emitter) {
	const Ref<PKEffect> effect = p_emitter->call("get_effect");
	if (!PKGD_VERIFY(effect->get_effect() != nullptr)) {
		return nullptr;
	}
	Ref<PKAttributeList> default_list;
	default_list.instantiate();
	default_list->set_effect(effect);
	default_list->set_emitter(p_emitter);

	// Attributes
	for (int i = 0; i < effect->get_effect()->GetAttributeCount(); i++) {
		default_list->attribute_descs.append(PKAttributeDesc::from_declaration(effect->get_effect()->GetAttributeDecl(i), i));
	}

	const SAttributesContainer *default_attributes = *(effect->get_effect()->AttributeFlatList()->DefaultAttributes());
	ERR_FAIL_COND_V(default_attributes == nullptr, nullptr);

	const int byte_count = default_attributes->Attributes().CoveredBytes();
	default_list->attribute_data.resize(byte_count);
	memcpy(default_list->attribute_data.ptrw(), default_attributes->Attributes().Data(), byte_count);

	// Attribute Samplers
	default_list->attribute_sampler_descs.resize(effect->get_effect()->GetAttributeSamplerCount());
	default_list->attribute_samplers.resize(default_list->attribute_sampler_descs.size());
	for (int i = 0; i < default_list->attribute_sampler_descs.size(); i++) {
		const CParticleAttributeSamplerDeclaration *decl = effect->get_effect()->GetAttributeSamplerDecl(i);
		default_list->attribute_sampler_descs[i] = PKAttributeSamplerDesc::from_declaration(decl, i);
		default_list->set_attribute_sampler_raw(i, default_list->create_default_sampler(decl));
	}

	return default_list;
}

Ref<PKAttributeDesc> PKAttributeList::get_attribute_desc(uint32_t p_id) const {
	if (p_id >= attribute_descs.size()) {
		return nullptr;
	}
	return attribute_descs[p_id];
}

Ref<PKAttributeSamplerDesc> PKAttributeList::get_attribute_sampler_desc(uint32_t p_id) const {
	if (p_id >= attribute_sampler_descs.size()) {
		return nullptr;
	}
	return attribute_sampler_descs[p_id];
}

Ref<PKAttributeDesc> PKAttributeList::get_attribute_desc(const String &p_name) const {
	for (int i = 0; i < attribute_descs.size(); i++) {
		const Ref<PKAttributeDesc> desc = get_attribute_desc(i);
		if (desc->get_name() == p_name) {
			return desc;
		}
	}
	return nullptr;
}

Ref<PKAttributeSamplerDesc> PKAttributeList::get_attribute_sampler_desc(const String &p_name) const {
	for (int i = 0; i < attribute_sampler_descs.size(); i++) {
		const Ref<PKAttributeSamplerDesc> desc = get_attribute_sampler_desc(i);
		if (desc->get_name() == p_name) {
			return desc;
		}
	}
	return nullptr;
}

CParticleAttributeList::_TypeOfAttributeAndSamplerList PKAttributeList::all_declarations() const {
	CHECK_EFFECT_VALID({});
	return effect->get_effect()->AttributeFlatList()->AttributeAndSamplerList();
}

TMemoryView<CParticleAttributeDeclaration *const> PKAttributeList::all_attribute_declarations() const {
	CHECK_EFFECT_VALID({});
	return effect->get_effect()->AttributeFlatList()->UniqueAttributeList();
}

TMemoryView<CParticleAttributeSamplerDeclaration *const> PKAttributeList::all_attribute_sampler_declarations() const {
	CHECK_EFFECT_VALID({});
	return effect->get_effect()->AttributeFlatList()->UniqueSamplerList();
}

void PKAttributeList::_bind_methods() {
	BIND_BASIC_PROPERTY(PKAttributeList, OBJECT, effect, PROPERTY_HINT_RESOURCE_TYPE, "PKEffect", PROPERTY_USAGE_STORAGE);
	BIND_BASIC_PROPERTY(PKAttributeList, ARRAY, attribute_descs, PROPERTY_HINT_ARRAY_TYPE, "PKAttributeDesc", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE);
	BIND_BASIC_PROPERTY(PKAttributeList, PACKED_BYTE_ARRAY, attribute_data, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE);
	BIND_BASIC_PROPERTY(PKAttributeList, ARRAY, attribute_sampler_descs, PROPERTY_HINT_ARRAY_TYPE, "PKAttributeSamplerDesc", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE);
	BIND_BASIC_PROPERTY(PKAttributeList, ARRAY, attribute_samplers, PROPERTY_HINT_ARRAY_TYPE, "PKAttributeSampler", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE);
	ClassDB::bind_method(D_METHOD("get_attribute", "name"), &PKAttributeList::get_attribute_variant);
	ClassDB::bind_method(D_METHOD("set_attribute", "name", "value"), &PKAttributeList::set_attribute_variant);
}

void PKAttributeList::_physics_process() {
	for (const Ref<PKAttributeSampler> &sampler : attribute_samplers) {
		if (sampler.is_valid()) {
			sampler->_physics_process();
		}
	}
}

void PKAttributeList::_ready() {
	ready = true;
	if (attribute_samplers.is_empty()) {
		return;
	}
	for (const Ref<PKAttributeSampler> &sampler : attribute_samplers) {
		if (sampler.is_valid()) {
			sampler->_ready();
		}
	}
}

PackedStringArray PKAttributeList::_get_configuration_warnings() const {
	PackedStringArray warnings;
	for (int i = 0; i < attribute_samplers.size(); i++) {
		String warning = _get_sampler_configuration_warnings(i);
		if (!warning.is_empty()) {
			warnings.push_back(warning);
		}
	}
	return warnings;
}

void PKAttributeList::_setup_local_to_scene() {
	Resource::_setup_local_to_scene();
	// Godot does not deep-duplicate arrays marked with PROPERTY_USAGE_ALWAYS_DUPLICATE. Do it here after our resource is initialised
	// (we mark every attribute list and its members as local to scene so that it gets duplicated instead of ref'd when instantiating a scene with an emitter)
	attribute_descs = attribute_descs.duplicate_deep();
	attribute_sampler_descs = attribute_sampler_descs.duplicate_deep();
	set_attribute_samplers(attribute_samplers.duplicate_deep());
}

bool attribs_match(const SAttributesContainer_SAttrib &p_a, const SAttributesContainer_SAttrib &p_b, int p_type, int p_dimension) {
	// For bool types we check int value instead of raw/boolean because popcorn doesn't use a standard value for bools
	// We also use != 0 instead of directly comparing because msvc doesn't respect C++ specs and uses a raw value compare instead of checking for non-zero
	switch (p_type) {
		case PopcornFX::BaseType_Bool:
		case PopcornFX::BaseType_Bool2:
		case PopcornFX::BaseType_Bool3:
		case PopcornFX::BaseType_Bool4:
			switch (p_dimension) {
				case 1:
					return (p_a.m_Data8b[0] != 0) == (p_b.m_Data8b[0] != 0);
				case 2:
					return (p_a.m_Data8b[0] != 0) == (p_b.m_Data8b[0] != 0) &&
							(p_a.m_Data8b[1] != 0) == (p_b.m_Data8b[1] != 0);
				case 3:
					return (p_a.m_Data8b[0] != 0) == (p_b.m_Data8b[0] != 0) &&
							(p_a.m_Data8b[1] != 0) == (p_b.m_Data8b[1] != 0) &&
							(p_a.m_Data8b[2] != 0) == (p_b.m_Data8b[2] != 0);
				case 4:
					return (p_a.m_Data8b[0] != 0) == (p_b.m_Data8b[0] != 0) &&
							(p_a.m_Data8b[1] != 0) == (p_b.m_Data8b[1] != 0) &&
							(p_a.m_Data8b[2] != 0) == (p_b.m_Data8b[2] != 0) &&
							(p_a.m_Data8b[3] != 0) == (p_b.m_Data8b[3] != 0);
			}
		default:
			return memcmp(&p_a, &p_b, sizeof(uint32_t) * p_dimension) == 0;
	}
}

void PKAttributeList::resolve_effect_change() {
	const SAttributesContainer *default_attributes = *(effect->get_effect()->AttributeFlatList()->DefaultAttributes());
	PackedByteArray new_attribute_data;
	const int byte_count = default_attributes->Attributes().CoveredBytes();
	new_attribute_data.resize(byte_count);
	memcpy(new_attribute_data.ptrw(), default_attributes->Attributes().Data(), byte_count);
	SAttributesContainer_SAttrib *new_attributes = reinterpret_cast<SAttributesContainer_SAttrib *>(new_attribute_data.ptrw());

	for (int i = 0; i < effect->get_effect()->GetAttributeCount(); i++) {
		const CParticleAttributeDeclaration *decl = effect->get_effect()->GetAttributeDecl(i);
		const Ref<PKAttributeDesc> old_desc = get_attribute_desc(to_gd(decl->ExportedName()));
		if (old_desc == nullptr) {
			continue;
		}
		resolve_attribute_change(decl, old_desc, new_attributes[i]);
	}

	attribute_data = new_attribute_data;

	attribute_descs.clear();
	for (int i = 0; i < effect->get_effect()->GetAttributeCount(); i++) {
		attribute_descs.append(PKAttributeDesc::from_declaration(effect->get_effect()->GetAttributeDecl(i), i));
	}

	const int sampler_count = effect->get_effect()->GetAttributeSamplerCount();
	TypedArray<PKAttributeSamplerDesc> new_attribute_sampler_descs;
	TypedArray<PKAttributeSampler> new_attribute_samplers;
	new_attribute_sampler_descs.resize(sampler_count);
	new_attribute_samplers.resize(sampler_count);

	for (int i = 0; i < sampler_count; i++) {
		const CParticleAttributeSamplerDeclaration *new_decl = effect->get_effect()->GetAttributeSamplerDecl(i);
		Ref<PKAttributeSamplerDesc> new_desc = PKAttributeSamplerDesc::from_declaration(new_decl, i);
		new_attribute_sampler_descs[i] = new_desc;
		Ref<PKAttributeSamplerDesc> old_desc = get_attribute_sampler_desc(new_desc->get_name());
		if (old_desc.is_null()) {
			new_attribute_samplers[i] = create_default_sampler(new_decl);
			continue;
		}
		if (new_desc->get_type() == old_desc->get_type()) {
			Ref<PKAttributeSampler> attribute_sampler = get_attribute_sampler(old_desc->get_index());
			if (attribute_sampler.is_valid()) {
				attribute_sampler->_update_from_descriptor(new_decl->AttribSamplerDefaultValue().Get());
				new_attribute_samplers[i] = attribute_sampler;
			}
		} else {
			new_attribute_samplers[i] = create_default_sampler(new_decl);
		}
	}

	set_attribute_sampler_descs(new_attribute_sampler_descs);
	set_attribute_samplers(new_attribute_samplers);

	reapply_attributes();
	_ready();
}

void PKAttributeList::resolve_attribute_change(const CParticleAttributeDeclaration *p_decl, Ref<PKAttributeDesc> p_old_desc, SAttributesContainer_SAttrib &r_value) const {
	const CBaseTypeTraits &old_traits = CBaseTypeTraits::Traits(EBaseTypeID(p_old_desc->get_type()));
	const CBaseTypeTraits &new_traits = CBaseTypeTraits::Traits(p_decl->GetType());
	if (old_traits.ScalarType != new_traits.ScalarType) {
		return; // Cannot keep anything with incompatible types
	}

	const int common_dimension = Math::min(old_traits.VectorDimension, new_traits.VectorDimension);
	SAttributesContainer_SAttrib current_value = attribute_raw_data()[p_old_desc->get_index()];
	if (attribs_match(current_value, p_old_desc->default_value_as_attrib(), p_decl->GetType(), common_dimension)) {
		return; // Keep updated default value if attribute value was still the default
	}

	p_decl->ClampToRangeIFN(current_value);
	memcpy(&r_value, &current_value, sizeof(uint32_t) * common_dimension);
}

void PKAttributeList::reapply_attributes() {
	PParticleEffectInstance effect_instance = _get_effect_instance();
	for (int i = 0; i < attribute_descs.size(); i++) {
		const Ref<PKAttributeDesc> desc = get_attribute_desc(i);
		effect_instance->SetRawAttribute(i, EBaseTypeID(desc->get_type()), &attribute_raw_data()[i]);
	}

	for (int i = 0; i < attribute_sampler_descs.size(); i++) {
		const Ref<PKAttributeSampler> sampler = get_attribute_sampler(i);
		if (sampler.is_null()) {
			continue;
		}
		effect_instance->SetAttributeSampler(i, sampler->get_sampler());
	}
}

bool PKAttributeList::get_attribute(const String &p_name, SAttributesContainer_SAttrib &r_value) const {
	CHECK_EFFECT_VALID(false);
	const CGuid id = effect->get_effect()->GetAttributeID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, false);
	if (_check_instance_valid()) {
		const Ref<PKAttributeDesc> desc = attribute_descs[id];
		return _get_effect_instance()->GetRawAttribute(id, EBaseTypeID(desc->get_type()), &r_value);
	}
	memcpy(&r_value, &attribute_raw_data()[id], sizeof(SAttributesContainer_SAttrib));
	return true;
}

bool PKAttributeList::get_attribute(uint32_t p_id, SAttributesContainer_SAttrib &r_value) const {
	CHECK_EFFECT_VALID(false);
	const Ref<PKAttributeDesc> desc = attribute_descs[p_id];
	if (_check_instance_valid()) {
		return _get_effect_instance()->GetRawAttribute(p_id, EBaseTypeID(desc->get_type()), &r_value);
	}
	memcpy(&r_value, &attribute_raw_data()[p_id], sizeof(SAttributesContainer_SAttrib));
	return true;
}

Variant PKAttributeList::get_attribute_variant(const String &p_name) const {
	CHECK_EFFECT_VALID(false);
	const CGuid id = effect->get_effect()->GetAttributeID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, nullptr);
	ERR_FAIL_COND_V(attribute_descs.size() <= id, nullptr);
	const Ref<PKAttributeDesc> desc = attribute_descs[id];
	const EBaseTypeID type = EBaseTypeID(desc->get_type());
	const EDataSemantic semantic = EDataSemantic(desc->get_semantic());
	SAttributesContainer_SAttrib data{};
	if (_check_instance_valid()) {
		const bool ok = _get_effect_instance()->GetRawAttribute(id, type, &data);
		ERR_FAIL_COND_V(!ok, nullptr);
	} else {
		memcpy(&data, &attribute_raw_data()[id], CBaseTypeTraits::Traits(type).Size);
	}

	switch (type) {
		case PopcornFX::BaseType_Bool:
			return data.m_Data8b[0];
		case PopcornFX::BaseType_Bool2:
			return Array({ Variant(data.m_Data8b[0]), Variant(data.m_Data8b[1]) });
		case PopcornFX::BaseType_Bool3:
			return Array({ Variant(data.m_Data8b[0]), Variant(data.m_Data8b[1]), Variant(data.m_Data8b[2]) });
		case PopcornFX::BaseType_Bool4:
			return Array({ Variant(data.m_Data8b[0]), Variant(data.m_Data8b[1]), Variant(data.m_Data8b[2]), Variant(data.m_Data8b[3]) });

		case PopcornFX::BaseType_I32:
			return data.m_Data32i[0];
		case PopcornFX::BaseType_Int2:
			return Vector2i(data.m_Data32i[0], data.m_Data32i[1]);
		case PopcornFX::BaseType_Int3:
			if (semantic == DataSemantic_Color) {
				return Color::from_rgba8(data.m_Data32i[0], data.m_Data32i[1], data.m_Data32i[2]).linear_to_srgb();
			}
			return Vector3i(data.m_Data32i[0], data.m_Data32i[1], data.m_Data32i[2]);
		case PopcornFX::BaseType_Int4:
			if (semantic == DataSemantic_Color) {
				return Color::from_rgba8(data.m_Data32i[0], data.m_Data32i[1], data.m_Data32i[2], data.m_Data32i[3]).linear_to_srgb();
			}
			return Vector4i(data.m_Data32i[0], data.m_Data32i[1], data.m_Data32i[2], data.m_Data32i[3]);

		case PopcornFX::BaseType_Float:
			return data.m_Data32f[0];
		case PopcornFX::BaseType_Float2:
			return Vector2(data.m_Data32f[0], data.m_Data32f[1]);
		case PopcornFX::BaseType_Float3:
			if (semantic == DataSemantic_Color) {
				return Color(data.m_Data32f[0], data.m_Data32f[1], data.m_Data32f[2]).linear_to_srgb();
			}
			return Vector3(data.m_Data32f[0], data.m_Data32f[1], data.m_Data32f[2]);
		case PopcornFX::BaseType_Float4:
			if (semantic == DataSemantic_Color) {
				return Color(data.m_Data32f[0], data.m_Data32f[1], data.m_Data32f[2], data.m_Data32f[3]).linear_to_srgb();
			}
			return Vector4(data.m_Data32f[0], data.m_Data32f[1], data.m_Data32f[2], data.m_Data32f[3]);

		default:
			ERR_FAIL_V_MSG(false, vformat("Unsupported attribute type %s", CBaseTypeTraits::Traits(type).Name));
	}
}

bool PKAttributeList::set_attribute(const String &p_name, const SAttributesContainer_SAttrib &p_value) {
	CHECK_EFFECT_VALID(false);
	const CGuid id = effect->get_effect()->GetAttributeID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, false);
	ERR_FAIL_COND_V(attribute_descs.size() <= id, false);
	const Ref<PKAttributeDesc> desc = attribute_descs[id];
	if (_check_instance_valid() && !_get_effect_instance()->SetRawAttribute(id, EBaseTypeID(desc->get_type()), &p_value)) {
		return false;
	}
	attribute_raw_data()[id] = p_value;
	return true;
}

bool PKAttributeList::set_attribute(uint32_t p_id, const SAttributesContainer_SAttrib &p_value) {
	ERR_FAIL_COND_V(emitter == nullptr, false);
	const Ref<PKAttributeDesc> desc = attribute_descs[p_id];
	if (_check_instance_valid() && !_get_effect_instance()->SetRawAttribute(p_id, EBaseTypeID(desc->get_type()), &p_value)) {
		return false;
	}
	attribute_raw_data()[p_id] = p_value;
	return true;
}

bool PKAttributeList::set_attribute_variant(const String &p_name, const Variant &p_value) {
	CHECK_EFFECT_VALID(false);
	const CGuid id = effect->get_effect()->GetAttributeID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, false);
	ERR_FAIL_COND_V(attribute_descs.size() <= id, false);

	const Ref<PKAttributeDesc> desc = attribute_descs[id];
	const EBaseTypeID type = EBaseTypeID(desc->get_type());
	const EDataSemantic semantic = EDataSemantic(desc->get_semantic());
	ERR_FAIL_COND_V_MSG(!_check_type_matches(p_value, type), false,
			vformat("Mismatched types when trying to set attribute %s. Given values were: %s", p_name.utf8().ptr(), p_value));

	SAttributesContainer_SAttrib data{};

	switch (type) {
		case PopcornFX::BaseType_Bool:
			data.m_Data8b[0] = bool(p_value);
			break;
		case PopcornFX::BaseType_Bool2: {
			const Array array = Array(p_value);
			data.m_Data8b[0] = bool(array[0]);
			data.m_Data8b[1] = bool(array[1]);
			break;
		}
		case PopcornFX::BaseType_Bool3: {
			const Array array = Array(p_value);
			data.m_Data8b[0] = bool(array[0]);
			data.m_Data8b[1] = bool(array[1]);
			data.m_Data8b[2] = bool(array[2]);
			break;
		}
		case PopcornFX::BaseType_Bool4: {
			const Array array = Array(p_value);
			data.m_Data8b[0] = bool(array[0]);
			data.m_Data8b[1] = bool(array[1]);
			data.m_Data8b[2] = bool(array[2]);
			data.m_Data8b[3] = bool(array[3]);
			break;
		}

		case PopcornFX::BaseType_I32:
			data.m_Data32i[0] = int(p_value);
			break;
		case PopcornFX::BaseType_Int2: {
			const Vector2i vec = Vector2i(p_value);
			data.m_Data32i[0] = vec[0];
			data.m_Data32i[1] = vec[1];
			break;
		}
		case PopcornFX::BaseType_Int3: {
			if (semantic == DataSemantic_Color) {
				const Color color = Color(p_value).srgb_to_linear();
				data.m_Data32i[0] = color.get_r8();
				data.m_Data32i[1] = color.get_g8();
				data.m_Data32i[2] = color.get_b8();
			} else {
				const Vector3i vec = Vector3i(p_value);
				data.m_Data32i[0] = vec[0];
				data.m_Data32i[1] = vec[1];
				data.m_Data32i[2] = vec[2];
			}
			break;
		}
		case PopcornFX::BaseType_Int4: {
			if (semantic == DataSemantic_Color) {
				const Color color = Color(p_value).srgb_to_linear();
				data.m_Data32i[0] = color.get_r8();
				data.m_Data32i[1] = color.get_g8();
				data.m_Data32i[2] = color.get_b8();
				data.m_Data32i[3] = color.get_a8();
			} else {
				const Vector4i vec = Vector4i(p_value);
				data.m_Data32i[0] = vec[0];
				data.m_Data32i[1] = vec[1];
				data.m_Data32i[2] = vec[2];
				data.m_Data32i[3] = vec[3];
			}
			break;
		}

		case PopcornFX::BaseType_Float:
			data.m_Data32f[0] = float(p_value);
			break;
		case PopcornFX::BaseType_Float2: {
			const Vector2 vec = Vector2(p_value);
			data.m_Data32f[0] = vec[0];
			data.m_Data32f[1] = vec[1];
			break;
		}
		case PopcornFX::BaseType_Float3: {
			if (semantic == DataSemantic_Color) {
				const Color color = Color(p_value).srgb_to_linear();
				data.m_Data32f[0] = color[0];
				data.m_Data32f[1] = color[1];
				data.m_Data32f[2] = color[2];
			} else {
				const Vector3 vec = Vector3(p_value);
				data.m_Data32f[0] = vec[0];
				data.m_Data32f[1] = vec[1];
				data.m_Data32f[2] = vec[2];
			}
			break;
		}
		case PopcornFX::BaseType_Float4: {
			if (semantic == DataSemantic_Color) {
				const Color color = Color(p_value).srgb_to_linear();
				data.m_Data32f[0] = color[0];
				data.m_Data32f[1] = color[1];
				data.m_Data32f[2] = color[2];
				data.m_Data32f[3] = color[3];
			} else {
				const Vector4 vec = Vector4(p_value);
				data.m_Data32f[0] = vec[0];
				data.m_Data32f[1] = vec[1];
				data.m_Data32f[2] = vec[2];
				data.m_Data32f[3] = vec[3];
			}
			break;
		}

		default:
			ERR_FAIL_V_MSG(false, vformat("Unsupported attribute type %s", CBaseTypeTraits::Traits(type).Name));
	}

	if (_check_instance_valid() && !_get_effect_instance()->SetRawAttribute(id, type, &data)) {
		return false;
	}
	attribute_raw_data()[id] = data;
	return true;
}

Ref<PKAttributeSampler> PKAttributeList::create_default_sampler(const CParticleAttributeSamplerDeclaration *p_decl) {
	const CResourceDescriptor *resource_descriptor = p_decl->AttribSamplerDefaultValue().Get();
	Ref<PKAttributeSampler> sampler;
	switch (p_decl->ExportedType()) {
		case SParticleDeclaration::SSampler::Sampler_Geometry:
			sampler = Ref(memnew(PKAttributeSamplerShape));
			break;
		case SParticleDeclaration::SSampler::Sampler_Audio:
			sampler = Ref(memnew(PKAttributeSamplerAudio(resource_descriptor)));
			break;
		case SParticleDeclaration::SSampler::Sampler_Image:
			sampler = Ref(memnew(PKAttributeSamplerImage));
			break;
		case SParticleDeclaration::SSampler::Sampler_Curve:
			sampler = Ref(memnew(PKAttributeSamplerCurve(resource_descriptor)));
			break;
	}
	if (sampler.is_valid()) {
		sampler->set_emitter(emitter);
		if (ready) {
			sampler->_ready();
		}
	}
	return sampler;
}

const Ref<PKAttributeSampler> PKAttributeList::get_attribute_sampler(uint32_t p_id) const {
	ERR_FAIL_COND_V(emitter == nullptr, nullptr);
	ERR_FAIL_COND_V(attribute_samplers.size() <= p_id, nullptr);

	Variant sampler = attribute_samplers[p_id];
	if (sampler.get_type() == Variant::NIL) {
		return nullptr;
	}
	return sampler;
}

const Ref<PKAttributeSampler> PKAttributeList::get_attribute_sampler(const String &p_name) const {
	CHECK_EFFECT_VALID(nullptr);
	const CGuid id = effect->get_effect()->GetAttributeSamplerID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, nullptr);
	return get_attribute_sampler(id);
}

bool PKAttributeList::set_attribute_sampler(const String &p_name, Ref<PKAttributeSampler> p_sampler) {
	ERR_FAIL_COND_V(emitter == nullptr, false);
	const CGuid id = effect->get_effect()->GetAttributeSamplerID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, false);
	ERR_FAIL_COND_V(attribute_samplers.size() <= id, false);
	const Ref<PKAttributeSamplerDesc> desc = attribute_sampler_descs[id];
	ERR_FAIL_NULL_V_MSG(desc, false, vformat("%s is not a valid attribute sampler name", p_name));
	return set_attribute_sampler(id, p_sampler);
}

bool PKAttributeList::set_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	CHECK_EFFECT_VALID(false);
	ERR_FAIL_COND_V(attribute_samplers.size() <= p_id, false);
	const Ref<PKAttributeSamplerDesc> desc = attribute_sampler_descs[p_id];
	ERR_FAIL_NULL_V_MSG(desc, false, vformat("%d is not a valid attribute sampler id", p_id));
	if (_get_effect_instance() != nullptr && !_get_effect_instance()->SetAttributeSampler(p_id, p_sampler.is_valid() ? p_sampler->get_sampler() : nullptr)) {
		return false;
	}
	return set_attribute_sampler_raw(p_id, p_sampler);
}

bool PKAttributeList::set_attribute_sampler_raw(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	if (p_sampler.is_null()) {
		p_sampler = create_default_sampler(all_attribute_sampler_declarations()[p_id]);
		if (p_sampler.is_null()) {
			return true; // Unsupported sampler
		}
	}
	const Callable set_on_change = callable_mp(this, static_cast<bool (PKAttributeList::*)(uint32_t, Ref<PKAttributeSampler>)>(&PKAttributeList::set_attribute_sampler)).bind(p_sampler).bind(p_id);
	const Callable emit_changed_on_change = callable_mp(static_cast<Resource *>(this), &PKAttributeList::emit_changed);
	_disconnect_attribute_sampler(p_id, attribute_samplers[p_id]);
	_connect_attribute_sampler(p_id, p_sampler);
	p_sampler->set_emitter(emitter);
	attribute_samplers[p_id] = p_sampler;

	return true;
}

bool PKAttributeList::_check_type_matches(const Variant &p_variant, EBaseTypeID p_type) {
	const CBaseTypeTraits &traits = CBaseTypeTraits::Traits(p_type);
	const EBaseTypeID scalar_type = traits.ScalarType;
	const PopcornFX::u32 dimension = traits.VectorDimension;
	Variant::Type variant_type = p_variant.get_type();

	if (dimension > 1) {
		switch (variant_type) {
			case Variant::VECTOR2I:
				return dimension == 2 && scalar_type == PopcornFX::BaseType_I32;
			case Variant::VECTOR3I:
				return dimension == 3 && scalar_type == PopcornFX::BaseType_I32;
			case Variant::VECTOR4I:
				return dimension == 4 && scalar_type == PopcornFX::BaseType_I32;
			case Variant::VECTOR2:
				return dimension == 2 && scalar_type == PopcornFX::BaseType_Float;
			case Variant::VECTOR3:
				return dimension == 3 && scalar_type == PopcornFX::BaseType_Float;
			case Variant::VECTOR4:
				return dimension == 4 && scalar_type == PopcornFX::BaseType_Float;
			case Variant::COLOR:
				return (dimension == 3 || dimension == 4) && (scalar_type == PopcornFX::BaseType_Float || scalar_type == PopcornFX::BaseType_I32);
			case Variant::ARRAY:
				break;
			default:
				PK_ASSERT_NOT_REACHED(); // TODO change that to a PKGD_ASSERT_etc when these macros get merged along with the sound renderers
		}
		const Array as_array = Array(p_variant);
		if (as_array.size() != dimension) {
			return false;
		}
		const Variant::Type array_type = as_array[0].get_type();
		for (const Variant &elem : as_array) {
			if (elem.get_type() != array_type) {
				return false;
			}
		}
		variant_type = array_type;
	}

	switch (scalar_type) {
		case PopcornFX::BaseType_Bool:
			return variant_type == Variant::BOOL;
		case PopcornFX::BaseType_I32:
			return variant_type == Variant::INT;
		case PopcornFX::BaseType_Float:
			return variant_type == Variant::FLOAT;
		default:
			ERR_FAIL_V_MSG(false, vformat("Unsupported attribute type %s", CBaseTypeTraits::Traits(p_type).Name));
	}
}

bool PKAttributeList::_check_effect_valid() const {
	ERR_FAIL_NULL_V(emitter, false);
	ERR_FAIL_NULL_V(effect, false);
	if (effect->get_effect() == nullptr) { // Can happen when reimporting, no err_fail
		return false;
	}

	return true;
}

bool PKAttributeList::_check_instance_valid() const {
	PParticleEffectInstance effect_instance = _get_effect_instance();
	return effect_instance != nullptr && effect_instance->Alive();
}

String PKAttributeList::_get_sampler_configuration_warnings(int p_sampler_id) const {
	const Ref<PKAttributeSampler> sampler = get_attribute_sampler(p_sampler_id);
	if (sampler.is_null()) {
		return "";
	}
	const PackedStringArray warnings = sampler->_get_configuration_warnings();
	if (warnings.is_empty()) {
		return "";
	}
	const Ref<PKAttributeSamplerDesc> desc = get_attribute_sampler_desc(p_sampler_id);
	String formatted = vformat("%s \"%s\": ", sampler->get_class(), desc->get_name());
	if (warnings.size() == 1) {
		formatted += warnings[0];
	} else {
		for (const String &warning : warnings) {
			formatted += U"\n◦ " + warning;
		}
	}

	return formatted;
}

PParticleEffectInstance PKAttributeList::_get_effect_instance() const {
	const PKEmitter3D *emitter_3d = get_emitter_3d();
	if (emitter_3d != nullptr) {
		return emitter_3d->effect_instance;
	}
	const PKEmitter2D *emitter_2d = get_emitter_2d();
	if (emitter_2d != nullptr) {
		return emitter_2d->effect_instance;
	}
	const PKEmitterControl *emitter_control = get_emitter_control();
	if (emitter_control != nullptr) {
		return emitter_control->effect_instance;
	}
	ERR_FAIL_V_MSG(nullptr, "No valid PKEmitter cast");
}

void PKAttributeList::_connect_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	if (p_sampler.is_null()) {
		return;
	}
	const Callable set_on_change = callable_mp(this, static_cast<bool (PKAttributeList::*)(uint32_t, Ref<PKAttributeSampler>)>(&PKAttributeList::set_attribute_sampler)).bind(p_sampler).bind(p_id);
	const Callable emit_changed_on_change = callable_mp(static_cast<Resource *>(this), &PKAttributeList::emit_changed);
	if (!p_sampler->is_connected("changed", set_on_change)) {
		p_sampler->connect("changed", set_on_change);
		p_sampler->connect("changed", emit_changed_on_change);
	}
}

void PKAttributeList::_disconnect_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	if (p_sampler.is_null()) {
		return;
	}
	const Callable set_on_change = callable_mp(this, static_cast<bool (PKAttributeList::*)(uint32_t, Ref<PKAttributeSampler>)>(&PKAttributeList::set_attribute_sampler)).bind(p_sampler).bind(p_id);
	const Callable emit_changed_on_change = callable_mp(static_cast<Resource *>(this), &PKAttributeList::emit_changed);
	if (p_sampler->is_connected("changed", set_on_change)) {
		p_sampler->disconnect("changed", set_on_change);
		p_sampler->disconnect("changed", emit_changed_on_change);
	}
}
} // namespace godot
