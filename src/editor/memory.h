// What AnyCockpit remembers between runs: the profile used last and the profile of each game, settings of the program. user.json
#pragma once

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace anycockpit {

struct Memory {
    std::string profile;                       // see Library: "name", "Game/name" or "template:name"
    std::map<std::string, std::string> games;  // executable -> profile; "": none, although one is made for it

    bool detailed_log = false;
    std::string language;  // code; "": that of Windows
    std::set<std::string> templates;  // only from versions that copied them to the player's profiles, see leave_templates()

    static Memory load(const std::filesystem::path& file);  // empty if there is none; throws if it is damaged
    void save(const std::filesystem::path& file) const;
};

// The ready profile that a new player sees first. Those who have been here before keep theirs.
constexpr const char* kFirstProfile = "template:festive";

// Chooses the first profile for a new player. For one who has been here before: older versions copied the templates to the player's
// profiles. Copies that are still the same go to the folder of the deleted ones, once. Returns their names.
std::vector<std::string> leave_templates(const std::filesystem::path& root, Memory& memory);

std::string short_name(const std::string& executable);  // "ES2-Win64-Shipping.exe" -> "ES2"

}  // namespace anycockpit
