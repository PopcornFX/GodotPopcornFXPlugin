//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#include "pk_attribute_utils.h"

#include "integration/pk_error_handling.h"
#include "integration/pk_plugin_types.h"

#include <pk_particles/include/ps_attributes.h>

template <typename T>
T get_min_value(T *p_values, int p_size) {
	T min = p_values[0];
	for (int i = 0; i < p_size; i++) {
		min = MIN(min, p_values[i]);
	}
	return min;
}

template <typename T>
T get_max_value(T *p_values, int p_size) {
	T max = p_values[0];
	for (int i = 0; i < p_size; i++) {
		max = MAX(max, p_values[i]);
	}
	return max;
}

// true is stored as 0xFF: read the raw byte to get a 0/1 bool (msvc may optimize `bool != 0` away)
static bool bool_at(const SAttributesContainer_SAttrib &p_data, int p_index) {
	return reinterpret_cast<const uint8_t *>(p_data.m_Data8b)[p_index] != 0;
}

namespace godot {

Variant::Type PKAttributeUtils::pk_type_to_gd_type(EBaseTypeID p_pk_type, EDataSemantic p_semantic, PropertyHint &r_hint_type, String &r_hint) {
	switch (p_pk_type) {
		case BaseType_I32:
			return Variant::INT;
		case BaseType_Int2:
			return Variant::VECTOR2I;
		case BaseType_Int3:
			if (p_semantic == DataSemantic_Color) {
				r_hint_type = PROPERTY_HINT_COLOR_NO_ALPHA;
				return Variant::COLOR;
			}
			return Variant::VECTOR3I;
		case BaseType_Int4:
			if (p_semantic == DataSemantic_Color) {
				r_hint_type = PROPERTY_HINT_COLOR_NO_ALPHA;
				return Variant::COLOR;
			}
			return Variant::VECTOR4I;

		case BaseType_Float:
			return Variant::FLOAT;
		case BaseType_Float2:
			return Variant::VECTOR2;
		case BaseType_Float3:
			if (p_semantic == DataSemantic_Color) {
				r_hint_type = PROPERTY_HINT_COLOR_NO_ALPHA;
				return Variant::COLOR;
			}
			return Variant::VECTOR3;
		case BaseType_Float4:
			if (p_semantic == DataSemantic_Color) {
				return Variant::COLOR;
			}
			return Variant::VECTOR4;

		case BaseType_Bool:
			return Variant::BOOL;
		case BaseType_Bool2:
		case BaseType_Bool3:
		case BaseType_Bool4:
			r_hint = "PKAttributeBool" + String::num_int64(CBaseTypeTraits::Traits(p_pk_type).VectorDimension);
			return Variant::ARRAY;

		default:
			return Variant::NIL;
	}
}

Variant PKAttributeUtils::attribute_to_variant(const SAttributesContainer_SAttrib &p_data, EBaseTypeID p_type, EDataSemantic p_semantic) {
	switch (p_type) {
		case PopcornFX::BaseType_Bool:
			return Variant(bool_at(p_data, 0));
		case PopcornFX::BaseType_Bool2:
			return Array({ Variant(bool_at(p_data, 0)), Variant(bool_at(p_data, 1)) });
		case PopcornFX::BaseType_Bool3:
			return Array({ Variant(bool_at(p_data, 0)), Variant(bool_at(p_data, 1)), Variant(bool_at(p_data, 2)) });
		case PopcornFX::BaseType_Bool4:
			return Array({ Variant(bool_at(p_data, 0)), Variant(bool_at(p_data, 1)), Variant(bool_at(p_data, 2)), Variant(bool_at(p_data, 3)) });

		case PopcornFX::BaseType_I32:
			return p_data.m_Data32i[0];
		case PopcornFX::BaseType_Int2:
			return Vector2i(p_data.m_Data32i[0], p_data.m_Data32i[1]);
		case PopcornFX::BaseType_Int3:
			if (p_semantic == DataSemantic_Color) {
				return Color::from_rgba8(p_data.m_Data32i[0], p_data.m_Data32i[1], p_data.m_Data32i[2]).linear_to_srgb();
			}
			return Vector3i(p_data.m_Data32i[0], p_data.m_Data32i[1], p_data.m_Data32i[2]);
		case PopcornFX::BaseType_Int4:
			if (p_semantic == DataSemantic_Color) {
				return Color::from_rgba8(p_data.m_Data32i[0], p_data.m_Data32i[1], p_data.m_Data32i[2], p_data.m_Data32i[3]).linear_to_srgb();
			}
			return Vector4i(p_data.m_Data32i[0], p_data.m_Data32i[1], p_data.m_Data32i[2], p_data.m_Data32i[3]);

		case PopcornFX::BaseType_Float:
			return p_data.m_Data32f[0];
		case PopcornFX::BaseType_Float2:
			return Vector2(p_data.m_Data32f[0], p_data.m_Data32f[1]);
		case PopcornFX::BaseType_Float3:
			if (p_semantic == DataSemantic_Color) {
				return Color(p_data.m_Data32f[0], p_data.m_Data32f[1], p_data.m_Data32f[2]).linear_to_srgb();
			}
			return Vector3(p_data.m_Data32f[0], p_data.m_Data32f[1], p_data.m_Data32f[2]);
		case PopcornFX::BaseType_Float4:
			if (p_semantic == DataSemantic_Color) {
				return Color(p_data.m_Data32f[0], p_data.m_Data32f[1], p_data.m_Data32f[2], p_data.m_Data32f[3]).linear_to_srgb();
			}
			return Vector4(p_data.m_Data32f[0], p_data.m_Data32f[1], p_data.m_Data32f[2], p_data.m_Data32f[3]);

		default:
			ERR_FAIL_V_MSG(nullptr, vformat("Unsupported attribute type %s", CBaseTypeTraits::Traits(p_type).Name));
	}
}

// Property value components, colors as linear
struct VariantComponents {
	SAttributesContainer_SAttrib data = {};
	EBaseTypeID scalar_type = PopcornFX::BaseType_Bool;
	int count = 0;
	bool is_color = false;

