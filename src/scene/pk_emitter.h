//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "pk_register_types.h"

#include "core/pk_attribute_list.h"
#include "core/samplers/pk_attribute_sampler.h"
#include "integration/internal/pk_scene.h"
#include "integration/pk_sdk.h"

#include <pk_particles/include/ps_effect.h>

namespace godot {

class PKAttributeList; // Legacy, only used to migrate old scenes
class PKEffect;

#define PK_EMITTER_FORWARD_VIRTUALS(base)                            \
public:                                                              \
	void _ready() override {                                         \
		PKEmitter<base>::_ready();                                   \
	}                                                                \
	void _process(double d) override {                               \
		PKEmitter<base>::_process(d);                                \
	}                                                                \
	void _physics_process(double d) override {                       \
		PKEmitter<base>::_physics_process(d);                        \
	}                                                                \
	PackedStringArray _get_configuration_warnings() const override { \
		return PKEmitter<base>::_get_configuration_warnings();       \
	}                                                                \
                                                                     \
private:

template <typename Super>
class PKEmitter : public Super {
	static_assert(std::is_base_of_v<Node, Super>, "PKEmitter's Super must derive from Node");

public:
	static const StringName &get_class_static() {
		static StringName name;
		if (name.is_empty()) {
			const StringName &super_name = Super::get_class_static();
			if (super_name != StringName("Node3D") && super_name != StringName("Node2D") && super_name != StringName("Control")) {
				ERR_FAIL_V_MSG(name, vformat("PKEmitter was instantiated with unknown super %s", super_name));
			}
			name = "PKEmitter" + super_name.trim_prefix("Node");
		}
		return name;
	}

	enum TransformMode {
		TRANSFORM_DEFAULT,
		TRANSFORM_GLOBAL,
		TRANSFORM_LOCAL,
	};

	virtual void _physics_process(double p_delta) override;
	virtual void _ready() override;

	const PParticleEffectInstance get_effect_instance() const;
	SSpawnTransformsPack get_transform_pack() const;

	void set_effect(const Ref<PKEffect> &p_effect);
	Ref<PKEffect> get_effect() const;

	void set_effect_is_playing(const bool p_is_playing);
	bool get_effect_is_playing() const;
	bool start_effect();
	void kill_effect();

	DEFINE_BASIC_PROPERTY(String, loaded_effect_path)

	void set_attribute_descs(TypedArray<PKAttributeDesc> attribute_descs);
	TypedArray<PKAttributeDesc> get_attribute_descs() const { return attribute_descs; }

	void set_attribute_data(PackedByteArray attribute_data) { this->attribute_data = attribute_data; }
	PackedByteArray get_attribute_data() const { return attribute_data; }

	DEFINE_BASIC_PROPERTY(TypedArray<PKAttributeSamplerDesc>, attribute_sampler_descs)

	TypedArray<PKAttributeSampler> attribute_samplers;

	void set_attribute_samplers(TypedArray<PKAttributeSampler> p_attribute_samplers);
	TypedArray<PKAttributeSampler> get_attribute_samplers() const {
		return attribute_samplers;
	}

	SAttributesContainer_SAttrib *attribute_raw_data();
	const SAttributesContainer_SAttrib *attribute_raw_data() const;

	Ref<PKAttributeDesc> get_attribute_desc(uint32_t p_id) const;
	Ref<PKAttributeSamplerDesc> get_attribute_sampler_desc(uint32_t p_id) const;
	Ref<PKAttributeDesc> get_attribute_desc(const String &p_name) const;
	Ref<PKAttributeSamplerDesc> get_attribute_sampler_desc(const String &p_name) const;

	void resolve_effect_change();
	void resolve_attribute_change(const CParticleAttributeDeclaration *p_decl, Ref<PKAttributeDesc> p_old_desc, SAttributesContainer_SAttrib &r_value) const;
	void reapply_attributes();

	bool get_attribute(const String &p_name, SAttributesContainer_SAttrib &r_value) const;
	bool get_attribute(uint32_t p_id, SAttributesContainer_SAttrib &r_value) const;
	Variant get_attribute_variant(const String &p_name) const;

	bool set_attribute(const String &p_name, const SAttributesContainer_SAttrib &p_value);
	bool set_attribute(uint32_t p_id, const SAttributesContainer_SAttrib &p_value);
	bool set_attribute_variant(const String &p_name, const Variant &p_value);

	Ref<PKAttributeSampler> create_default_sampler(const CParticleAttributeSamplerDeclaration *p_decl);

