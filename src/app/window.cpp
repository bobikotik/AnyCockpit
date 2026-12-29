#include "app/window.h"

#include <windows.h>

#include <dwmapi.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <thread>

#include "platform/log.h"
#include "app/editor_tab.h"
#include "app/ui.h"
#include "core/language.h"
#include "editor/library.h"

namespace anycockpit {

namespace {

constexpr const wchar_t* kClass = L"AnyCockpit.Window";
constexpr int kWidth = 860, kHeight = 652;  // at 96 dpi; the least
constexpr int kEditorWidth = 1320, kEditorHeight = 820;  // when the editor is opened for the first time
constexpr float kPad = 20, kGap = 16, kColumn = (kWidth - 2 * kPad - kGap) / 2, kRow = 38;
constexpr UINT_PTR kTimer = 1;

using Font = Ui::Font;
using Align = Ui::Align;

std::string percent(float v) { return std::to_string(std::lround(v * 100)) + " %"; }

// The colour of the hologram, bright enough to read on a dark ground.
Vec3 readable(Vec3 c) {
    const float high = std::max({c.x, c.y, c.z, 0.01f});
    c = c * (1 / high);
    return c * 0.72f + Vec3{0.28f, 0.28f, 0.28f};
}

class Window {
public:
    Window(Engine& engine, Connection& connection, std::filesystem::path root) : engine_(engine), connection_(connection), root_(std::move(root)), editor_([this](Engine::Command c) { send(std::move(c)); }, engine.looks().materials) {
        WNDCLASSEXW c{sizeof c};
        c.lpfnWndProc = [](HWND w, UINT m, WPARAM wp, LPARAM lp) -> LRESULT {
            auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(w, GWLP_USERDATA));
            return self ? self->handle(m, wp, lp) : DefWindowProcW(w, m, wp, lp);
        };
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = kClass;
        c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        c.hIcon = c.hIconSm = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
        RegisterClassExW(&c);
        window_ = CreateWindowExW(0, kClass, L"AnyCockpit " ANYCOCKPIT_VERSION, kFrame, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, nullptr, nullptr, c.hInstance, nullptr);
        const BOOL dark = TRUE;
        const COLORREF back = RGB(14, 17, 22);
        DwmSetWindowAttribute(window_, 20, &dark, sizeof dark);  // DWMWA_USE_IMMERSIVE_DARK_MODE
        DwmSetWindowAttribute(window_, 35, &back, sizeof back);  // DWMWA_CAPTION_COLOR, Windows 11
        const UINT dpi = GetDpiForWindow(window_);
        RECT r{0, 0, MulDiv(kWidth, dpi, 96), MulDiv(kHeight, dpi, 96)};
        AdjustWindowRectExForDpi(&r, kFrame, FALSE, 0, dpi);
        SetWindowPos(window_, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        ui_ = std::make_unique<Ui>(window_);
        ui_->content = [this](Ui& ui) { draw(ui); };
        now_ = engine_.status();
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        ShowWindow(window_, SW_SHOWNORMAL);
        SetTimer(window_, kTimer, 100, nullptr);
    }
    ~Window() {
        if (setup_.joinable()) setup_.join();
        if (window_) DestroyWindow(window_);
    }

    void loop(const std::function<bool()>& asked_to_quit) {
        asked_to_quit_ = &asked_to_quit;
        MSG m;
        while (window_ && GetMessageW(&m, nullptr, 0, 0) > 0) TranslateMessage(&m), DispatchMessageW(&m);
    }

private:
    static constexpr DWORD kFrame = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME;

    // ---- drawing

    void draw(Ui& ui) {
        ui.accent = readable(now_.look.color);
        const auto [width, height] = ui.size();
        draw_header(ui, width);
        if (in_editor_) return draw_editor(ui, width, height);
        body_.x = std::min(0.0f, (static_cast<float>(kWidth) - width) / 2);  // in the middle
        ui.begin_area({0, 56, width, height - 56}, body_, false);
        draw_main(ui);
        ui.end_area(kHeight - 56);
    }

