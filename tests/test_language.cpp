#include <doctest.h>

#include <fstream>
#include <regex>
#include <set>

#include "controls/control.h"
#include "core/config.h"
#include "core/language.h"
#include "editor/editor.h"

using namespace anycockpit;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

struct English {  // the other tests expect it
    ~English() { use_language("en"); }
};

// Every text that the program may show: what is passed to tr() in the code, and names from tables that are passed on to it.
std::set<std::string> all_texts() {
    std::set<std::string> found;
    const std::regex call(R"re(\btr\(\s*(?:kind == "axis" \? )?"((?:[^"\\]|\\.)*)"(?: : "((?:[^"\\]|\\.)*)")?)re");
    const std::regex channel(R"re(\{"[a-z_0-9]+", "([^"]+)"(?:, "[A-Z0-9]+")?\})re");
    const auto add = [&](std::string s) {
        for (const auto& [code, character] : {std::pair<std::string, std::string>{"\\n", "\n"}, {"\\\"", "\""}})
            for (size_t at; (at = s.find(code)) != std::string::npos;) s.replace(at, 2, character);
        if (!s.empty()) found.insert(s);
    };
    for (const auto& e : std::filesystem::recursive_directory_iterator(kRoot / "src")) {
        if (e.path().extension() != ".cpp") continue;
        std::ifstream file(e.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(file), {}};
        for (std::sregex_iterator i(text.begin(), text.end(), call), end; i != end; ++i) add((*i)[1]), add((*i)[2]);
        if (e.path().filename() != "assign.cpp") continue;
        const std::string names = text.substr(text.find("kController{"));
        for (std::sregex_iterator i(names.begin(), names.end(), channel), end; i != end; ++i) add((*i)[1]);
    }
    for (const auto& [id, type] : load_control_types(kRoot / "assets/controls")) {
        found.insert(type.name);
        if (!type.variant.empty()) found.insert(type.variant);
        std::vector<Setting> settings = behavior(type.behavior).settings;
        const auto& each = behavior(type.behavior).mark_settings;
        settings.insert(settings.end(), each.begin(), each.end());
        for (const Setting& s : settings) {
            found.insert(s.name);
            if (!s.hint.empty()) found.insert(s.hint);
            for (const auto& [name, value] : s.choices)
                if (std::regex_search(name, std::regex("[a-z]"))) found.insert(name);
        }
    }
    for (const auto& [section, name] : sections()) found.insert(name);
    for (const auto& [kind, name] : template_kinds()) found.insert(name);
    for (const Template& t : load_templates(kRoot / "templates")) {
        CHECK_FALSE(t.kind.empty());
        CHECK_FALSE(t.about.empty());
        found.insert(t.about);
    }
    for (const Behavior& b : behaviors())
        for (const ChannelInfo& c : b.channels) found.insert(c.name);
    for (const Glove& g : load_gloves(kRoot / "assets/gloves")) found.insert(g.name);
    std::vector<std::string> problems;
    for (const Material& m : load_materials(kRoot / "assets/materials", problems)) found.insert(m.name);
    for (const NamedColor& c : kColors) found.insert(c.name);
    for (const NamedColor& c : kCovers) found.insert(c.name);
    return found;
}

int places(const std::string& s) {
    int n = 0;
    for (size_t at = 0; (at = s.find("{}", at)) != std::string::npos; at += 2) ++n;
    return n;
}

}  // namespace

TEST_CASE("language: every text is translated, and nothing else") {
    const std::set<std::string> wanted = all_texts();
    CHECK(wanted.size() > 150);
    for (const auto& e : std::filesystem::directory_iterator(kRoot / "assets/lang")) {
        CAPTURE(e.path().string());
        const auto texts = read_json(e.path()).at("texts").get<std::map<std::string, std::string>>();
        for (const std::string& s : wanted) {
            CAPTURE(s);
            CHECK(texts.count(s) == 1);
        }
        for (const auto& [english, translated] : texts) {
            CAPTURE(english);
            CHECK(wanted.count(english) == 1);
            CHECK_FALSE(translated.empty());
            CHECK(places(english) == places(translated));
        }
    }
}

TEST_CASE("language: chosen by the player or taken from Windows") {
    const English restore;
    init_languages(kRoot / "assets/lang", "ru");
    CHECK(languages().front().code == "en");
    CHECK(languages().size() >= 2);
    use_language("");
    CHECK(tr("Joystick") == "Джойстик");
    CHECK(tr("Button {}", "5") == "Кнопка 5");
    CHECK(tr("not a text of the program") == "not a text of the program");
    use_language("en");
    CHECK(tr("Joystick") == "Joystick");
    use_language("xx");
    CHECK(tr("Joystick") == "Joystick");
    CHECK(fill("{} axis {}", {"vJoy {}", "X"}) == "vJoy {} axis X");
}

TEST_CASE("language: the letters for typing names fit into the menu") {
    init_languages(kRoot / "assets/lang", "en");
    CHECK(characters("AЖ-") == std::vector<std::string>{"A", "Ж", "-"});
    CHECK(characters("").empty());
    for (const Language& l : languages()) {
        CAPTURE(l.code);
        CHECK(l.letters.size() <= 3);
        for (const std::string& row : l.letters) CHECK(characters(row).size() <= 12);
        if (l.code == "ru") CHECK(l.letters.size() == 3);
    }
}

TEST_CASE("language: a damaged file is not offered") {
    const auto folder = std::filesystem::temp_directory_path() / "anycockpit_test_lang";
    std::filesystem::create_directories(folder);
    write_file(folder / "de.json", "{\"name\": ");
    init_languages(folder, "de");
    CHECK(languages().size() == 1);
    use_language("");
    CHECK(tr("Joystick") == "Joystick");
    std::filesystem::remove_all(folder);
    init_languages(kRoot / "assets/lang", "en");
}
