#include "schema_writer.h"

#include "byte_writer.h"
#include "reentry_guard.h"

#include <godot_cpp/classes/stream_peer_buffer.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <limits>

using namespace godot;
using byte_writer::put;
using byte_writer::put_bytes;

namespace {

// NetworkSchemas._VaruintSerializer: at most 10 bytes, and the continue test is signed, so
// a negative value is its low 7 bits alone.
void put_varuint(std::vector<uint8_t> &p_out, int64_t p_value) {
	for (int i = 0; i < 10; i++) {
		const bool more = p_value > 0x7F;
		p_out.push_back(static_cast<uint8_t>((p_value & 0x7F) | (more ? 0x80 : 0)));
		p_value >>= 7;
		if (!more) {
			return;
		}
	}
}

void put_cstring(std::vector<uint8_t> &p_out, const String &p_text) {
	const CharString utf8 = p_text.utf8();
	put_bytes(p_out, reinterpret_cast<const uint8_t *>(utf8.get_data()), utf8.length());
	p_out.push_back(0);
}

// Godot's own rounding, through the engine's encode_half.
void put_half(std::vector<uint8_t> &p_out, double p_value) {
	PackedByteArray two;
	two.resize(2);
	two.encode_half(0, p_value);
	put_bytes(p_out, two.ptr(), 2);
}

} // namespace

void SchemaWriter::_bind_methods() {
	ClassDB::bind_method(D_METHOD("encode_body", "properties", "values", "kinds", "serializers", "fallback", "sparse"),
			&SchemaWriter::encode_body);
	ClassDB::bind_method(D_METHOD("write_packets", "tick", "max_size", "ids", "names", "bodies"),
			&SchemaWriter::write_packets);

	BIND_ENUM_CONSTANT(KIND_SCRIPT);
	BIND_ENUM_CONSTANT(KIND_BOOL8);
	BIND_ENUM_CONSTANT(KIND_UINT8);
	BIND_ENUM_CONSTANT(KIND_INT32);
	BIND_ENUM_CONSTANT(KIND_FLOAT16);
	BIND_ENUM_CONSTANT(KIND_FLOAT32);
	BIND_ENUM_CONSTANT(KIND_VEC2F32);
	BIND_ENUM_CONSTANT(KIND_VEC3F16);
	BIND_ENUM_CONSTANT(KIND_VEC3F32);
	BIND_ENUM_CONSTANT(KIND_VARUINT);
	BIND_ENUM_CONSTANT(KIND_VARUINT_PLUS_ONE);
	BIND_ENUM_CONSTANT(KIND_CSTRING);
	BIND_ENUM_CONSTANT(KIND_BYTES);
}

bool SchemaWriter::put_value(int64_t p_kind, const Variant &p_value) {
	switch (p_kind) {
		case KIND_BOOL8:
			state.push_back(p_value.booleanize() ? 1 : 0);
			break;
		case KIND_UINT8:
			state.push_back(static_cast<uint8_t>(static_cast<int64_t>(p_value)));
			break;
		case KIND_INT32:
			put(state, static_cast<int32_t>(static_cast<int64_t>(p_value)));
			break;
		case KIND_FLOAT16:
			put_half(state, static_cast<double>(p_value));
			break;
		case KIND_FLOAT32:
			put(state, static_cast<float>(static_cast<double>(p_value)));
			break;
		case KIND_VEC2F32: {
			const Vector2 v = p_value;
			put(state, static_cast<float>(v.x));
			put(state, static_cast<float>(v.y));
		} break;
		case KIND_VEC3F16: {
			const Vector3 v = p_value;
			put_half(state, v.x);
			put_half(state, v.y);
			put_half(state, v.z);
		} break;
		case KIND_VEC3F32: {
			const Vector3 v = p_value;
			put(state, static_cast<float>(v.x));
			put(state, static_cast<float>(v.y));
			put(state, static_cast<float>(v.z));
		} break;
		case KIND_VARUINT:
			put_varuint(state, static_cast<int64_t>(p_value));
			break;
		case KIND_VARUINT_PLUS_ONE: {
			const int64_t number = p_value;
			// The script's signed wrap has low seven bits zero at this limit.
			put_varuint(state, number == std::numeric_limits<int64_t>::max() ? 0 : number + 1);
		} break;
		case KIND_CSTRING:
			put_cstring(state, p_value.stringify());
			break;
		case KIND_BYTES: {
			const PackedByteArray bytes = p_value;
			put_varuint(state, bytes.size());
			put_bytes(state, bytes.ptr(), bytes.size());
		} break;
		default:
			return false;
	}
	return true;
}

bool SchemaWriter::put_with_serializer(Object *p_serializer, const Variant &p_value) {
	if (p_serializer == nullptr || !p_serializer->has_method("encode")) {
		return false;
	}
	Ref<StreamPeerBuffer> buffer;
	buffer.instantiate();
	p_serializer->call("encode", p_value, buffer);
	const PackedByteArray bytes = buffer->get_data_array();
	put_bytes(state, bytes.ptr(), bytes.size());
	return true;
}

