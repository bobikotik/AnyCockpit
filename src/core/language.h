// The language of the interface. Texts are written in English in the code; assets/lang/<code>.json translates them, so a
// language can be added without building anything. May be used from any thread.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace anycockpit {

struct Language {
    std::string code, name;
    std::vector<std::string> letters = {};  // rows of keys for typing names, at most 3 of 12; empty: Latin ones do
};

// `system` is the code of the language of Windows. Without this call everything stays English.
void init_languages(const std::filesystem::path& folder, const std::string& system);
std::vector<Language> languages();        // English first
void use_language(const std::string& code);  // "": that of Windows; English if there is no such file or it is damaged

std::string tr(const std::string& english);  // the text itself if it is not translated
// Every "{}" is replaced with the next argument.
std::string fill(std::string text, std::initializer_list<std::string> values);
template <typename... Args> std::string tr(const std::string& english, const std::string& first, const Args&... more) { return fill(tr(english), {first, more...}); }

std::vector<std::string> characters(const std::string& utf8);  // one by one

}  // namespace anycockpit
