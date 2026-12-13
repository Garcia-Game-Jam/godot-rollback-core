#include "rollback_core.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

void RollbackCore::_bind_methods() {
	ClassDB::bind_static_method("RollbackCore", D_METHOD("api_version"), &RollbackCore::api_version);
	ClassDB::bind_static_method("RollbackCore", D_METHOD("ping", "value"), &RollbackCore::ping);
	ClassDB::bind_static_method("RollbackCore", D_METHOD("echo", "bytes"), &RollbackCore::echo);
}

int RollbackCore::api_version() {
	return 3;
}

int RollbackCore::ping(int p_value) {
	return p_value;
}

PackedByteArray RollbackCore::echo(const PackedByteArray &p_bytes) {
	return p_bytes;
}
