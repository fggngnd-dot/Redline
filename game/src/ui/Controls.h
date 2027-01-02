#pragma once
// Every game action a player can rebind, with its default keys and gamepad
// button. The game's code asks the window about the action's own key
// (isKeyDown(Key::W) = "move forward"); the window answers from whatever
// the player bound to it (see redline::InputBinding).

#include <redline/Window.h>

#include <string>
#include <vector>

namespace sandbox::ui {

// Actions with no key of their own (vehicle controls) use codes from here up:
// keyboard codes no key has (GLFW's highest is 348), so they never pass through raw.
constexpr int kVehicleActionBase = 400;
// "camera_view" (first person / behind him) has its own code too: V was the fly camera's key before it.
constexpr int kCameraViewAction = kVehicleActionBase + 5;

struct ActionInfo {
    const char* id;    // saved in the settings file
    const char* label; // shown in the menu
    int key, alt, pad; // defaults; `key` is also the code the game asks about (the action itself)
    const char* group; // heading in the menu
    int code = -1;     // the action's own code when it isn't `key` (vehicle controls: kVehicleActionBase + n)
};
// The code the game asks the window about for this action.
inline int actionCode(const ActionInfo& a) { return a.code >= 0 ? a.code : a.key; }

// In menu order.
const std::vector<ActionInfo>& actions();
// The binding for each action (same order as actions()), as shipped.
std::vector<redline::InputBinding> defaultBindings();
// A left-handed keyboard layout: move with the arrow keys / numpad side.
std::vector<redline::InputBinding> leftHandedBindings();
// Where an action does anything (keys only clash where both are used).
bool usedOnFoot(const ActionInfo& a);
bool usedInVehicles(const ActionInfo& a);
// Actions whose index is not `self` that use `code` (for the clash warning).
std::string clashes(const std::vector<redline::InputBinding>& bindings, size_t self, int code);

} // namespace sandbox::ui
