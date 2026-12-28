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
    r.tap("Save a copy");
    CHECK(r.editor->file().stem() == "hotas-2");
    CHECK_FALSE(r.editor->unsaved());
    CHECK(parse_profile(read_json(r.folder / "hotas-2.json")).controls.size() == r.start.controls.size() + 1);
    CHECK(parse_profile(read_json(r.folder / "hotas.json")).controls.size() == r.start.controls.size());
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
    r.tap("New, empty");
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
    r.tap("Copy for ES2");
    CHECK(r.editor->file().stem() == "ES2");
    CHECK(pinned().at("ES2-Win64-Shipping.exe") == "ES2");
    r.editor->set_game("Other.exe", true);
    CHECK(r.editor->file().stem() == "ES2");
    r.tap("xbox");
    r.tap("Profile");
    r.tap("Keep for Other");
    r.editor->set_game("", true);
    CHECK(r.editor->file().stem() == "xbox");  // quitting a game changes nothing
    r.editor->set_game("ES2-Win64-Shipping.exe", false);
    CHECK(r.editor->file().stem() == "xbox");  // --profile was given
    r.editor->set_game("", true);
    r.editor->set_game("ES2-Win64-Shipping.exe", true);
    CHECK(r.editor->file().stem() == "ES2");
    CHECK(r.cockpit->instances().size() == r.start.controls.size());
    CHECK(Memory::load(r.folder / "user.memory").profile == "ES2");

    // Unsaved work is not thrown away.
    r.step();
    r.tap("Add a control");
    r.pick("Throttle, upright grip");
    r.editor->set_game("Other.exe", true);
    CHECK(r.editor->file().stem() == "ES2");
    CHECK(r.editor->unsaved());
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
    CHECK(r.shows("own (Own, OwnDemo)"));
    r.tap("Kept for Own");
    CHECK(r.shows("Keep for Own"));
    e.set_game("", true);
    r.tap("xbox");
    REQUIRE(e.file().filename() == "xbox.json");
    e.set_game("Own.exe", true);
    CHECK(e.file().filename() == "xbox.json");  // unpinned stays unpinned
    e.set_game("OwnDemo.exe", true);
    CHECK(e.file().filename() == "own.json");

    // A copy for another game does not claim the first one.
    e.set_game("Other.exe", true);
    r.tap("Profile");
    r.tap("Copy for Other");
    CHECK(e.profile().games == std::vector<std::string>{"Other.exe"});
}

TEST_CASE("an empty profile grows into a HOSAS") {
    Rig r;
    r.tap("Profile");
    r.tap("New, empty");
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

TEST_CASE("the templates fill an empty folder of profiles and then stay out of it") {
    const auto root = std::filesystem::temp_directory_path() / "anycockpit_test_root";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "templates");
    write_file(root / "templates/a.json", "1");
    write_file(root / "templates/b.json", "1");
    write_file(root / "templates/note.md", "1");
    const auto folder = player_profiles(root);
    CHECK(std::filesystem::exists(folder / "a.json"));
    CHECK(std::filesystem::exists(folder / "b.json"));
    CHECK_FALSE(std::filesystem::exists(folder / "note.md"));

    write_file(folder / "a.json", "2");  // the player's version
    std::filesystem::remove(folder / "b.json");
    player_profiles(root);
    CHECK(read_json(folder / "a.json") == 2);
    CHECK_FALSE(std::filesystem::exists(folder / "b.json"));
    std::filesystem::remove_all(root);
}

TEST_CASE("only a new player starts with the first profile") {
    CHECK(std::filesystem::exists(kRoot / "templates" / (std::string(kFirstProfile) + ".json")));
    const auto root = std::filesystem::temp_directory_path() / "anycockpit_test_first";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "templates");
    for (const std::string name : {"hotas", kFirstProfile}) write_file(root / "templates" / (name + ".json"), "{}");
    Memory memory;
    add_new_templates(root, memory);
    CHECK(memory.profile == kFirstProfile);

    memory = {};  // the profiles are there already: an update, even if none was ever chosen
    add_new_templates(root, memory);
    CHECK(memory.profile.empty());
    std::filesystem::remove_all(root / "profiles");
    memory.profile = "hotas";
    memory.save(root / "user.json");
    add_new_templates(root, memory);
    CHECK(memory.profile == "hotas");
    std::filesystem::remove_all(root);
}

TEST_CASE("templates of a new version reach the player once") {
    const auto root = std::filesystem::temp_directory_path() / "anycockpit_test_templates";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "templates");
    std::filesystem::create_directories(root / "profiles");
    const auto put = [&](const char* file, const char* text) { std::ofstream(root / file) << text; };
    put("templates/hotas.json", "{}");
    put("templates/car.json", "{}");
    put("profiles/hotas.json", R"({"mine": 1})");
    Memory memory;
    CHECK(add_new_templates(root, memory) == std::vector<std::string>{"car"});
    CHECK(read_json(root / "profiles/hotas.json").contains("mine"));  // not touched

    std::filesystem::remove(root / "profiles/car.json");
    memory.save(root / "user.json");
    memory = Memory::load(root / "user.json");
    CHECK(add_new_templates(root, memory).empty());  // deleted on purpose

    put("templates/helicopter.json", "{}");
    CHECK(add_new_templates(root, memory) == std::vector<std::string>{"helicopter"});
    std::filesystem::remove_all(root);
}
