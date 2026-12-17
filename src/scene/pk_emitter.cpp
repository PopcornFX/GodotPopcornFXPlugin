//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_emitter.h"

#include "godot_cpp/classes/editor_interface.hpp"
#include "godot_cpp/classes/editor_settings.hpp"
#include "godot_cpp/classes/engine.hpp"
#include "godot_cpp/classes/node2d.hpp"
#include "godot_cpp/classes/node3d.hpp"
#include "godot_cpp/core/class_db.hpp"
#include "godot_cpp/core/defs.hpp"
#include "pk_manager.h"

#include "core/pk_attribute_list.h"
#include "core/pk_attribute_utils.h"
#include "core/pk_effect.h"
#include "core/pk_string_names.h"
#include "core/samplers/pk_attribute_sampler_audio.h"
#include "core/samplers/pk_attribute_sampler_curve.h"
#include "core/samplers/pk_attribute_sampler_image.h"
#include "core/samplers/pk_attribute_sampler_shape.h"
#include "integration/pk_plugin.h"
#include "scene/pk_emitter_2d.h"
#include "scene/pk_emitter_3d.h"
#include "scene/pk_emitter_control.h"

#include <pk_particles/include/ps_attributes.h>
#include <pk_particles/include/ps_effect.h>

#define DEBUG_NOTIFICATIONS 0

#define CHECK_EFFECT_VALID(return_value) \
	if (!_check_effect_valid())          \
	return return_value

