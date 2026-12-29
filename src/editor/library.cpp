#include "editor/library.h"

#include <algorithm>
#include <stdexcept>

#include "core/config.h"
#include "core/language.h"

namespace anycockpit {

std::string name_of(const std::filesystem::path& file) {
    const auto s = file.stem().u8string();
    return {s.begin(), s.end()};
}

const std::vector<TemplateKind>& template_kinds() {
    static const std::vector<TemplateKind> all{{"aircraft", "Aircraft", "yoke_basic"}, {"space", "Spaceships", "stick_center"}, {"car", "Cars, motorcycles", "wheel_basic"}, {"gamepad", "Xbox gamepad", "stick_basic"}, {"", "Other", "button_round"}};
    return all;
}

std::vector<Template> load_templates(const std::filesystem::path& folder) {
    std::vector<Template> all;
    for (const std::string& name : profile_names(folder)) {
        if (!game_of(name).empty()) continue;  // templates/blank
        Template t{kTemplate + name, name, "", ""};
        try {
            const auto j = read_json(folder / utf8_path(name + ".json"));
            t.name = j.value("name", name), t.kind = j.value("kind", ""), t.about = j.value("about", ""), t.order = j.value("order", t.order);
        } catch (const std::exception&) {  // reported when it is loaded
        }
        const auto& kinds = template_kinds();
        if (std::none_of(kinds.begin(), kinds.end(), [&](const auto& k) { return k.id == t.kind; })) t.kind.clear();
        all.push_back(std::move(t));
    }
    std::stable_sort(all.begin(), all.end(), [](const Template& a, const Template& b) { return a.order < b.order; });
    return all;
}

std::string game_of(const std::string& id) {
    const size_t at = id.find('/');
    return at == std::string::npos ? "" : id.substr(0, at);
}

std::string title_of(const std::string& id) { return is_template(id) ? id.substr(std::string(kTemplate).size()) : id.substr(id.find('/') + 1); }

namespace {
std::string called(const std::string& game, const std::string& name) { return game.empty() ? name : game + "/" + name; }

// Throws for what Windows does not take as the name of a file or a folder.
void check_name(const std::string& to) {
    std::string stem = to.substr(0, to.find('.'));
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return c < 128 ? static_cast<char>(std::toupper(c)) : static_cast<char>(c); });
    const bool port = stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3] >= '0' && stem[3] <= '9';
    if (to.empty() || to.find_first_of("<>:\"/\\|?*") != std::string::npos || to.back() == '.' || to.back() == ' ' || to.front() == ' ' || to.front() == '.' ||
        stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || port)
        throw std::runtime_error(tr("this cannot be the name of a file"));
}
}  // namespace

