#include "editor/assign.h"

#include <algorithm>

#include "controls/control.h"
#include "core/language.h"

namespace anycockpit {

const std::vector<std::string> kVJoyAxes{"X", "Y", "Z", "RX", "RY", "RZ", "SL0", "SL1"};
const std::vector<std::string> kXboxAxes{"LX", "LY", "RX", "RY", "LT", "RT"};
const std::vector<std::string> kXboxButtons{"A", "B", "X", "Y", "LB", "RB", "LS", "RS", "START", "BACK", "UP", "DOWN", "LEFT", "RIGHT"};
const std::vector<std::string> kKeyNames{
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
    "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
    "Space", "Enter", "Esc", "Tab", "Backspace", "Up", "Down", "Left", "Right", "Insert", "Delete", "Home", "End", "PageUp", "PageDown",
    "LShift", "LCtrl", "LAlt", "RShift", "RCtrl", "RAlt", "CapsLock",
    "minus", "equals", "lbracket", "rbracket", "backslash", "semicolon", "apostrophe", "comma", "period", "slash", "grave",
    "Num0", "Num1", "Num2", "Num3", "Num4", "Num5", "Num6", "Num7", "Num8", "Num9",
    "NumPlus", "NumMinus", "NumMultiply", "NumDivide", "NumPeriod", "NumEnter",
    "MediaPlay", "MediaStop", "MediaPrevious", "MediaNext", "VolumeMute", "VolumeDown", "VolumeUp"};

namespace {

constexpr int kDevices = 2, kButtons = 128;  // what tools/setup_vjoy.ps1 creates

std::string suffix(const std::string& channel) {
    const size_t dot = channel.find('.');
    return dot == std::string::npos ? channel : channel.substr(dot + 1);
}

// Without the hand that a control for two gives: "wheel.left.lower" -> "lower".
std::string plain(const std::string& channel) {
    const std::string s = suffix(channel);
    const size_t dot = s.rfind('.');
    return dot == std::string::npos ? s : s.substr(dot + 1);
}

// What the channels are called for people, in the order of lists, important axes first; and the vJoy axis they usually have.
struct ChannelInfo { std::string channel, name, axis = {}; };
const std::vector<ChannelInfo> kChannels{
    {"steer", "Steering", "X"},
    {"gas", "Gas", "Y"},
    {"brake", "Brake", "Z"},
    {"clutch", "Clutch", "RZ"},
    {"lean", "Lean", "RX"},
    {"gear_1", "1st gear"},
    {"gear_2", "2nd gear"},
    {"gear_3", "3rd gear"},
    {"gear_4", "4th gear"},
    {"gear_5", "5th gear"},
    {"gear_6", "6th gear"},
    {"gear_7", "7th gear"},
    {"gear_r", "Reverse"},
    {"shift_up", "Shift up"},
    {"shift_down", "Shift down"},
    {"x", "Roll", "X"},
    {"y", "Pitch", "Y"},
    {"twist", "Yaw", "Z"},
    {"rudder", "Rudder", "RZ"},
    {"value", "Lever", "SL0"},
    {"left", "Left lever", "SL0"},
    {"right", "Right lever", "SL1"},
    {"on", "Pulled"},
    {"thrust", "Thrust", "SL0"},
    {"level", "Level", "SL1"},
    {"mini_x", "Thumbstick: sideways", "RX"},
    {"mini_y", "Thumbstick: up", "RY"},
    {"trigger", "Trigger"},
    {"lower", "Button A/X"},
    {"upper", "Button B/Y"},
    {"click", "Stick click"},
    {"hat_up", "Hat up"},
    {"hat_right", "Hat right"},
    {"hat_down", "Hat down"},
    {"hat_left", "Hat left"},
    {"rest_tap", "Tap on the rest"},
    {"rest", "Thumb on the rest"},
    {"next", "Click clockwise"},
    {"previous", "Click back"},
    {"press", "Press"},
    {"btn_", "Key {}"},
    {"pos_", "Mark {}"},
    {"press_", "Press at mark {}"},
    {"enter_", "Arrival at mark {}"},
    {"leave_", "Leaving mark {}"},
    {"up", "Up / on"},
    {"middle", "Middle"},
    {"down", "Down / off"},
    {"flip", "Every flip"},
    {"cover", "Cover open"},
};

// At the end of a name: "pos_10" -> 10; 0 if there is none.
int number_of(const std::string& name) {
    const size_t digits = name.find_last_not_of("0123456789") + 1;
    return digits < name.size() ? std::stoi(name.substr(digits)) : 0;
}

// "pos_3" is "pos_" with a number. The size of the list if it is not there.
size_t row_of(const std::string& name) {
    const auto row = std::find_if(kChannels.begin(), kChannels.end(), [&](const ChannelInfo& c) {
        return c.channel == name || (c.channel.back() == '_' && name.rfind(c.channel, 0) == 0 && number_of(name) > 0 &&
                                     name.find_first_not_of("0123456789", c.channel.size()) == std::string::npos);
    });
    return static_cast<size_t>(row - kChannels.begin());
}

// Of a control for two hands: 0 none, 1 right, 2 left.
int hand_of(const std::string& channel) {
    const std::string s = suffix(channel);
    return s.rfind("right.", 0) == 0 ? 1 : s.rfind("left.", 0) == 0 ? 2 : 0;
}

std::string axis_target(int device, const std::string& axis) { return "vjoy:" + std::to_string(device) + ":axis:" + axis; }

}  // namespace

std::string user_of(const Profile& profile, const std::string& target) {
    for (const Binding& b : profile.bindings)
        if (b.target == target) return b.channel;
    return "";
}

std::string free_button(const Profile& profile, int device) {
    for (int n = 1; n <= kButtons; ++n) {
        const std::string t = "vjoy:" + std::to_string(device) + ":button:" + std::to_string(n);
        if (user_of(profile, t).empty()) return t;
    }
    return "";
}

bool bind_free(Profile& profile, const Channels& channels) {
    bool xbox = false, vjoy = false;
    for (const Binding& b : profile.bindings) {
        xbox = xbox || b.target.rfind("xbox:", 0) == 0;
        vjoy = vjoy || b.target.rfind("vjoy:", 0) == 0;
    }
    if (xbox && !vjoy) return false;

    std::vector<std::string> axes, buttons;
    for (const auto& [name, c] : channels) {
        if (c.kind != ChannelKind::Button) axes.push_back(name);
        else if (const std::string s = plain(name); s != "rest" && s != "flip" && s.rfind("enter_", 0) != 0 && s.rfind("leave_", 0) != 0) buttons.push_back(name);
    }
    // By number: 2 before 10.
    std::stable_sort(buttons.begin(), buttons.end(), [](const std::string& a, const std::string& b) {
        const auto stem = [](const std::string& s) { return s.substr(0, s.find_last_not_of("0123456789") + 1); };
        return std::pair(stem(a), number_of(a)) < std::pair(stem(b), number_of(b));
    });
    // The important axes first, in case they run out.
    std::stable_sort(axes.begin(), axes.end(), [](const auto& a, const auto& b) { return channel_rank(a) < channel_rank(b); });
    const auto free_axes = [&](int device) {
        std::vector<std::string> f;
        for (const std::string& a : kVJoyAxes)
            if (user_of(profile, axis_target(device, a)).empty()) f.push_back(a);
        return f;
    };
    int home = 1;
    while (home < kDevices && free_axes(home).size() < axes.size()) ++home;
    if (free_axes(home).size() < axes.size()) home = 1;
    for (const std::string& channel : axes) {
        for (int i = 0; i < kDevices; ++i) {
            const int device = (home - 1 + i) % kDevices + 1;
            const auto f = free_axes(device);
            if (f.empty()) continue;
            const size_t row = row_of(plain(channel));
            const std::string usual = row < kChannels.size() && hand_of(channel) != 2 ? kChannels[row].axis : "";
            const bool has = std::find(f.begin(), f.end(), usual) != f.end();
            // Up on a small stick is towards the minimum, as on real ones.
            profile.bindings.push_back({channel, axis_target(device, has ? usual : f.front()), plain(channel) == "mini_y"});
            break;
        }
    }
    for (const std::string& channel : buttons)
        for (int device = 1; device <= kDevices; ++device)
            if (const std::string t = free_button(profile, device); !t.empty()) {
                profile.bindings.push_back({channel, t});
                break;
            }
    return true;
}

bool is_unused(const std::string& channel, const nlohmann::json& params) {
    if (channel.find(params.value("ministick", "axis") == "hat" ? ".mini_" : ".hat_") != std::string::npos) return true;
    const Behavior& b = behavior(params.value("behavior", ""));
    return b.unused && b.unused(channel, params);
}

std::string unique_id(const Profile& profile, const std::string& type) {
    const std::string base = type.substr(0, type.find('_'));
    const auto taken = [&](const std::string& id) {
        return std::any_of(profile.controls.begin(), profile.controls.end(), [&](const Placement& p) { return p.id == id; });
    };
    if (!taken(base)) return base;
    int n = 2;
    while (taken(base + std::to_string(n))) ++n;
    return base + std::to_string(n);
}

int channel_rank(const std::string& channel) {
    const std::string name = plain(channel);
    const size_t row = row_of(name);
    const int number = row < kChannels.size() && kChannels[row].channel.back() == '_' ? number_of(name) : 0;
    return hand_of(channel) * 10000 + static_cast<int>(row) * 100 + number;
}

std::string channel_name(const std::string& channel) {
    const std::string name = plain(channel);
    const size_t row = row_of(name);
    const std::string hand = hand_of(channel) == 1 ? tr("R: ") : hand_of(channel) == 2 ? tr("L: ") : "";
    if (row == kChannels.size()) return hand + name;
    return hand + (kChannels[row].channel.back() == '_' ? tr(kChannels[row].name, std::to_string(number_of(name))) : tr(kChannels[row].name));
}

std::string target_name(const std::string& target) {
    const auto after = [&](const char* prefix) -> std::string {
        const std::string p = prefix;
        return target.rfind(p, 0) == 0 ? target.substr(p.size()) : "";
    };
    if (const std::string key = after("key:"); !key.empty()) return tr("Key {}", key);
    const size_t a = target.find(':'), b = a == std::string::npos ? a : target.find(':', a + 1), c = b == std::string::npos ? b : target.find(':', b + 1);
    if (c == std::string::npos) return target;
    const std::string device = target.substr(a + 1, b - a - 1), kind = target.substr(b + 1, c - b - 1), name = target.substr(c + 1);
    const std::string output = target.substr(0, a) == "vjoy" ? "vJoy " + device : target.substr(0, a) == "xbox" ? "Xbox" : target.substr(0, b);
    return tr(kind == "axis" ? "{} axis {}" : "{} button {}", output, name);
}

}  // namespace anycockpit