	bool decompose(const Variant &p_value);

private:
	void set(std::initializer_list<bool> p_values) {
		scalar_type = PopcornFX::BaseType_Bool;
		for (const bool value : p_values) {
			data.m_Data8b[count++] = value;
		}
	}
	void set(std::initializer_list<int32_t> p_values) {
		scalar_type = PopcornFX::BaseType_I32;
		for (const int32_t value : p_values) {
			data.m_Data32i[count++] = value;
		}
	}
	void set(std::initializer_list<float> p_values) {
		scalar_type = PopcornFX::BaseType_Float;
		for (const float value : p_values) {
			data.m_Data32f[count++] = value;
		}
	}
};

bool VariantComponents::decompose(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::BOOL:
			set({ bool(p_value) });
			return true;
		case Variant::INT:
			set({ int32_t(p_value) });
			return true;
		case Variant::FLOAT:
			set({ float(p_value) });
			return true;
		case Variant::VECTOR2I: {
			const Vector2i v = p_value;
			set({ v.x, v.y });
			return true;
		}
		case Variant::VECTOR3I: {
			const Vector3i v = p_value;
			set({ v.x, v.y, v.z });
			return true;
		}
		case Variant::VECTOR4I: {
			const Vector4i v = p_value;
			set({ v.x, v.y, v.z, v.w });
			return true;
		}
		case Variant::VECTOR2: {
			const Vector2 v = p_value;
			set({ v.x, v.y });
			return true;
		}
		case Variant::VECTOR3: {
			const Vector3 v = p_value;
			set({ v.x, v.y, v.z });
			return true;
		}
		case Variant::VECTOR4: {
			const Vector4 v = p_value;
			set({ v.x, v.y, v.z, v.w });
			return true;
		}
		case Variant::COLOR: {
			const Color c = Color(p_value).srgb_to_linear();
			is_color = true;
			set({ c.r, c.g, c.b, c.a });
			return true;
		}
		case Variant::ARRAY: { // Bool vectors
			const Array array = p_value;
			if (array.is_empty() || array.size() > 4) {
				return false;
			}
			scalar_type = PopcornFX::BaseType_Bool;
			for (const Variant &elem : array) {
				if (elem.get_type() != Variant::BOOL) {
					return false;
				}
				data.m_Data8b[count] = bool(elem);
				count++;
			}
			return true;
		}
		default:
			return false;
	}
}