    void draw_header(Ui& ui, float width) {
        ui.text({kPad, 14, 140, 32}, "AnyCockpit", Font::Title);
        float x = kPad + 140;
        const auto tab = [&](const char* id, const std::string& name, bool editor) {
            const float w = ui.button_width(name);
            ui.button(id, {x, 14, w, 32}, name, [this, editor] { show_editor(editor); }, in_editor_ == editor);
            x += w + 8;
        };
        tab("main", tr("Main"), false);
        tab("editor", tr("Editor"), true);
        draw_language(ui, width);
        const std::string how = tr("How it works");
        ui.button("help", {width - kPad - 218 - ui.button_width(how), 14, ui.button_width(how), 32}, how, [this] { help(); });
    }

    void draw_editor(Ui& ui, float width, float height) {
        editor_.draw(ui, {kPad, 60, width - 2 * kPad, height - 60 - 62}, now_);
        const float y = height - 48;
        float x = width - kPad;
        const auto button = [&](const char* id, const std::string& s, Ui::Action action, bool primary = false) {
            const float w = ui.button_width(s);
            x -= w;
            ui.button(id, {x, y, w, 32}, s, std::move(action), primary);
            x -= 10;
        };
        button("save", tr("Save"), can_save() ? Ui::Action([this] { save(); }) : nullptr, true);
        button("undo", tr("Undo"), now_.can_undo ? Ui::Action([this] { send([](Engine& e) { e.editor().undo(); }); }) : nullptr);
        button("picture", tr("Save as a picture..."), editor_.has_picture() ? Ui::Action([this] { save_picture(); }) : nullptr);
        ui.text({kPad, y, x - kPad, 32}, tr("Profile: {}", now_.shown_file) + (note().empty() ? "" : "   ·   " + note()), Font::Body, now_.unsaved ? Ui::kWarn : Ui::kDim);
    }

    void save_picture() {
        std::wstring name = wide(now_.shown_file);
        for (wchar_t& c : name)
            if (std::wstring(L"\\/:*?\"<>|").find(c) != std::wstring::npos) c = L'-';
        name.resize(1024);
        OPENFILENAMEW ask{sizeof ask};
        ask.hwndOwner = window_;
        ask.lpstrFilter = L"PNG\0*.png\0";
        ask.lpstrFile = name.data(), ask.nMaxFile = static_cast<DWORD>(name.size());
        ask.lpstrDefExt = L"png";
        ask.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ask)) return;
        const std::wstring file = name.c_str();
        if (editor_.save_picture(*ui_, file, now_.shown_file)) open(file);
        else ui_->ask(tr("The picture could not be saved"), narrow(file), {{"OK", [] {}, true}});
    }

    // Each tab has its own size of the window: the editor needs more room, as far as there is any on this screen.
    void show_editor(bool on) {
        if (on == in_editor_) return;
        Size& left = sizes_[in_editor_];
        left.zoomed = IsZoomed(window_) != 0;
        if (left.zoomed) ShowWindow(window_, SW_RESTORE);
        const int dpi = static_cast<int>(GetDpiForWindow(window_));
        RECT now{};
        GetWindowRect(window_, &now);
        left.w = MulDiv(now.right - now.left, 96, dpi), left.h = MulDiv(now.bottom - now.top, 96, dpi);
        in_editor_ = on;
        engine_.want_sheet(on);
        ui_->shortcut = nullptr;
        const Size& next = sizes_[on];
        MONITORINFO screen{sizeof screen};
        GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &screen);
        const RECT& work = screen.rcWork;
        const LONG w = std::min<LONG>(MulDiv(next.w, dpi, 96), work.right - work.left), h = std::min<LONG>(MulDiv(next.h, dpi, 96), work.bottom - work.top);
        SetWindowPos(window_, nullptr, std::clamp(now.left, work.left, work.right - w), std::clamp(now.top, work.top, work.bottom - h), w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        if (next.zoomed) ShowWindow(window_, SW_MAXIMIZE);
    }

