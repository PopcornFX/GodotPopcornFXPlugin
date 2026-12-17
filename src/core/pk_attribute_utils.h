//----------------------------------------------------------------------------
// Copyright Persistant Studios, SARL.
// https://popcornfx.com/popcornfx-community-license/
//----------------------------------------------------------------------------
#pragma once

#include "godot_cpp/classes/node2d.hpp"

#include "core/pk_effect.h"

#include <pk_particles/include/ps_attributes.h>

namespace godot {

struct PKAttributeUtils {
	static Variant::Type pk_type_to_gd_type(EBaseTypeID p_pk_type, EDataSemantic p_semantic, PropertyHint &r_hint_type, String &r_hint);
	static bool check_type_matches(const Variant &p_variant, EBaseTypeID p_type, EDataSemantic p_semantic);

	static Variant attribute_to_variant(const SAttributesContainer_SAttrib &p_data, EBaseTypeID p_type, EDataSemantic p_semantic);
	static bool variant_to_attribute(const Variant &p_value, EBaseTypeID p_type, EDataSemantic p_semantic, SAttributesContainer_SAttrib &r_data);

	static String make_range_hint(const CParticleAttributeDeclaration *p_decl);

	static bool attribs_match(const SAttributesContainer_SAttrib &p_a, const SAttributesContainer_SAttrib &p_b, int p_type, int p_dimension);
};

} // namespace godot