namespace godot {

template <typename Super>
void PKEmitter<Super>::_physics_process(double p_delta) {
	if (!is_playing) {
		return;
	}

	_update_transforms();
	for (const Ref<PKAttributeSampler> &sampler : attribute_samplers) {
		if (sampler.is_valid()) {
			sampler->_physics_process();
		}
	}
}

template <typename Super>
void PKEmitter<Super>::_ready() {
	ready = true;
	_ready_samplers();
}

template <typename Super>
const PParticleEffectInstance PKEmitter<Super>::get_effect_instance() const {
	return effect_instance;
}

template <typename Super>
PParticleEffectInstance PKEmitter<Super>::_get_effect_instance() const {
	return effect_instance;
}

template <typename Super>
SSpawnTransformsPack PKEmitter<Super>::get_transform_pack() const {
	SSpawnTransformsPack pack;
	pack.m_WorldTr_Current = &effect_transform;
	pack.m_WorldTr_Previous = &effect_prev_transform;
	pack.m_WorldVel_Current = &effect_velocity;
	pack.m_WorldVel_Previous = &effect_prev_velocity;
	return pack;
}

template <typename Super>
void PKEmitter<Super>::set_effect(const Ref<PKEffect> &p_effect) {
	if (effect == p_effect) {
		return;
	}

	if (effect.is_valid()) {
		effect->disconnect(PKStringNames::get_singleton()->changed, callable_mp(this, &PKEmitter::_effect_changed));
	}

	if (effect_instance != nullptr) {
		kill_effect();
	}
	effect = p_effect;

	if (effect.is_valid()) {
		effect->connect(PKStringNames::get_singleton()->changed, callable_mp(this, &PKEmitter::_effect_changed));
		_effect_changed();
	} else {
		notify_property_list_changed();
		update_configuration_warnings();
	}
}

template <typename Super>
Ref<PKEffect> PKEmitter<Super>::get_effect() const {
	return effect;
}

template <typename Super>
void PKEmitter<Super>::set_effect_is_playing(const bool p_is_playing) {
	is_playing = p_is_playing;
	if (is_playing) {
		start_effect();
	} else {
		kill_effect();
	}
}

template <typename Super>
bool PKEmitter<Super>::get_effect_is_playing() const {
	return is_playing;
}

template <typename Super>
bool PKEmitter<Super>::start_effect() {
	if (is_disabled || effect == nullptr || effect->get_effect() == nullptr) {
		return false;
	}
	_reset_transforms();
	if (effect_instance == nullptr) {
		effect_instance = effect->create_instance(_get_pk_scene());
	} else if (effect_instance->Alive()) {
		return true; // Already started
	}
	SEffectStartCtl effect_start_ctl;
	effect_start_ctl.m_SpawnTransformsPack = get_transform_pack();
	const bool ok = effect_instance->Start(effect_start_ctl);
	if (!ok) {
		return false;
	}
	effect_instance->SetVisible(is_visible());
	reapply_attributes();
	return true;
}

template <typename Super>
void PKEmitter<Super>::kill_effect() {
	if (effect_instance != nullptr) {
		effect_instance->KillDeferred();
		effect_instance = nullptr;
	}
}

template <typename Super>
void PKEmitter<Super>::set_attribute_samplers(TypedArray<PKAttributeSampler> p_attribute_samplers) {
	for (int i = 0; i < attribute_samplers.size(); i++) {
		_disconnect_attribute_sampler(i, attribute_samplers[i]);
	}
	if (effect.is_null() || effect->get_effect() == nullptr) {
		// When loading a scene, samplers are deserialised before the effect is assigned: keep them as-is,
		// resolve_effect_change() will match them against the effect's declarations once it is set.
		attribute_samplers = TypedArray<PKAttributeSampler>();
		attribute_samplers.resize(p_attribute_samplers.size());
		for (int i = 0; i < p_attribute_samplers.size(); i++) {
			const Ref<PKAttributeSampler> sampler = p_attribute_samplers[i];
			if (sampler.is_valid()) {
				_connect_attribute_sampler(i, sampler);
				sampler->set_emitter(this);
			}
			attribute_samplers[i] = sampler;
		}
		return;
	}
	attribute_samplers.resize(effect->get_effect()->GetAttributeSamplerCount());
	int samplers_copy_count = MIN(effect->get_effect()->GetAttributeSamplerCount(), p_attribute_samplers.size());
	for (int i = 0; i < samplers_copy_count; i++) {
		set_attribute_sampler_raw(i, p_attribute_samplers[i]);
	}
}

template <typename Super>
SAttributesContainer_SAttrib *PKEmitter<Super>::attribute_raw_data() {
	return reinterpret_cast<SAttributesContainer_SAttrib *>(attribute_data.ptrw());
}

template <typename Super>
const SAttributesContainer_SAttrib *PKEmitter<Super>::attribute_raw_data() const {
	return reinterpret_cast<const SAttributesContainer_SAttrib *>(attribute_data.ptr());
}

template <typename Super>
void PKEmitter<Super>::set_attribute_descs(TypedArray<PKAttributeDesc> p_attribute_descs) {
	attribute_data.resize(p_attribute_descs.size() * sizeof(SAttributesContainer_SAttrib));
	attribute_descs = p_attribute_descs;
}

template <typename Super>
Ref<PKAttributeDesc> PKEmitter<Super>::get_attribute_desc(uint32_t p_id) const {
	if (p_id >= attribute_descs.size()) {
		return nullptr;
	}
	return attribute_descs[p_id];
}

template <typename Super>
Ref<PKAttributeSamplerDesc> PKEmitter<Super>::get_attribute_sampler_desc(uint32_t p_id) const {
	if (p_id >= attribute_sampler_descs.size()) {
		return nullptr;
	}
	return attribute_sampler_descs[p_id];
}

template <typename Super>
Ref<PKAttributeDesc> PKEmitter<Super>::get_attribute_desc(const String &p_name) const {
	for (int i = 0; i < attribute_descs.size(); i++) {
		const Ref<PKAttributeDesc> desc = get_attribute_desc(i);
		if (desc->get_name() == p_name) {
			return desc;
		}
	}
	return nullptr;
}

template <typename Super>
Ref<PKAttributeSamplerDesc> PKEmitter<Super>::get_attribute_sampler_desc(const String &p_name) const {
	for (int i = 0; i < attribute_sampler_descs.size(); i++) {
		const Ref<PKAttributeSamplerDesc> desc = get_attribute_sampler_desc(i);
		if (desc->get_name() == p_name) {
			return desc;
		}
	}
	return nullptr;
}

template <typename Super>
CParticleAttributeList::_TypeOfAttributeAndSamplerList PKEmitter<Super>::all_declarations() const {
	if (!_is_effect_valid()) {
		return {};
	}
	return effect->get_effect()->AttributeFlatList()->AttributeAndSamplerList();
}

template <typename Super>
TMemoryView<CParticleAttributeDeclaration *const> PKEmitter<Super>::all_attribute_declarations() const {
	if (!_is_effect_valid()) {
		return {};
	}
	return effect->get_effect()->AttributeFlatList()->UniqueAttributeList();
}

template <typename Super>
TMemoryView<CParticleAttributeSamplerDeclaration *const> PKEmitter<Super>::all_attribute_sampler_declarations() const {
	if (!_is_effect_valid()) {
		return {};
	}
	return effect->get_effect()->AttributeFlatList()->UniqueSamplerList();
}

template <typename Super>
void PKEmitter<Super>::resolve_effect_change() {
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
}

template <typename Super>
void PKEmitter<Super>::resolve_attribute_change(const CParticleAttributeDeclaration *p_decl, Ref<PKAttributeDesc> p_old_desc, SAttributesContainer_SAttrib &r_value) const {
	const EBaseTypeID old_type = EBaseTypeID(p_old_desc->get_type());
	const SAttributesContainer_SAttrib current_value = attribute_raw_data()[p_old_desc->get_index()];
	if (PKAttributeUtils::attribs_match(current_value, p_old_desc->default_value_as_attrib(), old_type, CBaseTypeTraits::Traits(old_type).VectorDimension)) {
		return; // Keep updated default value if attribute value was still the default
	}

	const EBaseTypeID new_type = EBaseTypeID(p_decl->ExportedType());
	const EDataSemantic old_semantic = EDataSemantic(p_old_desc->get_semantic());
	const EDataSemantic new_semantic = p_decl->GetEffectiveDataSemantic();
	SAttributesContainer_SAttrib new_value = r_value;
	if (old_type == new_type && old_semantic == new_semantic) {
		new_value = current_value;
	} else if (!PKAttributeUtils::variant_to_attribute(PKAttributeUtils::attribute_to_variant(current_value, old_type, old_semantic), new_type, new_semantic, new_value)) {
		return; // Incompatible: keep the new default
	}
	p_decl->ClampToRangeIFN(new_value);
	r_value = new_value;
}

template <typename Super>
void PKEmitter<Super>::reapply_attributes() {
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

template <typename Super>
bool PKEmitter<Super>::get_attribute(const String &p_name, SAttributesContainer_SAttrib &r_value) const {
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

template <typename Super>
bool PKEmitter<Super>::get_attribute(uint32_t p_id, SAttributesContainer_SAttrib &r_value) const {
	CHECK_EFFECT_VALID(false);
	const Ref<PKAttributeDesc> desc = attribute_descs[p_id];
	if (_check_instance_valid()) {
		return _get_effect_instance()->GetRawAttribute(p_id, EBaseTypeID(desc->get_type()), &r_value);
	}
	memcpy(&r_value, &attribute_raw_data()[p_id], sizeof(SAttributesContainer_SAttrib));
	return true;
}

template <typename Super>
Variant PKEmitter<Super>::get_attribute_variant(const String &p_name) const {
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

	return PKAttributeUtils::attribute_to_variant(data, type, semantic);
}

template <typename Super>
bool PKEmitter<Super>::set_attribute(const String &p_name, const SAttributesContainer_SAttrib &p_value) {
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

template <typename Super>
bool PKEmitter<Super>::set_attribute(uint32_t p_id, const SAttributesContainer_SAttrib &p_value) {
	const Ref<PKAttributeDesc> desc = attribute_descs[p_id];
	if (_check_instance_valid() && !_get_effect_instance()->SetRawAttribute(p_id, EBaseTypeID(desc->get_type()), &p_value)) {
		return false;
	}
	attribute_raw_data()[p_id] = p_value;
	return true;
}

template <typename Super>
bool PKEmitter<Super>::set_attribute_variant(const String &p_name, const Variant &p_value) {
	CHECK_EFFECT_VALID(false);
	const CGuid id = effect->get_effect()->GetAttributeID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, false);
	ERR_FAIL_COND_V(attribute_descs.size() <= id, false);

	const Ref<PKAttributeDesc> desc = attribute_descs[id];
	const EBaseTypeID type = EBaseTypeID(desc->get_type());
	const EDataSemantic semantic = EDataSemantic(desc->get_semantic());
	ERR_FAIL_COND_V_MSG(!PKAttributeUtils::check_type_matches(p_value, type, semantic), false,
			vformat("Mismatched types when trying to set attribute %s. Given values were: %s", p_name.utf8().ptr(), p_value));

	SAttributesContainer_SAttrib data = attribute_raw_data()[id];
	PKAttributeUtils::variant_to_attribute(p_value, type, semantic, data);

	if (_check_instance_valid() && !_get_effect_instance()->SetRawAttribute(id, type, &data)) {
		return false;
	}
	attribute_raw_data()[id] = data;
	return true;
}

template <typename Super>
Ref<PKAttributeSampler> PKEmitter<Super>::create_default_sampler(const CParticleAttributeSamplerDeclaration *p_decl) {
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
		sampler->set_emitter(this);
		if (ready) {
			sampler->_ready();
		}
	}
	return sampler;
}

template <typename Super>
const Ref<PKAttributeSampler> PKEmitter<Super>::get_attribute_sampler(uint32_t p_id) const {
	ERR_FAIL_COND_V(attribute_samplers.size() <= p_id, nullptr);

	Variant sampler = attribute_samplers[p_id];
	if (sampler.get_type() == Variant::NIL) {
		return nullptr;
	}
	return sampler;
}

template <typename Super>
const Ref<PKAttributeSampler> PKEmitter<Super>::get_attribute_sampler(const String &p_name) const {
	CHECK_EFFECT_VALID(nullptr);
	const CGuid id = effect->get_effect()->GetAttributeSamplerID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, nullptr);
	return get_attribute_sampler(id);
}

template <typename Super>
bool PKEmitter<Super>::set_attribute_sampler(const String &p_name, Ref<PKAttributeSampler> p_sampler) {
	const CGuid id = effect->get_effect()->GetAttributeSamplerID(p_name.utf8().ptr());
	ERR_FAIL_COND_V(id == CGuid::INVALID, false);
	ERR_FAIL_COND_V(attribute_samplers.size() <= id, false);
	const Ref<PKAttributeSamplerDesc> desc = attribute_sampler_descs[id];
	ERR_FAIL_NULL_V_MSG(desc, false, vformat("%s is not a valid attribute sampler name", p_name));
	return set_attribute_sampler(id, p_sampler);
}

template <typename Super>
bool PKEmitter<Super>::set_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	CHECK_EFFECT_VALID(false);
	ERR_FAIL_COND_V(attribute_samplers.size() <= p_id, false);
	const Ref<PKAttributeSamplerDesc> desc = attribute_sampler_descs[p_id];
	ERR_FAIL_NULL_V_MSG(desc, false, vformat("%d is not a valid attribute sampler id", p_id));
	if (_get_effect_instance() != nullptr && !_get_effect_instance()->SetAttributeSampler(p_id, p_sampler.is_valid() ? p_sampler->get_sampler() : nullptr)) {
		return false;
	}
	return set_attribute_sampler_raw(p_id, p_sampler);
}

