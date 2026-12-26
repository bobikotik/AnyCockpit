#include "vr/picture.h"

#include <algorithm>

namespace anycockpit {

namespace {
bool same_place(const Item& a, const Item& b) { return a.mesh == b.mesh && a.scale == b.scale && a.pose == b.pose; }  // its light does not matter
}

bool Picture::create(Renderer& renderer, float radius) {
    target_ = renderer.add_target(panel_pixels(radius, renderer.size()));
    return ready();
}

bool Picture::outdated(const Renderer& renderer, const ScenePanel& scene, const std::array<Vec3, 2>& eyes) const {
    if (!drawn_ || scene.live || scene_.live || scene.radius != scene_.radius || scene.center != scene_.center) return true;
    if (renderer.light != tint_ || scene.items != scene_.items || !std::equal(scene.hiding.begin(), scene.hiding.end(), scene_.hiding.begin(), scene_.hiding.end(), same_place)) return true;
    for (int eye = 0; eye < 2; ++eye)
        if (parallax_error(scene.center, scene.radius, eyes_[eye], eyes[eye]) > kPixel) return true;
    return false;
}

bool Picture::update(Renderer& renderer, const ScenePanel& scene, Vec3 head, const std::array<Vec3, 2>& eyes) {
    if (!outdated(renderer, scene, eyes)) return false;
    renderer.resize_target(target_, panel_pixels(scene.radius, renderer.size(), scene.fine));  // another profile may have another control under this id
    panel_ = make_panel(scene.center, scene.radius, head);
    renderer.begin_target(target_);
    for (int eye = 0; eye < 2; ++eye) renderer.draw_eye(eye, look_through(panel_, eyes[eye]), scene.items, scene.hiding);
    renderer.end_target();
    drawn_ = true;
    scene_ = scene;
    eyes_ = eyes;
    tint_ = renderer.light;
    return true;
}

}  // namespace anycockpit