Library::Library(std::filesystem::path folder, Memory remembered, std::filesystem::path memory_file)
    : memory(std::move(remembered)), folder_(std::move(folder)), memory_file_(std::move(memory_file)), templates_(load_templates(folder_.parent_path() / "templates")) {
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

std::filesystem::path profile_file(const std::filesystem::path& root, const std::string& name) {
    const auto mine = player_profiles(root) / utf8_path(name + ".json"), ready = root / "templates" / utf8_path(title_of(name) + ".json");
    return is_template(name) || (!std::filesystem::exists(mine) && game_of(name).empty() && std::filesystem::exists(ready)) ? ready : mine;
}

std::vector<std::string> Library::games() const {
    std::vector<std::string> all;
    for (const std::string& id : names_)
        if (const std::string game = game_of(id); !game.empty() && (all.empty() || all.back() != game)) all.push_back(game);
    return all;
}

std::filesystem::path Library::file(const std::string& id) const {
    if (is_template(id)) return folder_.parent_path() / "templates" / utf8_path(title_of(id) + ".json");
    return (game_of(id).empty() ? folder_ : folder_ / utf8_path(game_of(id))) / utf8_path(title_of(id) + ".json");
}

std::string Library::id_of(const std::filesystem::path& file) const {
    const auto where = file.parent_path();
    if (where == folder_.parent_path() / "templates") return kTemplate + name_of(file);
    const auto game = where.filename().u8string();
    return where == folder_ ? name_of(file) : std::string(game.begin(), game.end()) + "/" + name_of(file);
}

std::filesystem::path Library::new_file(const std::string& game, const std::string& name) const {
    const std::string id = called(game, name);
    if (!std::filesystem::exists(file(id))) return file(id);
    int n = 2;
    while (std::filesystem::exists(file(id + "-" + std::to_string(n)))) ++n;
    return file(id + "-" + std::to_string(n));
}

std::string Library::folder_for(const std::string& executable) const {
    if (const std::string game = game_of(profile_for(executable)); !game.empty()) return game;
    for (const auto& [name, known] : known_)
        if (!game_of(name).empty() && std::find(names_.begin(), names_.end(), name) != names_.end() && std::find(known.games.begin(), known.games.end(), executable) != known.games.end()) return game_of(name);
    return short_name(executable);
}

void Library::bring(const std::string& from, const std::string& to) {
    const auto backup = [this](const std::string& id) {
        auto path = file(id);
        return path += ".bak";
    };
    std::error_code none;
    std::filesystem::create_directories(file(to).parent_path());
    std::filesystem::rename(file(from), file(to));
    if (!std::filesystem::exists(backup(to), none)) std::filesystem::rename(backup(from), backup(to), none);
    if (!game_of(from).empty()) std::filesystem::remove(file(from).parent_path(), none);  // only if it is empty
    for (auto& [game, name] : memory.games)
        if (name == from) name = to;
    if (memory.profile == from) memory.profile = to;
    refresh();
}

std::string Library::rename(const std::string& id, const std::string& name) {
    check_name(name);
    const std::string to = called(game_of(id), name);
    std::error_code none;
    if (std::filesystem::exists(file(to)) && !std::filesystem::equivalent(file(id), file(to), none)) throw std::runtime_error(tr("there is a profile {} already", name));
    bring(id, to);
    return to;
}

std::string Library::move(const std::string& id, const std::string& game) {
    if (game == game_of(id)) return id;
    if (!game.empty()) check_name(game);
    if (is_deleted(game)) throw std::runtime_error(tr("this cannot be the name of a file"));
    const std::string to = id_of(new_file(game, title_of(id)));
    bring(id, to);
    return to;
}

void Library::rename_game(const std::string& from, const std::string& to) {
    check_name(to);
    const auto was = folder_ / utf8_path(from), now = folder_ / utf8_path(to);
    std::error_code none;
    if (is_deleted(to) || (std::filesystem::exists(now) && !std::filesystem::equivalent(was, now, none))) throw std::runtime_error(tr("there is a game {} already", to));
    std::filesystem::rename(was, now);
    const auto follow = [&](std::string& id) {
        if (game_of(id) == from) id = called(to, title_of(id));
    };
    for (auto& [game, id] : memory.games) follow(id);
    follow(memory.profile);
    refresh();
}

void Library::remove(const std::string& id) {
    const auto bin = folder_ / kDeleted;
    std::filesystem::create_directories(bin);
    const std::string name = title_of(id);
    std::string free = name;
    for (int n = 2; std::filesystem::exists(bin / utf8_path(free + ".json")); ++n) free = name + "-" + std::to_string(n);
    const auto was = file(id);
    std::filesystem::rename(was, bin / utf8_path(free + ".json"));
    std::error_code none;
    std::filesystem::rename(was.parent_path() / utf8_path(name + ".json.bak"), bin / utf8_path(free + ".json.bak"), none);
    if (!game_of(id).empty()) std::filesystem::remove(was.parent_path(), none);
    std::erase_if(memory.games, [&](const auto& kept) { return kept.second == id; });
    refresh();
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
