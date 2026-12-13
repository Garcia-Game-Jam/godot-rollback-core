#include "register_types.h"

#include "rollback_session.h"

#include <gdextension_interface.h>
#include <godot_cpp/godot.hpp>

using namespace godot;

void initialize_rollback_core(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(RollbackSnapshot);
	GDREGISTER_CLASS(RollbackSession);
}

void uninitialize_rollback_core(ModuleInitializationLevel p_level) {
}

extern "C" {
GDExtensionBool GDE_EXPORT rollback_core_init(
		GDExtensionInterfaceGetProcAddress p_get_proc_address,
		const GDExtensionClassLibraryPtr p_library,
		GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);
	init_obj.register_initializer(initialize_rollback_core);
	init_obj.register_terminator(uninitialize_rollback_core);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_obj.init();
}
}
