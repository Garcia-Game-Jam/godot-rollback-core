#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string_name.hpp>

#include <cstdint>
#include <vector>

namespace godot {

// Native sparse state packing and unpacking.
// Same bytes as the GDScript, byte for byte: a field-count byte, a bitmask of non-zero
// fields, then each set field's value (zigzag varint ints, double floats, float32
// vectors and colours, u16-length UTF-8 strings). setup() takes the caller's field
// table ([node, property, Variant.Type] per field), so both sides always agree on it.
//
// Memory: holds ObjectIDs, StringNames and a reused scratch buffer, never an Object
// pointer; setup() refuses a freed node and pack/unpack skip one freed since. clear()
// empties it.
class PackedStateCodec : public RefCounted {
	GDCLASS(PackedStateCodec, RefCounted)

	struct Field {
		uint64_t object_id = 0;
		StringName property;
		int type = 0;
	};

	std::vector<Field> fields;
	std::vector<uint8_t> scratch;
	// Held by every public method (ReentryGuard): a getter or setter called from pack() or
	// unpack() runs GDScript, which must not resize `fields` or `scratch` under the loop.
	bool busy = false;

protected:
	static void _bind_methods();

public:
	void setup(const Array &p_fields);
	void clear();
	int field_count() const;
	PackedByteArray pack();
	bool unpack(const PackedByteArray &p_data);
};

} // namespace godot