PackedByteArray SchemaWriter::encode_body(const Array &p_properties, const Dictionary &p_values,
		const Dictionary &p_kinds, const Dictionary &p_serializers, const Variant &p_fallback, bool p_sparse) {
	// A KIND_SCRIPT property calls its GDScript serializer, which must not re-enter this writer.
	const ReentryGuard guard(busy);
	ERR_FAIL_COND_V_MSG(!guard.entered, PackedByteArray(), "SchemaWriter: encode_body() re-entered from a serializer");
	const int64_t count = p_properties.size();
	state.clear();
	// 7 property bits a byte, the top bit set while more follow (_VariableBitsetSerializer).
	bits.assign(count == 0 ? 1 : (count + 6) / 7, 0);
	// p_properties is the caller's Array, shared: a serializer may shrink it under this loop,
	// and godot-cpp's index operator returns null past the end.
	for (int64_t i = 0; i < count && i < p_properties.size(); i++) {
		const Variant property = p_properties[i];
		if (p_sparse && !p_values.has(property)) {
			continue;
		}
		const Variant value = p_values.get(property, Variant());
		bits[i / 7] |= static_cast<uint8_t>(1 << (i % 7));
		const int64_t kind = p_kinds.get(property, int64_t(KIND_SCRIPT));
		if (kind == KIND_SCRIPT) {
			// By id (get_validated_object): a freed serializer's Variant still holds its pointer.
			const bool encoded = put_with_serializer(
					p_serializers.get(property, p_fallback).get_validated_object(), value);
			ERR_FAIL_COND_V_MSG(!encoded, PackedByteArray(), "SchemaWriter: a property has no serializer with encode()");
		} else {
			ERR_FAIL_COND_V_MSG(!put_value(kind, value), PackedByteArray(), "SchemaWriter: unknown wire kind");
		}
	}
	for (size_t i = 0; i + 1 < bits.size(); i++) {
		bits[i] |= 0x80;
	}

	std::vector<uint8_t> size;
	put_varuint(size, static_cast<int64_t>(state.size()));
	const size_t bits_size = p_sparse ? bits.size() : 0;
	PackedByteArray out;
	out.resize(static_cast<int64_t>(size.size() + bits_size + state.size()));
	uint8_t *at = out.ptrw();
	std::memcpy(at, size.data(), size.size());
	at += size.size();
	if (bits_size > 0) {
		std::memcpy(at, bits.data(), bits_size);
		at += bits_size;
	}
	if (!state.empty()) {
		std::memcpy(at, state.data(), state.size());
	}
	return out;
}

TypedArray<PackedByteArray> SchemaWriter::write_packets(int64_t p_tick, int64_t p_max_size,
		const PackedInt64Array &p_ids, const PackedStringArray &p_names, const Array &p_bodies) {
	TypedArray<PackedByteArray> packets;
	const ReentryGuard guard(busy);
	ERR_FAIL_COND_V_MSG(!guard.entered, packets, "SchemaWriter: write_packets() re-entered");
	// One name and one body per id: godot-cpp's index operators return null out of range.
	ERR_FAIL_COND_V_MSG(p_names.size() != p_ids.size() || p_bodies.size() != p_ids.size(), packets,
			"SchemaWriter: write_packets() needs one name and one body per id");
	// `state` is the packet being filled (empty: none yet), `bits` the next frame.
	state.clear();
	for (int64_t i = 0; i < p_ids.size(); i++) {
		bits.clear();
		const int64_t id = p_ids[i];
		ERR_FAIL_COND_V_MSG(id == 0, TypedArray<PackedByteArray>(), "SchemaWriter: packet ID zero is reserved");
		if (id > 0) {
			put_varuint(bits, id);
		} else {
			bits.push_back(0);
			put_cstring(bits, p_names[i]);
		}
		const PackedByteArray body = p_bodies[i];
		ERR_FAIL_COND_V_MSG(body.is_empty(), TypedArray<PackedByteArray>(), "SchemaWriter: packet body is empty");
		put_bytes(bits, body.ptr(), body.size());
		// A frame over the limit still goes out, alone, as _PacketBuffer sends it.
		if (!state.empty() && p_max_size > 0
				&& static_cast<int64_t>(state.size() + bits.size()) > p_max_size) {
			packets.push_back(byte_writer::to_packed(state));
			state.clear();
		}
		if (state.empty()) {
			put(state, static_cast<uint32_t>(p_tick));
		}
		put_bytes(state, bits.data(), static_cast<int64_t>(bits.size()));
	}
	if (!state.empty()) {
		packets.push_back(byte_writer::to_packed(state));
	}
	return packets;
}
