#include "editor/memory.h"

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
    write_file(file, nlohmann::json{{"profile", profile}, {"games", games}, {"detailed_log", detailed_log}, {"language", language}, {"templates", templates}}.dump(2) + "\n");
}

std::vector<std::string> add_new_templates(const std::filesystem::path& root, Memory& memory) {
    const bool new_player = !std::filesystem::exists(root / "user.json") && profile_names(root / "profiles").empty();
    const auto mine = player_profiles(root), templates = root / "templates";
    std::vector<std::string> added;
    if (!std::filesystem::exists(templates)) return added;
    for (const auto& e : std::filesystem::directory_iterator(templates)) {
        if (e.path().extension() != ".json") continue;
        const auto text = e.path().stem().u8string();
        const std::string name(text.begin(), text.end());
        if (!memory.templates.insert(name).second || std::filesystem::exists(mine / e.path().filename())) continue;
        std::filesystem::copy_file(e.path(), mine / e.path().filename());
        added.push_back(name);
    }
    if (new_player && std::filesystem::exists(mine / (std::string(kFirstProfile) + ".json"))) memory.profile = kFirstProfile;
    return added;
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
