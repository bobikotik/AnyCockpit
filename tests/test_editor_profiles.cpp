#include "rig.h"

TEST_CASE("saved profiles read back the same") {
    for (const char* name : {"templates/hotas.json", "templates/xbox.json", "templates/hosas.json", "examples/EVERSPACE-2/ES2.json", "examples/EVERSPACE-2/ES2-xbox.json"}) {
        CAPTURE(name);
        const Profile a = parse_profile(read_json(kRoot / name));
        const Profile b = parse_profile(nlohmann::json::parse(to_text(a), nullptr, true, true));
        REQUIRE(a.controls.size() == b.controls.size());
        for (size_t i = 0; i < a.controls.size(); ++i) {
            CHECK(a.controls[i].id == b.controls[i].id);
            CHECK(a.controls[i].params == b.controls[i].params);
            CHECK(length(a.controls[i].pose.p - b.controls[i].pose.p) < 1e-4f);
            CHECK(length(a.controls[i].pose.rotate({1, 2, 3}) - b.controls[i].pose.rotate({1, 2, 3})) < 1e-3f);
        }
        CHECK(length(a.color - b.color) < 0.01f);
        CHECK(a.opacity == Approx(b.opacity));
        REQUIRE(a.bindings.size() == b.bindings.size());
        for (size_t i = 0; i < a.bindings.size(); ++i) {
            CHECK(a.bindings[i].target == b.bindings[i].target);
            CHECK(a.bindings[i].part == b.bindings[i].part);
            CHECK(a.bindings[i].invert == b.bindings[i].invert);
        }
        CHECK(to_text(a) == to_text(b));
    }
}

TEST_CASE("names are typed in the menu") {
    init_languages(kRoot / "assets/lang", "en");
    Rig r;
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Button");
    const std::string button = r.editor->profile().controls.back().id, before = r.control(button).params.at("label");
    r.tap("Rename");
    r.tap("Erase all");
    CHECK_FALSE(r.control(button).params.contains("label"));
    for (const char* key : {"G", "E", "Space", "2"}) r.tap(key);
    CHECK(r.control(button).params.at("label") == "GE 2");
    r.tap("Erase");
    r.tap("Erase");
    r.tap("Русский");
    r.tap("Ж");
    CHECK(r.control(button).params.at("label") == "GEЖ");
    r.tap("Erase");  // a whole letter, not half of it
    CHECK(r.control(button).params.at("label") == "GE");
    r.tap("Undo");  // all that was typed
    CHECK(r.control(button).params.at("label") == before);
    r.tap("English");
    for (int i = 0; i < 20; ++i)
        if (r.editor->menu().pad_of("W") >= 0) r.tap("W");
    CHECK(r.control(button).params.at("label").get<std::string>().size() == 16);

    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Rotary switch");
    const std::string dial = r.editor->profile().controls.back().id;
    r.tap("Rename");
    r.tap("→");
    r.tap("→");
    CHECK(r.shows("Mark 2: _"));
    r.tap("A");
    CHECK(r.control(dial).params.at("marks") == nlohmann::json{"", "A"});  // the first one shows its number
    r.tap("←");
    r.tap("←");
    r.tap("←");
    CHECK(r.shows("Mark 4: _"));

    // A stick has no name plate, but it is called so in the menu.
    r.tap("Control");
    r.cockpit->select(0);
    r.step();
    r.tap("Rename");
    CHECK(r.shows("Seen only in the menu"));
    r.tap("Q");
    r.tap("Save");
    CHECK(parse_profile(read_json(r.editor->file())).controls[0].params.at("label") == "Q");
}