bool PKAttributeUtils::variant_to_attribute(const Variant &p_value, EBaseTypeID p_type, EDataSemantic p_semantic, SAttributesContainer_SAttrib &r_data) {
	VariantComponents components;
	if (!components.decompose(p_value)) {
		return false;
	}
	const CBaseTypeTraits &traits = CBaseTypeTraits::Traits(p_type);
	if ((traits.ScalarType == PopcornFX::BaseType_Bool) != (components.scalar_type == PopcornFX::BaseType_Bool)) {
		return false;
	}
	const SAttributesContainer_SAttrib &source = components.data;
	const bool same_scalar_type = traits.ScalarType == components.scalar_type;
	const int count = MIN(traits.VectorDimension, components.count);
	for (int i = 0; i < count; i++) {
		switch (traits.ScalarType) {
			case PopcornFX::BaseType_Bool:
				r_data.m_Data8b[i] = source.m_Data8b[i];
				break;
			case PopcornFX::BaseType_I32:
				if (same_scalar_type) {
					r_data.m_Data32i[i] = source.m_Data32i[i];
				} else if (components.is_color) { // Int colors are stored as 0-255
					r_data.m_Data32i[i] = int32_t(CLAMP(Math::round(source.m_Data32f[i] * 255.0f), 0.0f, 255.0f));
				} else {
					r_data.m_Data32i[i] = int32_t(source.m_Data32f[i]);
				}
				break;
			case PopcornFX::BaseType_Float:
				r_data.m_Data32f[i] = same_scalar_type ? source.m_Data32f[i] : float(source.m_Data32i[i]);
				break;
			default:
				ERR_FAIL_V_MSG(false, vformat("Unsupported attribute type %s", traits.Name));
		}
	}
	return true;
}

bool PKAttributeUtils::check_type_matches(const Variant &p_variant, EBaseTypeID p_type, EDataSemantic p_semantic) {
	VariantComponents components;
	if (!components.decompose(p_variant)) {
		return false;
	}
	const CBaseTypeTraits &traits = CBaseTypeTraits::Traits(p_type);
	if ((traits.ScalarType == PopcornFX::BaseType_Bool) != (components.scalar_type == PopcornFX::BaseType_Bool)) {
		return false;
	}
	if (components.count == int(traits.VectorDimension)) {
		return true;
	}
	// Colors and 3 or 4 component vectors are interchangeable
	return (components.is_color || p_semantic == DataSemantic_Color) && components.count >= 3 && traits.VectorDimension >= 3;
}

String PKAttributeUtils::make_range_hint(const CParticleAttributeDeclaration *p_decl) {
	if (!p_decl->HasMin() && !p_decl->HasMax() && !p_decl->UseSlider()) {
		return "";
	}
	const CBaseTypeTraits &traits = CBaseTypeTraits::Traits(p_decl->GetType());
	double min = 0;
	double max = 0;
	double step = 0;

	if (p_decl->HasMin()) {
		if (traits.IsFp) {
			min = get_min_value(p_decl->GetMinValue().Get<float>(), traits.VectorDimension);
		} else {
			min = get_min_value(p_decl->GetMinValue().Get<PopcornFX::s32>(), traits.VectorDimension);
		}
	} else {
		if (traits.IsFp) {
			min = -1'000'000'000.0; // Due to how Godot's Range clamps values, using min/-inf doesn't work
		} else {
			min = TNumericTraits<PopcornFX::s32>::Min();
		}
	}

	if (p_decl->HasMax()) {
		if (traits.IsFp) {
			max = get_max_value(p_decl->GetMaxValue().Get<float>(), traits.VectorDimension);
		} else {
			max = get_max_value(p_decl->GetMaxValue().Get<PopcornFX::s32>(), traits.VectorDimension);
		}
	} else {
		if (traits.IsFp) {
			max = 1'000'000'000.0; // Due to how Godot's Range clamps values, using min/-inf doesn't work
		} else {
			max = TNumericTraits<PopcornFX::s32>::Max();
		}
	}

	double minimum_step = 0.01;
	if (!traits.IsFp) {
		minimum_step = 1;
	}

	if (p_decl->HasMin() && p_decl->HasMax()) {
		step = MAX((max - min) / 1000, minimum_step);
	} else {
		step = MAX(0.1, minimum_step);
	}

	String hint = vformat("%.2f,%.2f,%.2f", min, max, step);
	if (p_decl->UseSlider()) {
		hint = hint + ",prefer_slider";
		if (!p_decl->HasMin() || !p_decl->HasMax()) {
			hint = hint + ",exp";
		}
	} else if (traits.IsFp && (!p_decl->HasMin() || !p_decl->HasMax())) {
		hint = hint + ",hide_control"; // Godot defaults to sliders for floats, force no slider when unbounded.
	}

	return hint;
}

bool PKAttributeUtils::attribs_match(const SAttributesContainer_SAttrib &p_a, const SAttributesContainer_SAttrib &p_b, int p_type, int p_dimension) {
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

} // namespace godot
