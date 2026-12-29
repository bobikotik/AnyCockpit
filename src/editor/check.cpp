#include "editor/check.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

#include "controls/control.h"
#include "controls/size.h"
#include "core/board.h"
#include "core/device.h"
#include "editor/changes.h"
#include "core/grid.h"
#include "core/keys.h"
#include "core/steps.h"
#include "editor/assign.h"

namespace anycockpit {

using nlohmann::json;

namespace {

using Kind = Finding::Kind;

constexpr float kArm = 0.80f;  // metres from the shoulder
constexpr float kBehind = 0.10f;
constexpr float kFacing = 0.2f;  // cosine between the way a button faces and the direction to the eyes
constexpr float kSmall = 0.050f, kSmallGap = 0.040f, kHeldGap = 0.16f;

// Read by many behaviours, but neither in control.json nor on a page of the menu.
const std::set<std::string> kMoreParams{"label", "response", "size", "base_height", "base_length", "follows"};

template <typename T> bool has(const std::vector<T>& all, const T& one) { return std::find(all.begin(), all.end(), one) != all.end(); }

std::string trimmed(float v) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", v);
    std::string s = text;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}

bool is_axis_target(const std::string& target) { return target.find(":axis:") != std::string::npos; }

std::string wrong_target(const std::string& t) {  // "" if it is right
    if (t.starts_with("key:")) return parse_steps(t.substr(4)) ? "" : "there is no such key";
    std::vector<std::string> part;
    std::stringstream s(t);
    for (std::string p; std::getline(s, p, ':');) part.push_back(p);
    if (part.size() != 4 || (part[0] != "vjoy" && part[0] != "xbox") || (part[2] != "axis" && part[2] != "button"))
        return "expected vjoy:1:axis:X, vjoy:1:button:5, xbox:1:axis:LX, xbox:1:button:A or key:LCtrl+G";
    const bool xbox = part[0] == "xbox", axis = part[2] == "axis";
    if (part[1] != "1" && (xbox || part[1] != "2")) return xbox ? "there is one gamepad: xbox:1" : "there are two vJoy devices: vjoy:1 and vjoy:2";
    if (axis) return has(xbox ? kXboxAxes : kVJoyAxes, part[3]) ? "" : "there is no such axis";
    if (xbox) return has(kXboxButtons, part[3]) ? "" : "there is no such button";
    const bool digits = !part[3].empty() && part[3].size() <= 3 && std::all_of(part[3].begin(), part[3].end(), [](char c) { return c >= '0' && c <= '9'; });
    return digits && std::stoi(part[3]) >= 1 && std::stoi(part[3]) <= 128 ? "" : "vJoy buttons: 1..128";
}

}  // namespace

