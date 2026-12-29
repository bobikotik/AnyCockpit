// Binding the channels of a control, on the tab "Control".
#include "editor/editor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/language.h"
#include "editor/assign.h"
#include "editor/changes.h"
#include "editor/layout.h"

namespace {
constexpr const char* kModifiers[] = {"Ctrl", "Shift", "Alt"};
}

namespace anycockpit {

void Editor::bindings_page() {
    const Placement p = *selected();
    header(tr("{}: bindings", display_name(p)), Page::Control);
    Channels channels;
    cockpit_.instances()[cockpit_.selected()].control->publish(p.id, channels);
    const nlohmann::json params = all_params(cockpit_.types().at(p.type), p.params);
    std::vector<std::string> names;
    for (const auto& [name, c] : channels)
        if (!is_unused(name, params)) names.push_back(name);
    std::stable_sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return channel_rank(a) < channel_rank(b); });
    std::vector<Entry> entries;
    for (const std::string& name : names)
        entries.push_back({called(name) + ": " + targets_of(name), [this, name] {
            open_channel(name);
        }});
    const bool can = !cockpit_.instances()[cockpit_.selected()].control->followers().empty();
    add_list(menu_, entries, 2, kFirstRow, can ? kRows - 1 : kRows);
    if (can) menu_.button(kFirstRow + kRows - 1, 0, 12, tr("Follow a real joystick or throttle"), [this] { go(Page::Follow); });
}

// With conditions: the one that is met now, or else the first.
void Editor::open_channel(const std::string& channel) {
    go(Page::Channel);
    channel_ = channel;
    when_.clear();
    const Channels now = cockpit_.channels();
    bool first = true;
    for (const Binding& b : profile_.bindings) {
        if (b.channel != channel) continue;
        const auto gate = now.find(b.when);
        const bool met = gate != now.end() && gate->second.value > 0.5f;
        if (first || met) when_ = b.when;
        first = false;
        if (met) break;
    }
}

// What the channel does while other controls stand so or so. The whole table is seen at once.
void Editor::when_page() {
    header(tr("{}: depends on", called(channel_)), Page::Channel);
    const auto entry = [this](const std::string& when, const std::string& name) {
        const bool bound = std::any_of(profile_.bindings.begin(), profile_.bindings.end(), [&](const Binding& b) { return b.channel == channel_ && b.when == when; });
        return Entry{bound ? name + ": " + targets_of(channel_, &when) : name, [this, when] { go(Page::Channel); when_ = when; refresh(); }, when == when_};
    };
    std::vector<Group> all{{tr("Nothing"), {entry("", tr("Always"))}}};
    std::vector<std::string> known{""};
    for (const Cockpit::Instance& i : cockpit_.instances()) {
        const Behavior& b = behavior(i.type.behavior);
        if (!b.stands) continue;
        const nlohmann::json params = all_params(i.type, i.params);
        Channels channels;
        i.control->publish(i.id, channels);
        std::vector<std::string> names;
        for (const auto& [name, c] : channels)
            if (b.stands(name, params) && !is_unused(name, params)) names.push_back(name);
        if (names.empty()) continue;
        std::stable_sort(names.begin(), names.end(), [](const auto& x, const auto& y) { return channel_rank(x) < channel_rank(y); });
        const std::string label = i.params.value("label", "");
        const Placement* own = find_control(profile_, i.id);
        Group g{label.empty() && own ? display_name(*own) : label, {}};
        for (const std::string& name : names) g.entries.push_back(entry(name, called(name))), known.push_back(name);
        const bool used = std::any_of(profile_.bindings.begin(), profile_.bindings.end(), [&](const Binding& x) { return x.channel == channel_ && x.when.starts_with(i.id + "."); });
        all.insert(used ? all.begin() + 1 : all.end(), g);  // what it depends on already is seen without scrolling
    }
    Group other{tr("Others"), {}};  // written in the file, or left by a control that is gone
    for (const Binding& b : profile_.bindings)
        if (b.channel == channel_ && std::find(known.begin(), known.end(), b.when) == known.end()) other.entries.push_back(entry(b.when, stand_name(b.when))), known.push_back(b.when);
    if (!other.entries.empty()) all.push_back(other);
    add_groups(menu_, all, kFirstRow, kRows);
}

