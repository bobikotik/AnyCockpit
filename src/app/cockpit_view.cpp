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
constexpr int kMenuPanel = 900, kWristPanel = 901, kHandPanel = 1000;  // panel ids below are control indices,
constexpr int kAwayPanel = 450;                                     // and from here on what has left them
constexpr float kHandRadius = 0.17f;
constexpr float kRayGap = 0.012f, kRayShown = 0.045f;  // metres before the fingertip
constexpr float kNearGlow = 0.45f, kPointedGlow = 0.7f, kGlowSeconds = 0.08f, kPinchSeconds = 0.05f;
constexpr float kHides = 0.5f;  // opacity; what is behind a fainter thing is seen through it
constexpr float kRevealed = 0.7f, kInvisible = 0.02f;
constexpr const char* kBlockNode = "block";  // half extents 1
const Color kHandColor{0.16f, 0.17f, 0.19f, 1};

// By the colour in the model: marks and light rings shine in the colour of the light, warning buttons in their own.
Item::Backlit backlit(Vec3 c) {
    const float high = std::max({c.x, c.y, c.z}), low = std::min({c.x, c.y, c.z});
    return high - low >= 0.1f ? Item::Backlit::Own : high >= 0.45f ? Item::Backlit::Light : Item::Backlit::No;
}
// How a miniature is turned in the menu, which lies flat: from the front, somewhat from the right and above.
const Pose kMiniatureView = rotation({1, 0, 0}, -45) * rotation({0, 1, 0}, -25);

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

// A node of the model. What stands on the base changes with it, a handle only moves; see controls/size.h.
Pose place(const Cockpit::Instance& i, const Pose& world, const std::string& node) {
    const Pose at = world * i.control->part(node);
    if (i.whole != 1 || i.base == 1) return at;
    return at * (is_base(node) ? scaled(i.base) : translation(i.shift));
}
void style(std::vector<Item>& items, size_t from, const Cover& as) {
    for (size_t k = from; k < items.size(); ++k) items[k].style = as.style;
}

}  // namespace

