#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_int64_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <cstdint>
#include <vector>

namespace godot {

// netfox's state encoding in native code: the
// dense and sparse snapshot serializers' _encode_body, and write_bodies_for's packets.
// Same bytes as the GDScript, byte for byte. A property whose wire type has no Kind here
// is encoded by its own GDScript serializer, called from here.
//
// Memory: holds only reused scratch bytes. Every Object it touches is an argument, taken
// as a Variant and looked up by id, so a freed one reads as missing.
class SchemaWriter : public RefCounted {
	GDCLASS(SchemaWriter, RefCounted)

	std::vector<uint8_t> state;
	std::vector<uint8_t> bits;
	// See ReentryGuard: a GDScript serializer runs inside encode_body().
	bool busy = false;

	bool put_value(int64_t p_kind, const Variant &p_value);
	bool put_with_serializer(Object *p_serializer, const Variant &p_value);

protected:
	static void _bind_methods();

public:
	// Must match _NetworkSchema.Kind in addons/netfox/schemas/network-schema.gd.
	enum Kind {
		KIND_SCRIPT = 0,
		KIND_BOOL8,
		KIND_UINT8,
		KIND_INT32,
		KIND_FLOAT16,
		KIND_FLOAT32,
		KIND_VEC2F32,
		KIND_VEC3F16,
		KIND_VEC3F32,
		KIND_VARUINT,
		KIND_VARUINT_PLUS_ONE,
		KIND_CSTRING,
		KIND_BYTES,
	};

	// One subject's frame after its identifier. p_properties is its property list in wire
	// order, p_values its snapshot values, p_kinds and p_serializers its wire types.
	// Sparse writes the changed-property bits and skips properties with no value.
	PackedByteArray encode_body(const Array &p_properties, const Dictionary &p_values, const Dictionary &p_kinds,
			const Dictionary &p_serializers, const Variant &p_fallback, bool p_sparse);
	// _PacketBuffer over one peer's frames: a positive ID is written as a number,
	// below zero as the subject's full name.
	TypedArray<PackedByteArray> write_packets(int64_t p_tick, int64_t p_max_size, const PackedInt64Array &p_ids,
			const PackedStringArray &p_names, const Array &p_bodies);
};

} // namespace godot

VARIANT_ENUM_CAST(godot::SchemaWriter::Kind);