    bool can_save() const { return now_.unsaved || is_template(now_.file); }
    std::string note() const {
        return !now_.message.empty() ? now_.message : is_template(now_.file) ? tr("It becomes a profile of yours; the template stays as it is") : now_.unsaved ? tr("There are unsaved changes") : "";
    }

    void draw_main(Ui& ui) {
        const float left = kPad, right = kPad + kColumn + kGap, top = 4;
        draw_state(ui, left, top);
        draw_profile(ui, left, top + 296);
        draw_look(ui, right, top);
        draw_response(ui, right, top + 296);

        const float y = kHeight - 56 - 52.0f;
        float x = kPad;
        const auto button = [&](const char* id, const std::string& s, Ui::Action action, bool primary = false) {
            const float w = ui.button_width(s);
            ui.button(id, {x, y, w, 32}, s, std::move(action), primary);
            x += w + 10;
        };
        button("recentre", tr("Put the cockpit in front of me"), now_.running ? Ui::Action([this] { send([](Engine& e) { e.recentre(); }); }) : nullptr, true);
        button("folder", tr("Profiles folder"), [this] { open((root_ / "profiles").wstring()); });
        const float w = ui.button_width(tr("Open log"));
        ui.button("log", {kWidth - kPad - w, y, w, 32}, tr("Open log"), [this] { open(L"notepad.exe", (L"\"" + (root_ / "logs/anycockpit.log").wstring() + L"\"").c_str()); });
        const float wide_toggle = kWidth - kPad - w - 20 - (x + 14);
        ui.toggle("detailed", {std::max(x + 14, kWidth - kPad - w - 20 - 230), y, std::min(wide_toggle, 230.0f), 32}, tr("Detailed log"), now_.detailed_log, [this] {
            now_.detailed_log = !now_.detailed_log;
            log_details(now_.detailed_log);
            send([on = now_.detailed_log](Engine& e) { e.editor().set_detailed_log(on); });
        });
    }

    void draw_language(Ui& ui, float width) {
        std::vector<Ui::Option> options{{tr("As in Windows"), [this] { set_language(""); }, now_.language.empty()}};
        std::string shown = options[0].text;
        for (const Language& l : languages()) {
            if (l.code == now_.language) shown = l.name;
            options.push_back({l.name, [this, code = l.code] { set_language(code); }, l.code == now_.language});
        }
        ui.text({width - kPad - 206, 14, 20, 32}, "\xEE\x9D\xB4", Font::Icon, Ui::kDim, Align::Center);  // a globe
        ui.choice("language", {width - kPad - 180, 14, 180, 32}, shown, std::move(options));
    }

    void state(Ui& ui, float x, float y, const std::string& name, const std::string& value, Vec3 color, const char* id = "", const std::string& action_name = "",
               Ui::Action action = nullptr) {
        const float w = action_name.empty() ? 0 : ui.button_width(action_name);
        ui.dot(x + 22, y + 15, color);
        ui.text({x + 40, y, 110, 30}, name);
        ui.text({x + 150, y, kColumn - 166 - (w > 0 ? w + 8 : 0), 30}, value, Font::Body, color == Ui::kGood ? Ui::kText : color);
        if (w > 0) ui.button(id, {x + kColumn - 16 - w, y, w, 30}, action_name, std::move(action));
    }