TEST_CASE("a profile is renamed and deleted in the menu") {
    Rig r;
    std::filesystem::copy_file(r.folder / "hotas.json", r.folder / "hotas.json.bak");
    r.editor->set_game("Game.exe", false);
    r.editor->keep_for_game(true);
    r.step();
    r.tap("Profile");
    r.tap("This profile...");
    r.tap("Rename");
    r.tap("Erase all");
    CHECK(r.editor->file_name() == "hotas");  // not before it is confirmed
    for (const char* key : {"X", "B", "O", "X"}) r.tap(key);
    r.tap("Rename");
    CHECK(r.editor->file_name() == "hotas");  // XBOX is xbox, which is taken
    CHECK(r.editor->message().find("already") != std::string::npos);
    r.tap("Erase");
    r.tap("Русский");
    r.tap("Ж");
    r.tap("Rename");
    CHECK(r.editor->file_name() == "XBOЖ");
    CHECK(r.editor->profile().name == "XBOЖ");
    CHECK(r.editor->kept_for_game());
    CHECK_FALSE(std::filesystem::exists(r.folder / "hotas.json"));
    CHECK_FALSE(std::filesystem::exists(r.folder / "hotas.json.bak"));
    CHECK(std::filesystem::exists(r.folder / utf8_path("XBOЖ.json.bak")));
    CHECK(parse_profile(read_json(r.editor->file())).name == "XBOЖ");
    CHECK(Memory::load(r.folder / "user.memory").profile == "XBOЖ");

    Library library(r.folder, {}, r.folder / "user.memory");
    for (const char* bad : {"", "a/b", "what?", "CON", "com1", "end.", " x"}) CHECK_THROWS(library.rename("xbox", bad));
    CHECK(std::filesystem::exists(r.folder / "xbox.json"));

    r.tap("Delete");
    r.tap("Cancel");
    CHECK(r.editor->file_name() == "XBOЖ");
    r.tap("Delete");
    r.tap("Delete");
    CHECK(r.editor->file_name() == "xbox");
    CHECK_FALSE(r.editor->kept_for_game());
    CHECK(std::filesystem::exists(r.folder / "deleted" / utf8_path("XBOЖ.json")));
    CHECK_FALSE(std::filesystem::exists(r.folder / utf8_path("XBOЖ.json")));
    CHECK(r.editor->menu().pad_of("Delete") < 0);  // the last one stays
}

TEST_CASE("unchanged controls keep their state when the profile changes") {
    Rig r;
    const auto value = [&] { return r.cockpit->channels().at("throttle.value").value; };
    const auto& i = r.cockpit->instances()[0];
    REQUIRE(i.id == "throttle");
    r.hands[0].state.palm = r.cockpit->world(i) * translation(i.control->grip().center);
    r.step();
    r.hands[0].grip = 1;
    r.step();
    r.hands[0].state.palm.p.z -= 0.08f;
    r.step();
    r.hands[0] = idle();
    r.step();
    const float before = value();
    CHECK(before > 0.3f);
    r.tap("Cockpit");  // the menu shows what was used last
    r.tap("Add a control");
    r.pick("Toggle switch");
    CHECK(value() == before);
}

TEST_CASE("profiles: save, save as, switch") {
    Rig r;
    r.tap("Add a control");
    r.pick("Button");
    r.tap("Profile");
    r.tap("xbox");
    CHECK(r.shows("Save the changes?"));
    CHECK(r.editor->file().stem() == "hotas");
    r.tap("Cancel");
    CHECK(r.editor->file().stem() == "hotas");
    CHECK(r.editor->unsaved());
    r.tap("Profile");
    r.tap("This profile...");
    r.tap("Save a copy");
    CHECK(r.editor->file().stem() == "hotas-2");
    CHECK_FALSE(r.editor->unsaved());
    CHECK(parse_profile(read_json(r.folder / "hotas-2.json")).controls.size() == r.start.controls.size() + 1);
    CHECK(parse_profile(read_json(r.folder / "hotas.json")).controls.size() == r.start.controls.size());
    r.tap("Profile");
    r.tap("xbox");
    CHECK(r.editor->file().stem() == "xbox");
    CHECK(r.cockpit->instances().size() == 2);
    r.tap("Add a control");
    r.pick("Button");
    CHECK(r.shows("Bind its actions yourself"));  // a gamepad game does not see joysticks
    r.tap("Save");
    CHECK(std::filesystem::exists(r.folder / "xbox.json.bak"));
}

TEST_CASE("profiles: changes are saved or dropped on leaving, and nothing is asked without any") {
    Rig r;
    const auto change = [&] {
        r.tap("Add a control");
        r.pick("Button");
        CHECK(r.editor->unsaved());
    };
    const auto controls = [&] { return parse_profile(read_json(r.folder / "hotas.json")).controls.size(); };
    change();
    r.tap("Undo");
    CHECK_FALSE(r.editor->unsaved());  // all is as it was
    r.tap("Profile");
    r.tap("xbox");
    CHECK(r.editor->file().stem() == "xbox");
    r.tap("Profile");
    r.tap("hotas");

    change();
    r.tap("Profile");
    r.tap("xbox");
    r.tap("Do not save");
    CHECK(r.editor->file().stem() == "xbox");
    CHECK(controls() == r.start.controls.size());
    r.tap("Profile");
    r.tap("hotas");

    change();
    r.tap("Profile");
    r.tap("Templates");
    r.tap("Empty");
    r.tap("Save");
    CHECK(controls() == r.start.controls.size() + 1);
    CHECK(r.editor->profile().controls.empty());

    // A slider in the window that is put back.
    r.editor->adjust([](Profile& p) { p.sound += 0.2f; });
    CHECK(r.editor->unsaved());
    r.editor->adjust([](Profile& p) { p.sound -= 0.2f; });
    CHECK_FALSE(r.editor->unsaved());
}

