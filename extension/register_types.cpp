#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>

#include "desktop.hpp"
#include "riff_engine.hpp"
#include "riff_sound.hpp"

static void initialize(godot::ModuleInitializationLevel level) {
    if (level != godot::MODULE_INITIALIZATION_LEVEL_SCENE) return;
    GDREGISTER_CLASS(RiffPlayback);
    GDREGISTER_CLASS(RiffSound);
    GDREGISTER_CLASS(RiffEngine);
    GDREGISTER_CLASS(RiffDesktop);
}

static void uninitialize(godot::ModuleInitializationLevel) {}

extern "C" GDExtensionBool GDE_EXPORT riff_engine_init(GDExtensionInterfaceGetProcAddress get_proc_address,
                                                       GDExtensionClassLibraryPtr library,
                                                       GDExtensionInitialization *init) {
    godot::GDExtensionBinding::InitObject obj(get_proc_address, library, init);
    obj.register_initializer(initialize);
    obj.register_terminator(uninitialize);
    obj.set_minimum_library_initialization_level(godot::MODULE_INITIALIZATION_LEVEL_SCENE);
    return obj.init();
}