    void draw_state(Ui& ui, float x, float y) {
        using State = Connection::State;
        ui.card({x, y, kColumn, 280}, tr("State"));
        y += 42;
        const State s = connection_.state;
        const std::string error = connection_.error();
        const std::string steamvr = s == State::Waiting ? tr("not running")
                                    : s == State::Closing ? tr("closing")
                                    : s == State::Connecting ? (error.empty() ? tr("connecting…") : error)
                                    : now_.fps > 0 ? tr("running, {} fps", std::to_string(std::lround(now_.fps))) : tr("running");
        state(ui, x, y, "SteamVR", steamvr, s == State::Connected ? Ui::kGood : Ui::kWarn, "steamvr", s == State::Waiting ? tr("Start") : "", [this] { open(L"steam://run/250820"); });

        y += kRow;
        const auto vjoy = [&](const std::string& value, Vec3 color, const std::string& action = "") {
            state(ui, x, y, tr("vJoy joystick"), value, color, "vjoy", action, setting_up_ ? nullptr : Ui::Action([this] { set_up_vjoy(); }));
        };
        switch (now_.vjoy) {
            case DriverState::Ready: vjoy(tr("ready"), Ui::kGood); break;
            case DriverState::Busy: vjoy(tr("in use by another program"), Ui::kWarn); break;
            case DriverState::NotRunning: vjoy(tr("driver not working, restart the PC"), Ui::kWarn); break;
            case DriverState::NotConfigured: vjoy(tr("needs devices 1 and 2"), Ui::kWarn, tr("Set up")); break;
            case DriverState::Missing: vjoy(tr("driver not installed"), Ui::kWarn, tr("Download")); break;
        }

        y += kRow;
        if (!now_.uses_xbox) state(ui, x, y, tr("Xbox gamepad"), tr("not needed by this profile"), Ui::kDim);
        else if (now_.xbox_driver) state(ui, x, y, tr("Xbox gamepad"), tr("ready"), Ui::kGood);
        else state(ui, x, y, tr("Xbox gamepad"), tr("ViGEmBus not found"), Ui::kWarn, "xbox", tr("Download"), [this] { open(L"https://github.com/nefarius/ViGEmBus/releases"); });

        y += kRow;
        const std::string game = short_name(now_.game);
        state(ui, x, y, tr("Game"), game.empty() ? tr("none") : game, game.empty() ? Ui::kDim : Ui::kGood);
    }

    void draw_profile(Ui& ui, float x, float y) {
        ui.card({x, y, kColumn, 212}, tr("Profile"));
        y += 44;
        std::vector<Ui::Option> options;
        for (const std::string& p : now_.profiles) options.push_back({game_of(p).empty() ? p : game_of(p) + "  /  " + title_of(p), [this, p] { choose_profile(p); }, p == now_.file});
        const float w = ui.button_width(tr("Save"));
        ui.choice("profile", {x + 16, y, kColumn - 32 - w - 10, 32}, now_.shown_file, std::move(options));
        ui.button("save", {x + kColumn - 16 - w, y, w, 32}, tr("Save"), can_save() ? Ui::Action([this] { save(); }) : nullptr, true);
        std::vector<Ui::Option> fresh;
        for (const auto& [id, name] : now_.templates) fresh.push_back({name, [this, id = id] { choose_profile(id); }, id == now_.file});
        ui.choice("new", {x + 16, y + 38, kColumn - 32, 32}, tr("New profile: what to start with"), std::move(fresh));
        const std::string game = short_name(now_.game);
        ui.toggle("for_game", {x + 16, y + 78, kColumn - 32, 32}, game.empty() ? tr("Load it for the game (none is running)") : tr("Load it for {}", game), now_.kept_for_game,
                  game.empty() ? nullptr : Ui::Action([this] {
                      now_.kept_for_game = !now_.kept_for_game;
                      send([on = now_.kept_for_game](Engine& e) { e.editor().keep_for_game(on); });
                  }));
        const Ui::Rect below{x + 16, y + 116, kColumn - 32, 40};
        if (!note().empty()) ui.text(below, note(), Font::Small, now_.unsaved ? Ui::kWarn : Ui::kDim, Align::Left, true);
        else ui.text(below, tr("Controls are added and moved in the headset: turn your left palm to your face and press MENU. Names and bindings are also on the tab \"Editor\"."), Font::Small, Ui::kDim, Align::Left, true);
    }

    void slider(Ui& ui, const char* id, float x, float y, const std::string& name, float value, float high, void (*set)(Profile&, float)) {
        ui.text({x + 16, y, 128, 30}, name);
        ui.slider(id, {x + 144, y, kColumn - 144 - 68, 30}, value, high, [this, set](float v, bool first) { adjust([set, v](Profile& p) { set(p, v); }, first); });
        ui.text({x + kColumn - 64, y, 48, 30}, percent(value), Font::Body, Ui::kDim, Align::Right);
    }