	const Ref<PKAttributeSampler> get_attribute_sampler(uint32_t p_id) const;
	const Ref<PKAttributeSampler> get_attribute_sampler(const String &p_name) const;
	template <typename S>
	const Ref<S> get_attribute_sampler_or_default(const String &p_name) {
		const CGuid id = effect->get_effect()->GetAttributeSamplerID(p_name.utf8().ptr());
		ERR_FAIL_COND_V(id == CGuid::INVALID, nullptr);
		return get_attribute_sampler_or_default<S>(id);
	}
	template <typename S>
	const Ref<S> get_attribute_sampler_or_default(uint32_t p_id) {
		static_assert(std::is_base_of_v<PKAttributeSampler, S>, "get_attribute_sampler_or_default can only be used with PKAttributeSampler subclasses.");
		ERR_FAIL_COND_V(attribute_samplers.size() <= p_id, nullptr);

		Ref<PKAttributeSampler> sampler = get_attribute_sampler(p_id);
		if (sampler == nullptr) {
			const CResourceDescriptor *resource_desc = all_attribute_sampler_declarations()[p_id]->AttribSamplerDefaultValue().Get();
			sampler = Ref<PKAttributeSampler>(memnew(S(resource_desc)));
			sampler->set_emitter(this);

			set_attribute_sampler(p_id, sampler);
			return sampler;
		}
		ERR_FAIL_COND_V_MSG(!sampler->is_class(S::get_class_static()), nullptr, vformat("Expected type %s for Attribute Sampler %d, got %s", S::get_class_static(), p_id, sampler->get_class()));
		return sampler;
	}
	bool set_attribute_sampler(const String &p_name, Ref<PKAttributeSampler> p_sampler);
	bool set_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler);
	bool set_attribute_sampler_raw(uint32_t p_id, Ref<PKAttributeSampler> p_sampler);

	CParticleAttributeList::_TypeOfAttributeAndSamplerList all_declarations() const;
	TMemoryView<CParticleAttributeDeclaration *const> all_attribute_declarations() const;
	TMemoryView<CParticleAttributeSamplerDeclaration *const> all_attribute_sampler_declarations() const;

	void set_transform_mode(TransformMode p_mode);
	TransformMode get_transform_mode() { return transform_mode; }

	PKEmitter();
	~PKEmitter();
	virtual PackedStringArray _get_configuration_warnings() const override;

protected:
	static void _bind_methods();
	void _notification(int32_t p_what);
	void _get_property_list(List<PropertyInfo> *p_list) const;
	bool _set(const StringName &p_name, const Variant &p_property);
	bool _get(const StringName &p_name, Variant &r_property) const;
	bool _property_can_revert(const StringName &p_name) const;
	bool _property_get_revert(const StringName &p_name, Variant &r_property) const;

	TypedArray<PKAttributeDesc> _get_attribute_descs_bind() const { return attribute_descs.duplicate_deep(); }
	TypedArray<PKAttributeSamplerDesc> _get_attribute_sampler_descs_bind() const { return attribute_sampler_descs.duplicate_deep(); }

	static inline TransformMode default_transform_mode = TRANSFORM_DEFAULT;
	TransformMode transform_mode = TRANSFORM_DEFAULT;
	CFloat4x4 effect_transform;
	CFloat4x4 effect_prev_transform;
	CFloat3 effect_velocity;
	CFloat3 effect_prev_velocity;

	friend class PKManager;

	static const int PKNOTIFICATION_ENTER_WORLD = 96000;
	static const int PKNOTIFICATION_VISIBILITY_CHANGED = 96001;

private:
	Ref<PKEffect> effect;
	PParticleEffectInstance effect_instance;
	bool is_playing = false;
	bool is_disabled = false;
	bool ready = false;

	TypedArray<PKAttributeDesc> attribute_descs;
	PackedByteArray attribute_data;

	// Values loaded without a valid effect, so unmatched to declarations: saved back as-is, applied once the effect is valid.
	Dictionary unresolved_values;
	// Hidden property, undo/redo only (see _get_linked_undo_properties)
	static const StringName &_unresolved_values_property() {
		static const StringName name = "_unresolved_values";
		return name;
	}

	int _convert_notification(int p_what);

	void _effect_changed();
	void _migrate_attribute_list(const Ref<PKAttributeList> &p_attribute_list);
	void _ready_samplers();
	void _set_default_attribute_info();
	bool _is_attribute_default(uint32_t p_id) const;
	bool _has_last_known_attributes() const;
	bool _apply_attribute_value(const StringName &p_name, const Variant &p_value);
	void _apply_unresolved_values();
	PackedStringArray _get_linked_undo_properties(const StringName &p_property, const Variant &p_value) const;
	static bool _is_registered_property(const StringName &p_name);
	bool _set_attribute_compatible(uint32_t p_id, const Variant &p_value);
	bool _set_attribute_sampler_compatible(uint32_t p_id, const Ref<PKAttributeSampler> &p_sampler);
	static StringName _default_sampler_class(const CParticleAttributeSamplerDeclaration *p_decl);
	void _attribute_sampler_changed(uint32_t p_id, Ref<PKAttributeSampler> p_sampler);
	bool _check_effect_valid() const;
	bool _is_effect_valid() const;
	bool _check_instance_valid() const;

	String _get_sampler_configuration_warnings(int p_sampler_id) const;

	PParticleEffectInstance _get_effect_instance() const;
	void _connect_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler);
	void _disconnect_attribute_sampler(uint32_t p_id, Ref<PKAttributeSampler> p_sampler);

	void _reset_transforms();
	virtual void _update_transforms() = 0;
	virtual PKScene *_get_pk_scene() = 0;

	// TEMP: make this templated class compile on unix compilers. Ideally we'll be able to find a better fix later.
	void update_configuration_warnings() { Super::update_configuration_warnings(); }
	template <typename... Args>
	Error emit_signal(const StringName &p_signal, const Args &...p_args) { return Super::template emit_signal<Args...>(p_signal, p_args...); }
	void notify_property_list_changed() { Super::notify_property_list_changed(); }
	bool is_visible() const { return Super::is_visible(); }
	bool is_node_ready() const { return Super::is_node_ready(); }
};

} // namespace godot