std::vector<Finding> check_profile(const json& file, const std::map<std::string, ControlType>& types) {
    std::vector<Finding> found;
    const auto add = [&](Kind kind, const std::string& text) { found.push_back({kind, text}); };
    Profile p;
    try {
        p = parse_profile(file, types);
    } catch (const std::exception& e) {
        add(Kind::Error, std::string("cannot be read: ") + e.what());
        return found;
    }

    // Misspelled fields are silently ignored when a profile is loaded.
    const auto fields = [&](const json& object, const std::set<std::string>& known, const std::string& where) {
        for (const auto& [key, value] : object.items())
            if (!known.count(key)) add(Kind::Warning, where + ": unknown field \"" + key + "\", it has no effect");
    };
    std::set<std::string> whole{"version", "name", "kind", "about", "order", "games", "controls", "bindings"};
    for (const std::string& f : taste_fields()) whole.insert(f);
    fields(file, whole, "profile");
    for (const json& c : file.at("controls")) fields(c, {"id", "type", "position", "rotation", "params", "panel", "slot", "edge", "own_edge", "place", "angle", "style", "material", "material_colors", "opacity", "hand_opacity"}, c.value("id", ""));
    for (const json& b : file.at("bindings")) fields(b, {"channel", "target", "invert", "part", "when"}, b.value("channel", ""));

    Channels channels;
    std::map<std::string, json> params;  // by id
    std::map<std::string, std::unique_ptr<IControl>> controls;
    std::map<std::string, Pose> places;  // with the size
    std::map<std::string, float> sizes;
    std::set<std::string> followers;  // of a real joystick
    std::vector<Binding> bindings = p.bindings;
    for (const Placement& c : p.controls) {
        const auto type = types.find(c.type);
        if (type == types.end()) {
            add(Kind::Error, c.id + ": there is no control type \"" + c.type + "\"");
            continue;
        }
        std::set<std::string> known = kMoreParams;
        for (const auto& [key, value] : type->second.params.items()) known.insert(key);
        const Behavior& kind = behavior(type->second.behavior);
        for (const Setting& s : kind.settings) known.insert(s.key);
        for (const Setting& s : kind.mark_settings) known.insert(s.key);
        known.insert(kind.more.begin(), kind.more.end());
        fields(c.params, known, c.id + ", params");
        params[c.id] = all_params(type->second, c.params);
        try {
            sizes[c.id] = size_of(c, p.controls);
            const Sized now = sized(params[c.id], sizes[c.id]);
            places[c.id] = c.pose * scaled(now.whole);
            controls[c.id] = make_control(type->second.behavior, now.params);
        } catch (const std::exception& e) {
            add(Kind::Error, c.id + ": " + e.what());
            continue;
        }
        try {
            const auto can = controls[c.id]->followers();
            for (const auto& [name, source] : follow_from(c.params).sources) {
                if (std::find(can.begin(), can.end(), name) == can.end()) add(Kind::Warning, c.id + ", follows: there is no \"" + name + "\" that can follow a real joystick");
                else followers.insert(c.id);
            }
        } catch (const std::exception& e) {
            add(Kind::Error, c.id + ": " + e.what());
        }
        controls[c.id]->publish(c.id, channels);
        for (Binding& b : controls[c.id]->default_bindings(c.id))
            if (std::none_of(p.bindings.begin(), p.bindings.end(), [&](const Binding& o) { return o.channel == b.channel; })) bindings.push_back(std::move(b));

        // Its place. The head is at the origin and looks along -Z.
        if (is_grid(type->second)) continue;
        const GripPoint grip = controls[c.id]->grip();
        const bool held = grip.radius > 0;
        const Vec3 at = places[c.id].apply(held ? grip.center : type->second.center);
        const float left = length(at - Vec3{-0.18f, -0.2f, 0.05f}), right = length(at - Vec3{0.18f, -0.2f, 0.05f});
        if (std::min(left, right) > kArm) add(Kind::Warning, c.id + ": out of reach, from the shoulder " + trimmed(std::min(left, right)) + " m");
        if (at.z > kBehind) add(Kind::Warning, c.id + ": is behind the back");
        if (!controls[c.id]->pads().empty() && behavior(type->second.behavior).section != Section::Trinkets && dot(c.pose.rotate({0, 1, 0}), at * (-1 / std::max(length(at), 0.01f))) < kFacing)
            add(Kind::Warning, c.id + ": faces away from the eyes, its label cannot be read; the second number of rotation is the tilt");
        for (const Placement& o : p.controls) {
            if (&o == &c) break;
            const auto other = controls.find(o.id);
            if (other == controls.end() || is_grid(types.at(o.type))) continue;
            const GripPoint g = other->second->grip();
            if ((g.radius > 0) != held) continue;
            const bool small = type->second.radius <= kSmall && types.at(o.type).radius <= kSmall;
            const float gap = length(at - places[o.id].apply(held ? g.center : types.at(o.type).center));
            if (held ? gap < std::min(kHeldGap, grip.radius + g.radius) : small && gap < kSmallGap * std::min({1.0f, sizes[c.id], sizes[o.id]})) add(Kind::Warning, c.id + " and " + o.id + ": too close, " + trimmed(gap) + " m");
        }
    }
    for (const Placement& c : p.controls) {
        const auto written = std::find_if(file.at("controls").begin(), file.at("controls").end(), [&](const json& j) { return j.value("id", "") == c.id; });
        const std::string panel = written->value("panel", "");
        const bool placed = written->contains("place") || written->contains("edge") || written->contains("angle");
        if (placed && c.board.empty()) add(Kind::Warning, c.id + ": cannot stand so on \"" + panel + "\": \"place\" needs a panel with \"layout\": \"free\", and only panels are joined with \"edge\" and \"angle\"");
        else if (placed && written->contains("place") && (std::fabs(vec3((*written)["place"]).x - c.mount.x) > 0.001f || (c.mount.edge == Edge::None && std::fabs(vec3((*written)["place"]).y - c.mount.z) > 0.001f)))
            add(Kind::Warning, c.id + ": its \"place\" is outside of \"" + panel + "\", moved to the edge");
        if (placed) continue;
        if (!c.board.empty() && written->contains("slot")) add(Kind::Warning, c.id + ": \"" + panel + "\" has no cells, it needs a \"place\" instead of a \"slot\"");
        else if (!panel.empty() && c.panel.empty() && c.board.empty()) add(Kind::Warning, c.id + ": there is no panel \"" + panel + "\" or no room on it");
        else if (!panel.empty() && written->contains("slot") && ((*written)["slot"][0] != c.slot.column || (*written)["slot"][1] != c.slot.row))
            add(Kind::Warning, c.id + ": there is no such cell or it is taken, moved to another one");
    }

    bool vjoy = false, xbox = false;
    std::map<std::string, std::set<std::string>> users;
    for (const Binding& b : bindings) {
        const std::string name = b.channel + " -> " + b.target;
        vjoy = vjoy || b.target.starts_with("vjoy:");
        xbox = xbox || b.target.starts_with("xbox:");
        if (const std::string wrong = wrong_target(b.target); !wrong.empty()) add(Kind::Error, name + ": " + wrong);
        const auto channel = channels.find(b.channel);
        if (channel == channels.end()) {
            add(Kind::Error, name + ": there is no such channel");
            continue;
        }
        if (!b.when.empty() && !channels.count(b.when)) add(Kind::Error, name + ": \"when\": there is no channel \"" + b.when + "\"");
        const std::string id = b.channel.substr(0, b.channel.find('.'));
        if (followers.count(id)) continue;
        if (!b.when.empty() && followers.count(b.when.substr(0, b.when.find('.')))) add(Kind::Warning, name + ": \"when\": that control follows a real joystick and gives nothing");
        const bool axis = channel->second.kind == ChannelKind::Axis;
        if (axis && !is_axis_target(b.target) && b.part == 0) add(Kind::Warning, name + ": an axis on a button without \"part\" works in one direction only");
        if (axis && b.part == 0 && (b.target.ends_with(":LT") || b.target.ends_with(":RT")))
            add(Kind::Warning, name + ": at rest the trigger will be half pressed, \"part\" is needed");
        if (b.part != 0 && params[id].value("mode", "") == "one-sided" && channel->second.kind == ChannelKind::Slider)
            add(Kind::Warning, name + ": \"part\" uses only half of the travel of a one-sided throttle");
        if (b.part != 0 && b.invert) add(Kind::Warning, name + ": \"invert\" has no effect together with \"part\"");
        if (is_unused(b.channel, params[id])) add(Kind::Note, name + ": will not work with these settings of the control");
        users[b.target].insert(b.channel);
    }
    for (const auto& [target, by] : users) {
        if (by.size() < 2) continue;
        std::string all;
        for (const std::string& channel : by) all += (all.empty() ? "" : ", ") + channel;
        add(Kind::Note, target + ": from several channels (" + all + "), is that intended?");
    }
    if (vjoy && xbox) add(Kind::Note, "the game will see both a vJoy joystick and an Xbox gamepad");
    for (const auto& [id, control] : controls) {
        if (followers.count(id)) {
            add(Kind::Note, id + ": follows a real joystick, its bindings are not used");
            continue;
        }
        Channels own;
        control->publish(id, own);
        std::string free;
        for (const auto& [channel, value] : own) {
            const bool bound = std::any_of(bindings.begin(), bindings.end(), [&](const Binding& b) { return b.channel == channel; });
            // The ways to use a control with marks: only what is missing from one that is used is worth a note.
            const std::string stem = channel.substr(0, channel.find_last_of('_'));
            const bool other_way = behavior(params[id].value("behavior", "")).marks && std::none_of(bindings.begin(), bindings.end(), [&](const Binding& b) {
                return channel.find_last_of('_') == std::string::npos ? false : b.channel.starts_with(stem + "_");
            }) && std::any_of(bindings.begin(), bindings.end(), [&](const Binding& b) { return b.channel.starts_with(id + "."); });
            if (!bound && !other_way && !is_unused(channel, params[id]) && !channel.ends_with(".rest") && !channel.ends_with(".flip")) free += (free.empty() ? "" : ", ") + channel;
        }
        const bool any = std::any_of(bindings.begin(), bindings.end(), [&](const Binding& b) { return b.channel.starts_with(id + "."); });
        if (!any && !own.empty()) add(Kind::Warning, id + ": is not bound to anything");
        else if (!free.empty()) add(Kind::Note, id + ": free: " + free);
    }
    if (p.games.empty()) add(Kind::Note, "no \"games\": the profile will not load by itself together with the game");
    std::stable_sort(found.begin(), found.end(), [](const Finding& a, const Finding& b) { return a.kind < b.kind; });
    return found;
}

