// What Windows needs to know about the running game.
#pragma once

#include <godot_cpp/classes/object.hpp>

class RiffDesktop : public godot::Object {
    GDCLASS(RiffDesktop, godot::Object)

public:
    // Gives the window the same identity as the Start menu shortcut, so they share one taskbar button,
    // and lets the installer see that the game is open.
    static void identify(int64_t window, const godot::String &name);

    // A claim on a name, which only one game at a time can hold. Windows drops it when that game ends, in any way.
    static bool claim(const godot::String &name);
    static void release(const godot::String &name);

protected:
    static void _bind_methods();
};
