#include "core/language.h"
#include "app/cockpit_view.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/hand.h"
#include "core/order.h"
#include "platform/log.h"
#include "editor/menu.h"

namespace anycockpit {

namespace {
constexpr float kNearGlow = 0.45f, kPointedGlow = 0.7f, kGlowSeconds = 0.08f, kPinchSeconds = 0.05f;
constexpr float kHides = 0.5f;  // opacity; what is behind a fainter thing is seen through it
constexpr float kRevealed = 0.7f;
constexpr const char* kBlockNode = "block";  // half extents 1

// By the colour in the model: marks and light rings shine in the colour of the light, warning buttons in their own.
Item::Backlit backlit(Vec3 c) {
    return colourful(c) ? Item::Backlit::Own : std::max({c.x, c.y, c.z}) >= 0.45f ? Item::Backlit::Light : Item::Backlit::No;
}
// How a miniature is turned in the menu, which lies flat: from the front, somewhat from the right and above.
const Pose kMiniatureView = rotation({1, 0, 0}, -45) * rotation({0, 1, 0}, -25);

const Pose kSceneView = rotation({1, 0, 0}, -50);  // a whole cockpit: as its pilot sees it, but from farther above

void extend(Vec3& low, Vec3& high, Vec3 v) {
    low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
    high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
}

constexpr float kMiniatureDeep = 0.035f;  // metres at most, or it would hide its name from someone who looks from the side

bool drawn(const IControl& control, const std::string& node, int side) {
    return node != kBlockNode && !control.hidden(node) && (control.two_handed() || !node.ends_with(side ? "_left" : "_right"));
}

std::string head_model(const Head& h) { return "head:" + h.id; }

// Where the node of a head is, relative to the control.
Pose head_place(const IControl& control, const std::string& node, const HeadShape& shape) {
    const bool left = node.ends_with("_left");
    return control.part(std::string(kHead) + (left ? "_left" : "_right")) * control.held_buttons(left ? 0 : 1)->pressed(node, shape);
}

bool is_base(const std::string& node) { return node.starts_with("base"); }

}  // namespace

// A node of the model. What stands on the base changes with it, a handle only moves; see controls/size.h.
Pose CockpitView::place(const Cockpit::Instance& i, const Pose& world, const std::string& node) {
    const Pose at = world * i.control->part(node);
    if (i.whole != 1) return at;
    return at * (is_base(node) ? stretched(i.base) : translation(i.shift));
}

void CockpitView::style(std::vector<Item>& items, size_t from, const Cover& as) {
    for (size_t k = from; k < items.size(); ++k) items[k].style = as.style;
}

CockpitView::CockpitView(Renderer& renderer, const std::map<std::string, ControlType>& types, const std::filesystem::path& hands_folder,
                         const std::vector<Glove>& gloves, const std::vector<Material>& materials, const std::vector<Head>& heads)
    : renderer_(renderer), text_(renderer), gloves_(gloves), materials_(materials) {
    const auto add = [&](const std::string& name, const std::vector<ModelPiece>& model) {
        auto& pieces = models_[name];
        for (const ModelPiece& p : model) {
            const int mesh = renderer.add_mesh(p.vertices, p.indices);
            if (mesh < 0) throw std::runtime_error("no GPU memory for the model of '" + name + "'");
            Vec3 low = p.vertices.empty() ? Vec3{} : p.vertices.front().position, high = low;
            for (const Vertex& v : p.vertices) extend(low, high, v.position);
            pieces.push_back({p.node, mesh, p.color, low, high});
        }
    };
    std::vector<ModelPiece> usual_head;
    for (const Head& h : heads) {
        try {
            const std::vector<ModelPiece> model = load_model(h.model);
            add(head_model(h), model);
            if (heads_.empty()) usual_head = model;
            heads_.push_back(h);
        } catch (const std::exception& e) {
            logf("The model of the controller '%s': %s", h.id.c_str(), e.what());
        }
    }
    for (const auto& [name, type] : types) {
        std::vector<ModelPiece> model;
        try {
            model = load_model(type.model);
        } catch (const std::exception& e) {  // a model by the player; the control works, only its labels are seen
            logf("The model of '%s': %s", name.c_str(), e.what());
        }
        if (std::any_of(model.begin(), model.end(), [](const ModelPiece& p) { return without_side(p.node) == "trigger"; })) own_heads_.insert(name);
        measure_sample(type, model, usual_head);
        add(name, model);
        for (const Piece& p : models_[name])
            if (p.node == kBlockNode && (!block_ || name == "keyboard_basic")) block_ = p.mesh;  // the menu has the same whatever models are added
    }
    for (int i = 0; i < 2; ++i) {
        try {
            hands_[i].bare = load_hand(hands_folder / (i ? "vr_glove_right_model_slim.glb" : "vr_glove_left_model_slim.glb"));
            hands_[i].pinch = pinch_pose(hands_[i].bare.rest_bones());
        } catch (const std::exception& e) {
            logf("Hand model: %s. Simple markers are shown instead", e.what());
        }
    }
    const Vec3 up{0, 1, 0};
    sheet_ = renderer.add_mesh({{{-1, 0, -1}, up, 0, 0}, {{1, 0, -1}, up, 1, 0}, {{1, 0, 1}, up, 1, 1}, {{-1, 0, 1}, up, 0, 1}}, {0, 1, 2, 0, 2, 3}, false);
    wear(kDefaultGlove);
    cover_with({}, {});
}

void CockpitView::cover_with(const Cover& all, std::vector<Look> each) {
    const bool same = !coverings_.empty() && coverings_.front().cover == all &&
                      std::equal(each.begin(), each.end(), looks_.begin(), looks_.end(), [](const Look& a, const Look& b) { return a.cover == b.cover; });
    looks_ = std::move(each);
    if (same) return;
    coverings_.clear();
    covered_.clear();
    place_of(coverings_, all);
    for (const Look& look : looks_) covered_.push_back(place_of(coverings_, look.cover));
}

CockpitView::Covering CockpitView::covering_of(const Cover& cover) const {
    Covering c{cover, {}, {}};
    const auto found = std::find_if(materials_.begin(), materials_.end(), [&](const Material& m) { return m.id == cover.material; });
    if (!materials_.empty()) c.material = painted(found == materials_.end() ? materials_.front() : *found, cover.paint);
    for (const auto& [type, pieces] : models_)
        for (const Piece& p : pieces) c.coats[type].push_back(coat_of(c.material, p.node, {p.color.r, p.color.g, p.color.b}));
    return c;
}

// Where it is among them; it is added if it is not there yet.
size_t CockpitView::place_of(std::vector<Covering>& all, const Cover& cover) const {
    const auto known = std::find_if(all.begin(), all.end(), [&](const Covering& c) { return c.cover == cover; });
    if (known != all.end()) return static_cast<size_t>(known - all.begin());
    all.push_back(covering_of(cover));
    return all.size() - 1;
}

void CockpitView::Covering::paint(Item& item, const Coat& coat) const {
    if (cover.style != Style::Metal) return;
    item.color = {coat.color.x, coat.color.y, coat.color.z, item.color.a};
    item.surface = coat.surface;
}

float CockpitView::wanted_opacity(const Cockpit& cockpit, int n, const IVrBackend& vr) const {
    const float opacity = this->opacity(n);
    if (cockpit.editing() || cockpit.menu_open()) return std::max(opacity, Item::kReadable);  // or it could not be found again
    if (!reveal || cockpit.instances()[n].holder >= 0) return opacity;
    const float closeness = std::min(wanted_glow(cockpit, n, vr) / kNearGlow, 1.0f);
    return opacity + (std::max(opacity, kRevealed) - opacity) * closeness;
}

// Idle controls are dim, they light up as a hand comes near and are brightest in use.
float CockpitView::wanted_glow(const Cockpit& cockpit, int n, const IVrBackend& vr) const {
    const auto& i = cockpit.instances()[n];
    if (i.holder >= 0 || (cockpit.selected() == n && (cockpit.editing() || cockpit.menu_open()))) return 1;
    float glow = i.reachable ? kPointedGlow : 0;
    const Vec3 center = cockpit.world(i).apply(i.type.center);
    for (int hand = 0; hand < 2; ++hand) {
        const auto& p = cockpit.pointer(hand);
        // Big controls highlight only the pad itself, see add_decoration.
        if (p.instance == n && i.control->pads().size() < 3) glow = std::max(glow, p.pressed ? 1.0f : kPointedGlow);
        if (!vr.hand(hand).valid || cockpit.held_by(hand) >= 0) continue;
        const float gap = length(vr.hand(hand).pose.p - center) - i.type.radius * 0.6f;
        glow = std::max(glow, kNearGlow * std::clamp(1 - gap / 0.2f, 0.0f, 1.0f));
    }
    return glow;
}

int CockpitView::cap_of(const std::string& type) const {
    for (const Piece& p : models_.at(type))
        if (p.node == kBlockNode) return p.mesh;
    return block_;
}

void CockpitView::add_block(std::vector<Item>& items, const Pose& world, const Block& b, int cap, float glow, const Covering& made, bool painted) {
    Color color{b.color.x, b.color.y, b.color.z, 1};
    if (b.active && made.cover.style == Style::Hologram) color = {0.6f, 0.6f, 0.6f, 1};  // shines in the tint
    items.push_back({b.tilt == 0 && b.turn == 0 ? world * translation(b.center) : world * translation(b.center) * rotation({0, 1, 0}, b.turn) * rotation({1, 0, 0}, b.tilt), b.half, color, cap, b.active ? 1.0f : glow});
    items.back().backlit = b.active ? Item::Backlit::Light : backlit(b.color);
    if (painted && !b.active) made.paint(items.back(), coat_of(made.material, kBlockNode, b.color));
}

void CockpitView::add_decoration(std::vector<Item>& items, const Cockpit& cockpit, int n) {
    const bool menu = n == Cockpit::kMenu;
    const IControl& control = menu ? *cockpit.menu() : *cockpit.instances()[n].control;
    const Pose world = menu ? cockpit.menu_pose() : cockpit.world(cockpit.instances()[n]);
    const Covering& made = menu ? coverings_.front() : covering(n);
    const bool hologram = made.cover.style == Style::Hologram;
    const float glow = menu ? 0.25f : glow_[n];
    const auto pointed = [&](int pad) {
        for (int hand = 0; hand < 2; ++hand) {
            const auto& p = cockpit.pointer(hand);
            // A pressed menu may already show another page there.
            if (p.instance == n && p.pad == pad && !(menu && p.pressed)) return true;
        }
        return false;
    };
    const int cap = menu ? block_ : cap_of(cockpit.instances()[n].type.type);
    Decoration d;
    control.decorate(d);
    for (const Block& b : d.blocks) {
        const bool lit = b.active || (b.pad >= 0 && pointed(b.pad));
        add_block(items, world, b, cap, lit ? 1.0f : glow, made, !menu);
    }
    for (const Miniature& m : d.miniatures) add_miniature(items, world, m, m.pad >= 0 && pointed(m.pad) ? kPointedGlow : glow);
    for (int hand = 0; hand < 2; ++hand) {
        const auto& p = cockpit.pointer(hand);
        if (p.instance != n || !p.ray) continue;
        Pose spot = world;
        spot.p = world.apply(inverse(world).apply(p.at) + Vec3{0, 0.0005f, 0});
        const float size = p.pressed ? 0.0016f : 0.0024f;
        items.push_back({spot, {size, 0.0004f, size}, {0.2f, 0.8f, 1.0f, 1}, cap});
    }
    const bool dark_letters = !menu && !hologram && made.material.light();
    for (const Label& l : d.labels) {
        const int mesh = text_.mesh(l.text);
        const float wide = l.fit > 0 ? text_.width(l.text) * l.height : 0, height = wide > l.fit ? l.height * l.fit / wide : l.height;
        if (mesh > 0) items.push_back({world * translation(l.at), {height, 1, height}, (l.on_bright || (l.on_light ? hologram : dark_letters && !l.in_air)) ? Color{0.02f, 0.02f, 0.02f, 1} : Color{0.75f, 0.78f, 0.8f, 1}, mesh, 0, true});
    }
}

// Apart from the rest of the decoration: they go with the thing when it is taken away.
void CockpitView::add_inscriptions(std::vector<Item>& items, const Cockpit& cockpit, int n) {
    const Pose world = cockpit.world(cockpit.instances()[n]);
    const bool hologram = covering(n).cover.style == Style::Hologram;
    Decoration d;
    cockpit.instances()[n].control->decorate(d);
    for (const Inscription& i : d.inscriptions) {
        const auto [it, fresh] = lettering_.try_emplace(i.text);
        if (fresh) it->second = set_into(i.text, i.radius * i.arc / kDegreesPerRadian, i.height, i.height * 0.75f, [this](const std::string& s) { return text_.width(s); });
        const auto& [lines, high] = it->second;
        const Color ink = i.on_bright && hologram ? Color{0.02f, 0.02f, 0.02f, 1} : Color{0.75f, 0.78f, 0.8f, 1};
        for (size_t k = 0; k < lines.size(); ++k) {
            const float up = high * (static_cast<float>(lines.size() - 1) / 2 - static_cast<float>(k));
            if (const int mesh = text_.bent(lines[k], std::round(i.radius / high * 100) / 100); mesh > 0) items.push_back({world * i.at * translation({0, up, 0}), {high, high, high}, ink, mesh, 0, true});
        }
    }
}

void CockpitView::add_screen(std::vector<Item>& items, const Pose& world, const Screen& s, const Pose& head) {
    if (!screens) return;
    const Vec3 to = world.apply(s.center) - head.p;
    const bool seen = dot(to, head.rotate({0, 0, -1})) > 0.3f * length(to);  // otherwise the old picture will do
    const auto shown = screens->show(s.source, s.fps, seen);
    if (!shown) return;
    const Shown fit = fitted(s, shown->aspect);
    Item item{world * translation(s.center), {fit.half_x, 1, fit.half_z}, {1, 1, 1, 1}, sheet_};
    item.picture = shown->picture, item.revision = shown->revision, item.region = fit.region;
    items.push_back(item);
}

void CockpitView::light_up(const Cockpit& cockpit, const IVrBackend& vr, float blend) {
    glow_.resize(cockpit.instances().size());
    for (size_t n = shown_.size(); n < glow_.size(); ++n) shown_.push_back(opacity(static_cast<int>(n)));
    shown_.resize(glow_.size());
    for (size_t n = 0; n < glow_.size(); ++n) {
        // It arrives, so that a control at rest looks the same in every frame and need not be drawn again.
        const auto approach = [blend](float& v, float to) { v = std::fabs(to - v) < 0.004f ? to : v + (to - v) * blend; };
        approach(glow_[n], wanted_glow(cockpit, static_cast<int>(n), vr));
        approach(shown_[n], wanted_opacity(cockpit, static_cast<int>(n), vr));
    }
}

// The model as this control stands. `place` says where each node of it is.
template <typename Place>
void CockpitView::add_pieces(std::vector<Item>& items, const std::string& type, const IControl& control, const Covering& made, float glow, int side, const Place& place, Nodes which) {
    const auto& pieces = models_.at(type);
    const auto& coats = made.coats.at(type);
    for (size_t k = 0; k < pieces.size(); ++k) {
        const Piece& p = pieces[k];
        if (!drawn(control, p.node, side) || (which != Nodes::All && is_base(p.node) != (which == Nodes::Base))) continue;
        add_piece(items, control, made, p, coats[k], glow, place(p.node));
    }
}

void CockpitView::add_piece(std::vector<Item>& items, const IControl& control, const Covering& made, const Piece& p, const Coat& coat, float glow, const Pose& at) const {
    Item item{at, {1, 1, 1}, p.color, p.mesh, glow};
    made.paint(item, coat);
    item.backlit = backlit({p.color.r, p.color.g, p.color.b});
    Color& c = item.color;
    if (control.lit(p.node)) item.surface = Surface::Plain, c = std::max({c.r, c.g, c.b}) < 0.7f ? Color{0.95f, 0.95f, 0.95f, c.a} : Color{0.02f, 0.02f, 0.02f, c.a}, item.backlit = Item::Backlit::Own;
    if (const auto tint = control.tint(p.node)) item.surface = Surface::Plain, c = {tint->x, tint->y, tint->z, c.a}, item.backlit = backlit(*tint);
    items.push_back(item);
}

// The head of the controller that this hand has, on whatever has a place for it. `place`: from the control to the world.
template <typename Place>
void CockpitView::add_head(std::vector<Item>& items, const std::string& type, const IControl& control, const Covering& made, float glow, int side, const Place& place) {
    if (!has_head(type, control)) return;
    for (int hand = 0; hand < 2; ++hand) {
        if (!control.two_handed() && hand != side) continue;
        const Head& head = heads_[head_of_[hand]];
        const auto& pieces = models_.at(head_model(head));
        const auto& coats = made.coats.at(head_model(head));
        for (size_t k = 0; k < pieces.size(); ++k)
            if (pieces[k].node.ends_with(hand ? "_right" : "_left")) add_piece(items, control, made, pieces[k], coats[k], glow, place(head_place(control, pieces[k].node, head.shape)));
    }
}

void CockpitView::see_controllers(const IVrBackend& vr) {
    for (int n = 0; n < 2; ++n) {
        const HandInput& h = vr.hand(n);
        if (heads_.empty() || h.bare || h.controller.empty() || h.controller == controller_[n]) continue;
        controller_[n] = h.controller;
        head_of_[n] = head_for(heads_, h.controller);
        if (controller_[1 - n].empty()) head_of_[1 - n] = head_of_[n];  // the other one is hardly another kind
        logf("%s controller: %s, drawn as '%s'", n ? "Right" : "Left", h.controller.c_str(), heads_[head_of_[n]].id.c_str());
    }
}

void CockpitView::add_model(std::vector<Item>& items, const Cockpit& cockpit, int n, Nodes which) {
    const auto& i = cockpit.instances()[n];
    const Pose world = cockpit.world(i);
    add_pieces(items, i.type.type, *i.control, covering(n), glow_[n], i.side(), [&](const std::string& node) { return place(i, world, node); }, which);
    if (which == Nodes::Base) return;
    add_head(items, i.type.type, *i.control, covering(n), glow_[n], i.side(), [&](const Pose& at) { return world * at; });
}

void CockpitView::measure_sample(const ControlType& type, const std::vector<ModelPiece>& model, const std::vector<ModelPiece>& head) {
    Sample s{make_control(type.behavior, type.params), {1, 1, 1}, {-1, -1, -1}};
    const auto take = [&](Vec3 v) { extend(s.low, s.high, v); };
    for (const ModelPiece& p : model) {
        if (!drawn(*s.control, p.node, 1)) continue;
        const Pose at = kMiniatureView * s.control->part(p.node);
        for (const Vertex& v : p.vertices) take(at.apply(v.position));
    }
    if (has_head(type.type, *s.control))
        for (const ModelPiece& p : head) {
            if (!s.control->two_handed() && !p.node.ends_with("_right")) continue;
            const Pose at = kMiniatureView * head_place(*s.control, p.node, heads_.front().shape);
            for (const Vertex& v : p.vertices) take(at.apply(v.position));
        }
    Decoration d;
    s.control->decorate(d);
    for (const Block& b : d.blocks)
        for (const float x : {-1.0f, 1.0f})
            for (const float z : {-1.0f, 1.0f}) take(kMiniatureView.apply(b.center + Vec3{x * b.half.x, b.half.y, z * b.half.z}));
    if (s.low.x < s.high.x) samples_[type.type] = std::move(s);
}

void CockpitView::bounds(const Cockpit& cockpit, const Cockpit::Instance& i, Vec3& low, Vec3& high) const {
    const Pose world = kSceneView * cockpit.world(i);
    for (const Piece& p : models_.at(i.type.type)) {
        if (!drawn(*i.control, p.node, i.side())) continue;
        const Pose at = place(i, world, p.node);
        for (int corner = 0; corner < 8; ++corner) extend(low, high, at.apply({corner & 1 ? p.high.x : p.low.x, corner & 2 ? p.high.y : p.low.y, corner & 4 ? p.high.z : p.low.z}));
    }
    Decoration d;
    i.control->decorate(d);
    for (const Block& b : d.blocks)  // most of a panel
        for (const float x : {-1.0f, 1.0f})
            for (const float z : {-1.0f, 1.0f}) extend(low, high, world.apply(b.center + Vec3{x * b.half.x, b.half.y, z * b.half.z}));
}

// The sticks, throttles and wheels tell one cockpit from another; the rest is left out, unless there is nothing else.
// True to scale they would be small and far apart. So they move to the largest one, the nearest first, as far as none gets
// in the way of another, and all stand on the menu, whatever their height.
void CockpitView::picture(const std::string& id, const Profile* profile, const std::map<std::string, ControlType>& types) {
    scenes_.erase(id);
    if (!profile) return;
    Scene s{std::make_unique<Cockpit>(*profile, types), {}, {}, {}, profile->color, {100, 100, 100}, {-100, -100, -100}};
    const auto& all = s.cockpit->instances();
    struct Part { Vec3 low{100, 100, 100}, high{-100, -100, -100}; };
    std::map<size_t, Part> parts;
    const auto main = [](const Cockpit::Instance& i) {
        const Section section = behavior(i.type.behavior).section;
        return section == Section::Sticks || section == Section::Throttles || section == Section::Vehicles;
    };
    const bool any = std::any_of(all.begin(), all.end(), main);
    for (size_t n = 0; n < all.size(); ++n) {
        Cover cover = look_of(profile->controls[n], *profile).cover;
        cover.style = Style::Metal;  // solid: lines would be too thin
        s.covered.push_back(place_of(s.coverings, cover));
        if (any && !main(all[n])) continue;
        Part p;
        bounds(*s.cockpit, all[n], p.low, p.high);
        if (p.low.x < p.high.x) parts[n] = p;
    }
    if (parts.empty()) return;
    const auto middle = [](const Part& p) { return (p.low + p.high) * 0.5f; };
    const auto area = [](const Part& p) { return (p.high.x - p.low.x) * (p.high.z - p.low.z); };
    const Vec3 center = middle(std::max_element(parts.begin(), parts.end(), [&](const auto& p, const auto& q) { return area(p.second) < area(q.second); })->second);
    std::vector<size_t> order;
    for (const auto& [n, p] : parts) order.push_back(n);
    const auto off = [&](size_t n) { const Vec3 v = middle(parts.at(n)) - center; return Vec3{v.x, 0, v.z}; };
    std::stable_sort(order.begin(), order.end(), [&](size_t p, size_t q) { return length(off(p)) < length(off(q)); });
    std::map<size_t, Vec3> moves;
    for (const size_t n : order) {
        constexpr float kGap = 0.02f, kStep = 0.05f;
        const auto free = [&](Vec3 move) {
            const Part& p = parts.at(n);
            return std::none_of(moves.begin(), moves.end(), [&](const auto& other) {
                const Part& q = parts.at(other.first);
                const Vec3 apart = middle(p) + move - middle(q) - other.second, room = (p.high - p.low + q.high - q.low) * 0.5f;
                return std::fabs(apart.x) < room.x + kGap && std::fabs(apart.z) < room.z + kGap;
            });
        };
        float by = 0;
        while (by < 1 && !free(off(n) * (by - 1))) by += kStep;
        moves[n] = off(n) * (std::min(by, 1.0f) - 1) + Vec3{0, -parts.at(n).low.y, 0};
    }
    for (const auto& [n, p] : parts) extend(s.low, s.high, p.low + moves[n]), extend(s.low, s.high, p.high + moves[n]);
    s.moved = std::move(moves);
    scenes_.insert_or_assign(id, std::move(s));
}

void CockpitView::add_scene(std::vector<Item>& items, const Pose& menu, const Miniature& m, const Scene& s, float glow) {
    const Vec3 size = s.high - s.low, middle = (s.high + s.low) * 0.5f;
    const float by = std::min({2 * m.half_x / size.x, 2 * m.half_z / size.z, kMiniatureDeep / size.y});
    const Pose view = menu * translation(m.at) * scaled(by) * translation({-middle.x, -s.low.y, -middle.z});
    const size_t from = items.size();
    for (const auto& [n, move] : s.moved) {
        const auto& i = s.cockpit->instances()[n];
        const Covering& made = s.coverings[s.covered[n]];
        const Pose world = view * translation(move) * kSceneView * s.cockpit->world(i);
        add_pieces(items, i.type.type, *i.control, made, glow, i.side(), [&](const std::string& node) { return place(i, world, node); });
        add_head(items, i.type.type, *i.control, made, glow, i.side(), [&](const Pose& at) { return world * at; });
        Decoration d;
        i.control->decorate(d);
        for (const Block& b : d.blocks) add_block(items, world, b, cap_of(i.type.type), glow, made, true);
    }
    for (size_t k = from; k < items.size(); ++k) {
        items[k].style = Style::Metal;
        if (items[k].backlit != Item::Backlit::Light) continue;
        items[k].backlit = Item::Backlit::Own;  // the light of that cockpit, not of this one
        items[k].color = {s.color.x, s.color.y, s.color.z, items[k].color.a};
    }
}

// It stands on its place and comes out of the menu towards the eyes.
void CockpitView::add_miniature(std::vector<Item>& items, const Pose& menu, const Miniature& m, float glow) {
    const auto found = samples_.find(m.type);
    if (found == samples_.end()) return;
    const Sample& s = found->second;
    const Vec3 size = s.high - s.low, middle = (s.high + s.low) * 0.5f;
    const float by = std::min({2 * m.half_x / size.x, 2 * m.half_z / size.z, kMiniatureDeep / size.y});
    const Pose world = menu * translation(m.at) * scaled(by) * translation({-middle.x, -s.low.y, -middle.z}) * kMiniatureView;
    const Covering& made = coverings_.front();
    add_pieces(items, m.type, *s.control, made, glow, 1, [&](const std::string& node) { return world * s.control->part(node); });
    add_head(items, m.type, *s.control, made, glow, 1, [&](const Pose& at) { return world * at; });
    Decoration d;
    s.control->decorate(d);  // the letters would be too small to read
    for (const Block& b : d.blocks) add_block(items, world, b, cap_of(m.type), glow, made, true);
}

// A control with the hands that hold it. nullopt: it is not seen now.
std::optional<ScenePanel> CockpitView::control_picture(const Cockpit& cockpit, int n, const IVrBackend& vr) {
    const auto& i = cockpit.instances()[n];
    const Pose world = cockpit.world(i);
    ScenePanel panel;
    panel.id = n;
    panel.center = world.apply(i.type.center);
    panel.radius = i.type.radius;
    panel.fine = i.board && i.board->carries && !i.board->free;
    const bool visible = shown_[n] > kInvisible;
    if (!visible && i.holder < 0) return std::nullopt;  // costs nothing
    const bool away = i.control->away().has_value();
    if (visible) add_model(panel.items, cockpit, n, away ? Nodes::Base : Nodes::All);
    if (const auto screen = i.control->screen(); visible && screen) add_screen(panel.items, world, *screen, vr.head());  // before the letters that lie on it
    if (visible) add_decoration(panel.items, cockpit, n);
    if (visible && !away) add_inscriptions(panel.items, cockpit, n);
    finish(panel, cockpit, n);
    if (!away) add_holders(panel, cockpit, n, vr);
    return panel;
}

std::optional<ScenePanel> CockpitView::away_picture(const Cockpit& cockpit, int n, const IVrBackend& vr) {
    const auto& i = cockpit.instances()[n];
    const auto away = i.control->away();
    if (!away) return std::nullopt;
    ScenePanel panel;
    panel.id = kAwayPanel + n;
    panel.center = cockpit.world(i).apply(away->center);
    panel.radius = away->radius * std::max(i.whole, 1.0f);  // the hand stays as large as it is
    if (shown_[n] > kInvisible) add_model(panel.items, cockpit, n, Nodes::Rest), add_inscriptions(panel.items, cockpit, n);
    finish(panel, cockpit, n);
    add_holders(panel, cockpit, n, vr);
    return panel;
}

void CockpitView::finish(ScenePanel& panel, const Cockpit& cockpit, int n) {
    const int on = cockpit.instances()[n].panel;
    const Covering& made = covering(n);
    // Fainter than its panel: the panel shows through, not the game behind it.
    const bool veil = on >= 0 && (opacity(n) < opacity(on) || (made.cover.style == Style::Hologram && covering(on).cover.style == Style::Metal));
    for (Item& item : panel.items) item.opacity = shown_[n], item.veil = veil, item.night = backlight;
    style(panel.items, 0, made.cover);
}

ScenePanel CockpitView::menu_picture(const Cockpit& cockpit) {
    ScenePanel panel;
    panel.id = cockpit.menu_open() ? kMenuPanel : kWristPanel;
    panel.center = cockpit.menu_pose().p;
    panel.radius = cockpit.menu_open() ? Menu::kRadius : WristButton::kRadius;
    add_decoration(panel.items, cockpit, Cockpit::kMenu);
    style(panel.items, 0, coverings_.front().cover);
    Decoration d;
    cockpit.menu()->decorate(d);
    std::vector<Item> scenes;  // before the letters, which have to come last
    for (const Miniature& m : d.miniatures)
        if (const auto scene = scenes_.find(m.type); scene != scenes_.end()) add_scene(scenes, cockpit.menu_pose(), m, scene->second, 0.25f);
    panel.items.insert(panel.items.begin(), scenes.begin(), scenes.end());
    return panel;
}

ScenePanel CockpitView::seam_picture(const Cockpit::Seam& seam, int hand, const IVrBackend& vr) {
    constexpr float kLetters = 0.016f, kAbove = 0.045f;
    ScenePanel panel;
    panel.id = kSeamPanel + hand;
    const Covering& made = coverings_.front();
    const auto line = [&](const Pose& at) { add_block(panel.items, at, {{0, 0.004f, 0}, {seam.half, 0.0015f, 0.0025f}, {0.6f, 0.6f, 0.6f}, -1, true}, block_, 1, made, false); };
    line(seam.other);
    if (!seam.joined) line(seam.own);
    // The words are turned to the eyes, a little nearer to them than the edges.
    const Vec3 middle = (seam.own.p + seam.other.p) * 0.5f, y = unit(vr.head().p - middle), side = cross({0, 1, 0}, y);
    const Vec3 x = length(side) > 0.05f ? unit(side) : Vec3{1, 0, 0}, z = cross(x, y);
    const Pose sign{{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, middle + y * kAbove};
    const char* button = hand == 1 || vr.hand(hand).controller.find("knuckles") != std::string::npos ? "A" : "X";
    const std::string text = seam.joined ? tr("{}: undock", button) : tr("{}: dock", button);
    const float half = text_.width(text) * kLetters / 2 + 0.008f;
    add_block(panel.items, sign, {{0, -0.002f, 0}, {half, 0.001f, 0.014f}, {0.03f, 0.03f, 0.035f}}, block_, 0.3f, made, false);
    if (const int mesh = text_.mesh(text); mesh > 0) panel.items.push_back({sign, {kLetters, 1, kLetters}, {0.75f, 0.78f, 0.8f, 1}, mesh, 0, true});
    panel.center = middle;
    panel.radius = std::max(seam.half + length(seam.own.p - seam.other.p), kAbove + half) + 0.02f;
    style(panel.items, 0, made.cover);
    return panel;
}

// Which picture is before which, and what of the ones in front cuts into those behind.
void CockpitView::stack(std::vector<ScenePanel>& panels, const std::vector<std::optional<Seen::Flat>>& flat, const Pose& head) {
    std::vector<Seen> seen;
    for (size_t k = 0; k < panels.size(); ++k) seen.push_back({flat[k] ? flat[k]->pose.p : panels[k].center, panels[k].radius, flat[k]});
    const std::vector<int> layers = drawing_order(seen, head.p);
    const Vec3 eye = head.p;
    for (size_t k = 0; k < panels.size(); ++k) {
        panels[k].layer = layers[k];
        if (panels[k].id >= kMenuPanel) continue;  // hands and the menu are always seen as a whole
        for (size_t o = 0; o < panels.size(); ++o) {
            const bool behind = length(seen[o].center - eye) - seen[o].radius >= length(seen[k].center - eye) + seen[k].radius;
            if (panels[o].id >= kMenuPanel || layers[o] >= layers[k] || behind || !overlap(seen[o], seen[k], eye)) continue;
            for (const Item& item : panels[o].items)
                if (!item.text && item.opacity >= kHides) panels[k].hiding.push_back(item);
        }
    }
}

std::vector<ScenePanel> CockpitView::build(const Cockpit& cockpit, const IVrBackend& vr) {
    const auto now = std::chrono::steady_clock::now();
    const float passed = std::chrono::duration<float>(now - last_).count();
    last_ = now;
    see_controllers(vr);
    for (int n = 0; n < 2; ++n)
        if (hands_[n].now && vr.hand(n).valid) pinch(n, cockpit, vr.hand(n), 1 - std::exp(-passed / kPinchSeconds));
    light_up(cockpit, vr, 1 - std::exp(-passed / kGlowSeconds));

    std::vector<ScenePanel> panels;
    // What stands on a panel is drawn in one picture with it: SteamVR would not know which of them is in front.
    std::vector<std::optional<Seen::Flat>> flat;  // for each of `panels`
    std::vector<int> order, picture(cockpit.instances().size(), -1);
    for (const bool fixed : {false, true})
        for (size_t n = 0; n < cockpit.instances().size(); ++n)
            if ((cockpit.instances()[n].panel >= 0) == fixed) order.push_back(static_cast<int>(n));
    for (const int n : order) {
        const auto& i = cockpit.instances()[n];
        std::optional<ScenePanel> drawn = control_picture(cockpit, n, vr);
        if (!drawn) continue;
        ScenePanel& panel = *drawn;
        if (const int onto = i.panel >= 0 ? picture[i.panel] : -1; onto >= 0) {
            auto& items = panels[onto].items;
            // A stick reaches farther than a small panel; what is outside of the picture is not seen.
            panels[onto].radius = std::max(panels[onto].radius, length(panel.center - panels[onto].center) + panel.radius);
            items.insert(items.end(), panel.items.begin(), panel.items.end());
            continue;
        }
        picture[n] = static_cast<int>(panels.size());
        flat.resize(panels.size() + 1);
        if (i.board)  // what lies on another panel is a little above it
            flat.back() = Seen::Flat{rigid(cockpit.world(i)) * translation({0, 0.002f * (hinged(i.mount) ? 0.0f : static_cast<float>(cockpit.depth(n))), 0}), i.board->half_x, i.board->half_z};
        panels.push_back(std::move(panel));
    }
    for (const int n : order)
        if (auto away = away_picture(cockpit, n, vr)) panels.push_back(std::move(*away));
    if (cockpit.menu()) panels.push_back(menu_picture(cockpit));
    for (int hand = 0; hand < 2; ++hand)
        if (const auto seam = cockpit.seam(hand)) panels.push_back(seam_picture(*seam, hand, vr));
    for (int n = 0; n < 2; ++n)
        if (vr.hand(n).valid && cockpit.held_by(n) < 0) panels.push_back(hand_picture(cockpit, n, vr.hand(n)));
    flat.resize(panels.size());
    stack(panels, flat, vr.head());
    return panels;
}

}  // namespace anycockpit
