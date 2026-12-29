#include "editor/editor.h"

#include "controls/size.h"

#include <algorithm>
#include <cmath>

#include "core/grid.h"
#include "core/language.h"
#include "editor/assign.h"
#include "editor/changes.h"
#include "editor/layout.h"

namespace anycockpit {

namespace {

constexpr float kOpenFacing = 0.75f, kCloseFacing = 0.45f;  // cosine between the palm and the direction to the head
constexpr float kOpenAfter = 0.25f, kCloseAfter = 0.35f;
constexpr float kSignalAxis = 2.0f, kSignalButton = 0.5f;
constexpr float kLeftBehind = 1.2f;  // metres from the head
constexpr size_t kUndoSteps = 50;


// A sheet at `at` turned to the viewer: +Y towards the eyes, text upright.
Pose facing(Vec3 at, Vec3 eyes) {
    const Vec3 y = eyes == at ? Vec3{0, 1, 0} : unit(eyes - at);
    Vec3 x = cross({0, 1, 0}, y);
    x = length(x) > 0.05f ? unit(x) : Vec3{1, 0, 0};
    const Vec3 z = cross(x, y);
    return {{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, at};
}

}  // namespace

Editor::Editor(Cockpit& cockpit, Profile profile, std::filesystem::path file, Memory memory, std::filesystem::path memory_file, const std::filesystem::path& folder)
    : cockpit_(cockpit), profile_(std::move(profile)), file_(std::move(file)), library_(folder.empty() ? file_.parent_path() : folder, std::move(memory), std::move(memory_file)) {
    cockpit_.set_menu_bar(Menu::kCarry - Vec3{Menu::kCarryHalf, 0, 0}, Menu::kCarry + Vec3{Menu::kCarryHalf, 0, 0});
    saved_ = as_saved();
    refresh();
}

void Editor::say(const std::string& text) {
    status_ = text;
    status_left_ = 5;
}

void Editor::remember() {
    library_.memory.profile = file_name();
    guarded([&] { library_.save(); });
}

void Editor::keep_for_game(const std::string& profile) {
    if (game_.empty()) return;
    library_.keep(game_, profile);
    remember();
}

void Editor::set_game(const std::string& executable, bool follow) {
    if (executable == game_) return;
    game_ = executable;
    library_.refresh();
    const std::string wanted = library_.profile_for(game_);
    if (!follow || wanted.empty() || wanted == file_name()) return;
    const auto file = library_.file(wanted);
    if (!std::filesystem::exists(file)) say(tr("There is no profile {}", wanted));
    else if (unsaved_) say(tr("Unsaved changes: the profile of the game was not loaded"));
    else load(file);
}

// ---- state

void Editor::refresh() {
    const bool one = !channel_.empty() && (only_this_ || signal_ >= 0);
    const std::vector<Binding> all = cockpit_.bindings(profile_);
    outgoing_.clear();
    for (const Binding& b : all)
        if (!one || (b.channel == channel_ && b.when == when_)) {
            outgoing_.push_back(b);
            if (one) outgoing_.back().when.clear();  // wherever the other control stands now
        }
    ++version_;
}

void Editor::guarded(const std::function<void()>& f) {
    try {
        f();
    } catch (const std::exception& e) {
        say(tr("Error: {}", e.what()));
    }
}

void Editor::change(const std::function<void(Profile&)>& edit, bool undoable) {
    guarded([&] {
        Profile next = profile_;
        edit(next);
        arrange(next, cockpit_.types());
        cockpit_.apply(next);  // throws before anything has changed
        if (undoable) {
            undo_.push_back(std::move(profile_));
            if (undo_.size() > kUndoSteps) undo_.erase(undo_.begin());
        }
        profile_ = std::move(next);
        changed();
        refresh();
    });
}

void Editor::adjust(const std::function<void(Profile&)>& edit, bool undoable) {
    if (undoable) {
        undo_.push_back(profile_);
        if (undo_.size() > kUndoSteps) undo_.erase(undo_.begin());
    }
    edit(profile_);
    changed();
}

void Editor::open(const std::string& profile) { load(library_.file(profile)); }

std::string Editor::file_name() const { return library_.id_of(file_); }

std::string Editor::shown_name() const {
    const std::string id = file_name(), game = game_of(id);
    if (is_template(id)) return tr("New: {}", profile_.name);
    return game.empty() ? id : game + " / " + title_of(id);
}

void Editor::set_detailed_log(bool on) {
    library_.memory.detailed_log = on;
    guarded([&] { library_.save(); });
}

void Editor::set_language(const std::string& code) {
    library_.memory.language = code;
    use_language(code);
    guarded([&] { library_.save(); });
}

const Placement* Editor::selected() const {
    const int n = cockpit_.selected();
    return n >= 0 && n < static_cast<int>(profile_.controls.size()) ? &profile_.controls[n] : nullptr;
}

std::string Editor::display_name(const Placement& p) const {
    const std::string name = tr(cockpit_.types().at(p.type).name), label = p.params.value("label", "");
    if (!label.empty()) return name + " " + label;
    int all = 0, number = 0;  // of those that are called the same
    for (const Placement& o : profile_.controls)
        if (o.params.value("label", "").empty() && cockpit_.types().at(o.type).name == cockpit_.types().at(p.type).name && (++all, o.id == p.id)) number = all;
    return all > 1 ? name + " " + std::to_string(number) : name;
}

const Placement* Editor::owner_of(const std::string& channel) const {
    for (const Placement& p : profile_.controls)
        if (channel.starts_with(p.id + ".")) return &p;
    return nullptr;
}

std::string Editor::called(const std::string& channel) const {
    const Placement* p = owner_of(channel);
    const auto is = [&](const char* kind) { return channel.find(kind) != std::string::npos; };
    if (!p || (!is(".pos_") && !is(".press_") && !is(".enter_") && !is(".leave_") && !is(".btn_"))) return channel_name(channel);
    const nlohmann::json params = all_params(cockpit_.types().at(p->type), p->params);
    const Behavior& b = behavior(cockpit_.types().at(p->type).behavior);
    const auto marks = params.value("marks", std::vector<std::string>{});
    const size_t n = std::stoul(channel.substr(channel.rfind('_') + 1));
    if (!b.marks || b.marks(params) <= 0 || n < 1 || n > marks.size() || marks[n - 1].empty()) return channel_name(channel);
    return is(".press_") ? tr("{}, press", marks[n - 1]) : is(".enter_") ? tr("{}, arrival", marks[n - 1]) : is(".leave_") ? tr("{}, leaving", marks[n - 1]) : marks[n - 1];
}

std::string Editor::stand_name(const std::string& channel) const {
    const Placement* p = owner_of(channel);
    if (!p) return tr("{} (is gone)", channel);
    const std::string label = p->params.value("label", "");
    return (label.empty() ? display_name(*p) : label) + ": " + called(channel);
}

std::string Editor::targets_of(const std::string& channel, const std::string* when) const {
    std::string s;
    std::vector<std::string> by;  // controls it depends on
    for (const Binding& b : cockpit_.bindings(profile_)) {
        if (b.channel != channel || (when && b.when != *when)) continue;
        if (!when && !b.when.empty()) {
            const Placement* p = owner_of(b.when);
            const std::string label = p ? p->params.value("label", "") : "?";
            const std::string name = tr("by {}", label.empty() ? display_name(*p) : label);
            if (std::find(by.begin(), by.end(), name) == by.end()) by.push_back(name);
            continue;
        }
        s += (s.empty() ? "" : ", ") + target_name(b.target) + (b.part > 0 ? " (+)" : b.part < 0 ? " (-)" : "");
    }
    for (const std::string& name : by) s += (s.empty() ? "" : ", ") + name;
    return s.empty() ? tr("not bound") : s;
}

Channels Editor::channels() const {
    Channels c = cockpit_.channels();
    if (signal_ < 0) return c;
    const auto it = c.find(channel_);
    if (it == c.end()) return c;
    const float t = signal_ - kSignalDelay;
    if (it->second.kind == ChannelKind::Button) it->second.value = t >= 0 && t < kSignalButton ? 1.0f : 0.0f;
    else it->second.value = t >= 0 && t < kSignalAxis ? std::sin(t / kSignalAxis * kPi) : 0.0f;
    return c;
}

void Editor::pin(const Pose& pose) {
    pinned_ = shown_ = true;
    pose_ = pose;
}

void Editor::show(int page, int section) {
    section_[0] = sections()[std::clamp<size_t>(static_cast<size_t>(section), 1, sections().size()) - 1].first;
    if (cockpit_.selected() < 0) cockpit_.select(1);
    if (page_ != static_cast<Page>(page)) {
        go(static_cast<Page>(page));
        if (page_ == Page::Profiles) open_shelf(static_cast<Shelf>(std::clamp(section, 1, 3) - 1));
    }
    if (page_ == Page::Colors && profile_.cover.style == Style::Metal) open_colors(Tint::Controls);
    if (((page_ >= Page::Channel && page_ <= Page::Xbox) || page_ == Page::When) && channel_.empty() && selected()) channel_ = selected()->id + ".trigger";
}

void Editor::update(const Pose& head, bool carrier_valid, const Pose& carrier, float dt) {
    if (const std::vector<int> moved = cockpit_.take_moved(); !moved.empty()) {
        change([&](Profile& p) {
            for (const int n : moved) {
                const auto& i = cockpit_.instances()[n];
                Placement& c = p.controls[n];
                c.pose = i.pose, c.slot = i.slot;
                c.panel = i.panel >= 0 ? cockpit_.instances()[i.panel].id : "";
                c.board = i.on >= 0 ? cockpit_.instances()[i.on].id : "";
                c.mount = c.board.empty() ? Mount{} : i.mount;
                if (c.panel.empty() && i.size != size_of(c.params)) resize(c.params, i.type.params, i.size);
                if (i.follow.seat) c.params["follows"]["seat"] = seat_to_json(cockpit_.seat());
            }
        });
        // Taking hold of a control opens its page, unless the player is somewhere deeper in the menu.
        if (page_ <= Page::Add) go(Page::Control);
    }

    if (signal_ >= 0) {
        signal_ += dt;
        if (signal_ > kSignalDelay + kSignalAxis + 0.3f) {
            signal_ = -1;
            refresh();
        }
    }
    status_left_ -= dt;

    if (const Menu::Action action = menu_.take_pressed()) action();
    search();
    if (!pinned_) {
        // Turning the palm to the face only shows the button; the menu itself needs a finger of the other hand.
        const Vec3 wrist = carrier.apply({0, 0, 0.16f}), palm = carrier.rotate({1, 0, 0});
        const float facing_head = dot(palm, unit(head.p - wrist));
        const bool free = carrier_valid && cockpit_.held_by(0) < 0 && !shown_;
        const bool turn = wrist_shown_ ? facing_head < kCloseFacing : facing_head > kOpenFacing;
        turned_for_ = free && turn ? turned_for_ + dt : 0;
        if (!free) wrist_shown_ = false;
        else if (turned_for_ > (wrist_shown_ ? kCloseAfter : kOpenAfter)) wrist_shown_ = !wrist_shown_, turned_for_ = 0;
        if (wrist_shown_) wrist_pose_ = facing(wrist + palm * 0.055f, head.p);

        if (wrist_button_.take_pressed() && wrist_shown_) {
            // Opens over the wrist and stays there, so that it is steady and both hands are free.
            shown_ = true;
            wrist_shown_ = false;
            pose_ = wrist_pose_;
            pose_.p = wrist_pose_.apply({0, 0, -(Menu::kHeight / 2 + 0.045f)});
        } else if (shown_ && (((cockpit_.held_by(0) >= 0 || cockpit_.held_by(1) >= 0) && page_ != Page::Curves) ||  // there it can be tried
                              length(head.p - pose_.p) > kLeftBehind)) {
            shown_ = false;  // the player flies, or has walked away
        }
    }

    if (const int used = cockpit_.take_used(); used >= 0) follow(used);

    if (shown_ && cockpit_.menu_carried()) {  // it goes with the hand, turned to the eyes
        pose_ = facing(cockpit_.carried_to() - pose_.rotate(Menu::kCarry), head.p);
        pose_.p = cockpit_.carried_to() - pose_.rotate(Menu::kCarry);
    }
    menu_.light_bar(cockpit_.menu_carried() || cockpit_.menu_bar_near());
    if (shown_) build();
    if (shown_) cockpit_.set_menu(&menu_, pose_, -1, true);
    else cockpit_.set_menu(wrist_shown_ ? &wrist_button_ : nullptr, wrist_pose_, 0, false);
}

// ---- changes

void Editor::add_control(const std::string& type, const std::string& panel) {
    change([&](Profile& p) {
        const bool bound = anycockpit::add_control(p, type, panel, cockpit_.types());
        const auto there = [&](const std::string& id) { return std::any_of(p.controls.begin(), p.controls.end() - 1, [&](const Placement& c) { return c.id == id; }); };  // but for the new one
        // Instead of one that was deleted: the game knows its axes and buttons.
        for (auto gone = removed_.rbegin(); gone != removed_.rend(); ++gone) {
            if (there(gone->control.id)) continue;  // came back with Undo, or has a successor
            Profile next = p;
            const std::string prefix = next.controls.back().id + ".";
            std::erase_if(next.bindings, [&](const Binding& b) { return b.channel.starts_with(prefix); });
            next.controls.back().id = gone->control.id;
            if (!take_over(next, next.controls.size() - 1, *gone, nlohmann::json::object(), cockpit_.types())) continue;
            p = std::move(next);
            say(tr("Bound like the deleted one"));
            return;
        }
        if (!bound) say(tr("Bind its actions yourself"));
        Added now{p.controls.back(), {}};
        for (const Binding& b : p.bindings)
            if (b.channel.starts_with(now.control.id + ".")) now.bindings.push_back(b);
        added_.push_back(std::move(now));
    });
    if (!panel.empty()) return;  // more will follow
    cockpit_.select(static_cast<int>(profile_.controls.size()) - 1);
    cockpit_.set_editing(true);
    go(Page::Control);
}

void Editor::copy_control() {
    if (!selected()) return;
    const int copy = static_cast<int>(profile_.controls.size());
    change([&](Profile& p) { anycockpit::copy_control(p, cockpit_.selected(), cockpit_); });
    if (copy < static_cast<int>(profile_.controls.size())) cockpit_.select(copy);
}

int Editor::heir_of(const Placement& p) const {
    const auto own = [&](const std::string& id) {
        std::vector<Binding> all;
        for (const Binding& b : profile_.bindings)
            if (b.channel.starts_with(id + ".")) all.push_back(b);
        return all;
    };
    if (own(p.id).empty()) return -1;
    const auto& types = cockpit_.types();
    for (int n = static_cast<int>(profile_.controls.size()) - 1; n >= 0 && profile_.controls[n].id != p.id; --n) {
        const Placement& c = profile_.controls[n];
        if (family_of(c.type, types) != family_of(p.type, types)) continue;
        // Not if the player has bound it already.
        if (std::any_of(added_.begin(), added_.end(), [&](const Added& a) { return a.control.id == c.id && a.bindings == own(c.id); })) return n;
    }
    return -1;
}

void Editor::remove_control(int heir) {
    if (!selected()) return;
    change([&](Profile& p) {
        const int which = cockpit_.selected();
        const std::string to = heir >= 0 ? p.controls[heir].id : "";
        Removed gone = anycockpit::remove_control(p, which);
        if (heir < 0) {
            if (!gone.bindings.empty()) removed_.push_back(std::move(gone));
            return;
        }
        const size_t n = static_cast<size_t>(heir > which ? heir - 1 : heir);
        nlohmann::json own = p.controls[n].params;
        for (const Added& a : added_)
            if (a.control.id == to)
                for (const auto& [key, value] : a.control.params.items())
                    if (own.contains(key) && own[key] == value) own.erase(key);  // as it was given, not chosen
        for (const char* key : {"size", "base_height", "base_length"})
            if (p.controls[n].params.contains(key)) own[key] = p.controls[n].params[key];
        if (take_over(p, n, gone, own, cockpit_.types())) say(tr("Bound like the deleted one"));
    });
    go(Page::Controls);
}

void Editor::set_target(const std::string& target) {
    change([&](Profile& p) { anycockpit::set_target(p, channel_, when_, target); });
}

void Editor::save(const std::filesystem::path& file) {
    if (is_template(library_.id_of(file))) return take_new(title_of(library_.id_of(file)), profile_);  // it stays as it is
    guarded([&] {
        // The examples have comments that saving would lose.
        auto backup = file;
        backup += ".bak";
        if (std::filesystem::exists(file) && !std::filesystem::exists(backup)) std::filesystem::copy_file(file, backup);
        write_file(file, to_text(profile_));
        file_ = file;
        saved_ = as_saved(), unsaved_ = false;
        say(tr("Saved"));
        remember();
    });
}

std::string Editor::as_saved() const {
    Profile p = profile_;
    arrange(p, cockpit_.types());  // as after every change
    return to_text(p);
}

void Editor::leave(std::function<void()> then) {
    if (!unsaved_) return then();
    const auto go_on = [this, then = std::move(then)] {
        go(Page::Profiles);  // where it stays if that fails
        then();
    };
    ask(tr("Save the changes?"), {tr("The profile \"{}\" has unsaved changes.", shown_name())}, tr("Save"), [this, go_on] {
        save(file_);
        if (!unsaved_) go_on();
    }, Page::Profiles);
    question_.other = tr("Do not save"), question_.other_action = go_on;
}

void Editor::load(const std::filesystem::path& file) {
    guarded([&] {
        Profile next = parse_profile(read_json(file), cockpit_.types());
        cockpit_.apply(next);
        profile_ = std::move(next);
        file_ = file;
        undo_.clear(), removed_.clear(), added_.clear();
        saved_ = as_saved(), unsaved_ = false;
        refresh();
        remember();
        go(Page::Main);
    });
}

void Editor::rename_profile(const std::string& name) {
    if (name == title_of(file_name())) return go(Page::Own);
    guarded([&] {
        file_ = library_.file(library_.rename(file_name(), name));
        profile_.name = name;
        for (Profile& p : undo_) p.name = name;
        if (unsaved_) remember();
        else save(file_);  // the name is in the file too
        go(Page::Own);
    });
}

void Editor::remove_profile() {
    const std::string name = file_name();
    const auto& all = library_.names();
    // Another one for the same game rather than any.
    auto next = std::find_if(all.begin(), all.end(), [&](const std::string& n) { return n != name && game_of(n) == game_of(name); });
    if (next == all.end()) next = std::find_if(all.begin(), all.end(), [&](const std::string& n) { return n != name; });
    if (next == all.end() && library_.templates().empty()) return;
    const auto other = library_.file(next == all.end() ? library_.templates().front().id : *next);
    load(other);
    if (file_ != other) return;  // it is damaged, and that has been said
    guarded([&] {
        library_.remove(name);
        remember();
        go(Page::Profiles);
    });
}

// ---- the menu

void Editor::go(Page page) {
    if (page != Page::Channel && page != Page::Axis && page != Page::Button && page != Page::Key && page != Page::Xbox && page != Page::When) {
        const bool filtered = only_this_ || signal_ >= 0;
        only_this_ = false;
        signal_ = -1;
        channel_.clear();
        when_.clear();
        if (filtered) refresh();
    }
    if (page_ == Page::Controls) controls_top_ = menu_.top();
    page_ = page;
    named_ = 0;
    follower_.clear(), search_.reset();
    typing_ = naming_profile_ = false;
    naming_game_ = NamingGame::No;
    if (page == Page::Profiles) {
        library_.refresh();
        const std::string running = game_.empty() ? "" : library_.folder_for(game_);
        const auto games = library_.games();
        const bool ready = std::find(games.begin(), games.end(), running) != games.end();
        open_shelf(ready || !game_of(file_name()).empty() ? Shelf::Games : is_template(file_name()) ? Shelf::Templates : Shelf::Others);
    }
    if (page == Page::Window) windows_ = open_windows_ ? open_windows_() : std::vector<WindowName>{};
    if (page != Page::Profiles) menu_.scroll_to(page == Page::Controls ? controls_top_ : 0);
    filling_.clear();
}

void Editor::follow(int used) {
    if (only_this_ || signal_ >= 0) return;  // a control is being bound in the game
    const bool same = used == cockpit_.selected();
    // On these something is under way that belongs to one control.
    const bool busy = (page_ >= Page::Channel && page_ <= Page::Xbox) || page_ == Page::When || page_ == Page::Name || page_ == Page::Confirm || page_ == Page::Window || page_ == Page::Marks || page_ == Page::Follow || page_ == Page::Colors;
    if (busy && (shown_ || same)) return;
    cockpit_.select(used);
    if (page_ <= Page::Add || (busy && tab() == Tab::Control)) go(Page::Control);
}

Editor::Tab Editor::tab() const {
    if (page_ == Page::Confirm) return question_.back == Page::Profiles || question_.back == Page::Own ? Tab::Profile : Tab::Control;
    if (page_ == Page::Name) return naming_profile_ ? Tab::Profile : Tab::Control;
    if (page_ == Page::When || page_ == Page::Dress || page_ == Page::Size || page_ == Page::Window || page_ == Page::Marks || page_ == Page::Follow || page_ == Page::Undock || (page_ == Page::Colors && colors_from_ == Page::Dress)) return Tab::Control;
    if (page_ == Page::Add) return filling_.empty() ? Tab::Cockpit : Tab::Control;
    return page_ <= Page::Controls ? Tab::Cockpit : page_ <= Page::Xbox ? Tab::Control : page_ == Page::Profiles || page_ == Page::Own || page_ == Page::Games ? Tab::Profile : page_ == Page::General ? Tab::General : Tab::Look;
}

void Editor::build() {
    if (((page_ > Page::Control && page_ <= Page::Xbox) || (page_ == Page::Name && !naming_profile_) || page_ == Page::When) && !selected()) go(Page::Control);
    if (page_ == Page::Colors && colors_from_ == Page::Dress && !(selected() && selected()->cover)) go(Page::Dress);  // another one was selected, or it is undone
    if ((page_ == Page::Dress || page_ == Page::Size || page_ == Page::Marks) && !selected()) go(Page::Control);
    if (page_ == Page::Follow && !(selected() && !cockpit_.instances()[cockpit_.selected()].control->followers().empty())) go(Page::Control);
    if (page_ == Page::Undock && !(selected() && !joined_to(selected()->id).empty())) go(Page::Control);
    if (page_ == Page::Window && !(selected() && cockpit_.instances()[cockpit_.selected()].control->screen())) go(Page::Control);
    menu_.clear();
    pictured_.clear();
    title_.clear();
    back_ = nullptr;
    struct { std::string name; Page page; float width; } const tabs[] = {
        {tr("Cockpit"), Page::Main, 1.75f}, {tr("Control"), Page::Control, 1.85f}, {tr("Look"), Page::Look, 1.2f}, {tr("Profile"), Page::Profiles, 1.8f}, {tr("Settings"), Page::General, 2.0f}};
    float x = 1.25f;
    for (int i = 0; i < 5; ++i) {
        menu_.button(0, x, x + tabs[i].width, tabs[i].name, [this, page = tabs[i].page] { go(page); }, static_cast<Tab>(i) == tab());
        x += tabs[i].width;
    }
    menu_.button(0, x, 10.75f, "×", [this] { shown_ = false; });
    switch (page_) {
        case Page::Main: main_page(); break;
        case Page::Controls: header(tr("All controls"), Page::Main); controls_list(); break;
        case Page::Add: add_page(); break;
        case Page::Control: control_page(); break;
        case Page::Settings: settings_page(); break;
        case Page::Curves: curves_page(); break;
        case Page::Bindings: bindings_page(); break;
        case Page::Channel: channel_page(); break;
        case Page::Axis: axis_page(); break;
        case Page::Button: button_page(); break;
        case Page::Key: key_page(); break;
        case Page::Xbox: xbox_page(); break;
        case Page::Look: look_page(); break;
        case Page::Colors: colors_page(); break;
        case Page::Gloves: gloves_page(); break;
        case Page::Profiles: profiles_page(); break;
        case Page::Own: own_page(); break;
        case Page::Games: games_page(); break;
        case Page::Materials: materials_page(); break;
        case Page::Name: name_page(); break;
        case Page::When: when_page(); break;
        case Page::Follow: follow_page(); break;
        case Page::Undock: undock_page(); break;
        case Page::Confirm: confirm_page(); break;
        case Page::Dress: dress_page(); break;
        case Page::Size: size_page(); break;
        case Page::Marks: marks_page(); break;
        case Page::General: general_page(); break;
        case Page::Window: window_page(); break;
    }
    const std::string hint = pointed_hint();
    menu_.text(kTitleRow, 0.2f, 11.8f, status_left_ > 0 ? status_ : hint.empty() ? title_ : hint);
    menu_.button(kLastRow, 1.3f, 4.4f, tr("← Back"), back_);
    menu_.button(kLastRow, 4.4f, 7.6f, tr("Undo"), undo_.empty() ? nullptr : Menu::Action([this] {
        Profile last = std::move(undo_.back());
        undo_.pop_back();
        typing_ = false;
        change([&](Profile& p) { p = last; }, false);
    }));
    if (is_template(file_name())) {
        menu_.hint(kLastRow, 7.6f, 10.7f, tr("It becomes a profile of yours; the template stays as it is"));
        // Without a running game the player says what it is for.
        menu_.button(kLastRow, 7.6f, 10.7f, tr("Save"), [this] { with_own([this] { if (game_.empty()) go(Page::Games), status_left_ = 0; }); });
    } else menu_.button(kLastRow, 7.6f, 10.7f, unsaved_ ? tr("Save") : tr("Saved"), unsaved_ ? Menu::Action([this] { save(file_); }) : nullptr);
}

std::string Editor::pointed_hint() const {
    for (const int hand : {1, 0}) {
        const Cockpit::Pointer& p = cockpit_.pointer(hand);
        if (p.instance != Cockpit::kMenu) continue;
        if (const std::string hint = menu_.hint_at(inverse(pose_).apply(p.at)); !hint.empty()) return hint;
    }
    return "";
}

void Editor::ask(const std::string& title, std::vector<std::string> lines, const std::string& yes, Menu::Action action, Page back) {
    go(Page::Confirm);
    question_ = {std::move(lines), title, yes, std::move(action), back};
}

void Editor::confirm_page() {
    header(question_.title, question_.back);
    for (size_t i = 0; i < question_.lines.size(); ++i) menu_.text(3 + static_cast<int>(i), 0, 12, question_.lines[i]);
    menu_.button(6, 0, 6, question_.yes, question_.action);
    menu_.button(6, 6, 12, tr("Cancel"), [this] { go(question_.back); });
    if (!question_.other.empty()) menu_.button(7, 0, 12, question_.other, question_.other_action);
}

void Editor::header(const std::string& title) { title_ = title; }

void Editor::header(const std::string& title, Page back) {
    title_ = title;
    back_ = [this, back] { go(back); };
}

}  // namespace anycockpit
