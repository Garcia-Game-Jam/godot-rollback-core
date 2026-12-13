#include "rollback_session.h"

#include "reentry_guard.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/char_string.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

using namespace godot;

namespace {

constexpr size_t HEADER_BYTES = 16;
constexpr size_t MAX_STORAGE = 64 * 1024 * 1024;

template <typename T>
void write_value(uint8_t *output, T value) {
	std::memcpy(output, &value, sizeof(T));
}

template <typename T>
T read_value(const uint8_t *input) {
	T value;
	std::memcpy(&value, input, sizeof(T));
	return value;
}

size_t field_width(Variant::Type type) {
	switch (type) {
		case Variant::BOOL: return 1;
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::VECTOR2: return 8;
		case Variant::VECTOR3: return 12;
		default: return 0;
	}
}

void write_field(uint8_t *output, const Variant &value) {
	switch (value.get_type()) {
		case Variant::BOOL: *output = static_cast<bool>(value); break;
		case Variant::INT: write_value(output, static_cast<int64_t>(value)); break;
		case Variant::FLOAT: write_value(output, static_cast<double>(value)); break;
		case Variant::VECTOR2: {
			const Vector2 v = value;
			write_value(output, static_cast<float>(v.x));
			write_value(output + 4, static_cast<float>(v.y));
		} break;
		case Variant::VECTOR3: {
			const Vector3 v = value;
			write_value(output, static_cast<float>(v.x));
			write_value(output + 4, static_cast<float>(v.y));
			write_value(output + 8, static_cast<float>(v.z));
		} break;
		default: break;
	}
}

Variant read_field(const uint8_t *bytes, Variant::Type type) {
	switch (type) {
		case Variant::BOOL: return *bytes != 0;
		case Variant::INT: return read_value<int64_t>(bytes);
		case Variant::FLOAT: return read_value<double>(bytes);
		case Variant::VECTOR2: return Vector2(read_value<float>(bytes), read_value<float>(bytes + 4));
		case Variant::VECTOR3:
			return Vector3(read_value<float>(bytes), read_value<float>(bytes + 4), read_value<float>(bytes + 8));
		default: return Variant();
	}
}

void hash_text(uint64_t &hash, const String &text) {
	const CharString bytes = text.utf8();
	for (int64_t i = 0; i < bytes.length(); ++i) {
		hash = (hash ^ static_cast<uint8_t>(bytes[i])) * UINT64_C(1099511628211);
	}
	hash *= UINT64_C(1099511628211); // Separate fields with a zero byte.
}

} // namespace

void RollbackSession::_bind_methods() {
	BIND_CONSTANT(API_VERSION);
	ClassDB::bind_method(D_METHOD("configure", "snapshot_script", "capacity", "transport"),
			&RollbackSession::configure, DEFVAL(Callable()));
	ClassDB::bind_method(D_METHOD("record", "tick", "snapshot"), &RollbackSession::record);
	ClassDB::bind_method(D_METHOD("read", "tick"), &RollbackSession::read);
	ClassDB::bind_method(D_METHOD("send", "tick"), &RollbackSession::send);
	ClassDB::bind_method(D_METHOD("receive", "packet"), &RollbackSession::receive);
}

Error RollbackSession::configure(const Ref<Script> &script, int64_t capacity, const Callable &transport) {
	const ReentryGuard guard(busy);
	if (!guard.entered) {
		return ERR_BUSY;
	}
	if (script.is_null() || !script->can_instantiate() || script->get_base_script().is_valid()
			|| script->get_instance_base_type() != StringName("RollbackSnapshot")
			|| capacity < 1 || capacity > 65536) {
		return ERR_INVALID_PARAMETER;
	}

	const Dictionary constants = script->get_script_constant_map();
	const Variant id = constants.get("SNAPSHOT_ID", Variant());
	if (id.get_type() != Variant::STRING || String(id).is_empty()) {
		return ERR_INVALID_DATA;
	}

	std::vector<Field> layout;
	const Array properties = script->get_script_property_list();
	for (int64_t i = 0; i < properties.size(); ++i) {
		const Dictionary property = properties[i];
		if ((static_cast<int64_t>(property["usage"]) & PROPERTY_USAGE_SCRIPT_VARIABLE) == 0) {
			continue;
		}
		const int64_t type_id = property["type"];
		const auto type = static_cast<Variant::Type>(type_id);
		if (field_width(type) == 0) {
			return ERR_INVALID_DATA;
		}
		layout.push_back({ StringName(property["name"]), type, 0 });
	}
	if (layout.empty()) {
		return ERR_INVALID_DATA;
	}

	std::sort(layout.begin(), layout.end(), [](const Field &a, const Field &b) {
		return String(a.name) < String(b.name);
	});
	uint64_t fingerprint = UINT64_C(14695981039346656037);
	hash_text(fingerprint, "rollback.snapshot.1");
	hash_text(fingerprint, String(id));
	size_t size = HEADER_BYTES;
	for (Field &field : layout) {
		field.offset = size;
		size += field_width(field.type);
		hash_text(fingerprint, String(field.name));
		fingerprint = (fingerprint ^ static_cast<uint64_t>(field.type)) * UINT64_C(1099511628211);
	}
	if (size > MAX_STORAGE / static_cast<size_t>(capacity)) {
		return ERR_OUT_OF_MEMORY;
	}

	snapshot_script = script;
	sender = transport;
	fields = std::move(layout);
	storage.resize(size * static_cast<size_t>(capacity));
	scratch.resize(size);
	ticks.assign(static_cast<size_t>(capacity), -1);
	schema = fingerprint;
	latest = -1;
	return OK;
}

