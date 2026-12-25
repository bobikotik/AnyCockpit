// The folder with the profiles of the player, which of them belongs to which game, and the rest that is remembered.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "editor/memory.h"

namespace anycockpit {

std::string name_of(const std::filesystem::path& file);  // without .json, UTF-8

class Library {
public:
    Library(std::filesystem::path folder, Memory memory, std::filesystem::path memory_file);

    void refresh();  // looks into the folder; only files that have changed are read
    const std::vector<std::string>& names() const { return names_; }
    std::filesystem::path file(const std::string& name) const;
    std::filesystem::path new_file(const std::string& name) const;  // with a number if the name is taken

    // Both throw if it cannot be done. The former file (.bak) goes along, and so do the games kept for the profile.
    void rename(const std::string& from, const std::string& to);
    void remove(const std::string& name);  // into the folder "deleted" beside the profiles

    std::string profile_for(const std::string& game) const;  // the player's choice, or else the one that names the game; or ""
    std::vector<std::string> games_of(const std::string& profile) const;
    void keep(const std::string& game, const std::string& profile);  // "": none

    Memory memory;
    void save() const { memory.save(memory_file_); }  // throws

private:
    struct Known { std::filesystem::file_time_type written; std::vector<std::string> games; };
    const std::filesystem::path folder_, memory_file_;
    std::vector<std::string> names_;
    std::map<std::string, Known> known_;  // what was read from the files
    std::map<std::string, std::string> made_for_;  // executable -> profile, from the files themselves
};

}  // namespace anycockpit