TEST_CASE("a profile for every game") {
    Rig r;
    const auto pinned = [&] { return Memory::load(r.folder / "user.memory").games; };
    r.editor->set_game("ES2-Win64-Shipping.exe", true);
    CHECK(r.editor->file().stem() == "hotas");  // nothing is kept for it yet
    r.tap("Profile");
    r.tap("This profile...");
    r.tap("Copy for ES2");
    CHECK(r.editor->file_name() == "ES2/hotas");
    CHECK(pinned().at("ES2-Win64-Shipping.exe") == "ES2/hotas");
    CHECK(r.shows("Game: ES2"));
    r.tap("Profile");
    CHECK(r.editor->menu().pad_of("ES2, hotas •") >= 0);
    r.editor->set_game("Other.exe", true);
    CHECK(r.editor->file_name() == "ES2/hotas");
    CHECK(r.editor->menu().pad_of("xbox") < 0);  // it is on another shelf
    r.tap("Others");
    r.tap("xbox");
    r.tap("Profile");
    r.tap("This profile...");
    r.tap("Keep for Other");
    r.editor->set_game("", true);
    CHECK(r.editor->file().stem() == "xbox");  // quitting a game changes nothing
    r.editor->set_game("ES2-Win64-Shipping.exe", false);
    CHECK(r.editor->file().stem() == "xbox");  // --profile was given
    r.editor->set_game("", true);
    r.editor->set_game("ES2-Win64-Shipping.exe", true);
    CHECK(r.editor->file_name() == "ES2/hotas");
    CHECK(r.cockpit->instances().size() == r.start.controls.size());
    CHECK(Memory::load(r.folder / "user.memory").profile == "ES2/hotas");

    // Unsaved work is not thrown away.
    r.step();
    r.tap("Add a control");
    r.pick("Throttle, upright grip");
    r.editor->set_game("Other.exe", true);
    CHECK(r.editor->file_name() == "ES2/hotas");
    CHECK(r.editor->unsaved());
}

TEST_CASE("a profile is put under a game in the menu") {
    Rig r;
    r.tap("Profile");
    CHECK(r.editor->menu().pad_of("Games") < 0);  // there are none
    r.tap("This profile...");
    r.tap("Game: none");
    r.tap("Another game...");
    for (const char* key : {"A", "B"}) r.tap(key);
    r.tap("Move there");
    CHECK(r.editor->file_name() == "AB/hotas");
    r.tap("Game: AB");
    r.tap("Rename this game");
    r.tap("C");
    r.tap("Rename");
    CHECK(r.editor->file_name() == "ABC/hotas");
    CHECK(Memory::load(r.folder / "user.memory").profile == "ABC/hotas");
    r.tap("Without a game");
    CHECK(r.editor->file_name() == "hotas");
    CHECK(profile_names(r.folder) == std::vector<std::string>{"hotas", "xbox"});
}

TEST_CASE("a profile names its game, the player may decide otherwise") {
    Rig r;
    Profile own = r.start;
    own.name = "Own";
    own.games = {"Own.exe", "OwnDemo.exe"};
    write_file(r.folder / "own.json", to_text(own));
    CHECK(parse_profile(read_json(r.folder / "own.json")).games == own.games);

    Editor& e = *r.editor;
    e.set_game("Own.exe", true);
    CHECK(e.file().filename() == "own.json");
    r.tap("Profile");
    CHECK(r.shows("own •"));
    r.tap("This profile...");
    r.tap("Kept for Own");
    CHECK(r.shows("Keep for Own"));
    e.set_game("", true);
    r.tap("Profile");
    r.tap("xbox");
    REQUIRE(e.file().filename() == "xbox.json");
    e.set_game("Own.exe", true);
    CHECK(e.file().filename() == "xbox.json");  // unpinned stays unpinned
    e.set_game("OwnDemo.exe", true);
    CHECK(e.file().filename() == "own.json");

    // A copy for another game does not claim the first one.
    e.set_game("Other.exe", true);
    r.tap("Profile");
    r.tap("This profile...");
    r.tap("Copy for Other");
    CHECK(e.profile().games == std::vector<std::string>{"Other.exe"});
}

