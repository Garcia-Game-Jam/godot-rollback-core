#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <cstdint>
#include <vector>

namespace godot {

class RollbackSnapshot : public RefCounted {
	GDCLASS(RollbackSnapshot, RefCounted)

protected:
	static void _bind_methods() {}
};

class RollbackSession : public RefCounted {
	GDCLASS(RollbackSession, RefCounted)

	struct Field {
		StringName name;
		Variant::Type type;
		size_t offset;
	};
	Ref<Script> snapshot_script;
	Callable sender;
	std::vector<Field> fields;
	std::vector<uint8_t> storage;
	std::vector<uint8_t> scratch;
	std::vector<int64_t> ticks;
	uint8_t stream_id = 0;
	int64_t latest = -1;
	bool busy = false;

	bool in_window(int64_t tick) const;
	const uint8_t *find(int64_t tick) const;
	void store(int64_t tick, const uint8_t *bytes);

protected:
	static void _bind_methods();

public:
	static String api_version();
	Error configure(const Ref<Script> &script, int64_t capacity, const Callable &transport, int64_t id);
	Error record(int64_t tick, const Ref<RollbackSnapshot> &snapshot);
	Ref<RollbackSnapshot> read(int64_t tick);
	Error send(int64_t tick);
	Error receive(const PackedByteArray &packet);
};

} // namespace godot
