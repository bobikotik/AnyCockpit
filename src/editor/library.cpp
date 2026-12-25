#include "editor/library.h"

#include "core/config.h"

namespace anycockpit {

std::string name_of(const std::filesystem::path& file) {
    const auto s = file.stem().u8string();
    return {s.begin(), s.end()};
}

Library::Library(std::filesystem::path folder, Memory remembered, std::filesystem::path memory_file)
    : memory(std::move(remembered)), folder_(std::move(folder)), memory_file_(std::move(memory_file)) {
    refresh();
}

void Library::refresh() {
    made_for_.clear();
    names_ = profile_names(folder_);
    for (const std::string& name : names_) {
        const auto file = this->file(name);
        std::error_code ignored;
        const auto written = std::filesystem::last_write_time(file, ignored);
        const auto [known, added] = known_.try_emplace(name);
        if (added || known->second.written != written) {
            known->second = {written, {}};
            try {
                known->second.games = read_json(file).value("games", std::vector<std::string>{});
            } catch (const std::exception&) {  // a broken file is reported when it is loaded
            }
        }
        for (const std::string& game : known->second.games) made_for_.try_emplace(game, name);
    }
}

std::filesystem::path Library::file(const std::string& name) const { return folder_ / utf8_path(name + ".json"); }

std::filesystem::path Library::new_file(const std::string& name) const {
    if (!std::filesystem::exists(file(name))) return file(name);
    int n = 2;
    while (std::filesystem::exists(file(name + "-" + std::to_string(n)))) ++n;
    return file(name + "-" + std::to_string(n));
}

std::string Library::profile_for(const std::string& game) const {
    if (const auto kept = memory.games.find(game); kept != memory.games.end()) return kept->second;
    const auto made = made_for_.find(game);
    return made == made_for_.end() ? "" : made->second;
}

std::vector<std::string> Library::games_of(const std::string& profile) const {
    std::map<std::string, std::string> all = memory.games;
    all.insert(made_for_.begin(), made_for_.end());  // does not replace the player's choice
    std::vector<std::string> games;
    for (const auto& [game, name] : all)
        if (name == profile) games.push_back(game);
    return games;
}

void Library::keep(const std::string& game, const std::string& profile) {
    if (profile.empty() && !made_for_.count(game)) memory.games.erase(game);
    else memory.games[game] = profile;
}

}  // namespace anycockpit
