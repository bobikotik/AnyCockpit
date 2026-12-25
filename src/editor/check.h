// Tools for whoever writes a profile without a headset: AnyCockpit-cli.exe --check and --describe. The texts are in Russian.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "core/config.h"

namespace anycockpit {

struct Finding {
    enum class Kind { Error, Warning, Note } kind;  // an error: it does not load, or something in it cannot work
    std::string text;
};

// `file`: the content of a profile. Checks what can be told without the game: names, targets, places within reach.
std::vector<Finding> check_profile(const nlohmann::json& file, const std::map<std::string, ControlType>& types);

// Markdown: every control with its channels and settings, every target. Made from the code, so that it is never out of date.
std::string describe(const std::map<std::string, ControlType>& types);

}  // namespace anycockpit