void Editor::channel_page() {
    const auto whole = std::find_if(profile_.bindings.begin(), profile_.bindings.end(), [&](const Binding& b) { return b.channel == channel_ && b.when == when_; });
    const bool bound = whole != profile_.bindings.end();
    header(called(channel_), Page::Bindings);
    menu_.text(2, 0, 6, tr("Now: {}", targets_of(channel_, &when_)));
    menu_.hint(2, 6, 12, tr("Always, or only while another control stands so"));
    menu_.button(2, 6, 12, when_.empty() ? tr("Works: always") : tr("When {}", stand_name(when_)), [this] { go(Page::When); }, !when_.empty());
    menu_.button(3, 0, 6, tr("Joystick axis"), [this] { go(Page::Axis); });
    menu_.button(3, 6, 12, tr("Joystick button"), [this] {
        button_device_ = 1;
        button_number_ = 1;
        for (const Binding& b : profile_.bindings)
            if (b.channel == channel_ && b.when == when_ && std::sscanf(b.target.c_str(), "vjoy:%d:button:%d", &button_device_, &button_number_) == 2) break;
        go(Page::Button);
    });
    menu_.button(4, 0, 6, tr("Key"), [this] { go(Page::Key); });
    menu_.button(4, 6, 12, tr("Xbox gamepad"), [this] { go(Page::Xbox); });
    menu_.button(5, 0, 6, tr("Remove the binding"), bound ? Menu::Action([this] { set_target(""); }) : nullptr);
    if (bound) menu_.hint(5, 6, 12, tr("If the game answers the wrong way round"));
    if (bound)
        menu_.button(5, 6, 12, whole->invert ? tr("Inverted: yes") : tr("Inverted: no"), [this] {
            change([&](Profile& p) {
                for (Binding& b : p.bindings)
                    if (b.channel == channel_ && b.when == when_) b.invert = !b.invert;
            });
        }, whole->invert);
    menu_.text(6, 0, 12, tr("To bind it in the menu of the game:"));
    menu_.hint(7, 0, 12, tr("So the game does not take another axis by mistake"));
    menu_.button(7, 0, 12, only_this_ ? tr("The game gets only this") : tr("Send only this to the game"), [this] {
        only_this_ = !only_this_;
        refresh();
    }, only_this_);
    std::string signal = tr("Send a signal in 3 s");
    if (signal_ >= 0) signal = signal_ < kSignalDelay ? tr("Signal in {} s", std::to_string(static_cast<int>(std::ceil(kSignalDelay - signal_)))) : tr("Sending the signal");
    menu_.hint(8, 0, 12, tr("Time to press \"assign\" in the game; then the signal comes"));
    menu_.button(8, 0, 12, signal, [this] {
        signal_ = 0;
        refresh();
    }, signal_ >= 0);
}

void Editor::axis_page() {
    header(tr("{}: axis", called(channel_)), Page::Channel);
    std::vector<Entry> entries;
    for (int device = 1; device <= 2; ++device)
        for (const std::string& axis : kVJoyAxes) {
            const std::string t = "vjoy:" + std::to_string(device) + ":axis:" + axis, user = user_of(profile_, t);
            entries.push_back({user.empty() || user == channel_ ? std::to_string(device) + ": " + axis : tr("{} (taken)", std::to_string(device) + ": " + axis),
                               [this, t] { set_target(t); }, user == channel_});
        }
    add_list(menu_, entries, 4, 2, 7);
}

void Editor::button_page() {
    header(tr("{}: button", called(channel_)), Page::Channel);
    const auto target = [this] { return "vjoy:" + std::to_string(button_device_) + ":button:" + std::to_string(button_number_); };
    const auto by = [this](int n) { return [this, n] { button_number_ = std::clamp(button_number_ + n, 1, 128); }; };
    menu_.text(2, 0, 6, tr("vJoy device"));
    for (int d = 1; d <= 2; ++d)
        menu_.button(2, 3.0f + 3 * static_cast<float>(d), 6.0f + 3 * static_cast<float>(d), std::to_string(d), [this, d] { button_device_ = d; }, d == button_device_);
    menu_.button(4, 0, 2, "-10", by(-10));
    menu_.button(4, 2, 4, "-1", by(-1));
    menu_.text(4, 4, 8, tr("Button {}", std::to_string(button_number_)));
    menu_.button(4, 8, 10, "+1", by(1));
    menu_.button(4, 10, 12, "+10", by(10));
    const std::string user = user_of(profile_, target());
    menu_.text(5, 0, 12, user.empty() ? tr("Free") : user == channel_ ? tr("Bound to this") : tr("Taken by {}", user));
    menu_.button(6, 0, 6, tr("First free one"), [this] {
        const std::string t = free_button(profile_, button_device_);
        if (!t.empty()) button_number_ = std::stoi(t.substr(t.rfind(':') + 1));
    });
    menu_.button(6, 6, 12, tr("Bind"), [this, target] {
        set_target(target());
        go(Page::Channel);
    }, user == channel_);
}

void Editor::key_page() {
    header(tr("{}: key", called(channel_)), Page::Channel);
    for (int i = 0; i < 3; ++i)
        menu_.button(2, 4.0f * static_cast<float>(i), 4.0f * static_cast<float>(i + 1), kModifiers[i], [this, i] { modifiers_[i] = !modifiers_[i]; }, modifiers_[i]);
    std::vector<Entry> entries;
    for (const std::string& key : kKeyNames) {
        std::string t = "key:";
        for (int i = 0; i < 3; ++i)
            if (modifiers_[i]) t += std::string(kModifiers[i]) + "+";
        t += key;
        entries.push_back({key, [this, t] { set_target(t); go(Page::Channel); }, user_of(profile_, t) == channel_});
    }
    add_list(menu_, entries, 6, 3, 6);
}

void Editor::xbox_page() {
    header(called(channel_) + ": Xbox", Page::Channel);
    std::vector<Entry> entries;
    const auto add = [&](const std::string& kind, const std::string& name) {
        const std::string t = "xbox:1:" + kind + ":" + name, user = user_of(profile_, t);
        entries.push_back({kind == "axis" ? tr("axis {}", name) : name, [this, t] { set_target(t); }, user == channel_});
    };
    for (const std::string& a : kXboxAxes) add("axis", a);
    for (const std::string& b : kXboxButtons) add("button", b);
    add_list(menu_, entries, 4, 2, 7);
}

}  // namespace anycockpit