    void draw_look(Ui& ui, float x, float y) {
        ui.card({x, y, kColumn, 280}, tr("Look"));
        y += 42;
        const bool metal = now_.look.cover.style == Style::Metal;
        std::vector<Ui::Option> styles{{tr("Hologram"), [this] { adjust([](Profile& p) { p.cover.style = Style::Hologram; }); }, !metal}};
        std::string style = metal ? now_.look.cover.material : tr("Hologram");
        for (const Material& m : engine_.looks().materials) {
            const bool chosen = metal && m.id == now_.look.cover.material;
            if (chosen) style = tr(m.name);
            styles.push_back({tr(m.name), [this, id = m.id] { adjust([id](Profile& p) { p.cover.use_material(id); }); }, chosen});
        }
        const float field = x + 144, w = kColumn - 160;
        ui.text({x + 16, y, 126, 30}, tr("Style"));
        ui.choice("style", {field, y, w, 30}, style, std::move(styles));
        y += kRow;
        std::vector<Ui::Option> gloves;
        std::string worn = now_.look.gloves;
        for (const Glove& g : engine_.looks().gloves) {
            const bool chosen = g.id == now_.look.gloves;
            if (chosen) worn = tr(g.name);
            gloves.push_back({tr(g.name), [this, id = g.id] { adjust([id](Profile& p) { p.use_gloves(id); }); }, chosen});
        }
        ui.text({x + 16, y, 126, 30}, tr("Gloves"));
        ui.choice("gloves", {field, y, w, 30}, worn, std::move(gloves));
        y += kRow;
        const auto wrist = [&](Wrist w, const std::string& name) {
            return Ui::Option{name, [this, w] { adjust([w](Profile& p) { p.watch = w; }); }, now_.look.watch == w};
        };
        std::vector<Ui::Option> wrists{wrist(Wrist::None, tr("No watch")), wrist(Wrist::Left, tr("On the left")), wrist(Wrist::Right, tr("On the right"))};
        const std::string worn_on = wrists[static_cast<size_t>(now_.look.watch)].text;
        ui.text({x + 16, y, 126, 30}, tr("Watch"));
        ui.choice("watch", {field, y, w, 30}, worn_on, std::move(wrists));
        y += kRow;
        std::vector<Ui::Option> colors;
        std::string shown = tr("Own colour");
        for (const NamedColor& c : kColors) {
            const bool chosen = length(c.color - now_.look.color) < 0.02f;
            if (chosen) shown = tr(c.name);
            colors.push_back({tr(c.name), [this, color = c.color] { adjust([color](Profile& p) { p.color = color; }); }, chosen, readable(c.color)});
        }
        ui.text({x + 16, y, 126, 30}, tr("Light"));
        ui.choice("color", {field, y, w, 30}, shown, std::move(colors), ui.accent);
        y += kRow;
        slider(ui, "fade", x, y, tr("Transparency"), 1 - now_.look.opacity, 1, [](Profile& p, float v) { p.opacity = 1 - v; });
        y += kRow;
        ui.toggle("reveal", {x + 16, y, kColumn - 32, 30}, tr("Show faded controls near a hand"), now_.look.reveal, [this] { adjust([](Profile& p) { p.reveal = !p.reveal; }); });
    }

    void draw_response(Ui& ui, float x, float y) {
        ui.card({x, y, kColumn, 212}, tr("Feel"));
        y += 44;
        slider(ui, "haptics", x, y, tr("Vibration"), now_.look.haptics, 2, [](Profile& p, float v) { p.haptics = v; });
        slider(ui, "sound", x, y + kRow, tr("Click sound"), now_.look.sound, 1, [](Profile& p, float v) { p.sound = v; });
        y += 2 * kRow + 6;
        ui.toggle("hide", {x + 16, y, kColumn - 32, 30}, tr("Hide both controllers from the game"), now_.look.hide_both_controllers,
                  [this] { adjust([](Profile& p) { p.hide_both_controllers = !p.hide_both_controllers; }); });
        ui.text({x + 16, y + 34, kColumn - 32, 40}, tr("While a hand holds a control. Off: only that hand is hidden."), Font::Small, Ui::kDim, Align::Left, true);
    }