template <typename Super>
bool PKEmitter<Super>::set_attribute_sampler_raw(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	if (p_sampler.is_null()) {
		p_sampler = create_default_sampler(all_attribute_sampler_declarations()[p_id]);
		if (p_sampler.is_null()) {
			return true; // Unsupported sampler
		}
	}
	_disconnect_attribute_sampler(p_id, attribute_samplers[p_id]);
	_connect_attribute_sampler(p_id, p_sampler);
	p_sampler->set_emitter(this);
	attribute_samplers[p_id] = p_sampler;
	if (ready) {
		p_sampler->_ready();
	}

	return true;
}

template <typename Super>
void PKEmitter<Super>::set_transform_mode(TransformMode p_mode) {
	transform_mode = p_mode;
	_reset_transforms();
}

template <typename Super>
PKEmitter<Super>::PKEmitter() {
	is_playing = true;
	is_disabled = true;
	effect_transform = to_pk(Transform3D());
	effect_prev_transform = effect_transform;
	effect_velocity = CFloat3::ZERO;
	effect_prev_velocity = effect_velocity;
	attribute_samplers = TypedArray<PKAttributeSampler>();
}

template <typename Super>
PKEmitter<Super>::~PKEmitter() {
}

template <typename Super>
PackedStringArray PKEmitter<Super>::_get_configuration_warnings() const {
	PackedStringArray warnings;
	if (!unresolved_values.is_empty()) {
		warnings.push_back(vformat("The effect could not be loaded: %d attribute value(s) are kept, but not applied. Assign a valid effect to apply them.", unresolved_values.size()));
	} else if (!_is_effect_valid() && _has_last_known_attributes()) {
		warnings.push_back("The effect is not loaded: attributes are read-only, their last known values are kept.");
	}
	for (int i = 0; i < attribute_samplers.size(); i++) {
		String warning = _get_sampler_configuration_warnings(i);
		if (!warning.is_empty()) {
			warnings.push_back(warning);
		}
	}
	return warnings;
}