bool RollbackSession::in_window(int64_t tick) const {
	return !ticks.empty() && tick >= 0
			&& (tick > latest || latest - tick < static_cast<int64_t>(ticks.size()));
}

const uint8_t *RollbackSession::find(int64_t tick) const {
	if (!in_window(tick)) {
		return nullptr;
	}
	const size_t slot = static_cast<size_t>(static_cast<uint64_t>(tick) % ticks.size());
	return ticks[slot] == tick ? storage.data() + slot * scratch.size() : nullptr;
}

void RollbackSession::store(int64_t tick, const uint8_t *bytes) {
	const size_t slot = static_cast<size_t>(static_cast<uint64_t>(tick) % ticks.size());
	std::memcpy(storage.data() + slot * scratch.size(), bytes, scratch.size());
	ticks[slot] = tick;
	latest = std::max(latest, tick);
}

Error RollbackSession::record(int64_t tick, const Ref<RollbackSnapshot> &snapshot) {
	const ReentryGuard guard(busy);
	if (!guard.entered) {
		return ERR_BUSY;
	}
	if (!in_window(tick) || snapshot.is_null() || snapshot->get_script() != Variant(snapshot_script)) {
		return ERR_INVALID_PARAMETER;
	}
	uint8_t *bytes = scratch.data();
	write_value(bytes, schema);
	write_value(bytes + 8, static_cast<uint64_t>(tick));
	for (const Field &field : fields) {
		const Variant value = snapshot->get(field.name);
		if (value.get_type() != field.type) {
			return ERR_INVALID_DATA;
		}
		write_field(bytes + field.offset, value);
	}
	store(tick, bytes);
	return OK;
}

Ref<RollbackSnapshot> RollbackSession::read(int64_t tick) {
	const ReentryGuard guard(busy);
	const uint8_t *bytes = guard.entered ? find(tick) : nullptr;
	if (bytes == nullptr) {
		return {};
	}
	Ref<RollbackSnapshot> snapshot;
	snapshot.instantiate();
	snapshot->set_script(snapshot_script);
	if (snapshot->get_script() != Variant(snapshot_script)) {
		return {};
	}
	for (const Field &field : fields) {
		snapshot->set(field.name, read_field(bytes + field.offset, field.type));
	}
	return snapshot;
}

Error RollbackSession::send(int64_t tick) {
	const ReentryGuard guard(busy);
	if (!guard.entered) {
		return ERR_BUSY;
	}
	const uint8_t *bytes = find(tick);
	if (bytes == nullptr) {
		return ERR_DOES_NOT_EXIST;
	}
	if (!sender.is_valid()) {
		return ERR_UNCONFIGURED;
	}
	PackedByteArray packet;
	if (packet.resize(static_cast<int64_t>(scratch.size())) != OK) {
		return ERR_OUT_OF_MEMORY;
	}
	std::memcpy(packet.ptrw(), bytes, scratch.size());
	Callable transport = sender;
	const Variant result = transport.call(packet);
	return result.get_type() == Variant::INT ? static_cast<Error>(static_cast<int64_t>(result)) : OK;
}

Error RollbackSession::receive(const PackedByteArray &packet) {
	const ReentryGuard guard(busy);
	if (!guard.entered) {
		return ERR_BUSY;
	}
	if (ticks.empty() || packet.size() != static_cast<int64_t>(scratch.size())) {
		return ERR_INVALID_DATA;
	}
	const uint8_t *bytes = packet.ptr();
	if (read_value<uint64_t>(bytes) != schema) {
		return ERR_INVALID_DATA;
	}
	const uint64_t wire_tick = read_value<uint64_t>(bytes + 8);
	if (wire_tick > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())
			|| !in_window(static_cast<int64_t>(wire_tick))) {
		return ERR_INVALID_DATA;
	}
	for (const Field &field : fields) {
		if (field.type == Variant::BOOL && bytes[field.offset] > 1) {
			return ERR_INVALID_DATA;
		}
	}
	store(static_cast<int64_t>(wire_tick), bytes);
	return OK;
}
