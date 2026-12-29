// The part of CockpitView about the hands: gloves, the watch, the ray, and how they lie on what they hold.
#include "app/cockpit_view.h"

#include <algorithm>
#include <cmath>

#include "core/hand.h"
#include "platform/log.h"

namespace anycockpit {

namespace {
constexpr float kHandRadius = 0.17f;
constexpr float kRayGap = 0.012f, kRayShown = 0.045f;  // metres before the fingertip
const Color kHandColor{0.16f, 0.17f, 0.19f, 1};
}  // namespace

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

// How a hand is drawn on what it holds: like the real one, or closed round a thing that is thicker than the controller.
CockpitView::HeldHand CockpitView::held_hand(int which, const Cockpit& cockpit, const HandInput& hand) const {
    const int held = cockpit.held_by(which);
    if (held < 0) return {hand.device, hand.bones};
    const auto& i = cockpit.instances()[held];
    const auto rod = i.control->clasped();
    if (!rod || !hands_[which].now) return {cockpit.shown_palm(which) * inverse(hand.pose) * hand.device, hand.bones};
    const Pose world = cockpit.world(i), turn = rigid(world);
    const Rod there{world.apply(rod->at), turn.rotate(rod->along), rod->radius * i.whole, turn.rotate(rod->out)};
    const std::vector<Pose>& rest = hands_[which].bare.rest_bones();
    const Pose device = hand_round(rest, which == kRight, there), back = inverse(device);
    return {device, clasp(rest, {back.apply(there.at), back.rotate(there.along), there.radius, back.rotate(there.out)})};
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
        const std::vector<Pose> bones = held_hand(which, cockpit, hand).bones;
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

// The hands that hold it. Drawn together with the control, so that fingers and handle cover each other correctly.
void CockpitView::add_holders(ScenePanel& panel, const Cockpit& cockpit, int n, const IVrBackend& vr) {
    const size_t from = panel.items.size();
    const bool through = cockpit.instances()[n].control->seats_hand() && covering(n).cover.style == Style::Hologram;  // the light of a hologram shows through the fingers
    for (int hand = 0; hand < 2; ++hand) {
        if (cockpit.held_by(hand) != n) continue;
        const HandInput& h = vr.hand(hand);
        panel.live = true;
        HandInput drawn = h;
        auto [device, bones] = held_hand(hand, cockpit, h);
        drawn.bones = std::move(bones);  // the watch is on them
        add_hand(panel.items, hand, device, drawn, through ? 0.4f : 0.8f, looks_.at(static_cast<size_t>(n)).hand);
    }
    style(panel.items, from, coverings_.front().cover);
    for (size_t k = from; k < panel.items.size(); ++k) panel.items[k].night = backlight;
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

}  // namespace anycockpit
