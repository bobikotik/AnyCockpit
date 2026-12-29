#include "editor/memory.h"

#include <utility>

#include "core/config.h"

namespace anycockpit {

Memory Memory::load(const std::filesystem::path& file) {
    Memory m;
    if (!std::filesystem::exists(file)) return m;
    const nlohmann::json j = read_json(file);
    m.profile = j.value("profile", "");
    m.games = j.value("games", std::map<std::string, std::string>{});
    m.detailed_log = j.value("detailed_log", false);
    m.language = j.value("language", "");
    m.templates = j.value("templates", std::set<std::string>{});
    return m;
}

void Memory::save(const std::filesystem::path& file) const {
    write_file(file, nlohmann::json{{"profile", profile}, {"games", games}, {"detailed_log", detailed_log}, {"language", language}}.dump(2) + "\n");
}

std::vector<std::string> leave_templates(const std::filesystem::path& root, Memory& memory) {
    if (!std::filesystem::exists(root / "user.json") && profile_names(root / "profiles").empty()) memory.profile = kFirstProfile;
    const auto mine = player_profiles(root), bin = mine / kDeleted;
    std::vector<std::string> left;
    for (const std::string& name : std::exchange(memory.templates, {})) {
        const auto copy = mine / utf8_path(name + ".json"), ready = root / "templates" / utf8_path(name + ".json");
        try {
            if (!std::filesystem::exists(copy) || !std::filesystem::exists(ready) || std::filesystem::exists(bin / copy.filename())) continue;
            if (to_text(parse_profile(read_json(copy))) != to_text(parse_profile(read_json(ready)))) continue;  // the player has changed it, or it is of an older version
            std::filesystem::create_directories(bin);
            std::filesystem::rename(copy, bin / copy.filename());
            const auto backup = utf8_path(name + ".json.bak");
            std::error_code none;
            if (!std::filesystem::exists(bin / backup, none)) std::filesystem::rename(mine / backup, bin / backup, none);
        } catch (const std::exception&) {  // then it stays
            continue;
        }
        const std::string now = "template:" + name;
        if (memory.profile == name) memory.profile = now;
        for (auto& [game, profile] : memory.games)
            if (profile == name) profile = now;
        left.push_back(name);
    }
    return left;
}

std::string short_name(const std::string& executable) {
    std::string s = executable;
    for (const char* tail : {".exe", "-Win64-Shipping", "-WinGDK-Shipping"}) {
        const std::string t = tail;
        if (s.size() > t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0) s.erase(s.size() - t.size());
    }
    return s;
}

}  // namespace anycockpit
