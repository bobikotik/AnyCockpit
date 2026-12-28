#include "core/stack.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {

constexpr float kGap = 0.006f, kLeastGap = 0.002f;  // of the distance; the first when it is placed, the second is enough to stay
constexpr float kTurned = 0.985f, kMovedOff = 0.06f;  // of the best place: cosine of 10°, and a share of the distance. One seen at a slant is blurred
constexpr float kNearest = 0.35f;                   // of the distance of the thing itself

// How far along `way` the plane is, in lengths of `way`; 0 if it is not met.
float until(const Panel& p, Vec3 from, Vec3 way) {
    const Vec3 out = p.pose.rotate({0, 0, 1});
    const float along = dot(way, out);
    return along < -0.05f * length(way) ? dot(p.pose.p - from, out) / along : 0;
}

bool within(Vec3 way, Vec3 from, Vec3 center, float radius) {
    const Vec3 to = center - from;
    const float far = length(to);
    return far <= radius || dot(way, to) >= length(way) * std::sqrt(std::max(0.0f, far * far - radius * radius));
}

// Ways through a sphere: its middle, half way out and just inside its outline.
template <typename F> void each_way(Vec3 center, float radius, Vec3 from, const F& f) {
    const Pose face = make_panel(center, radius, from).pose;
    f(center - from);
    for (const float out : {0.5f, 0.98f})
        for (int k = 0; k < 12; ++k) {
            const float a = static_cast<float>(k) * 30 / kDegreesPerRadian;
            f(face.apply({std::cos(a) * radius * out, std::sin(a) * radius * out, 0}) - from);
        }
}

std::vector<Standing> near(Vec3 center, float radius, const std::vector<Standing>& all, Vec3 eye) {  // those that may overlap
    constexpr float kEyes = 0.05f;  // they are not where `eye` is
    std::vector<Standing> some;
    const Vec3 to = center - eye;
    const float far = length(to), own = radius + kEyes;
    for (const Standing& o : all) {
        const Vec3 other = o.center - eye;
        const float away = length(other), its = o.radius + kEyes;
        if (far <= own || away <= its || std::acos(std::clamp(dot(to, other) / (far * away), -1.0f, 1.0f)) < std::asin(own / far) + std::asin(its / away)) some.push_back(o);
    }
    return some;
}

struct Ray { Vec3 from, way; float other; };  // where both are seen; how far along it the nearest of the others is

std::vector<Ray> shared(Vec3 center, float radius, const std::vector<Standing>& under, const Eyes& eyes) {
    std::vector<Ray> all;
    for (const Vec3 eye : eyes) {
        each_way(center, radius, eye, [&](Vec3 way) {
            float nearest = 0;
            for (const Standing& o : under)
                if (within(way, eye, o.center, o.radius))
                    if (const float other = until(o.panel, eye, way); other > 0 && (nearest == 0 || other < nearest)) nearest = other;
            if (nearest > 0) all.push_back({eye, way, nearest});
        });
        for (const Standing& o : under)
            each_way(o.center, o.radius, eye, [&](Vec3 way) {
                if (!within(way, eye, center, radius)) return;
                if (const float other = until(o.panel, eye, way); other > 0) all.push_back({eye, way, other});
            });
    }
    return all;
}

// The smallest share of the way to one of the others at which this one is met: above 1 it is in front everywhere.
float room(const Panel& p, const std::vector<Ray>& rays) {
    float least = 1e6f;
    for (const Ray& r : rays) {
        const float own = until(p, r.from, r.way);
        least = std::min(least, own > 0 ? r.other / own : 0.0f);
    }
    return least;
}

bool holds(const Panel& p, Vec3 center, float radius, const Eyes& eyes) {  // the whole outline is on it
    bool all = true;
    for (const Vec3 eye : eyes)
        each_way(center, radius, eye, [&](Vec3 way) {
            const float t = until(p, eye, way);
            const Vec3 at = inverse(p.pose).apply(eye + way * t);
            all = all && t > 0 && std::fabs(at.x) <= p.half && std::fabs(at.y) <= p.half;
        });
    return all;
}

}  // namespace

Panel stand_before(Vec3 center, float radius, const std::vector<Standing>& all, Vec3 head, const Eyes& eyes) {
    const std::vector<Standing> under = near(center, radius, all, head);
    const std::vector<Ray> rays = shared(center, radius, under, eyes);
    const Panel usual = make_panel(center, radius, head);
    std::vector<Pose> turns{usual.pose};
    for (const Standing& o : under) turns.push_back(o.panel.pose);
    Panel best = usual;
    float farthest = 0;
    for (size_t n = 0; n < turns.size(); ++n) {
        Panel it{turns[n], usual.half};
        float share = 1;
        for (int pass = 0; pass < 4; ++pass) {  // the eyes are beside the point it is moved to, so once is not exact
            it.pose.p = head + (center - head) * share;
            const float space = room(it, rays) * (1 - kGap);
            if (space >= 1) break;
            share = std::max(share * space, kNearest);
            if (share <= farthest) break;
        }
        it.pose.p = head + (center - head) * share;
        if (share <= farthest || (n > 0 && !holds(it, center, radius, eyes))) continue;
        farthest = share;
        best = it;
        if (share == 1) break;
    }
    return best;
}

bool stands_before(const Standing& it, const std::vector<Standing>& under, const Eyes& eyes) {
    return room(it.panel, shared(it.center, it.radius, near(it.center, it.radius, under, (eyes[0] + eyes[1]) * 0.5f), eyes)) > 1 + kLeastGap;
}

bool may_stay(const Standing& it, const std::vector<Standing>& under, Vec3 head, const Eyes& eyes) {
    const Vec3 forward{0, 0, 1};
    const Pose best = stand_before(it.center, it.radius, under, head, eyes).pose;
    return dot(it.panel.pose.rotate(forward), best.rotate(forward)) > kTurned && length(it.panel.pose.p - best.p) < kMovedOff * length(it.center - head) &&
           holds(it.panel, it.center, it.radius, eyes) && stands_before(it, under, eyes);
}

}  // namespace anycockpit