CockpitView::CockpitView(Renderer& renderer, const std::map<std::string, ControlType>& types, const std::filesystem::path& hands_folder,
                         const std::vector<Glove>& gloves, const std::vector<Material>& materials, const std::vector<Head>& heads)
    : renderer_(renderer), text_(renderer), gloves_(gloves), materials_(materials) {
    const auto add = [&](const std::string& name, const std::vector<ModelPiece>& model) {
        auto& pieces = models_[name];
        for (const ModelPiece& p : model) {
            const int mesh = renderer.add_mesh(p.vertices, p.indices);
            if (mesh < 0) throw std::runtime_error("no GPU memory for the model of '" + name + "'");
            pieces.push_back({p.node, mesh, p.color});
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
    for (size_t part = 0; part < sheets_.size(); ++part) {
        const float left = part == static_cast<size_t>(Screen::Part::Right) ? 0.5f : 0.0f, right = part == static_cast<size_t>(Screen::Part::Left) ? 0.5f : 1.0f;
        sheets_[part] = renderer.add_mesh({{{-1, 0, -1}, up, left, 0}, {{1, 0, -1}, up, right, 0}, {{1, 0, 1}, up, right, 1}, {{-1, 0, 1}, up, left, 1}}, {0, 1, 2, 0, 2, 3}, false);
    }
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
    const auto add = [this](const Cover& cover) {
        const auto known = std::find_if(coverings_.begin(), coverings_.end(), [&](const Covering& c) { return c.cover == cover; });
        if (known != coverings_.end()) return static_cast<size_t>(known - coverings_.begin());
        Covering c{cover, {}, {}};
        const auto found = std::find_if(materials_.begin(), materials_.end(), [&](const Material& m) { return m.id == cover.material; });
        if (!materials_.empty()) c.material = painted(found == materials_.end() ? materials_.front() : *found, cover.paint);
        for (const auto& [type, pieces] : models_)
            for (const Piece& p : pieces) c.coats[type].push_back(coat_of(c.material, p.node, {p.color.r, p.color.g, p.color.b}));
        coverings_.push_back(std::move(c));
        return coverings_.size() - 1;
    };
    add(all);
    for (const Look& look : looks_) covered_.push_back(add(look.cover));
}

void CockpitView::Covering::paint(Item& item, const Coat& coat) const {
    if (cover.style != Style::Metal) return;
    item.color = {coat.color.x, coat.color.y, coat.color.z, item.color.a};
    item.surface = coat.surface;
}

void CockpitView::wear(const std::string& name, const Paint& paint) {
    if ((name == worn_ && paint == glove_paint_) || gloves_.empty()) return;
    const bool other = name != worn_;
    worn_ = name;
    glove_paint_ = paint;
    auto glove = std::find_if(gloves_.begin(), gloves_.end(), [&](const Glove& g) { return g.id == name; });
    if (glove == gloves_.end()) {
        if (other) logf("There are no gloves '%s'", name.c_str());
        glove = gloves_.begin();
    }
    painted_ = !glove->zones.empty();
    for (HandModel& h : hands_) {
        if (h.bare.points.empty()) continue;
        const auto [it, fresh] = h.gloves.try_emplace(glove->id);
        // The same zones in other colours have the same vertices, so the mesh on the GPU stays: it is filled again every frame.
        if (fresh || it->second.paint != paint) it->second.mesh = dress(h.bare, painted(*glove, paint)), it->second.paint = paint;
        if (fresh) {
            it->second.id = renderer_.add_mesh(it->second.mesh.pose({}), it->second.mesh.indices, false);
            const Wristwatch w = make_wristwatch(it->second.mesh, &h == &hands_[1], painted_);
            if (!w.indices.empty()) it->second.watch = renderer_.add_mesh(w.vertices, w.indices, !painted_);
            it->second.face = w.face;
        }
        h.now = it->second.id > 0 ? &it->second : nullptr;
    }
}

void CockpitView::add_hand(std::vector<Item>& items, int which, const Pose& device, const HandInput& hand, float alpha, std::optional<float> wanted) {
    if (wanted && *wanted < kInvisible) return;
    Color color = kHandColor;
    const Style style = coverings_.front().cover.style;
    if (painted_) color.a = alpha < 0.5f && style == Style::Hologram ? 0.6f : 1;
    else if (style == Style::Hologram) color.a = alpha;
    if (wanted) color.a = *wanted;
    if (hands_[which].now) items.push_back({device, {1, 1, 1}, color, hands_[which].now->id, 0.3f, false, wanted ? *wanted < 1 : alpha < 0.5f});
    else items.push_back({device * translation({0, 0, 0.09f}), {0.02f, 0.02f, 0.05f}, {0.6f, 0.6f, 0.6f}});
    const size_t from = items.size();
    add_watch(items, which, device, hand);
    if (wanted)
        for (size_t k = from; k < items.size(); ++k) items[k].opacity = *wanted * Item::kReadable, items[k].veil = *wanted < 1;
}

void CockpitView::add_watch(std::vector<Item>& items, int which, const Pose& device, const HandInput& hand) {
    const Dressed* now = hands_[which].now;
    if (watch != (which == kLeft ? Wrist::Left : Wrist::Right) || !now || now->watch < 0) return;
    constexpr size_t kWristBone = 1;
    const Pose wrist = device * (hand.bones.size() > kWristBone ? hand.bones : now->mesh.rest_bones())[kWristBone], face = wrist * now->face;
    items.push_back({wrist, {1, 1, 1}, {0.055f, 0.06f, 0.07f, 1}, now->watch, 0.2f});
    const auto line = [&](const std::string& s, float height, float down) {
        if (const int mesh = text_.mesh(s); mesh > 0) items.push_back({face * translation({0, 0.0004f, down}), {height, 1, height}, {0.75f, 0.78f, 0.8f, 1}, mesh, 0, true});
    };
    line(time, 0.0135f, -0.0025f);
    line(flown, 0.0070f, 0.0080f);
}

// The hand that has the lever of a switch is drawn holding it: thumb and index finger close on the lever, and the hand goes
// where the lever is, not where the controller is.
void CockpitView::pinch(int which, const Cockpit& cockpit, const HandInput& hand, float blend) {
    HandModel& h = hands_[which];
    const int lever = cockpit.pinched_by(which);
    if (cockpit.held_by(which) >= 0) h.pinching = 0;
    else h.pinching += ((lever >= 0 ? 1.0f : 0.0f) - h.pinching) * blend;
    if (h.pinching < 0.01f) {
        h.pinching = 0;
        const int held = cockpit.held_by(which);
        std::vector<Pose> bones = hand.bones;
        if (const float open = held >= 0 ? cockpit.instances()[held].control->loose_grip() : 0; open > 0) loosen_hand(bones, h.bare.rest_bones(), open);
        renderer_.update_mesh(h.now->id, h.now->mesh.pose(bones));
        return;
    }
    std::vector<Pose> bones = hand.bones.empty() ? h.bare.rest_bones() : hand.bones;
    const Vec3 fingers = hand.device.apply(h.pinch.blend(bones, h.pinching));
    if (lever >= 0) {
        const auto& i = cockpit.instances()[lever];
        h.shift = cockpit.world(i).apply(i.control->pinch().center) - fingers;
    }
    renderer_.update_mesh(h.now->id, h.now->mesh.pose(bones));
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
    items.push_back({b.tilt == 0 ? world * translation(b.center) : world * translation(b.center) * rotation({1, 0, 0}, b.tilt), b.half, color, cap, b.active ? 1.0f : glow});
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

void CockpitView::add_screen(std::vector<Item>& items, const Pose& world, const Screen& s, const Pose& head) {
    if (!screens) return;
    const Vec3 to = world.apply(s.center) - head.p;
    const bool seen = dot(to, head.rotate({0, 0, -1})) > 0.3f * length(to);  // otherwise the old picture will do
    const auto shown = screens->show(s.source, s.fps, seen);
    if (!shown) return;
    const float aspect = s.part == Screen::Part::All ? shown->aspect : shown->aspect / 2, half_x = std::min(s.half_x, s.half_z * aspect);
    Item item{world * translation(s.center), {half_x, 1, half_x / aspect}, {1, 1, 1, 1}, sheets_[static_cast<size_t>(s.part)]};
    item.picture = shown->picture, item.revision = shown->revision;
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
    const auto take = [&](Vec3 v) {
        s.low = {std::min(s.low.x, v.x), std::min(s.low.y, v.y), std::min(s.low.z, v.z)};
        s.high = {std::max(s.high.x, v.x), std::max(s.high.y, v.y), std::max(s.high.z, v.z)};
    };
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
    if (visible) add_decoration(panel.items, cockpit, n);
    if (const auto screen = i.control->screen(); visible && screen) add_screen(panel.items, world, *screen, vr.head());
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
    if (shown_[n] > kInvisible) add_model(panel.items, cockpit, n, Nodes::Rest);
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

// The hands that hold it. Drawn together with the control, so that fingers and handle cover each other correctly.
void CockpitView::add_holders(ScenePanel& panel, const Cockpit& cockpit, int n, const IVrBackend& vr) {
    const size_t from = panel.items.size();
    const bool through = cockpit.instances()[n].control->seats_hand() && covering(n).cover.style == Style::Hologram;  // the light of a hologram shows through the fingers
    for (int hand = 0; hand < 2; ++hand) {
        if (cockpit.held_by(hand) != n) continue;
        const HandInput& h = vr.hand(hand);
        panel.live = true;
        add_hand(panel.items, hand, cockpit.shown_palm(hand) * inverse(h.pose) * h.device, h, through ? 0.4f : 0.8f, glove_opacity_held);
    }
    style(panel.items, from, coverings_.front().cover);
    for (size_t k = from; k < panel.items.size(); ++k) panel.items[k].night = backlight;
}

ScenePanel CockpitView::menu_picture(const Cockpit& cockpit) {
    ScenePanel panel;
    panel.id = cockpit.menu_open() ? kMenuPanel : kWristPanel;
    panel.center = cockpit.menu_pose().p;
    panel.radius = cockpit.menu_open() ? Menu::kRadius : WristButton::kRadius;
    add_decoration(panel.items, cockpit, Cockpit::kMenu);
    style(panel.items, 0, coverings_.front().cover);
    return panel;
}

// A hand that holds nothing, with its ray, and the lever of a switch between its fingers.
ScenePanel CockpitView::hand_picture(const Cockpit& cockpit, int n, const HandInput& h) {
    const HandModel& model = hands_[n];
    Pose device = h.device;
    device.p = device.p + model.shift * model.pinching;
    ScenePanel panel;
    panel.id = kHandPanel + n;
    panel.center = device.apply({0, 0, 0.09f});
    panel.radius = kHandRadius;
    panel.hand = model.pinching > 0 ? -1 : n;  // it stays with the lever
    panel.live = true;
    add_hand(panel.items, n, device, h, 0.8f, glove_opacity);
    if (const auto& p = cockpit.pointer(n); p.instance >= 0 && p.ray) {  // the beginning of the ray, out of the finger
        const float half = std::min(length(p.at - h.aim.p) - kRayGap, kRayShown) / 2;
        if (half > 0) panel.items.push_back({h.aim * translation({0, 0, -kRayGap - half}), {0.0006f, 0.0006f, half}, {0.2f, 0.8f, 1.0f, 1}, block_, 1.0f});
    }
    style(panel.items, 0, coverings_.front().cover);
    if (cockpit.pinched_by(n) >= 0) {  // the lever once more, so that the fingers go round it
        const auto& i = cockpit.instances()[cockpit.pinched_by(n)];
        const std::string moving = i.type.params.value("moving_node", "");
        const Covering& made = covering(cockpit.pinched_by(n));
        const auto& pieces = models_.at(i.type.type);
        const size_t from = panel.items.size();
        for (size_t k = 0; k < pieces.size(); ++k)
            if (const Piece& p = pieces[k]; p.node == moving) {
                panel.items.push_back({place(i, cockpit.world(i), p.node), {1, 1, 1}, p.color, p.mesh, 1.0f});
                made.paint(panel.items.back(), made.coats.at(i.type.type)[k]);
            }
        style(panel.items, from, made.cover);
    }
    for (Item& item : panel.items) item.night = backlight;
    const size_t plates = panel.items.size();
    if (n == 0 && cockpit.menu_open())  // the plates of the tool the menu comes from, along the forearm
        for (int k = 0; k < 3; ++k)
            panel.items.push_back({h.device * translation({0.042f, 0, 0.125f + 0.032f * static_cast<float>(k)}) * rotation({0, 0, 1}, -90),
                                   {0.030f - 0.004f * static_cast<float>(k), 0.0012f, 0.013f}, {0.5f, 0.5f, 0.5f, 1}, block_, 1.0f});
    style(panel.items, plates, coverings_.front().cover);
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
    for (int n = 0; n < 2; ++n)
        if (vr.hand(n).valid && cockpit.held_by(n) < 0) panels.push_back(hand_picture(cockpit, n, vr.hand(n)));
    flat.resize(panels.size());
    stack(panels, flat, vr.head());
    return panels;
}

}  // namespace anycockpit
