// AnyCockpit: virtual controls over any SteamVR game.
//
//   AnyCockpit.exe [--profile NAME]    profiles/NAME.json instead of the last one; NAME may be Game/name or the name of a template
//   --log                         detailed log, as the box in the window, but only this time
//   --offline                     do not connect to SteamVR: only the window
//
// Tools without a window are in cli.cpp.
#include <windows.h>

#include <tlhelp32.h>

#include <cstring>
#include <thread>

#include "app/crash.h"
#include "app/engine.h"
#include "platform/log.h"
#include "app/single.h"
#include "app/window.h"
#include "core/language.h"
#include "render/renderer.h"
#include "vr/openvr_backend.h"

using namespace anycockpit;

namespace {

bool steamvr_runs() {
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W p{};
    p.dwSize = sizeof p;
    bool found = false;
    for (BOOL more = Process32FirstW(list, &p); more && !found; more = Process32NextW(list, &p)) found = _wcsicmp(p.szExeFile, L"vrserver.exe") == 0;
    CloseHandle(list);
    return found;
}

// Connecting would start SteamVR, so it waits for the player to do that; and it carries on when SteamVR is started again.
void vr_thread(Engine& engine, Connection& connection, const std::filesystem::path& root, bool offline) {
    using State = Connection::State;
    constexpr DWORD kTick = 50;
    const auto pause = [&](int ticks) {
        for (int i = 0; i < ticks && !engine.stopping(); ++i) engine.idle(kTick / 1000.0f), Sleep(kTick);
    };
    std::string reported;
    const auto failed = [&](const std::string& error) {
        connection.set_error(error);
        if (error != reported) logf("SteamVR: %s", (reported = error).c_str());
    };
    while (!engine.stopping()) {
        if (offline || !steamvr_runs()) {
            connection.state = State::Waiting;
            connection.set_error("");
            pause(20);
            continue;
        }
        connection.state = State::Connecting;
        std::string error;
        bool ran = false;
        {
            OpenVrBackend vr;
            Renderer renderer;
            if (!vr.init((root / "assets/input/actions.json").wstring(), error)) {
                failed(error);
            } else if (!renderer.init(vr.adapter_index(), 1536)) {
                failed("Direct3D 11 is not available");
            } else {
                connection.set_error("");
                reported.clear();
                connection.state = State::Connected;
                engine.run(vr, renderer, &vr);
                ran = true;
            }
        }
        if (!ran) {
            pause(60);
            continue;
        }
        if (engine.stopping()) break;
        logf("SteamVR has quit");
        connection.state = State::Closing;
        for (int i = 0; i < 20 && steamvr_runs() && !engine.stopping(); ++i) pause(20);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const std::filesystem::path root = app_root();
    choose_language(root);
    EngineOptions options;
    bool log = false, offline = false;
    for (int i = 1; i < __argc; ++i) {
        char arg[1024] = {};
        WideCharToMultiByte(CP_UTF8, 0, __wargv[i], -1, arg, sizeof arg - 1, nullptr, nullptr);
        if (std::strcmp(arg, "--log") == 0) log = true;
        else if (std::strcmp(arg, "--offline") == 0) offline = true;
        else if (std::strcmp(arg, "--profile") == 0 && i + 1 < __argc) {
            WideCharToMultiByte(CP_UTF8, 0, __wargv[++i], -1, arg, sizeof arg - 1, nullptr, nullptr);
            options.profile = arg;
        } else {
            show_error(tr("Unknown argument: {}", arg) + "\n\n" + tr("Commands for checking profiles and for development are in AnyCockpit-cli.exe."));
            return 1;
        }
    }
    if (options.profile.empty() && show_running_window()) return 0;
    report_crashes(root / "logs");
    SingleInstance single;
    if (!offline && !single.take_over()) {
        show_error(tr("AnyCockpit is already running and does not close."));
        return 1;
    }
    log_open(root / "logs/anycockpit.log");
    logf("AnyCockpit " ANYCOCKPIT_VERSION);
    try {  // not worth stopping for
        const auto file = root / "user.json";
        Memory memory = Memory::load(file);
        const bool copies = !memory.templates.empty() || !std::filesystem::exists(file);
        for (const std::string& name : leave_templates(root, memory)) logf("Unchanged copy of the template '%s' moved to profiles/deleted", name.c_str());
        if (copies) memory.save(file);
    } catch (const std::exception& e) {
        logf("Templates: %s", e.what());
    }
    try {
        Engine engine(root, options);
        log_details(log || engine.status().detailed_log);
        Connection connection;
        std::string failure;
        std::thread worker([&] {
            try {
                vr_thread(engine, connection, root, offline);
            } catch (const std::exception& e) {
                failure = e.what();
            }
            connection.finished = true;
        });
        window_loop(engine, connection, root, [&] { return single.asked_to_quit(); });
        engine.stop();
        worker.join();
        if (!failure.empty()) throw std::runtime_error(failure);
    } catch (const std::exception& e) {
        emergency_release_keys();
        logf("Error: %s", e.what());
        show_error(tr("AnyCockpit has stopped because of an error:") + "\n" + e.what());
        return 1;
    }
    logf("Finished");
    return 0;
}
