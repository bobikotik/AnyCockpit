// What AnyCockpit remembers between runs: the profile used last and the profile of each game, settings of the program. user.json
#pragma once

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace anycockpit {

struct Memory {
    std::string profile;                       // file name without .json
    std::map<std::string, std::string> games;  // executable -> profile; "": none, although one is made for it

    bool detailed_log = false;
    std::string language;  // code; "": that of Windows
    std::set<std::string> templates;  // that the player has been given once; one that was deleted does not come back

    static Memory load(const std::filesystem::path& file);  // empty if there is none; throws if it is damaged
    void save(const std::filesystem::path& file) const;
};

// The ready profile that a new player sees first. Those who have been here before keep theirs.
constexpr const char* kFirstProfile = "festive";

// Copies profiles that came with a new version from templates/ to the player's, and chooses the first one for a new player.
// Returns what was copied.
std::vector<std::string> add_new_templates(const std::filesystem::path& root, Memory& memory);

std::string short_name(const std::string& executable);  // "ES2-Win64-Shipping.exe" -> "ES2"

}  // namespace anycockpit
