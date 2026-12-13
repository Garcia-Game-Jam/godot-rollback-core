#include "packed_state_codec.h"

#include "byte_writer.h"
#include "reentry_guard.h"

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <cstring>

using namespace godot;
using byte_writer::put;

namespace {

constexpr int HEADER = 1;

int mask_length(int p_count) {
	return HEADER + ((p_count + 7) >> 3);
}

// Zigzag then LEB128 for signed integers.
void put_zigzag(std::vector<uint8_t> &p_out, int64_t p_value) {
	uint64_t z = (static_cast<uint64_t>(p_value) << 1) ^ static_cast<uint64_t>(p_value >> 63);
	while (true) {
		const uint8_t low = static_cast<uint8_t>(z & 0x7F);
		z >>= 7;
		if (z == 0) {
			p_out.push_back(low);
			return;
		}
		p_out.push_back(low | 0x80);
	}
}

// A cursor over the packed bytes that never reads past the end (a short or corrupt
// state reads as zeros and sets `bad`).
struct Reader {
	const uint8_t *data;
	int64_t size;
	int64_t at;
	bool bad = false;

	bool need(int64_t p_bytes) {
		if (at + p_bytes > size) {
			bad = true;
			return false;
		}
		return true;
	}

	float get_float() {
		float value = 0.0f;
		if (need(4)) {
			std::memcpy(&value, data + at, 4);
			at += 4;
		}
		return value;
	}

	double get_double() {
		double value = 0.0;
		if (need(8)) {
			std::memcpy(&value, data + at, 8);
			at += 8;
		}
		return value;
	}

	int64_t get_zigzag() {
		uint64_t z = 0;
		for (int shift = 0; shift < 64 && need(1); shift += 7) {
			const uint8_t b = data[at++];
			if (shift == 63 && b > 1) {
				break;
			}
			z |= static_cast<uint64_t>(b & 0x7F) << shift;
			if (b < 0x80) {
				return static_cast<int64_t>(z >> 1) ^ -static_cast<int64_t>(z & 1);
			}
		}
		bad = true;
		return 0;
	}

	String get_string() {
		if (!need(2)) {
			return String();
		}
		const int length = data[at] | (data[at + 1] << 8);
		at += 2;
		if (!need(length)) {
			return String();
		}
		const String text = String::utf8(reinterpret_cast<const char *>(data + at), length);
		at += length;
		return text;
	}
};

} // namespace

void PackedStateCodec::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup", "fields"), &PackedStateCodec::setup);
	ClassDB::bind_method(D_METHOD("clear"), &PackedStateCodec::clear);
	ClassDB::bind_method(D_METHOD("field_count"), &PackedStateCodec::field_count);
	ClassDB::bind_method(D_METHOD("pack"), &PackedStateCodec::pack);
	ClassDB::bind_method(D_METHOD("unpack", "data"), &PackedStateCodec::unpack);
}

void PackedStateCodec::setup(const Array &p_fields) {
	const ReentryGuard guard(busy);
	ERR_FAIL_COND_MSG(!guard.entered, "PackedStateCodec: setup() from inside pack() or unpack()");
	fields.clear();
	fields.reserve(p_fields.size());
	for (int64_t i = 0; i < p_fields.size(); i++) {
		// [object, property, Variant.Type] supplied by the caller.
		const Variant item = p_fields[i];
		if (item.get_type() != Variant::ARRAY || Array(item).size() < 3) {
			UtilityFunctions::push_error("PackedStateCodec: field ", i, " is not [node, property, type]; left out");
			continue;
		}
		const Array entry = item;
		// By id, never `Object *node = entry[0]`: a Variant holding a freed object still
		// holds its pointer, and a newer object may live at that address.
		const Object *node = Variant(entry[0]).get_validated_object();
		if (node == nullptr) {
			UtilityFunctions::push_error("PackedStateCodec: field ", i, " has no live node; left out");
			continue;
		}
		Field field;
		field.object_id = node->get_instance_id();
		field.property = entry[1];
		field.type = entry[2];
		fields.push_back(field);
	}
	scratch.reserve(mask_length(static_cast<int>(fields.size())) + fields.size() * 16);
}

void PackedStateCodec::clear() {
	const ReentryGuard guard(busy);
	ERR_FAIL_COND_MSG(!guard.entered, "PackedStateCodec: clear() from inside pack() or unpack()");
	fields.clear();
	scratch.clear();
	scratch.shrink_to_fit();
}

int PackedStateCodec::field_count() const {
	return static_cast<int>(fields.size());
}