    // ---- acting

    void send(Engine::Command command) { sent_ = engine_.post(std::move(command)); }
    // At once here, and as soon as it can in the headset.
    void adjust(std::function<void(Profile&)> edit, bool undoable = true) {
        edit(now_.look);
        send([edit = std::move(edit), undoable](Engine& e) { e.editor().adjust(edit, undoable); });
    }
    void save() { send([](Engine& e) { e.editor().save(); }); }
    void open(const std::wstring& what, const wchar_t* arguments = nullptr) { ShellExecuteW(window_, nullptr, what.c_str(), arguments, nullptr, SW_SHOWNORMAL); }
    void set_language(const std::string& code) {
        now_.language = code;
        use_language(code);
        send([code](Engine& e) { e.editor().set_language(code); });
    }

    // Asks what to do with unsaved changes, then carries on unless the player wants to go back.
    void keep_changes(std::function<void()> then) {
        if (!engine_.status().unsaved && !now_.unsaved) return then();
        ui_->ask(tr("Save the changes?"), tr("The profile \"{}\" has unsaved changes.", now_.shown_file),
                 {{tr("Save"), [this, then] { save(), then(); }}, {tr("Do not save"), then}, {tr("Cancel"), nullptr}});
    }

    void choose_profile(const std::string& name) {
        if (name != now_.file) keep_changes([this, name] { send([name](Engine& e) { e.editor().open(name); }); });
    }

    void set_up_vjoy() {
        if (now_.vjoy == DriverState::Missing) return open(L"https://github.com/BrunnerInnovation/vJoy/releases");
        ui_->ask(tr("Set up vJoy"),
                 tr("AnyCockpit will set up the vJoy devices 1 and 2: 8 axes and 128 buttons each. This replaces the present settings of these two devices.\n\nWindows will ask for permission twice."),
                 {{tr("Set up"), [this] { run_vjoy_setup(); }}, {tr("Cancel"), nullptr}});
    }

    void run_vjoy_setup() {
        if (setup_.joinable()) setup_.join();
        setting_up_ = true;
        const int paused = engine_.post([](Engine& e) { e.pause_outputs(true); });
        setup_ = std::thread([this, paused, script = (root_ / "tools/setup_vjoy.ps1").wstring()] {
            for (int i = 0; i < 100 && engine_.status().commands_done < paused; ++i) Sleep(50);
            const std::wstring arguments = L"-NoProfile -ExecutionPolicy Bypass -File \"" + script + L"\" -FromApp";
            SHELLEXECUTEINFOW run{sizeof run};
            run.fMask = SEE_MASK_NOCLOSEPROCESS;
            run.lpFile = L"powershell.exe";
            run.lpParameters = arguments.c_str();
            run.nShow = SW_SHOWNORMAL;
            if (ShellExecuteExW(&run) && run.hProcess) {
                while (WaitForSingleObject(run.hProcess, 100) == WAIT_TIMEOUT && !closing_) {}
                CloseHandle(run.hProcess);
            }
            engine_.post([](Engine& e) { e.pause_outputs(false); });
            setting_up_ = false;
        });
    }

    void help() {
        ui_->ask(tr("How it works"),
                 tr("1. Start SteamVR, then the game. AnyCockpit may run all the time.") + "\n\n" +
                     tr("2. Bring a hand to the joystick or the throttle and squeeze the grip. While it is squeezed, all buttons of that hand are buttons of the control.") + "\n\n" +
                     tr("3. Press buttons and switches with a finger, or with the ray and the trigger of a free hand.") + "\n\n" +
                     tr("4. The menu: turn your left palm to your face and press MENU on the wrist. There you add, move and bind controls.") + "\n\n" +
                     tr("5. Press both thumbsticks for a second to put the cockpit in front of you.") + "\n\n" +
                     tr("6. In the control settings of the game bind the axes and buttons of the vJoy joystick."),
                 {{tr("Close"), nullptr}, {tr("Manual"), [this] { open(wide("https://github.com/bobikotik/AnyCockpit/blob/main/docs/" + tr("MANUAL.md"))); }}});
    }

