#include "core/language.h"

#include <algorithm>
#include <map>
#include <mutex>

#include "core/config.h"

namespace anycockpit {

namespace {
std::mutex g_mutex;
std::filesystem::path g_folder;
std::string g_system;
std::vector<Language> g_languages{{"en", "English"}};
std::map<std::string, std::string> g_texts;
}  // namespace

void init_languages(const std::filesystem::path& folder, const std::string& system) {
    std::vector<Language> found;
    std::error_code ignored;
    for (const auto& e : std::filesystem::directory_iterator(folder, ignored)) {
        if (e.path().extension() != ".json") continue;
        try {
            const nlohmann::json file = read_json(e.path());
            found.push_back({e.path().stem().string(), file.at("name").get<std::string>(), file.value("letters", std::vector<std::string>{})});
        } catch (const std::exception&) {  // a damaged file is not offered
        }
    }
    std::sort(found.begin(), found.end(), [](const Language& a, const Language& b) { return a.name < b.name; });
    found.insert(found.begin(), {"en", "English"});
    const std::lock_guard lock(g_mutex);
    g_folder = folder;
    g_system = system;
    g_languages = std::move(found);
}

std::vector<Language> languages() {
    const std::lock_guard lock(g_mutex);
    return g_languages;
}

void use_language(const std::string& code) {
    const std::lock_guard lock(g_mutex);
    const std::string wanted = code.empty() ? g_system : code;
    g_texts.clear();
    if (std::none_of(g_languages.begin() + 1, g_languages.end(), [&](const Language& l) { return l.code == wanted; })) return;
    try {
        g_texts = read_json(g_folder / (wanted + ".json")).at("texts").get<std::map<std::string, std::string>>();
    } catch (const std::exception&) {
    }
}

std::string tr(const std::string& english) {
    const std::lock_guard lock(g_mutex);
    const auto it = g_texts.find(english);
    return it == g_texts.end() ? english : it->second;
}

std::string fill(std::string text, std::initializer_list<std::string> values) {
    size_t from = 0;
    for (const std::string& v : values) {
        const size_t at = text.find("{}", from);
        if (at == std::string::npos) break;
        text.replace(at, 2, v);
        from = at + v.size();
    }
    return text;
}

std::vector<std::string> characters(const std::string& utf8) {
    std::vector<std::string> all;
    for (const char c : utf8) {
        if (all.empty() || (static_cast<unsigned char>(c) & 0xC0) != 0x80) all.emplace_back();
        all.back() += c;
    }
    return all;
}

}  // namespace anycockpit