PackedByteArray PackedStateCodec::pack() {
	const ReentryGuard guard(busy);
	ERR_FAIL_COND_V_MSG(!guard.entered, PackedByteArray(), "PackedStateCodec: pack() from inside pack() or unpack()");
	const int count = static_cast<int>(fields.size());
	const int mask_len = mask_length(count);
	scratch.assign(mask_len, 0);
	scratch[0] = static_cast<uint8_t>(count & 0xFF);
	for (int i = 0; i < count; i++) {
		const Field &field = fields[i];
		Object *node = ObjectDB::get_instance(field.object_id);
		if (node == nullptr) {
			continue;
		}
		const Variant value = node->get(field.property);
		switch (field.type) {
			case Variant::BOOL:
				if (!static_cast<bool>(value)) {
					continue;
				}
				break;
			case Variant::INT: {
				const int64_t number = value;
				if (number == 0) {
					continue;
				}
				put_zigzag(scratch, number);
			} break;
			case Variant::FLOAT: {
				const double number = value;
				if (number == 0.0) {
					continue;
				}
				put<double>(scratch, number);
			} break;
			case Variant::VECTOR3: {
				const Vector3 v = value;
				if (v == Vector3()) {
					continue;
				}
				put<float>(scratch, v.x);
				put<float>(scratch, v.y);
				put<float>(scratch, v.z);
			} break;
			case Variant::VECTOR2: {
				const Vector2 v = value;
				if (v == Vector2()) {
					continue;
				}
				put<float>(scratch, v.x);
				put<float>(scratch, v.y);
			} break;
			case Variant::COLOR: {
				const Color c = value;
				if (c == Color(0, 0, 0, 0)) {
					continue;
				}
				put<float>(scratch, c.r);
				put<float>(scratch, c.g);
				put<float>(scratch, c.b);
				put<float>(scratch, c.a);
			} break;
			case Variant::STRING:
			case Variant::STRING_NAME: {
				const CharString utf8 = String(value).utf8();
				const int length = static_cast<int>(utf8.length());
				if (length == 0) {
					continue;
				}
				scratch.push_back(static_cast<uint8_t>(length & 0xFF));
				scratch.push_back(static_cast<uint8_t>((length >> 8) & 0xFF));
				const uint8_t *chars = reinterpret_cast<const uint8_t *>(utf8.get_data());
				scratch.insert(scratch.end(), chars, chars + length);
			} break;
			default:
				continue;
		}
		scratch[HEADER + (i >> 3)] |= static_cast<uint8_t>(1 << (i & 7));
	}
	return byte_writer::to_packed(scratch);
}

bool PackedStateCodec::unpack(const PackedByteArray &p_data) {
	const ReentryGuard guard(busy);
	ERR_FAIL_COND_V_MSG(!guard.entered, false, "PackedStateCodec: unpack() from inside pack() or unpack()");
	const int count = static_cast<int>(fields.size());
	const int mask_len = mask_length(count);
	// Never recorded (an empty default): every field zero.
	std::vector<uint8_t> empty;
	const uint8_t *data = p_data.ptr();
	int64_t size = p_data.size();
	if (size == 0) {
		empty.assign(mask_len, 0);
		empty[0] = static_cast<uint8_t>(count & 0xFF);
		data = empty.data();
		size = mask_len;
	}
	if (size < mask_len || data[0] != static_cast<uint8_t>(count & 0xFF)) {
		UtilityFunctions::push_error("PackedStateCodec: state for ", size > 0 ? int64_t(data[0]) : int64_t(0),
				" fields (", size, " bytes) does not match this table of ", count);
		return false;
	}
	Reader reader{ data, size, mask_len };
	for (int i = 0; i < count; i++) {
		const Field &field = fields[i];
		const bool present = (data[HEADER + (i >> 3)] & (1 << (i & 7))) != 0;
		Variant value;
		switch (field.type) {
			case Variant::BOOL:
				value = present;
				break;
			case Variant::INT:
				value = present ? reader.get_zigzag() : int64_t(0);
				break;
			case Variant::FLOAT:
				value = present ? reader.get_double() : 0.0;
				break;
			case Variant::VECTOR3:
				if (present) {
					const float x = reader.get_float();
					const float y = reader.get_float();
					const float z = reader.get_float();
					value = Vector3(x, y, z);
				} else {
					value = Vector3();
				}
				break;
			case Variant::VECTOR2:
				if (present) {
					const float x = reader.get_float();
					const float y = reader.get_float();
					value = Vector2(x, y);
				} else {
					value = Vector2();
				}
				break;
			case Variant::COLOR:
				if (present) {
					const float r = reader.get_float();
					const float g = reader.get_float();
					const float b = reader.get_float();
					const float a = reader.get_float();
					value = Color(r, g, b, a);
				} else {
					value = Color(0, 0, 0, 0);
				}
				break;
			case Variant::STRING:
				value = present ? reader.get_string() : String();
				break;
			case Variant::STRING_NAME:
				value = StringName(present ? reader.get_string() : String());
				break;
			default:
				continue;
		}
		if (reader.bad) {
			UtilityFunctions::push_error("PackedStateCodec: invalid or truncated state; restored up to the field it reached");
			return false;
		}
		Object *node = ObjectDB::get_instance(field.object_id);
		if (node == nullptr) {
			continue;
		}
		if (node->get(field.property) != value) {
			node->set(field.property, value);
		}
	}
	return true;
}