template <typename Super>
void PKEmitter<Super>::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_attribute_descs"), &PKEmitter<Super>::_get_attribute_descs_bind);
	ClassDB::bind_method(D_METHOD("get_attribute_sampler_descs"), &PKEmitter<Super>::_get_attribute_sampler_descs_bind);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "attribute_descs", PROPERTY_HINT_ARRAY_TYPE, "PKAttributeDesc", PROPERTY_USAGE_NONE), "", "get_attribute_descs");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "attribute_sampler_descs", PROPERTY_HINT_ARRAY_TYPE, "PKAttributeSamplerDesc", PROPERTY_USAGE_NONE), "", "get_attribute_sampler_descs");

	// Editor inspector hook
	ClassDB::bind_method(D_METHOD("_get_linked_undo_properties", "property", "value"), &PKEmitter<Super>::_get_linked_undo_properties);

	ClassDB::bind_method(D_METHOD("get_attribute", "name"), &PKEmitter<Super>::get_attribute_variant);
	ClassDB::bind_method(D_METHOD("set_attribute", "name", "value"), &PKEmitter<Super>::set_attribute_variant);

	ClassDB::bind_method(D_METHOD("set_effect_is_playing", "effect"), &PKEmitter::set_effect_is_playing);
	ClassDB::bind_method(D_METHOD("get_effect_is_playing"), &PKEmitter::get_effect_is_playing);
	::godot::ClassDB::add_property(get_class_static(), PropertyInfo(Variant::BOOL, "is_playing", PROPERTY_HINT_NONE, ""), "set_effect_is_playing", "get_effect_is_playing");

	ClassDB::bind_method(D_METHOD("set_effect", "effect"), &PKEmitter::set_effect);
	ClassDB::bind_method(D_METHOD("get_effect"), &PKEmitter::get_effect);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "effect", PROPERTY_HINT_RESOURCE_TYPE, "PKEffect"), "set_effect", "get_effect");

	BIND_BASIC_PUBLIC_PROPERTY(PKEmitter<Super>, INT, transform_mode, PROPERTY_HINT_ENUM, "Default,Global,Local", PROPERTY_USAGE_DEFAULT);

	ADD_SIGNAL(MethodInfo("effect_changed"));
	ClassDB::bind_method(D_METHOD("_effect_changed"), &PKEmitter::_effect_changed);

	BIND_ENUM_CONSTANT(TRANSFORM_DEFAULT);
	BIND_ENUM_CONSTANT(TRANSFORM_GLOBAL);
	BIND_ENUM_CONSTANT(TRANSFORM_LOCAL);
}

template <typename Super>
void PKEmitter<Super>::_notification(int32_t p_what) {
	const int notification = _convert_notification(p_what);
	switch (notification) {
		case Node::NOTIFICATION_PREDELETE:
			if (effect_instance != nullptr) {
				kill_effect();
			}
			break;
#if DEBUG_NOTIFICATIONS
			UtilityFunctions::print(NotificationNames::get_notification_name(p_what), " ", (size_t)this);
#endif
			break;
		case Node::NOTIFICATION_EXIT_TREE:
			is_disabled = true;
			if (is_node_ready() && is_playing && effect_instance != nullptr) {
				kill_effect();
			}
			break;
#if DEBUG_NOTIFICATIONS
			UtilityFunctions::print(NotificationNames::get_notification_name(p_what), " ", (size_t)this);
#endif
			break;
		case PKNOTIFICATION_ENTER_WORLD: {
			is_disabled = false;
			if (effect.is_valid() && is_playing) {
				if (!start_effect()) {
					CLog::Log(PK_WARN, "PKEmitter Failed to start effect");
				}
			}
			break;
		}
		case PKNOTIFICATION_VISIBILITY_CHANGED:
			if (effect_instance != nullptr) {
				effect_instance->SetVisible(is_visible());
			}
			break;
#if DEBUG_NOTIFICATIONS
		case NOTIFICATION_PROCESS:
		case NOTIFICATION_WM_MOUSE_ENTER:
		case NOTIFICATION_WM_MOUSE_EXIT:
		case NOTIFICATION_WM_WINDOW_FOCUS_IN:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT:
		case NOTIFICATION_APPLICATION_FOCUS_IN:
		case NOTIFICATION_APPLICATION_FOCUS_OUT:
			break;
		default:
			UtilityFunctions::print(NotificationNames::get_notification_name(p_what), " ", (size_t)this);
#endif // DEBUG_NOTIFICATIONS
	}
}

