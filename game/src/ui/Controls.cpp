#include "ui/Controls.h"

namespace sandbox::ui {

using redline::Key;
using redline::MouseButton;
namespace in = redline::input;

const std::vector<ActionInfo>& actions()
{
    static const std::vector<ActionInfo> list = {
        {"move_forward", "Move forward / Accelerate", in::key(Key::W), in::kNone, in::padAxis(in::LeftY, false), "On foot and driving"},
        {"move_back", "Move back / Brake, reverse", in::key(Key::S), in::key(Key::Down), in::padAxis(in::LeftY, true), "On foot and driving"},
        {"move_left", "Move left / Steer left", in::key(Key::A), in::key(Key::Left), in::padAxis(in::LeftX, false), "On foot and driving"},
        {"move_right", "Move right / Steer right", in::key(Key::D), in::key(Key::Right), in::padAxis(in::LeftX, true), "On foot and driving"},
        {"sprint", "Sprint", in::key(Key::LeftShift), in::kNone, in::pad(in::PadLS), "On foot and driving"},
        {"walk", "Walk", in::key(Key::LeftAlt), in::kNone, in::kNone, "On foot and driving"},
        {"crouch", "Crouch / sneak (toggle)", in::key(Key::LeftControl), in::kNone, in::pad(in::PadB), "On foot and driving"},
        {"jump", "Jump / Handbrake", in::key(Key::Space), in::kNone, in::pad(in::PadA), "On foot and driving"},
        {"enter", "Enter / exit vehicle (rolling: brakes to a stop, then out; again: jump), take down, hide", in::key(Key::F), in::kNone, in::pad(in::PadY), "On foot and driving"},
        {"horn", "Horn / Greet on foot (with Sprint: antagonize)", in::key(Key::H), in::kNone, in::pad(in::PadLS), "On foot and driving"},
        {"phone", "Phone: take out (Backspace on its home screen puts it away)", in::key(Key::Up), in::kNone, in::pad(in::PadUp), "On foot and driving"},
        {"lights", "Headlights", in::key(Key::L), in::kNone, in::pad(in::PadRight), "On foot and driving"},
        {"aim", "Aim", in::mouse(MouseButton::Right), in::kNone, in::padAxis(in::LeftTrigger, true), "Weapons"},
        {"fire", "Fire / Attack", in::mouse(MouseButton::Left), in::kNone, in::padAxis(in::RightTrigger, true), "Weapons"},
        {"reload", "Reload / Go limp", in::key(Key::R), in::kNone, in::pad(in::PadX), "Weapons"},
        {"wheel", "Weapon wheel (hold)", in::key(Key::Tab), in::kNone, in::pad(in::PadLB), "Weapons"},
        {"emote_wheel", "Emote wheel (hold)", in::mouse(MouseButton::Middle), in::kNone, in::kNone, "On foot and driving"},
        {"prev_weapon", "Previous weapon", in::key(Key::Q), in::kNone, in::pad(in::PadLeft), "Weapons"},
        {"next_weapon", "Next weapon / Interact", in::key(Key::E), in::kNone, in::pad(in::PadRB), "Weapons"},
        {"kick", "Kick / throw (hand to hand; with guard: check a leg kick)", in::key(Key::Z), in::kNone, in::kNone, "Weapons"},
        {"fight_style", "Next fighting style", in::key(Key::Num0), in::kNone, in::kNone, "Weapons"},
        {"holster", "Holster weapon / Feint (fists up)", in::key(Key::X), in::kNone, in::pad(in::PadDown), "Weapons"},
        {"gear_wheel", "Equipment wheel (hold): binoculars, flashlight, masks, tools", in::key(Key::J), in::kNone, in::kNone, "Weapons"},
        {"minimap_3d", "Minimap: flat / 3D buildings", in::key(Key::Comma), in::kNone, in::kNone, "On foot and driving"},
        {"quicksave", "Quicksave (Shift + it twice: load the quicksave)", in::key(Key::F11), in::kNone, in::kNone, "On foot and driving"},
        {"cinematic_cam", "Cinematic camera while driving (hold)", in::key(Key::N), in::kNone, in::kNone, "On foot and driving"},
        {"sense", "Hunter's eye (hold)", in::key(Key::C), in::kNone, in::pad(in::PadRS), "Weapons"},
        {"camera_view", "Camera: first person / behind him", in::key(Key::V), in::kNone, in::kNone, "On foot and driving", kCameraViewAction},
        {"fly", "Fly camera", 92 /* \\ */, in::kNone, in::pad(in::PadBack), "Testing", in::key(Key::V)}, // the game still asks for V (its old key)
        {"prop", "Detonate sticky charges / Drop a prop", in::key(Key::G), in::kNone, in::kNone, "Weapons"},
        {"blast", "Set off a blast", in::key(Key::B), in::kNone, in::kNone, "Testing"},
        {"dummies", "Range dummies", in::key(Key::T), in::kNone, in::kNone, "Testing"},
        {"ammo", "Refill ammo", in::key(Key::Y), in::kNone, in::kNone, "Testing"},
        {"radio", "Car radio: next station (tap) / station wheel (hold)", in::key(Key::U), in::kNone, in::kNone, "On foot and driving"},
        // In vehicles (vehicles/VehicleInput.h). Their own action codes (kVehicleActionBase + n), so
        // the same key can kick on foot and signal in a car. The gamepad's vehicle layout is fixed:
        // D-pad left/right signals (hold left: the vehicle menu), B lights / high beams / duck.
        {"signal_left", "Turn signal left (tap again: off; a quick tap: lane change)", in::key(Key::Z), in::kNone, in::kNone, "In vehicles", kVehicleActionBase + 0},
        {"signal_right", "Turn signal right", in::key(Key::C), in::kNone, in::kNone, "In vehicles", kVehicleActionBase + 1},
        {"hazards", "Hazard lights", 46 /* . */, in::kNone, in::kNone, "In vehicles", kVehicleActionBase + 2},
        {"duck", "Duck behind the wheel (hold)", in::key(Key::LeftControl), in::kNone, in::kNone, "In vehicles", kVehicleActionBase + 3},
        // Testing only: does nothing until the dev menu's VEHICLES > "Boost for cars" is on.
        {"boost", "Boost (dev menu: tap for a burst, hold to keep it going)", in::key(Key::LeftAlt), in::kNone, in::kNone, "In vehicles", kVehicleActionBase + 4},
    };
    return list;
}

std::vector<redline::InputBinding> defaultBindings()
{
    std::vector<redline::InputBinding> out;
    for (const ActionInfo& a : actions()) {
        redline::InputBinding b;
        b.action = a.code >= 0 ? a.code : a.key;
        b.keys[0] = a.key;
        b.keys[1] = a.alt;
        b.pad = a.pad;
        out.push_back(b);
    }
    return out;
}

std::vector<redline::InputBinding> leftHandedBindings()
{
    // Movement on the arrows, everything else on the keys around them and the
    // numpad, so the left hand can stay on the mouse.
    std::vector<redline::InputBinding> out = defaultBindings();
    auto set = [&](const char* id, int key, int alt) {
        for (size_t i = 0; i < actions().size(); ++i)
            if (std::string(actions()[i].id) == id) {
                out[i].keys[0] = key;
                out[i].keys[1] = alt;
            }
    };
    set("move_forward", in::key(Key::Up), in::kNone);
    set("phone", 328 /* Num 8 */, in::kNone);
    set("move_back", in::key(Key::Down), in::kNone);
    set("move_left", in::key(Key::Left), in::kNone);
    set("move_right", in::key(Key::Right), in::kNone);
    set("sprint", in::key(Key::RightShift), in::kNone);
    set("walk", in::key(Key::RightControl), in::kNone);
    set("jump", 320 /* Num 0 */, in::kNone);
    set("enter", in::key(Key::Enter), 335 /* Num Enter */);
    set("reload", 330 /* Num . */, in::kNone);
    set("holster", in::key(Key::End), in::kNone);
    set("prev_weapon", in::key(Key::Delete), in::kNone);
    set("next_weapon", in::key(Key::PageDown), in::kNone);
    set("wheel", in::key(Key::Insert), in::kNone);
    set("horn", in::key(Key::Home), in::kNone);
    set("lights", in::key(Key::PageUp), in::kNone);
    set("sense", 334 /* Num + */, in::kNone);
    return out;
}

bool usedOnFoot(const ActionInfo& a) { return std::string(a.group) != "In vehicles"; }

bool usedInVehicles(const ActionInfo& a)
{
    // Actions that only ever do anything on foot (kick, hunter's eye...).
    static const char* const footOnly[] = {"walk", "crouch", "kick", "fight_style", "sense", "prop", "emote_wheel"};
    for (const char* id : footOnly)
        if (std::string(a.id) == id)
            return false;
    return true;
}

std::string clashes(const std::vector<redline::InputBinding>& bindings, size_t self, int code)
{
    if (code < 0)
        return {};
    std::string out;
    const auto& list = actions();
    for (size_t i = 0; i < bindings.size() && i < list.size(); ++i) {
        if (i == self)
            continue;
        // Keys only clash where both actions are used: Z kicks on foot and signals left in a car.
        if (self < list.size()) {
            const ActionInfo& a = list[self];
            const ActionInfo& b = list[i];
            const bool together = (usedOnFoot(a) && usedOnFoot(b)) || (usedInVehicles(a) && usedInVehicles(b));
            if (!together)
                continue;
        }
        const redline::InputBinding& b = bindings[i];
        if (b.keys[0] == code || b.keys[1] == code || b.pad == code)
            out += (out.empty() ? "" : ", ") + std::string(actions()[i].label);
    }
    return out;
}

} // namespace sandbox::ui
