// What Windows needs to know about the running game.
#pragma once

#include <godot_cpp/classes/object.hpp>

class RiffDesktop : public godot::Object {
    GDCLASS(RiffDesktop, godot::Object)

public:
    // Gives the window the same identity as the Start menu shortcut, so they share one taskbar button,
    // and lets the installer see that the game is open.
    static void identify(int64_t window, const godot::String &name);

protected:
    static void _bind_methods();
};
