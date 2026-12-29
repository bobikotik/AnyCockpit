#include "core/config.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <set>
#include <stdexcept>

#include "core/grid.h"

namespace anycockpit {

using nlohmann::json;

Vec3 vec3(const json& a) {
    if (!a.is_array() || a.size() != 3) throw std::runtime_error("expected [x, y, z], got " + a.dump());
    return {a[0].get<float>(), a[1].get<float>(), a[2].get<float>()};
}

Pose pose_from_json(const json& o) {
    const Vec3 r = o.contains("rotation") ? vec3(o["rotation"]) : Vec3{};
    return with_angles(vec3(o.at("position")), {r.x, r.y, r.z});
}

Pose with_angles(Vec3 position, const Angles& a) {
    Pose p = rotation({0, 1, 0}, a.yaw) * rotation({1, 0, 0}, a.pitch) * rotation({0, 0, 1}, a.roll);
    p.p = position;
    return p;
}

Angles angles(const Pose& pose) {
    const auto& m = pose.m;
    if (std::fabs(m[1][2]) > 0.9999f)  // straight up or down: yaw and roll turn about the same axis
        return {std::atan2(-m[2][0], m[0][0]) * kDegreesPerRadian, m[1][2] < 0 ? 90.0f : -90.0f, 0};
    return {std::atan2(m[0][2], m[2][2]) * kDegreesPerRadian, std::asin(-m[1][2]) * kDegreesPerRadian, std::atan2(m[1][0], m[1][1]) * kDegreesPerRadian};
}

Pose snapped(const Pose& pose) {
    const auto to = [](float v, float step) { return std::round(v / step) * step; };
    const Angles a = angles(pose);
    return with_angles({to(pose.p.x, 0.005f), to(pose.p.y, 0.005f), to(pose.p.z, 0.005f)}, {to(a.yaw, 5), to(a.pitch, 5), to(a.roll, 5)});
}

std::filesystem::path utf8_path(const std::string& name) { return std::u8string(name.begin(), name.end()); }

json read_json(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    try {
        return json::parse(file, nullptr, true, true);  // comments allowed
    } catch (const std::exception& e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}

namespace {
// Without "cells" in the file they follow from the size of the model: a base is usually narrower than the whole.
Cells cells_from(const json& j, const ControlType& t) {
    Cells c;
    if (j.contains("cells")) {
        c.columns = j["cells"].at(0).get<int>();
        c.rows = j["cells"].at(1).get<int>();
    } else if (t.radius > 0.05f) {
        c.columns = std::clamp(static_cast<int>(std::ceil(1.4f * t.radius / Grid::kCellX)), 1, Grid::kMostColumns);
        c.rows = std::clamp(static_cast<int>(std::ceil(1.4f * t.radius / Grid::kCellZ)), 1, Grid::kMostRows);
        c.mount = {t.center.x, 0, t.center.z};
    }
    if (c.columns < 1 || c.columns > Grid::kMostColumns || c.rows < 1 || c.rows > Grid::kMostRows) throw std::runtime_error("cells must be [columns, rows] of a panel");
    if (j.contains("mount")) c.mount = vec3(j["mount"]);
    return c;
}
}  // namespace

ControlType parse_control_type(const std::string& type, const json& j, const std::filesystem::path& folder) {
    try {
        ControlType t;
        t.type = type;
        t.name = j.at("name").get<std::string>();
        t.variant = j.value("variant", "");
        t.variant_of = j.value("variant_of", "");
        t.behavior = j.at("behavior").get<std::string>();
        t.model = folder / j.value("model", "model.glb");
        t.center = vec3(j.at("bounds").at("center"));
        t.radius = j.at("bounds").at("radius").get<float>();
        if (!(t.radius > 0)) throw std::runtime_error("bounds.radius must be positive");
        t.cells = cells_from(j, t);
        if (j.contains("place")) t.place = vec3(j.at("place"));
        t.params = j;
        return t;
    } catch (const std::exception& e) {
        throw std::runtime_error("control '" + type + "': " + e.what());
    }
}

std::map<std::string, ControlType> load_control_types(const std::filesystem::path& folder, std::vector<std::string>* problems) {
    std::map<std::string, ControlType> types;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        const auto file = entry.path() / "control.json";
        if (!std::filesystem::exists(file)) continue;
        const std::string type = entry.path().filename().string();
        try {
            ControlType t = parse_control_type(type, read_json(file), entry.path());
            if (!std::filesystem::exists(t.model)) throw std::runtime_error("control '" + type + "': there is no " + t.model.filename().string());
            types[type] = std::move(t);
        } catch (const std::exception& e) {
            if (!problems) throw;
            problems->push_back(e.what());
        }
    }
    return types;
}

std::filesystem::path player_profiles(const std::filesystem::path& root) {
    const auto folder = root / "profiles";
    std::filesystem::create_directories(folder);
    return folder;
}

bool is_deleted(std::string folder) {
    std::transform(folder.begin(), folder.end(), folder.begin(), [](unsigned char c) { return c < 128 ? static_cast<char>(std::tolower(c)) : static_cast<char>(c); });
    return folder == kDeleted;
}

std::vector<std::string> profile_names(const std::filesystem::path& folder) {
    std::vector<std::string> games, all;
    std::error_code ignored;
    const auto text = [](const std::filesystem::path& p) {
        const auto s = p.u8string();
        return std::string(s.begin(), s.end());
    };
    const auto look = [&](const std::filesystem::path& where, const std::string& before, std::vector<std::string>& to) {
        std::vector<std::string> found;
        for (const auto& e : std::filesystem::directory_iterator(where, ignored))
            if (e.path().extension() == ".json" && !e.is_directory(ignored)) found.push_back(before + text(e.path().stem()));
        std::sort(found.begin(), found.end());
        to.insert(to.end(), found.begin(), found.end());
    };
    for (const auto& e : std::filesystem::directory_iterator(folder, ignored))
        if (e.is_directory(ignored) && !is_deleted(text(e.path().filename()))) games.push_back(text(e.path().filename()));
    std::sort(games.begin(), games.end());
    for (const std::string& game : games) look(folder / utf8_path(game), game + "/", all);
    look(folder, "", all);
    return all;
}

Wrist parse_wrist(const std::string& s) {
    if (s != "off" && s != "left" && s != "right") throw std::runtime_error("watch must be \"off\", \"left\" or \"right\"");
    return s == "left" ? Wrist::Left : s == "right" ? Wrist::Right : Wrist::None;
}

namespace {
Paint parse_paint(const json& j, const char* field) {
    Paint p;
    const auto given = j.find(field);
    if (given == j.end()) return p;
    for (const auto& [name, to] : {std::pair{"main", &p.main}, std::pair{"second", &p.second}}) {
        if (!given->contains(name)) continue;
        const Vec3 c = vec3(given->at(name));
        const auto [low, high] = std::minmax({c.x, c.y, c.z});
        if (!(low >= 0 && high <= 1)) throw std::runtime_error(std::string(field) + ": a colour is three numbers 0..1");
        *to = c;
    }
    return p;
}

// What is not given is as in `cover`.
Cover parse_cover(const json& j, Cover cover) {
    if (j.contains("material")) cover.use_material(j["material"].get<std::string>());
    if (j.contains("material_colors")) cover.style = Style::Metal, cover.paint = parse_paint(j, "material_colors");
    const std::string style = j.value("style", cover.style == Style::Metal ? "metal" : "hologram");
    if (style != "hologram" && style != "metal") throw std::runtime_error("style must be \"hologram\" or \"metal\"");
    cover.style = style == "metal" ? Style::Metal : Style::Hologram;
    return cover;
}

constexpr std::pair<const char*, Edge> kEdgeNames[] = {{"far", Edge::Far}, {"left", Edge::Left}, {"right", Edge::Right}, {"near", Edge::Near}};
Edge parse_edge(const std::string& s) {
    for (const auto& [name, edge] : kEdgeNames)
        if (s == name) return edge;
    throw std::runtime_error("edge must be \"far\", \"left\", \"right\" or \"near\"");
}

float parse_opacity(const json& j, float otherwise, const char* key = "opacity") {
    const float v = j.value(key, otherwise);
    if (!(v >= 0 && v <= 1)) throw std::runtime_error(std::string(key) + " must be 0..1");
    return v;
}
json number(float v) { return json(std::round(v * 100.0) / 100 + 0.0); }
std::string list(std::initializer_list<float> values, double digits) {
    std::string s = "[";
    for (const float v : values) s += (s.size() > 1 ? ", " : "") + json(std::round(v * digits) / digits + 0.0).dump();
    return s + "]";
}
std::string colors(const Paint& given) {
    std::string t;
    for (const auto& [name, c] : {std::pair{"main", given.main}, std::pair{"second", given.second}})
        if (c) t += (t.empty() ? "\"" : ", \"") + std::string(name) + "\": " + list({c->x, c->y, c->z}, 1e4);
    return "{" + t + "}";
}

// One setting of the whole cockpit in the file.
struct Setting {
    const char* key;
    const char* comment;  // written beside it
    std::function<void(const json&, Taste&)> read;  // leaves the usual value if it is not given
    std::function<std::string(const Taste&)> write;  // "": nothing to write
};

Setting range(const char* key, const char* comment, float Taste::*field, float most = 1) {
    return {key, comment,
            [=](const json& j, Taste& t) {
                t.*field = j.value(key, t.*field);
                if (!(t.*field >= 0 && t.*field <= most)) throw std::runtime_error(std::string(key) + " must be 0.." + number(most).dump());
            },
            [=](const Taste& t) { return number(t.*field).dump(); }};
}
Setting range(const char* key, const char* comment, std::optional<float> Taste::*field) {
    return {key, comment,
            [=](const json& j, Taste& t) { if (j.contains(key)) t.*field = parse_opacity(j, 1, key); },
            [=](const Taste& t) { return t.*field ? number(*(t.*field)).dump() : std::string(); }};
}
Setting yes_no(const char* key, const char* comment, bool Taste::*field) {
    return {key, comment, [=](const json& j, Taste& t) { t.*field = j.value(key, t.*field); }, [=](const Taste& t) { return std::string(t.*field ? "true" : "false"); }};
}

const char* name_of(Style s) { return s == Style::Metal ? "\"metal\"" : "\"hologram\""; }
std::string painted(const Paint& p) { return p == Paint{} ? std::string() : colors(p); }

// In the order of the file.
const std::vector<Setting> kTaste{
    range("haptics", "strength of the vibration: 0 off .. 2", &Taste::haptics, 2),
    range("game_vibration", "of the game, only with the Xbox gamepad: 0 off .. 1", &Taste::game_vibration),
    range("sound", "volume of the clicks: 0 off .. 1", &Taste::sound),
    {"style", "hologram or metal",
     [](const json& j, Taste& t) {
         t.cover = parse_cover(j, {});  // with the material and its colours
         if (!j.contains("style")) t.cover.style = Style::Hologram;
     },
     [](const Taste& t) { return std::string(name_of(t.cover.style)); }},
    {"material", "of the controls in metal: a file of assets/materials", [](const json&, Taste&) {}, [](const Taste& t) { return json(t.cover.material).dump(); }},
    {"material_colors", "", [](const json&, Taste&) {}, [](const Taste& t) { return painted(t.cover.paint); }},
    {"gloves", "the hands: a file of assets/gloves, or plain: like the controls",
     [](const json& j, Taste& t) { t.gloves = j.value("gloves", t.gloves); }, [](const Taste& t) { return json(t.gloves).dump(); }},
    {"glove_colors", "", [](const json& j, Taste& t) { t.glove_paint = parse_paint(j, "glove_colors"); }, [](const Taste& t) { return painted(t.glove_paint); }},
    range("glove_opacity", "of a free hand: 0 invisible .. 1", &Taste::glove_opacity),
    range("glove_opacity_held", "of a hand on a handle; a control can have its own, hand_opacity", &Taste::glove_opacity_held),
    {"watch", "on the wrist: off, left or right", [](const json& j, Taste& t) { t.watch = parse_wrist(j.value("watch", "off")); },
     [](const Taste& t) { return std::string(t.watch == Wrist::Left ? "\"left\"" : t.watch == Wrist::Right ? "\"right\"" : "\"off\""); }},
    {"color", "of the light: red, green, blue, 0 .. 1",
     [](const json& j, Taste& t) {
         if (j.contains("color")) t.color = vec3(j["color"]);
         const auto [low, high] = std::minmax({t.color.x, t.color.y, t.color.z});
         if (!(low >= 0 && high >= 0.3f && high <= 1)) throw std::runtime_error("color must be three numbers 0..1, the largest at least 0.3");
     },
     [](const Taste& t) { return list({t.color.x, t.color.y, t.color.z}, 1e2); }},
    range("backlight", "of the controls in metal: 0 by day .. 1 at night", &Taste::backlight),
    range("opacity", "of the controls: 0 invisible .. 1", &Taste::opacity),
    yes_no("reveal", "show faded controls while a free hand is near", &Taste::reveal),
    yes_no("hide_both_controllers", "from the game while a control is held; false: only the hand that holds it", &Taste::hide_both_controllers),
};
}  // namespace

std::vector<std::string> taste_fields() {
    std::vector<std::string> all;
    for (const Setting& s : kTaste) all.push_back(s.key);
    return all;
}

int index_of(const Profile& profile, const std::string& id) {
    const auto found = std::find_if(profile.controls.begin(), profile.controls.end(), [&](const Placement& p) { return p.id == id; });
    return found == profile.controls.end() ? -1 : static_cast<int>(found - profile.controls.begin());
}

json all_params(const ControlType& type, const json& own) {
    json params = type.params;
    params.merge_patch(own);
    return params;
}

Look look_of(const Placement& c, const Profile& profile) {
    const Placement* panel = c.panel.empty() ? nullptr : find_control(profile, c.panel);
    Look look{profile.cover, profile.opacity};
    if (panel) look = {panel->cover.value_or(look.cover), panel->opacity.value_or(look.opacity)};
    const float opacity = c.opacity.value_or(look.opacity);
    std::optional<float> hand = c.hand ? c.hand : profile.glove_opacity_held;
    if (!hand && opacity < kInvisible) hand = 0.0f;  // it lies over one that the game draws, with a hand of its own
    return {c.cover.value_or(look.cover), opacity, hand};
}

Profile parse_profile(const json& j, const std::map<std::string, ControlType>& types) {
    const int version = j.at("version").get<int>();
    if (version != Profile::kVersion) throw std::runtime_error("profile version " + std::to_string(version) + " is not supported");
    Profile p;
    p.name = j.at("name").get<std::string>();
    p.games = j.value("games", std::vector<std::string>{});
    for (const Setting& one : kTaste) one.read(j, p);
    std::set<std::string> ids;
    for (const json& c : j.at("controls")) {
        Placement x;
        x.id = c.at("id").get<std::string>();
        x.type = c.at("type").get<std::string>();
        x.pose = pose_from_json(c);
        if (c.contains("params")) x.params = c["params"];
        x.panel = c.value("panel", "");
        if (c.contains("slot")) x.slot = {c["slot"].at(0).get<int>(), c["slot"].at(1).get<int>()};
        if (c.contains("place")) {
            const Vec3 at = vec3(c["place"]);
            x.mount = {Edge::None, at.x, at.y, at.z};
        }
        if (c.contains("edge")) x.mount.edge = parse_edge(c["edge"].get<std::string>());
        x.mount.angle = c.value("angle", 0.0f);
        if (c.contains("own_edge")) x.mount.own = parse_edge(c["own_edge"].get<std::string>());
        if (c.contains("place") || c.contains("edge") || c.contains("angle")) std::swap(x.board, x.panel);
        if (c.contains("style") || c.contains("material") || c.contains("material_colors")) x.cover = parse_cover(c, p.cover);
        if (c.contains("opacity")) x.opacity = parse_opacity(c, 1);
        if (c.contains("hand_opacity")) x.hand = parse_opacity(c, 1, "hand_opacity");
        if (!ids.insert(x.id).second) throw std::runtime_error("duplicate control id '" + x.id + "'");
        p.controls.push_back(std::move(x));
    }
    arrange(p, types);
    for (const json& b : j.at("bindings")) {
        const std::string part = b.value("part", "");
        if (!part.empty() && part != "+" && part != "-") throw std::runtime_error("binding part must be \"+\" or \"-\"");
        p.bindings.push_back({b.at("channel").get<std::string>(), b.at("target").get<std::string>(), b.value("invert", false),
                              part == "+" ? 1 : part == "-" ? -1 : 0, b.value("when", "")});
    }
    return p;
}

// One control or binding per line, so that the file stays pleasant to edit by hand.
std::string to_text(const Profile& p) {
    std::string s = "{\n  \"version\": " + std::to_string(Profile::kVersion) + ",\n  \"name\": " + json(p.name).dump() + ",\n";
    if (!p.games.empty()) s += "  \"games\": " + json(p.games).dump() + ",  // loaded when one of these runs\n";
    for (const Setting& one : kTaste) {
        const std::string value = one.write(p);
        if (!value.empty()) s += std::string("  \"") + one.key + "\": " + value + "," + (*one.comment ? std::string("  // ") + one.comment : "") + "\n";
    }
    s += "  \"controls\": [";
    for (size_t i = 0; i < p.controls.size(); ++i) {
        const Placement& c = p.controls[i];
        const Angles a = angles(c.pose);
        s += std::string(i ? "," : "") + "\n    {\"id\": " + json(c.id).dump() + ", \"type\": " + json(c.type).dump() +
             ", \"position\": " + list({c.pose.p.x, c.pose.p.y, c.pose.p.z}, 1e4) + ", \"rotation\": " + list({a.yaw, a.pitch, a.roll}, 1e2);
        if (!c.panel.empty())
            s += ", \"panel\": " + json(c.panel).dump() + ", \"slot\": [" + std::to_string(c.slot.column) + ", " + std::to_string(c.slot.row) + "]";
        if (!c.board.empty()) {
            s += ", \"panel\": " + json(c.board).dump();
            for (const auto& [name, edge] : kEdgeNames)
                if (c.mount.edge == edge) s += std::string(", \"edge\": \"") + name + "\"";
            for (const auto& [name, edge] : kEdgeNames)
                if (c.mount.own == edge && edge != Edge::Near) s += std::string(", \"own_edge\": \"") + name + "\"";
            s += ", \"place\": " + list({c.mount.x, c.mount.z, c.mount.turn}, 1e4);
            if (c.mount.angle != 0) s += ", \"angle\": " + number(c.mount.angle).dump();
        }
        if (c.cover) {
            s += std::string(", \"style\": ") + name_of(c.cover->style);
            // Always with the colours: without them they would be those of the profile.
            if (c.cover->style == Style::Metal) s += ", \"material\": " + json(c.cover->material).dump() + ", \"material_colors\": " + colors(c.cover->paint);
        }
        if (c.opacity) s += ", \"opacity\": " + number(*c.opacity).dump();
        if (c.hand) s += ", \"hand_opacity\": " + number(*c.hand).dump();
        if (!c.params.empty()) s += ", \"params\": " + c.params.dump();
        s += "}";
    }
    s += "\n  ],\n  \"bindings\": [";
    for (size_t i = 0; i < p.bindings.size(); ++i) {
        const Binding& b = p.bindings[i];
        s += std::string(i ? "," : "") + "\n    {\"channel\": " + json(b.channel).dump() + ", \"target\": " + json(b.target).dump();
        if (b.invert) s += ", \"invert\": true";
        if (b.part) s += std::string(", \"part\": \"") + (b.part > 0 ? "+" : "-") + "\"";
        if (!b.when.empty()) s += ", \"when\": " + json(b.when).dump();
        s += "}";
    }
    return s + "\n  ]\n}\n";
}

void write_file(const std::filesystem::path& path, const std::string& text) {
    auto fresh = path;
    fresh += ".new";
    {
        std::ofstream file(fresh, std::ios::binary);
        file << text;
        file.close();
        if (!file) throw std::runtime_error("cannot write " + fresh.string());
    }
    std::filesystem::rename(fresh, path);
}

}  // namespace anycockpit