template <typename Super>
void PKEmitter<Super>::_get_property_list(List<PropertyInfo> *p_list) const {
	CParticleAttributeList::_TypeOfAttributeAndSamplerList all_decl = all_declarations();
	const bool list_last_known = !_is_effect_valid() && _has_last_known_attributes();
	if (all_decl.Empty() && !list_last_known && unresolved_values.is_empty()) {
		return;
	}
	PropertyUsageFlags parent_usage = PROPERTY_USAGE_CATEGORY;
	PropertyUsageFlags child_usage = PROPERTY_USAGE_GROUP;
	if (Engine::get_singleton()->is_editor_hint() && EditorInterface::get_singleton()->get_editor_settings()->get_setting("popcornfx/emitters/foldable_attributes")) {
		parent_usage = PROPERTY_USAGE_GROUP;
		child_usage = PROPERTY_USAGE_SUBGROUP;
	}
	p_list->push_back(PropertyInfo(
			Variant::NIL,
			"Emitter Attributes",
			PROPERTY_HINT_NONE, "",
			parent_usage));

	String current_category = "";
	p_list->push_back(PropertyInfo(
			Variant::NIL,
			"General",
			PROPERTY_HINT_NONE, "",
			child_usage));
	for (int i = 0; i < all_decl.Count(); i++) {
		CParticleAttributeDeclarationAbstract *decl = all_decl[i];
		const String category = to_gd(decl->CategoryName());
		if (category != "" && category != current_category) {
			current_category = category;
			p_list->push_back(PropertyInfo(
					Variant::NIL,
					current_category,
					PROPERTY_HINT_NONE, "",
					child_usage));
		}

		if (!decl->IsSampler()) {
			CParticleAttributeDeclaration *attr_decl = static_cast<CParticleAttributeDeclaration *>(decl);
			PropertyHint hint_type = PROPERTY_HINT_NONE;
			String hint = "";
			const Variant::Type type = PKAttributeUtils::pk_type_to_gd_type(attr_decl->GetType(), attr_decl->GetEffectiveDataSemantic(), hint_type, hint);

			if (hint_type == PROPERTY_HINT_NONE && hint == "") {
				hint = PKAttributeUtils::make_range_hint(attr_decl);
				if (hint != "") {
					hint_type = PROPERTY_HINT_RANGE;
				}
			}
			const String name = to_gd(attr_decl->ExportedName());
			const Ref<PKAttributeDesc> desc = get_attribute_desc(name);
			uint32_t usage = PROPERTY_USAGE_EDITOR;
			if (desc.is_valid() && !_is_attribute_default(desc->get_index())) {
				usage |= PROPERTY_USAGE_STORAGE; // Only save overridden values
			}
			p_list->push_back(PropertyInfo(type, name, hint_type, hint, usage));
		} else {
			const CParticleAttributeSamplerDeclaration *sampler_decl = static_cast<CParticleAttributeSamplerDeclaration *>(decl);
			Ref<PKAttributeSamplerDesc> desc = get_attribute_sampler_desc(to_gd(sampler_decl->ExportedName()));
			if (desc.is_null()) {
				continue;
			}
			const Ref<PKAttributeSampler> sampler = get_attribute_sampler(desc->get_index());
			if (sampler.is_valid()) {
				p_list->push_back(PropertyInfo(
						Variant::OBJECT,
						to_gd(sampler_decl->ExportedName()),
						PROPERTY_HINT_RESOURCE_TYPE, sampler->get_class(),
						PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE));
			} else {
				p_list->push_back(PropertyInfo(
						Variant::NIL,
						to_gd(sampler_decl->ExportedName()),
						PROPERTY_HINT_NONE, "",
						PROPERTY_USAGE_EDITOR));
			}
		}
	}

	if (list_last_known) {
		// Effect no longer loads (e.g. failed reimport): expose last known values read-only so saving doesn't drop them.
		for (int i = 0; i < attribute_descs.size(); i++) {
			const Ref<PKAttributeDesc> desc = attribute_descs[i];
			if (desc.is_null() || unresolved_values.has(desc->get_name())) {
				continue;
			}
			PropertyHint hint_type = PROPERTY_HINT_NONE;
			String hint = "";
			const Variant::Type type = PKAttributeUtils::pk_type_to_gd_type(EBaseTypeID(desc->get_type()), EDataSemantic(desc->get_semantic()), hint_type, hint);
			uint32_t usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;
			if (!_is_attribute_default(i)) {
				usage |= PROPERTY_USAGE_STORAGE;
			}
			p_list->push_back(PropertyInfo(type, desc->get_name(), hint_type, hint, usage));
		}
		for (int i = 0; i < attribute_sampler_descs.size(); i++) {
			const Ref<PKAttributeSamplerDesc> desc = attribute_sampler_descs[i];
			const Ref<PKAttributeSampler> sampler = i < attribute_samplers.size() ? get_attribute_sampler(i) : Ref<PKAttributeSampler>();
			if (desc.is_null() || sampler.is_null() || unresolved_values.has(desc->get_name())) {
				continue;
			}
			p_list->push_back(PropertyInfo(
					Variant::OBJECT,
					desc->get_name(),
					PROPERTY_HINT_RESOURCE_TYPE, sampler->get_class(),
					PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_ALWAYS_DUPLICATE));
		}
	}

	if (!unresolved_values.is_empty()) {
		p_list->push_back(PropertyInfo(Variant::NIL, "Unresolved", PROPERTY_HINT_NONE, "", child_usage));
		const Array names = unresolved_values.keys();
		for (int i = 0; i < names.size(); i++) {
			const Variant value = unresolved_values[names[i]];
			const Variant::Type type = value.get_type();
			uint32_t usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_STORAGE;
			PropertyHint hint_type = PROPERTY_HINT_NONE;
			String hint = "";
			if (type == Variant::OBJECT) {
				const Object *object = value;
				if (object != nullptr) {
					hint_type = PROPERTY_HINT_RESOURCE_TYPE;
					hint = object->get_class();
				}
				usage |= PROPERTY_USAGE_ALWAYS_DUPLICATE;
			}
			p_list->push_back(PropertyInfo(type, names[i], hint_type, hint, usage));
		}
	}
}

