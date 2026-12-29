// The profiles: those of the player, by games, and the ready ones to start from; which belongs to which game, and the rest that is
// remembered.
//
// A profile is called "name", or "Game/name" if it is in the folder of a game, as the files are in profiles/. A ready one of
// templates/ is called "template:name"; it is only read, saving it makes a profile of the player.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "editor/memory.h"

namespace anycockpit {

std::string name_of(const std::filesystem::path& file);  // without .json, UTF-8

struct Template {
    std::string id, name, kind, about;  // `kind`: see template_kinds(); `about` in English
    int order = 100;  // the lowest first
};
struct TemplateKind { std::string id, name, sign; };  // `name` in English; `sign`: the control that stands for it
const std::vector<TemplateKind>& template_kinds();  // in the order of the menu
std::vector<Template> load_templates(const std::filesystem::path& folder);
constexpr const char* kTemplate = "template:";
inline bool is_template(const std::string& id) { return id.starts_with(kTemplate); }

std::string game_of(const std::string& id);   // "Game/name" -> "Game"; "": none
std::string title_of(const std::string& id);  // "Game/name" -> "name"

// profiles/NAME.json, or if there is none the template of that name.
std::filesystem::path profile_file(const std::filesystem::path& root, const std::string& name);

class Library {
public:
    // The templates are in templates/ beside the folder.
    Library(std::filesystem::path folder, Memory memory, std::filesystem::path memory_file);

    void refresh();  // looks into the folder; only files that have changed are read
    const std::vector<std::string>& names() const { return names_; }  // the player's
    std::vector<std::string> games() const;  // that have a folder
    const std::vector<Template>& templates() const { return templates_; }
    std::filesystem::path file(const std::string& id) const;
    std::string id_of(const std::filesystem::path& file) const;
    std::filesystem::path new_file(const std::string& game, const std::string& name) const;  // with a number if the name is taken
    std::string folder_for(const std::string& executable) const;  // the game whose folder has profiles for it, or a name for a new one

    // All throw if it cannot be done. The former file (.bak) goes along, and so do the games kept for the profile. They return what it is called now.
    std::string rename(const std::string& id, const std::string& name);
    std::string move(const std::string& id, const std::string& game);  // "": to those without a game
    void rename_game(const std::string& from, const std::string& to);
    void remove(const std::string& id);  // into the folder "deleted" beside the profiles

    std::string profile_for(const std::string& executable) const;  // the player's choice, or else the one that names the game; or ""
    std::vector<std::string> games_of(const std::string& profile) const;  // executables
    void keep(const std::string& game, const std::string& profile);  // "": none

    Memory memory;
    void save() const { memory.save(memory_file_); }  // throws

private:
    struct Known { std::filesystem::file_time_type written; std::vector<std::string> games; };
    void bring(const std::string& from, const std::string& to);  // the files and what is remembered
    const std::filesystem::path folder_, memory_file_;
    const std::vector<Template> templates_;
    std::vector<std::string> names_;
    std::map<std::string, Known> known_;  // what was read from the files
    std::map<std::string, std::string> made_for_;  // executable -> profile, from the files themselves
};

}  // namespace anycockpit