std::string describe(const std::map<std::string, ControlType>& types) {
    std::ostringstream s;
    s << "# Reference: controls, channels, targets\n\n"
         "Made by `AnyCockpit-cli.exe --describe templates\\REFERENCE.md`, do not edit by hand.\n\n"
         "The name of a channel is the `id` of the control, a dot and the name from the table: for a joystick with `\"id\": \"stick\"` roll is `stick.x`.\n"
         "An axis runs from -1 to 1 and rests at 0, a slider from 0 to 1, a button is 0 or 1.\n"
         "Every control has `size` in `params`: 0.6 to 2, normally 1; what has a handle for the hand is best at 1.3 at most. A joystick, throttle or collective keeps its handle, only the base and the way of a throttle change. Its base has `base_height` too, 0.1 (flat) to 1.5, and that of a throttle or a mode lever `base_length`, 0.5 to 1.5, which is also the length of the travel; normally 1. "
         "What stands on a panel has the size of the panel.\n";
    for (const auto& [id, type] : types) {
        const Behavior& b = behavior(type.behavior);
        const auto control = make_control(type.behavior, type.params);
        s << "\n## `" << id << "` — " << type.name << "\n\n";
        const float radius = control->radius() > 0 ? control->radius() : type.radius;
        s << (control->grip().radius > 0 ? "Held by the hand." : is_grid(type) ? "Carries other controls, in cells or anywhere on it, and other panels are joined to its edges." : control->screen() ? control->pads().empty() ? "Shows a window of the desktop, only to look at." : "Shows a window of the desktop; its keys are pressed with a finger or the ray." : "Pressed with a finger or the ray.")
          << (control->grip().radius > 0 && !control->pads().empty() ? " Pressed with the trigger of that hand, a finger or the ray." : "") << (control->pinch().radius > 0 ? " Its lever can be taken with the trigger and moved." : "") << (is_grid(type) || !b.on_panels ? "" : type.cells.columns * type.cells.rows == 1 ? " Fits a cell of a panel."
                 : " Takes " + std::to_string(type.cells.columns) + " × " + std::to_string(type.cells.rows) + " cells of a panel; its slot is the far left one.") << " Lies within a sphere with a radius of " << trimmed(radius) << " m.\n";
        if (!control->default_bindings("").empty()) {
            s << "\nEvery key is already bound to the same key, no `bindings` are needed.\n";
            continue;
        }
        Channels channels;
        control->publish("", channels);  // ".x"
        make_control(type.behavior, all_params(type, b.all_channels))->publish("", channels);
        std::vector<std::string> names;
        for (const auto& [name, c] : channels) names.push_back(name);
        std::stable_sort(names.begin(), names.end(), [](const auto& a, const auto& b) { return channel_rank(a) < channel_rank(b); });
        if (!names.empty()) s << "\n| Channel | Kind | What it is |\n|---|---|---|\n";
        for (const std::string& name : names) {
            const ChannelKind kind = channels[name].kind;
            s << "| `" << name.substr(1) << "` | " << (kind == ChannelKind::Axis ? "axis" : kind == ChannelKind::Slider ? "slider" : "button") << " | "
              << channel_name(name) << (is_unused(name, type.params) ? " (with another setting)" : "") << " |\n";
        }
        const auto tunables = control->tunables();
        if (b.settings.empty() && tunables.empty()) continue;
        s << "\nSettings in `params`:\n\n";
        for (const Setting& set : b.settings) {
            // This model cannot have it.
            if (!set.needs_key.empty() && !type.params.contains(set.needs_key) && std::none_of(b.settings.begin(), b.settings.end(), [&](const Setting& o) { return o.key == set.needs_key; })) continue;
            s << "- `" << set.key << "` — " << set.name << ": ";
            if (set.choices.empty()) s << trimmed(set.low) << ".." << trimmed(set.high);
            for (size_t i = 0; i < set.choices.size(); ++i) s << (i ? ", " : "") << "`" << set.choices[i].second.dump() << "` (" << set.choices[i].first << ")";
            if (type.params.contains(set.key) && !type.params[set.key].is_array()) s << "; normally `" << type.params[set.key].dump() << "`";
            if (!set.needs_key.empty()) s << "; only with `\"" << set.needs_key << "\": " << (set.needs_value == "true" || set.needs_value == "false" ? set.needs_value : '"' + set.needs_value + '"') << "`";
            s << "\n";
        }
        for (const Setting& set : b.mark_settings) {
            s << "- `" << set.key << "` — " << set.name << ", a list with an entry for each position: ";
            if (set.choices.empty()) s << trimmed(set.low) << ".." << trimmed(set.high);
            for (size_t i = 0; i < set.choices.size(); ++i) s << (i ? ", " : "") << "`" << set.choices[i].second.dump() << "`" << (i ? "" : " (normally)");
            s << "\n";
        }
        if (type.params.contains("label") && b.inscribed) s << "- `label` — what is written on it: `\"BEST PILOT\"`. In the menu up to " << kLongestInscription << " letters; it is broken into lines and sized by itself\n";
        else if (type.params.contains("label")) s << "- `label` — short and in capitals: `\"GEAR\"`\n";
        s << b.reference;
        if (const auto can = control->followers(); !can.empty()) {
            s << "- `follows` — repeats a real joystick, see below; what can follow:";
            for (size_t i = 0; i < can.size(); ++i) s << (i ? ", `" : " `") << can[i] << "`";
            s << "\n";
        }
        if (!tunables.empty()) {
            s << "- `response` — response of the axes, each has its own `deadzone`, `curve`, `gain`, `out_min`. Axes and normal values:";
            for (size_t i = 0; i < tunables.size(); ++i)
                s << (i ? ", " : " ") << "`" << tunables[i].key << "` (" << trimmed(tunables[i].response.deadzone) << ", " << trimmed(tunables[i].response.curve) << ", "
                  << trimmed(tunables[i].response.gain) << ", " << trimmed(tunables[i].response.out_min) << ")";
            s << "\n";
        }
    }
    const auto list = [&](const std::vector<std::string>& all) {
        for (size_t i = 0; i < all.size(); ++i) s << (i ? " " : "") << "`" << all[i] << "`";
        s << "\n";
    };
    s << "\n## A real joystick (`follows`)\n\n"
         "A joystick, throttle, collective or yoke of the cockpit can repeat a real one. Then the game gets nothing from it, no hand takes it, and its `bindings` rest. "
         "It is easiest set in the menu, by moving the real one. In `params`:\n\n"
         "```json\n\"follows\": {\"x\": {\"device\": \"Name in Windows\", \"axis\": \"X\"}, \"y\": {\"device\": \"Name in Windows\", \"axis\": \"Y\", \"invert\": true}, \"trigger\": {\"device\": \"Name in Windows\", \"button\": 1}}\n```\n\n"
         "Axes: ";
    for (size_t i = 0; i < kDeviceAxes.size(); ++i) s << (i ? " " : "") << "`" << kDeviceAxes[i] << "`";
    s << ", buttons from 1. `id` is written by the menu and tells two devices of one name apart. `\"travel\": 0.6` beside them: the real lever goes 60 % of the way of this one. `seat` is written by \"Put it into my hand\": the place of the player's head then, so that the control stays with the real one when the cockpit is moved. "
         "`AnyCockpit-cli.exe --joysticks` names the connected ones.\n";
    s << "\n## Targets (`target`)\n\n"
         "| Kind | Example | Allowed |\n|---|---|---|\n"
         "| Joystick axis | `vjoy:1:axis:X` | devices 1 and 2, eight axes |\n"
         "| Joystick button | `vjoy:1:button:5` | devices 1 and 2, buttons 1..128 |\n"
         "| Gamepad axis | `xbox:1:axis:LX` | LX, RX: + right; LY, RY: + up; LT, RT: -1 released, 1 pressed |\n"
         "| Gamepad button | `xbox:1:button:A` | |\n"
         "| Keys | `key:LCtrl+G` | a combination is joined with plus signs |\n"
         "| Keys in a row | `key:Home, PageUp, PageUp` | separated by commas, up to 0.1 s each; sent once when the channel comes on, not when the profile loads |\n\n";
    s << "Two controls can work as a pair: with `\"when\": \"kind.pos_2\"` a binding works only while that channel is on. So a rotary switch chooses what the switch beside it does:\n\n"
         "```json\n{\"channel\": \"step.up\", \"target\": \"key:H\", \"when\": \"kind.pos_1\"},\n{\"channel\": \"step.up\", \"target\": \"key:Y\", \"when\": \"kind.pos_2\"}\n```\n\n";
    s << "vJoy axes: ", list(kVJoyAxes);
    s << "\nXbox axes: ", list(kXboxAxes);
    s << "\nXbox buttons: ", list(kXboxButtons);
    s << "\nKeys: ", list(kKeyNames);
    return s.str();
}

}  // namespace anycockpit