template <typename Super>
bool PKEmitter<Super>::_set(const StringName &p_name, const Variant &p_property) {
	// Scenes saved before attributes were moved onto the emitter store them in an "attribute_list" sub-resource.
	// That property is not registered anymore, so it only reaches us here when loading such a scene, and is never saved back.
	static const StringName legacy_attribute_list = "attribute_list";
	if (p_name == legacy_attribute_list) {
		_migrate_attribute_list(p_property);
		return true;
	}
	if (p_name == _unresolved_values_property()) {
		// Undo/redo only
		unresolved_values = Dictionary(p_property).duplicate();
		notify_property_list_changed();
		update_configuration_warnings();
		return true;
	}
	if (!_is_effect_valid()) {
		// Keep for later (see unresolved_values). _set runs before built-in setters: skip registered properties.
		if (_is_registered_property(p_name)) {
			return false;
		}
		unresolved_values[String(p_name)] = p_property;
		update_configuration_warnings();
		return true;
	}
	return _apply_attribute_value(p_name, p_property);
}

template <typename Super>
bool PKEmitter<Super>::_apply_attribute_value(const StringName &p_name, const Variant &p_value) {
	const Ref<PKAttributeDesc> desc = get_attribute_desc(p_name);
	if (desc.is_valid()) {
		return _set_attribute_compatible(desc->get_index(), p_value);
	}
	const Ref<PKAttributeSamplerDesc> sampler_desc = get_attribute_sampler_desc(p_name);
	if (sampler_desc.is_valid()) {
		return _set_attribute_sampler_compatible(sampler_desc->get_index(), p_value);
	}
	return false;
}

template <typename Super>
void PKEmitter<Super>::_apply_unresolved_values() {
	if (unresolved_values.is_empty() || !_is_effect_valid()) {
		return;
	}

	const Array names = unresolved_values.keys();
	for (int i = 0; i < names.size(); i++) {
		if (!_apply_attribute_value(names[i], unresolved_values[names[i]])) {
			WARN_PRINT(vformat("Dropping value for \"%s\": the effect %s has no such attribute or attribute sampler.", names[i], effect->get_path()));
		}
	}
	unresolved_values.clear();
}

template <typename Super>
PackedStringArray PKEmitter<Super>::_get_linked_undo_properties(const StringName &p_property, const Variant &p_value) const {
	// Changing the effect resets attributes and consumes unresolved_values: record them in the same undo action.
	if (p_property != SNAME("effect")) {
		return {};
	}
	PackedStringArray linked;
	if (!unresolved_values.is_empty()) {
		linked.push_back(_unresolved_values_property());
	}
	for (int i = 0; i < attribute_descs.size(); i++) {
		if (!_is_attribute_default(i)) {
			linked.push_back(get_attribute_desc(i)->get_name());
		}
	}
	for (int i = 0; i < attribute_sampler_descs.size() && i < attribute_samplers.size(); i++) {
		if (get_attribute_sampler(i).is_valid()) {
			linked.push_back(get_attribute_sampler_desc(i)->get_name());
		}
	}
	return linked;
}

template <typename Super>
bool PKEmitter<Super>::_is_registered_property(const StringName &p_name) {
	// Names with '/' are other dynamic properties (metadata/, theme_override_*/...)
	if (p_name == StringName("script") || String(p_name).contains("/")) {
		return true;
	}
	static HashSet<StringName> registered;
	if (registered.is_empty()) {
		const TypedArray<Dictionary> properties = ClassDB::class_get_property_list(get_class_static());
		for (int i = 0; i < properties.size(); i++) {
			const Dictionary property = properties[i];
			registered.insert(StringName(property["name"]));
		}
	}
	return registered.has(p_name);
}

template <typename Super>
bool PKEmitter<Super>::_has_last_known_attributes() const {
	// Clearing the effect is deliberate: don't preserve its values
	return effect.is_valid() && (!attribute_descs.is_empty() || !attribute_sampler_descs.is_empty());
}

template <typename Super>
bool PKEmitter<Super>::_property_can_revert(const StringName &p_name) const {
	return _is_effect_valid() && get_attribute_desc(p_name).is_valid();
}

template <typename Super>
bool PKEmitter<Super>::_property_get_revert(const StringName &p_name, Variant &r_property) const {
	const Ref<PKAttributeDesc> desc = get_attribute_desc(p_name);
	if (desc.is_null()) {
		return false;
	}
	r_property = PKAttributeUtils::attribute_to_variant(desc->default_value_as_attrib(), EBaseTypeID(desc->get_type()), EDataSemantic(desc->get_semantic()));
	return true;
}

template <typename Super>
bool PKEmitter<Super>::_is_attribute_default(uint32_t p_id) const {
	const Ref<PKAttributeDesc> desc = get_attribute_desc(p_id);
	if (desc.is_null() || attribute_data.size() < (p_id + 1) * sizeof(SAttributesContainer_SAttrib)) {
		return true;
	}
	const EBaseTypeID type = EBaseTypeID(desc->get_type());
	return PKAttributeUtils::attribs_match(attribute_raw_data()[p_id], desc->default_value_as_attrib(), type, CBaseTypeTraits::Traits(type).VectorDimension);
}

