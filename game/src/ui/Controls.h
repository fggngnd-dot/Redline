#pragma once
// Every game action a player can rebind, with its default keys and gamepad
// button. The game's code asks the window about the action's own key
// (isKeyDown(Key::W) = "move forward"); the window answers from whatever
// the player bound to it (see redline::InputBinding).

#include <redline/Window.h>

#include <string>
#include <vector>

namespace sandbox::ui {

struct ActionInfo {
    const char* id;    // saved in the settings file
    const char* label; // shown in the menu
    int key, alt, pad; // defaults; `key` is also the code the game asks about (the action itself)
    const char* group; // heading in the menu
};

// In menu order.
const std::vector<ActionInfo>& actions();
// The binding for each action (same order as actions()), as shipped.
std::vector<redline::InputBinding> defaultBindings();
// A left-handed keyboard layout: move with the arrow keys / numpad side.
std::vector<redline::InputBinding> leftHandedBindings();
// Actions whose index is not `self` that use `code` (for the clash warning).
std::string clashes(const std::vector<redline::InputBinding>& bindings, size_t self, int code);

} // namespace sandbox::ui