TEST_CASE("an empty profile grows into a HOSAS") {
    Rig r;
    r.tap("Profile");
    r.tap("Templates");
    r.tap("Empty");
    CHECK(r.cockpit->instances().empty());
    for (int i = 0; i < 2; ++i) {
        r.pick("Joystick, on the desk");
        r.tap("Cockpit");
        r.tap("Add a control");
    }
    const Profile& p = r.editor->profile();
    REQUIRE(p.controls.size() == 2);
    CHECK(user_of(p, "vjoy:1:axis:X") == "stick.x");
    CHECK(user_of(p, "vjoy:2:axis:X") == "stick2.x");
}

TEST_CASE("a new player starts with the first template, copies of older versions leave the profiles") {
    const std::string first = title_of(kFirstProfile);
    CHECK(std::filesystem::exists(kRoot / "templates" / (first + ".json")));
    const auto root = std::filesystem::temp_directory_path() / "anycockpit_test_leave";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "templates");
    for (const std::string name : {"hotas", "xbox", "hosas", "car"}) std::filesystem::copy_file(kRoot / "templates" / (name + ".json"), root / "templates" / (name + ".json"));
    Memory memory;
    CHECK(leave_templates(root, memory).empty());
    CHECK(memory.profile == kFirstProfile);
    CHECK(profile_names(player_profiles(root)).empty());  // they stay in templates/

    // What a version that copied them has left.
    const auto mine = root / "profiles";
    for (const std::string name : {"hotas", "xbox", "car"}) std::filesystem::copy_file(root / "templates" / (name + ".json"), mine / (name + ".json"));
    write_file(mine / "hotas.json.bak", "{}");
    Profile own = parse_profile(read_json(mine / "xbox.json"));
    own.controls.pop_back();
    write_file(mine / "xbox.json", to_text(own));
    memory = {};
    memory.profile = "hotas";
    memory.games = {{"A.exe", "hotas"}, {"B.exe", "xbox"}};
    memory.templates = {"hotas", "xbox", "hosas"};  // the car was put there by the player
    memory.save(root / "user.json");
    CHECK(leave_templates(root, memory) == std::vector<std::string>{"hotas"});
    CHECK(profile_names(mine) == std::vector<std::string>{"car", "xbox"});
    CHECK(std::filesystem::exists(mine / "deleted/hotas.json"));
    CHECK(std::filesystem::exists(mine / "deleted/hotas.json.bak"));
    CHECK_FALSE(std::filesystem::exists(mine / "hotas.json.bak"));
    CHECK(memory.profile == "template:hotas");
    CHECK(memory.games.at("A.exe") == "template:hotas");
    CHECK(memory.games.at("B.exe") == "xbox");
    CHECK(leave_templates(root, memory).empty());  // once
    CHECK(memory.profile == "template:hotas");

    CHECK(profile_file(root, "xbox") == mine / "xbox.json");
    CHECK(profile_file(root, "hosas") == root / "templates/hosas.json");
    CHECK(profile_file(root, "Game/hosas") == mine / "Game/hosas.json");
    std::filesystem::remove_all(root);
}

namespace {
// A program folder with templates and the profiles of two games.
struct Shelf {
    std::filesystem::path root = std::filesystem::temp_directory_path() / "anycockpit_test_shelf", folder = root / "profiles";
    std::map<std::string, ControlType> types = load_control_types(kRoot / "assets/controls");
    Shelf() {
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root / "templates");
        for (const std::string name : {"hotas", "xbox"}) std::filesystem::copy_file(kRoot / "templates" / (name + ".json"), root / "templates" / (name + ".json"));
        for (const std::string game : {"Alpha", "Beta"}) std::filesystem::create_directories(folder / game);
        for (const std::string name : {"Alpha/one", "Alpha/two", "Beta/one", "loose"}) put(name);
    }
    ~Shelf() {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
    void put(const std::string& name, const std::vector<std::string>& games = {}) {
        Profile p = parse_profile(read_json(kRoot / "templates/xbox.json"));
        p.name = title_of(name), p.games = games;
        write_file(folder / utf8_path(name + ".json"), to_text(p));
    }
    Library library(Memory memory = {}) { return Library(folder, std::move(memory), root / "user.json"); }
};
}  // namespace

