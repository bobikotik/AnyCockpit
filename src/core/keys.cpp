#include "core/keys.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace anycockpit {

namespace {

const std::map<std::string, Key>& table() {
    static const std::map<std::string, Key> keys = [] {
        std::map<std::string, Key> t{
            {"esc", {0x01}}, {"minus", {0x0C}}, {"equals", {0x0D}}, {"backspace", {0x0E}}, {"tab", {0x0F}},
            {"lbracket", {0x1A}}, {"rbracket", {0x1B}}, {"enter", {0x1C}}, {"lctrl", {0x1D}}, {"ctrl", {0x1D}},
            {"semicolon", {0x27}}, {"apostrophe", {0x28}}, {"grave", {0x29}}, {"lshift", {0x2A}}, {"shift", {0x2A}},
            {"backslash", {0x2B}}, {"comma", {0x33}}, {"period", {0x34}}, {"slash", {0x35}}, {"rshift", {0x36}},
            {"nummultiply", {0x37}}, {"lalt", {0x38}}, {"alt", {0x38}}, {"space", {0x39}}, {"capslock", {0x3A}},
            {"numlock", {0x45}}, {"scrolllock", {0x46}}, {"num7", {0x47}}, {"num8", {0x48}}, {"num9", {0x49}},
            {"numminus", {0x4A}}, {"num4", {0x4B}}, {"num5", {0x4C}}, {"num6", {0x4D}}, {"numplus", {0x4E}},
            {"num1", {0x4F}}, {"num2", {0x50}}, {"num3", {0x51}}, {"num0", {0x52}}, {"numperiod", {0x53}},
            {"f11", {0x57}}, {"f12", {0x58}},
            {"numenter", {0x1C, true}}, {"rctrl", {0x1D, true}}, {"numdivide", {0x35, true}}, {"ralt", {0x38, true}},
            {"home", {0x47, true}}, {"up", {0x48, true}}, {"pageup", {0x49, true}}, {"left", {0x4B, true}},
            {"right", {0x4D, true}}, {"end", {0x4F, true}}, {"down", {0x50, true}}, {"pagedown", {0x51, true}},
            {"insert", {0x52, true}}, {"delete", {0x53, true}},
            {"mediaplay", {0x22, true}}, {"mediastop", {0x24, true}}, {"medianext", {0x19, true}}, {"mediaprevious", {0x10, true}},
            {"volumemute", {0x20, true}}, {"volumedown", {0x2E, true}}, {"volumeup", {0x30, true}}};
        const auto row = [&](const char* letters, unsigned short first) {
            for (const char* c = letters; *c; ++c) t[std::string(1, *c)] = {static_cast<unsigned short>(first + (c - letters))};
        };
        row("1234567890", 0x02);
        row("qwertyuiop", 0x10);
        row("asdfghjkl", 0x1E);
        row("zxcvbnm", 0x2C);
        for (int i = 1; i <= 10; ++i) t["f" + std::to_string(i)] = {static_cast<unsigned short>(0x3A + i)};
        return t;
    }();
    return keys;
}

}  // namespace

std::optional<std::vector<Key>> parse_keys(const std::string& chord) {
    std::vector<Key> keys;
    size_t start = 0;
    while (true) {
        const size_t plus = chord.find('+', start);
        std::string name = chord.substr(start, plus == std::string::npos ? plus : plus - start);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const auto it = table().find(name);
        if (it == table().end()) return std::nullopt;
        keys.push_back(it->second);
        if (plus == std::string::npos) return keys;
        start = plus + 1;
    }
}

std::string key_name(const Key& key, const std::vector<std::string>& names) {
    for (const std::string& name : names)
        if (const auto keys = parse_keys(name); keys && keys->size() == 1 && keys->front() == key) return name;
    return "";
}

}  // namespace anycockpit