    // ---- messages

    void look_again() {
        if (connection_.finished || (*asked_to_quit_)()) return close();
        if (IsIconic(window_)) return;
        Status s = engine_.status();
        if (s.commands_done < sent_ || ui_->dragging()) {  // what was changed here is still on its way
            s.look = now_.look, s.file = now_.file, s.shown_file = now_.shown_file, s.language = now_.language;
            s.detailed_log = now_.detailed_log, s.kept_for_game = now_.kept_for_game;
        }
        const Connection::State state = connection_.state;
        const std::string error = connection_.error();
        const auto shown = [](const Status& a) {
            return std::tie(a.running, a.fps, a.game, a.file, a.shown_file, a.message, a.language, a.profiles, a.unsaved, a.kept_for_game, a.detailed_log, a.uses_xbox, a.xbox_driver, a.vjoy, a.sheet, a.selected, a.can_undo, static_cast<const Taste&>(a.look));
        };
        const bool same = shown(s) == shown(now_) && state == state_ && error == error_ && setting_up_ == was_setting_up_;
        now_ = std::move(s), state_ = state, error_ = error, was_setting_up_ = setting_up_;
        if (!same) ui_->changed();
    }

    LRESULT handle(UINT m, WPARAM wp, LPARAM lp) {
        if (ui_->handle(m, wp, lp)) return m == WM_ERASEBKGND ? 1 : 0;
        switch (m) {
            case WM_TIMER: look_again(); return 0;
            case WM_DPICHANGED: {
                const RECT& r = *reinterpret_cast<const RECT*>(lp);
                SetWindowPos(window_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            case WM_GETMINMAXINFO: {
                const UINT dpi = GetDpiForWindow(window_);
                RECT r{0, 0, MulDiv(kWidth, dpi, 96), MulDiv(kHeight, dpi, 96)};
                AdjustWindowRectExForDpi(&r, kFrame, FALSE, 0, dpi);
                reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
                return 0;
            }
            case WM_CLOSE: keep_changes([this] { close(); }); return 0;
            case WM_ENDSESSION:
                if (wp) engine_.stop();
                return 0;
        }
        return DefWindowProcW(window_, m, wp, lp);
    }

    void close() {
        // What was asked for last, such as saving, is still carried out.
        for (int i = 0; i < 100 && !connection_.finished && engine_.status().commands_done < sent_; ++i) Sleep(20);
        closing_ = true;
        KillTimer(window_, kTimer);
        DestroyWindow(std::exchange(window_, nullptr));
        PostQuitMessage(0);
    }

    Engine& engine_;
    Connection& connection_;
    const std::filesystem::path root_;
    const std::function<bool()>* asked_to_quit_ = nullptr;
    HWND window_ = nullptr;
    std::unique_ptr<Ui> ui_;
    EditorTab editor_;
    bool in_editor_ = false;
    struct Size { int w, h; bool zoomed; };
    std::array<Size, 2> sizes_{{{kWidth, kHeight, false}, {kEditorWidth, kEditorHeight, false}}};  // at 96 dpi, of the main tab and the editor
    Ui::View body_;
    Status now_;  // what is shown
    Connection::State state_ = Connection::State::Waiting;
    std::string error_;
    bool was_setting_up_ = false;
    int sent_ = 0;
    std::thread setup_;
    std::atomic<bool> setting_up_ = false, closing_ = false;
};

}  // namespace

bool show_running_window() {
    const HWND other = FindWindowW(kClass, nullptr);
    if (!other) return false;
    if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
    SetForegroundWindow(other);
    return true;
}

void window_loop(Engine& engine, Connection& connection, const std::filesystem::path& root, const std::function<bool()>& asked_to_quit) {
    Window(engine, connection, root).loop(asked_to_quit);
}

void show_error(const std::string& text) { MessageBoxW(nullptr, wide(text).c_str(), L"AnyCockpit", MB_OK | MB_ICONERROR); }

}  // namespace anycockpit