TEST_CASE("profiles stand in the folders of their games") {
    Shelf s;
    std::filesystem::create_directories(s.folder / "deleted");
    s.put("deleted/old");
    Memory memory;
    memory.profile = "Alpha/two";
    memory.games = {{"Alpha.exe", "Alpha/two"}, {"Loose.exe", "loose"}};
    Library l = s.library(memory);
    CHECK(l.names() == std::vector<std::string>{"Alpha/one", "Alpha/two", "Beta/one", "loose"});
    CHECK(l.games() == std::vector<std::string>{"Alpha", "Beta"});
    REQUIRE(l.templates().size() == 2);
    CHECK(l.templates()[0].id == "template:hotas");
    CHECK(l.templates()[0].kind == "aircraft");
    for (const std::string id : {"Alpha/one", "loose", "template:hotas"}) CHECK(l.id_of(l.file(id)) == id);

    CHECK(l.rename("Alpha/two", "three") == "Alpha/three");
    CHECK(l.memory.profile == "Alpha/three");
    CHECK(l.memory.games.at("Alpha.exe") == "Alpha/three");
    CHECK_THROWS(l.rename("Alpha/three", "one"));
    CHECK(l.move("Beta/one", "Alpha") == "Alpha/one-2");  // the name is taken there
    CHECK_FALSE(std::filesystem::exists(s.folder / "Beta"));  // nothing left in it
    CHECK(l.move("loose", "Gamma") == "Gamma/loose");
    CHECK(l.memory.games.at("Loose.exe") == "Gamma/loose");
    CHECK(l.move("Gamma/loose", "") == "loose");
    for (const char* bad : {"deleted", "Deleted", "a/b", "..", "NUL"}) CHECK_THROWS(l.move("loose", bad));

    CHECK_THROWS(l.rename_game("Alpha", "deleted"));
    l.rename_game("Alpha", "Омега");
    CHECK(l.games() == std::vector<std::string>{"Омега"});
    CHECK(l.memory.games.at("Alpha.exe") == "Омега/three");
    l.remove("Омега/three");
    CHECK(std::filesystem::exists(s.folder / "deleted/three.json"));
    CHECK_FALSE(l.memory.games.contains("Alpha.exe"));
}

TEST_CASE("a new profile goes where those of the running game are") {
    Shelf s;
    s.put("Beta/one", {"Beta-Win64-Shipping.exe", "BetaDemo.exe"});
    Library l = s.library();
    CHECK(l.folder_for("BetaDemo.exe") == "Beta");
    CHECK(l.folder_for("New-Win64-Shipping.exe") == "New");
    l.keep("BetaDemo.exe", "loose");  // another one is loaded, but its folder is known
    CHECK(l.folder_for("BetaDemo.exe") == "Beta");
}

TEST_CASE("a template is only read") {
    Shelf s;
    Library l = s.library();
    const auto file = l.file("template:hotas");
    const Profile start = parse_profile(read_json(file), s.types);
    const auto written = std::filesystem::last_write_time(file);
    Cockpit cockpit(start, s.types);
    Editor e(cockpit, start, file, {}, s.root / "user.json", s.folder);
    CHECK(e.file_name() == "template:hotas");
    CHECK(e.shown_name() == "New: HOTAS");
    e.adjust([](Profile& p) { p.sound += 0.2f; });
    e.set_game("Alpha.exe", false);
    e.save();
    CHECK(e.file_name() == "Alpha/hotas");
    CHECK(e.kept_for_game());
    CHECK_FALSE(e.unsaved());
    CHECK(e.profile().sound == Approx(start.sound + 0.2f));
    CHECK(e.profile().games == std::vector<std::string>{"Alpha.exe"});
    CHECK(std::filesystem::last_write_time(file) == written);
    CHECK(Memory::load(s.root / "user.json").profile == "Alpha/hotas");
    e.set_game("", true);
    e.pin(translation({0, 2, -0.4f}));
    std::array<HandFrame, 2> none{idle(), idle()};
    const auto tap = [&](const std::string& text) {
        CAPTURE(text);
        for (int i = 0; i < 3; ++i) cockpit.update(none, kDt), e.update({}, true, {}, kDt);
        REQUIRE(e.menu().pad_of(text) >= 0);
        const_cast<Menu&>(e.menu()).press(e.menu().pad_of(text));
        e.update({}, true, {}, kDt);
    };
    tap("Cockpit");
    tap("New profile");
    CHECK(e.pictured() == std::vector<std::string>{"template:hotas", "template:xbox"});
    const std::string tile = "Xbox, HOTAS as a gamepad";
    tap(tile);
    CHECK(e.file_name() == "template:xbox");
    CHECK(profile_names(s.folder).size() == 5);  // nothing is written before it is saved
    tap("Save");
    CHECK(e.menu().has("Which game is xbox for?"));
    CHECK(e.file_name() == "xbox");  // no game: with the others
    e.save();
    CHECK(e.file_name() == "xbox");  // now it is the player's own
}