template <typename Super>
bool PKEmitter<Super>::_set_attribute_compatible(uint32_t p_id, const Variant &p_value) {
	CHECK_EFFECT_VALID(false);
	const CParticleAttributeDeclaration *decl = effect->get_effect()->GetAttributeDecl(p_id);
	const Ref<PKAttributeDesc> desc = get_attribute_desc(p_id);
	ERR_FAIL_COND_V(decl == nullptr || desc.is_null(), false);

	const EBaseTypeID type = EBaseTypeID(desc->get_type());
	const EDataSemantic semantic = EDataSemantic(desc->get_semantic());
	SAttributesContainer_SAttrib data = attribute_raw_data()[p_id];

	// Type may have changed since the scene was saved: convert like resolve_attribute_change()
	if (!PKAttributeUtils::variant_to_attribute(p_value, type, semantic, data)) {
		WARN_PRINT(vformat("Ignoring value %s for attribute \"%s\": incompatible with its type %s.", p_value, desc->get_name(), CBaseTypeTraits::Traits(type).Name));
		return true;
	}

	decl->ClampToRangeIFN(data);
	return set_attribute(p_id, data);
}

template <typename Super>
StringName PKEmitter<Super>::_default_sampler_class(const CParticleAttributeSamplerDeclaration *p_decl) {
	switch (p_decl->ExportedType()) {
		case SParticleDeclaration::SSampler::Sampler_Geometry:
			return PKAttributeSamplerShape::get_class_static();
		case SParticleDeclaration::SSampler::Sampler_Audio:
			return PKAttributeSamplerAudio::get_class_static();
		case SParticleDeclaration::SSampler::Sampler_Image:
			return PKAttributeSamplerImage::get_class_static();
		case SParticleDeclaration::SSampler::Sampler_Curve:
			return PKAttributeSamplerCurve::get_class_static();
		default:
			return {};
	}
}

template <typename Super>
bool PKEmitter<Super>::_set_attribute_sampler_compatible(uint32_t p_id, const Ref<PKAttributeSampler> &p_sampler) {
	CHECK_EFFECT_VALID(false);
	const CParticleAttributeSamplerDeclaration *decl = effect->get_effect()->GetAttributeSamplerDecl(p_id);
	ERR_FAIL_NULL_V(decl, false);
	if (p_sampler.is_valid()) {
		const StringName expected_class = _default_sampler_class(decl);
		if (!p_sampler->is_class(expected_class)) {
			// Sampler type changed since the scene was saved: keep the default one
			WARN_PRINT(vformat("Ignoring %s for attribute sampler \"%s\": expected a %s.", p_sampler->get_class(), to_gd(decl->ExportedName()), expected_class));
			return true;
		}
		p_sampler->_update_from_descriptor(decl->AttribSamplerDefaultValue().Get());
	}
	return set_attribute_sampler(p_id, p_sampler);
}

template <typename Super>
bool PKEmitter<Super>::_get(const StringName &p_name, Variant &r_property) const {
	if (p_name == _unresolved_values_property()) {
		r_property = unresolved_values.duplicate();
		return true;
	}
	if (unresolved_values.has(String(p_name))) {
		r_property = unresolved_values[String(p_name)];
		return true;
	}
	if (!_is_effect_valid()) {
		if (!_has_last_known_attributes()) {
			return false;
		}
		const Ref<PKAttributeDesc> desc = get_attribute_desc(p_name);
		if (desc.is_valid()) {
			const int index = desc->get_index();
			if (attribute_data.size() < (index + 1) * sizeof(SAttributesContainer_SAttrib)) {
				return false;
			}
			r_property = PKAttributeUtils::attribute_to_variant(attribute_raw_data()[index], EBaseTypeID(desc->get_type()), EDataSemantic(desc->get_semantic()));
			return true;
		}
		const Ref<PKAttributeSamplerDesc> sampler_desc = get_attribute_sampler_desc(p_name);
		if (sampler_desc.is_valid() && sampler_desc->get_index() < attribute_samplers.size()) {
			r_property = attribute_samplers[sampler_desc->get_index()];
			return r_property.get_type() != Variant::NIL;
		}
		return false;
	}
	if (get_attribute_desc(p_name) != nullptr) {
		r_property = get_attribute_variant(p_name);
		return r_property.get_type() != Variant::NIL;
	}
	if (get_attribute_sampler_desc(p_name) != nullptr) {
		const Ref<PKAttributeSampler> sampler = get_attribute_sampler(p_name);
		r_property = sampler;
		const Variant::Type type = r_property.get_type();
		return type != Variant::NIL;
	}
	return false;
}

template <typename Super>
int PKEmitter<Super>::_convert_notification(int p_what) {
	const StringName &class_static = get_class_static();
	if (std::is_base_of_v<Node3D, Super>) {
		switch (p_what) {
			case Node3D::NOTIFICATION_ENTER_WORLD:
				return PKNOTIFICATION_ENTER_WORLD;
			case Node3D::NOTIFICATION_VISIBILITY_CHANGED:
				return PKNOTIFICATION_VISIBILITY_CHANGED;
			default:
				return p_what;
		}
	}
	if (std::is_base_of_v<CanvasItem, Super>) {
		switch (p_what) {
			case CanvasItem::NOTIFICATION_ENTER_CANVAS:
				return PKNOTIFICATION_ENTER_WORLD;
			case CanvasItem::NOTIFICATION_VISIBILITY_CHANGED:
				return PKNOTIFICATION_VISIBILITY_CHANGED;
			default:
				return p_what;
		}
	}
	ERR_FAIL_V_MSG(p_what, vformat("Emitter class %s does not descend from Node3D or CanvasItem", class_static));
}

