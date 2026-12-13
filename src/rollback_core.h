#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

namespace godot {

// Phase 0 of docs/plans/cpp-rollback-core.md: proves the extension loads and prices an
// empty call from GDScript. The work is in PackedStateCodec and
// SchemaWriter. Memory rules: never own a Godot object (keep ObjectIDs and bytes),
// no raw new/delete, and clear() on session reset.
class RollbackCore : public RefCounted {
	GDCLASS(RollbackCore, RefCounted)

protected:
	static void _bind_methods();

public:
	// Bumped when the native API changes, so GDScript can refuse a stale binary.
	static int api_version();
	// Does nothing: a native call's fixed cost, for benches.
	static int ping(int p_value);
	// Returns its argument: the cost of passing bytes across the boundary.
	static PackedByteArray echo(const PackedByteArray &p_bytes);
};

} // namespace godot
