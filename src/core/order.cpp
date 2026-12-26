#include "core/order.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {

// 1: `o` covers the panel, -1: the panel covers it, 0: the panel does not tell.
int against(const Seen::Flat& panel, Vec3 o, Vec3 eye) {
    const Pose in = inverse(panel.pose);
    const Vec3 e = in.apply(eye), p = in.apply(o);
    if (std::fabs(e.y) < 0.001f || std::fabs(p.y) < 0.0005f) return 0;
    if ((e.y > 0) == (p.y > 0)) return 1;
    const Vec3 through = e + (p - e) * (e.y / (e.y - p.y));  // where the view of it meets the plane
    return std::fabs(through.x) <= panel.half_x && std::fabs(through.z) <= panel.half_z ? -1 : 0;
}

// The same for another panel, which has to be on one side as a whole.
int against(const Seen::Flat& panel, const Seen::Flat& o, Vec3 eye) {
    const Pose in = inverse(panel.pose), there = in * o.pose;
    const float e = in.apply(eye).y;
    if (std::fabs(e) < 0.001f) return 0;
    int sides = 0;  // 1: some corner is on the side of the eyes, 2: behind
    for (const float x : {-1.0f, 1.0f})
        for (const float z : {-1.0f, 1.0f})
            if (const float y = there.apply({x * o.half_x, 0, z * o.half_z}).y; std::fabs(y) > 0.0005f) sides |= (y > 0) == (e > 0) ? 1 : 2;
    return sides == 1 ? 1 : sides == 2 ? -1 : 0;
}
int against(const Seen& panel, const Seen& o, Vec3 eye) { return !panel.flat ? 0 : o.flat ? against(*panel.flat, *o.flat, eye) : against(*panel.flat, o.center, eye); }

}  // namespace

bool overlap(const Seen& a, const Seen& b, Vec3 eye) {
    const Vec3 to_a = a.center - eye, to_b = b.center - eye;
    const float da = length(to_a), db = length(to_b);
    if (da <= a.radius || db <= b.radius) return true;
    return std::acos(std::clamp(dot(to_a, to_b) / (da * db), -1.0f, 1.0f)) < std::asin(a.radius / da) + std::asin(b.radius / db);
}

namespace {

// > 0: b covers a. The size says how sure that is.
int covers(const Seen& a, const Seen& b, Vec3 eye) {
    constexpr int kSure = 100;
    if (!overlap(a, b, eye)) return 0;
    const int by_a = against(a, b, eye), by_b = -against(b, a, eye);
    if (by_a * by_b < 0) return 0;  // the two sides of a fold: neither covers the other
    if (by_a + by_b != 0) return by_a + by_b > 0 ? kSure : -kSure;
    return length(a.center - eye) >= length(b.center - eye) ? 1 : -1;
}

}  // namespace

std::vector<int> drawing_order(const std::vector<Seen>& all, Vec3 eye) {
    const size_t n = all.size();
    std::vector<int> under(n), place(n, -1), relation(n * n);  // `under`: how much of what it covers is not drawn yet
    for (size_t a = 0; a < n; ++a)
        for (size_t b = a + 1; b < n; ++b) {
            const int c = covers(all[a], all[b], eye);
            relation[a * n + b] = c, relation[b * n + a] = -c;
            under[c > 0 ? b : a] += std::abs(c);
        }
    // In a ring the least certain is given up. Without a reason to change the order stays, so that SteamVR has little to do.
    for (size_t k = 0; k < n; ++k) {
        size_t next = n;
        for (size_t i = 0; i < n; ++i)
            if (place[i] < 0 && (next == n || under[i] < under[next])) next = i;
        place[next] = static_cast<int>(k);
        for (size_t i = 0; i < n; ++i) under[i] -= std::max(0, relation[next * n + i]);
    }
    return place;
}

}  // namespace anycockpit