template <typename Super>
void PKEmitter<Super>::_effect_changed() {
	ERR_FAIL_COND(effect.is_null());

	if (effect_instance != nullptr) {
		kill_effect();
	}

	if (effect->get_effect() == nullptr) {
		// Attributes become read-only last known values
		notify_property_list_changed();
		update_configuration_warnings();
		return;
	}

	effect_instance = effect->create_instance(_get_pk_scene());
	ERR_FAIL_NULL(effect_instance);

	if (effect.is_null() || loaded_effect_path != effect->get_load_path()) {
		loaded_effect_path = effect->get_load_path();
		_set_default_attribute_info();
	} else {
		resolve_effect_change();
	}
	_apply_unresolved_values();
	notify_property_list_changed();
	update_configuration_warnings();

	set_effect_is_playing(is_playing);

	emit_signal("effect_changed");
}

template <typename Super>
void PKEmitter<Super>::_migrate_attribute_list(const Ref<PKAttributeList> &p_attribute_list) {
	if (p_attribute_list.is_null()) {
		return;
	}
	const Ref<PKEffect> list_effect = p_attribute_list->get_effect();
	loaded_effect_path = list_effect.is_valid() ? list_effect->get_load_path() : String();

	set_attribute_descs(p_attribute_list->get_attribute_descs().duplicate());
	set_attribute_data(p_attribute_list->get_attribute_data().duplicate());
	set_attribute_sampler_descs(p_attribute_list->get_attribute_sampler_descs().duplicate());
	set_attribute_samplers(p_attribute_list->get_attribute_samplers());

	if (effect.is_valid() && effect->get_effect() != nullptr) {
		_effect_changed();
	}
}

template <typename Super>
void PKEmitter<Super>::_ready_samplers() {
	if (attribute_samplers.is_empty()) {
		return;
	}
	for (const Ref<PKAttributeSampler> &sampler : attribute_samplers) {
		if (sampler.is_valid()) {
			sampler->_ready();
		}
	}
}

template <typename Super>
void PKEmitter<Super>::_attribute_sampler_changed(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	set_attribute_sampler(p_id, p_sampler);
	update_configuration_warnings();
}

template <typename Super>
void PKEmitter<Super>::_set_default_attribute_info() {
	if (!PKGD_VERIFY(effect.is_valid() && effect->get_effect() != nullptr)) {
		return;
	}

	// Attributes
	attribute_descs = TypedArray<PKAttributeDesc>();
	for (int i = 0; i < effect->get_effect()->GetAttributeCount(); i++) {
		attribute_descs.append(PKAttributeDesc::from_declaration(effect->get_effect()->GetAttributeDecl(i), i));
	}

	const SAttributesContainer *default_attributes = *(effect->get_effect()->AttributeFlatList()->DefaultAttributes());
	ERR_FAIL_NULL(default_attributes);

	const int byte_count = default_attributes->Attributes().CoveredBytes();
	attribute_data.resize(byte_count);
	memcpy(attribute_data.ptrw(), default_attributes->Attributes().Data(), byte_count);

	// Attribute Samplers
	for (int i = 0; i < attribute_samplers.size(); i++) {
		_disconnect_attribute_sampler(i, attribute_samplers[i]);
	}
	attribute_sampler_descs = TypedArray<PKAttributeSamplerDesc>();
	attribute_sampler_descs.resize(effect->get_effect()->GetAttributeSamplerCount());
	attribute_samplers = TypedArray<PKAttributeSampler>();
	attribute_samplers.resize(attribute_sampler_descs.size());
	for (int i = 0; i < attribute_sampler_descs.size(); i++) {
		const CParticleAttributeSamplerDeclaration *decl = effect->get_effect()->GetAttributeSamplerDecl(i);
		attribute_sampler_descs[i] = PKAttributeSamplerDesc::from_declaration(decl, i);
		set_attribute_sampler_raw(i, create_default_sampler(decl));
	}
}

template <typename Super>
bool PKEmitter<Super>::_check_effect_valid() const {
	ERR_FAIL_NULL_V(effect, false);
	if (effect->get_effect() == nullptr) { // Can happen when reimporting, no err_fail
		return false;
	}

	return true;
}

template <typename Super>
bool PKEmitter<Super>::_is_effect_valid() const {
	return effect.is_valid() && effect->get_effect() != nullptr;
}

template <typename Super>
bool PKEmitter<Super>::_check_instance_valid() const {
	return effect_instance != nullptr && effect_instance->Alive();
}

template <typename Super>
String PKEmitter<Super>::_get_sampler_configuration_warnings(int p_sampler_id) const {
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

template <typename Super>
void PKEmitter<Super>::_connect_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	if (p_sampler.is_null()) {
		return;
	}
	const Callable on_change = callable_mp(this, &PKEmitter<Super>::_attribute_sampler_changed).bind(p_sampler).bind(p_id);
	if (!p_sampler->is_connected("changed", on_change)) {
		p_sampler->connect("changed", on_change);
	}
}

template <typename Super>
void PKEmitter<Super>::_disconnect_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler) {
	if (p_sampler.is_null()) {
		return;
	}
	const Callable on_change = callable_mp(this, &PKEmitter<Super>::_attribute_sampler_changed).bind(p_sampler).bind(p_id);
	if (p_sampler->is_connected("changed", on_change)) {
		p_sampler->disconnect("changed", on_change);
	}
}

template <typename Super>
void PKEmitter<Super>::_reset_transforms() {
	_update_transforms();
	effect_prev_transform = effect_transform;
	effect_prev_velocity = effect_velocity;
}

template class PKEmitter<Node3D>;
template class PKEmitter<Node2D>;
template class PKEmitter<Control>;

} // namespace godot

VARIANT_ENUM_CAST(PKEmitter3D::TransformMode);
VARIANT_ENUM_CAST(PKEmitter2D::TransformMode);
VARIANT_ENUM_CAST(PKEmitterControl::TransformMode);
