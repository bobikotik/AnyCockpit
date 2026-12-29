// AnyCockpit-cli: AnyCockpit without its window, for making profiles and for development. Only --mirror needs SteamVR.
#include <windows.h>

#include <cstdio>
#include <cstring>

#include "app/engine.h"
#include "platform/joysticks.h"
#include "platform/log.h"
#include "app/single.h"
#include "editor/check.h"
#include "editor/library.h"
#include "render/renderer.h"
#include "vr/desktop_backend.h"
#include "vr/openvr_backend.h"

using namespace anycockpit;

namespace {

constexpr const char* kHelp =
    "  --check NAME                  report what is wrong with a profile; exit code 1 if it cannot work\n"
    "  --profile NAME                profiles/NAME.json for the commands below, also GAME/NAME, or else templates/NAME.json\n"
    "  --picture FOLDER              save how the profile looks to its pilot\n"
    "  --desktop                     try it in a window: the mouse moves the right hand, its left button is the grip,\n"
    "                                the right one turns the wrist, space is the trigger, the wheel moves up and down\n"
    "  --script FOLDER               run the scripted sequence for 'hotas' or 'car' and save pictures\n"
    "  --mirror FILE                 save what SteamVR shows (FILE-left.bmp, FILE-right.bmp); a running AnyCockpit is closed\n"
    "  --style hologram|metal        instead of the style of the profile\n"
    "  --controller NAME             draw the buttons of this controller: a folder of assets/heads\n"
    "  --material NAME               instead of the material of the profile, seen with --style metal\n"
    "  --gloves NAME                 instead of the gloves of the profile\n"
    "  --watch off|left|right        instead of the watch of the profile\n"
    "  --language CODE               instead of the player's: en, ru or another one of assets/lang\n"
    "  --menu N                      with --desktop or --script: show this page of the menu; 2.4: its fourth section\n"
    "  --joysticks                   name the real joysticks and where their axes and buttons are now\n"
    "  --describe FILE               write the reference of all controls, channels and targets\n";

Engine* g_engine = nullptr;
volatile bool g_finished = false;

BOOL WINAPI on_console(DWORD) {
    if (g_engine) g_engine->stop();
    for (int i = 0; i < 100 && !g_finished; ++i) Sleep(20);  // Windows ends the process when this returns
    return TRUE;
}

int check(const std::string& name, const std::filesystem::path& root) {
    const auto file = name.ends_with(".json") ? utf8_path(name) : profile_file(root, name);
    std::vector<std::string> problems;
    const auto types = usable_control_types(root / "assets/controls", problems);
    for (const std::string& p : problems) std::printf("WARNING  left out: %s\n", p.c_str());
    const auto found = check_profile(read_json(file), types);
    int errors = 0, warnings = static_cast<int>(problems.size());
    for (const Finding& f : found) {
        errors += f.kind == Finding::Kind::Error;
        warnings += f.kind == Finding::Kind::Warning;
        std::printf("%s  %s\n", f.kind == Finding::Kind::Error ? "ERROR  " : f.kind == Finding::Kind::Warning ? "WARNING" : "note   ", f.text.c_str());
    }
    std::printf("Errors: %d, warnings: %d\n", errors, warnings);
    return errors ? 1 : 0;
}

int list_joysticks() {
    const Joysticks joysticks;
    Sleep(1000);  // they are looked for on another thread
    const auto all = joysticks.now();
    for (const RealDevice& d : all) {
        std::printf("%s  %s\n   ", d.name.c_str(), d.id.c_str());
        for (size_t i = 0; i < d.axes.size(); ++i) std::printf(" %s %.2f", kDeviceAxes[i], d.axes[i]);
        std::printf("\n    pressed:");
        for (size_t i = 0; i < d.buttons.size(); ++i)
            if (d.buttons[i]) std::printf(" %zu", i + 1);
        std::printf("\n");
    }
    if (all.empty()) std::printf("No real joystick is connected\n");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    EngineOptions options;
    std::string language, script, picture, check_name, describe_file;
    bool desktop = false, joysticks = false;
    for (int i = 1; i < argc; ++i) {
        const auto value = [&](const char* name, std::string& to) {
            if (std::strcmp(argv[i], name) != 0 || i + 1 >= argc) return false;
            to = argv[++i];
            return true;
        };
        if (std::string page; value("--menu", page)) {
            options.menu = std::atoi(page.c_str());  // "2.4": the fourth section of the page 2
            if (const size_t dot = page.find('.'); dot != std::string::npos) options.menu_section = std::atoi(page.c_str() + dot + 1);
        }
        else if (std::strcmp(argv[i], "--desktop") == 0) desktop = true;
        else if (std::strcmp(argv[i], "--joysticks") == 0) joysticks = true;
        else if (!value("--script", script) && !value("--language", language) && !value("--picture", picture) && !value("--check", check_name) && !value("--describe", describe_file) &&
                 !value("--profile", options.profile) && !value("--mirror", options.mirror) && !value("--style", options.style) && !value("--gloves", options.gloves) && !value("--material", options.material) && !value("--controller", options.controller) && !value("--watch", options.watch)) {
            std::fprintf(stderr, "Unknown argument: %s\n%s", argv[i], kHelp);
            return 1;
        }
    }
    const std::filesystem::path root = app_root();
    int code = 1;
    try {
        if (joysticks) return list_joysticks();
        if (!check_name.empty()) return check(check_name, root);
        if (!describe_file.empty()) return write_file(utf8_path(describe_file), describe(load_control_types(root / "assets/controls"))), 0;
        if (!desktop && script.empty() && picture.empty() && options.mirror.empty()) {
            std::printf("AnyCockpit-cli\n%s", kHelp);
            return 0;
        }
        choose_language(root, language);
        log_open(root / "logs/cli.log");
        log_details(true);
        Renderer renderer;
        SingleInstance single;
        for (const std::string& folder : {script, picture})
            if (!folder.empty()) std::filesystem::create_directories(utf8_path(folder));
        options.picture = utf8_path(picture);
        if (options.mirror.empty()) {
            Engine engine(root, options);
            g_engine = &engine;
            SetConsoleCtrlHandler(on_console, TRUE);
            if (!renderer.init(-1, 1024)) return 1;
            const auto vr = make_desktop_backend(renderer, utf8_path(picture.empty() ? script : picture),
                                                 !picture.empty() ? Sequence::Still : options.profile.starts_with("car") ? Sequence::Car : Sequence::Flight, options.controller);
            code = engine.run(*vr, renderer, nullptr);
        } else {
            if (!single.take_over()) return std::fprintf(stderr, "Another AnyCockpit is running and does not quit\n"), 1;
            Engine engine(root, options);
            g_engine = &engine;
            SetConsoleCtrlHandler(on_console, TRUE);
            OpenVrBackend vr;
            std::string error;
            if (!vr.init((root / "assets/input/actions.json").wstring(), error)) return logf("SteamVR: %s", error.c_str()), 1;
            if (!renderer.init(vr.adapter_index(), 1536)) return 1;
            code = engine.run(vr, renderer, &vr);
        }
        g_engine = nullptr;
    } catch (const std::exception& e) {
        logf("Error: %s", e.what());
    }
    g_finished = true;
    return code;
}
