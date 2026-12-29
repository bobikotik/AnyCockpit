// Key names to keyboard scan codes. Scan codes name physical keys, so the current Windows layout does not matter.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace anycockpit {

struct Key {
    unsigned short scan = 0;
    bool extended = false;
    auto operator<=>(const Key&) const = default;
};

// "G", "F5", "LCtrl+Shift+Num1". Names are case-insensitive. Empty optional if any name is unknown.
std::optional<std::vector<Key>> parse_keys(const std::string& chord);
std::string key_name(const Key& key, const std::vector<std::string>& names);  // the one of them that stands for it, or ""

}  // namespace anycockpit
