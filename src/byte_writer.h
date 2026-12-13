#pragma once

#include <godot_cpp/variant/packed_byte_array.hpp>

#include <cstdint>
#include <cstring>
#include <vector>

// Little-endian writes into a reused byte vector, as StreamPeerBuffer's defaults.
namespace byte_writer {

template <typename T>
inline void put(std::vector<uint8_t> &p_out, T p_value) {
	uint8_t bytes[sizeof(T)];
	std::memcpy(bytes, &p_value, sizeof(T));
	p_out.insert(p_out.end(), bytes, bytes + sizeof(T));
}

inline void put_bytes(std::vector<uint8_t> &p_out, const uint8_t *p_data, int64_t p_size) {
	if (p_size > 0) {
		p_out.insert(p_out.end(), p_data, p_data + p_size);
	}
}

inline godot::PackedByteArray to_packed(const std::vector<uint8_t> &p_bytes) {
	godot::PackedByteArray out;
	out.resize(static_cast<int64_t>(p_bytes.size()));
	if (!p_bytes.empty()) {
		std::memcpy(out.ptrw(), p_bytes.data(), p_bytes.size());
	}
	return out;
}

} // namespace byte_writer
