#include "render/glove.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>

namespace anycockpit {

namespace {

constexpr int kWrist = 1, kThumb = 2, kIndex = 6, kLittle = 21;  // first bones
constexpr float kBevel = 0.0012f;

Vec3 unit(Vec3 v) {
    const float n = length(v);
    return n > 0 ? v * (1 / n) : v;
}
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 column(const Pose& p, int c) { return {p.m[0][c], p.m[1][c], p.m[2][c]}; }

using Point = HandMesh::Point;
using Field = std::function<float(const Point&)>;  // positive inside the zone

struct Triangle {
    Point at[3];
    bool sharp[3] = {};  // the side after corner k lies on the border of a zone
    const GloveZone* zone = nullptr;
    int plate = -1;
};

// A plate, or a zone that is only painted.
struct Patch {
    const GloveZone* zone = nullptr;
    std::vector<Field> inside;
    Vec3 center, out;  // out is 0: the zone goes round the hand and is lifted along its normals
    float shrink = 0;  // of the top, for slanting sides
};

Point between(const Point& a, const Point& b, float t) {
    Point p;
    p.position = a.position * (1 - t) + b.position * t;
    p.normal = unit(a.normal * (1 - t) + b.normal * t);
    std::vector<std::pair<float, uint16_t>> weights;
    for (const auto& [from, share] : {std::pair{&a, 1 - t}, std::pair{&b, t}})
        for (int k = 0; k < 4; ++k) {
            const float w = from->influence.weight[k] * share;
            if (w <= 0) continue;
            const auto same = std::find_if(weights.begin(), weights.end(), [&](const auto& x) { return x.second == from->influence.bone[k]; });
            if (same == weights.end()) weights.push_back({w, from->influence.bone[k]});
            else same->first += w;
        }
    std::sort(weights.rbegin(), weights.rend());
    weights.resize(std::min<size_t>(weights.size(), 4));
    float sum = 0;
    for (const auto& w : weights) sum += w.first;
    for (size_t k = 0; k < weights.size(); ++k) p.influence.weight[k] = weights[k].first / sum, p.influence.bone[k] = weights[k].second;
    return p;
}

constexpr char kCut = 2;

struct Polygon {
    std::vector<Point> at;
    std::vector<char> sharp;  // the side after this corner: 1 was so before, kCut has been cut for the zone at hand
};

// The part where the field is positive, or the rest.
Polygon part(const Polygon& p, const std::vector<float>& f, bool inside) {
    Polygon out;
    const size_t n = p.at.size();
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        const bool here = (f[i] > 0) == inside, next = (f[j] > 0) == inside;
        // Always from the outside in, so that both neighbours of a side cut it in exactly the same place.
        const auto border = [&] { return f[i] < f[j] ? between(p.at[i], p.at[j], f[i] / (f[i] - f[j])) : between(p.at[j], p.at[i], f[j] / (f[j] - f[i])); };
        if (here) out.at.push_back(p.at[i]), out.sharp.push_back(p.sharp[i]);
        if (here && !next) out.at.push_back(border()), out.sharp.push_back(kCut);
        if (!here && next) out.at.push_back(border()), out.sharp.push_back(p.sharp[i]);
    }
    return out;
}

void add(std::vector<Triangle>& to, const Polygon& p, const GloveZone* zone, int plate, char seam) {
    const auto sharp = [&](size_t i) { return p.sharp[i] == 1 || p.sharp[i] == seam; };
    for (size_t i = 1; i + 1 < p.at.size(); ++i) {
        Triangle t{{p.at[0], p.at[i], p.at[i + 1]}, {i == 1 && sharp(0), sharp(i), i + 2 == p.at.size() && sharp(i + 1)}, zone, plate};
        if (length(cross(t.at[1].position - t.at[0].position, t.at[2].position - t.at[0].position)) > 1e-10f) to.push_back(t);
    }
}

void apply(std::vector<Triangle>& triangles, const Patch& patch, int plate) {
    std::vector<Triangle> out;
    out.reserve(triangles.size() + 256);
    for (const Triangle& t : triangles) {
        const bool apart = std::any_of(patch.inside.begin(), patch.inside.end(), [&](const Field& f) { return f(t.at[0]) <= 0 && f(t.at[1]) <= 0 && f(t.at[2]) <= 0; });
        if (apart) {
            out.push_back(t);
            continue;
        }
        Polygon rest{{t.at[0], t.at[1], t.at[2]}, {t.sharp[0] ? 1 : 0, t.sharp[1] ? 1 : 0, t.sharp[2] ? 1 : 0}};
        for (const Field& field : patch.inside) {
            std::vector<float> f;
            for (const Point& p : rest.at) f.push_back(field(p));
            add(out, part(rest, f, false), t.zone, t.plate, 1);
            rest = part(rest, f, true);
            if (rest.at.size() < 3) break;
        }
        add(out, rest, patch.zone, patch.zone->raise > 0 ? plate : t.plate, patch.zone->raise > 0 ? 1 : kCut);  // a plate shows its border by its sides
    }
    triangles = std::move(out);
}

using Key = std::array<int, 3>;
Key key(Vec3 p) { return {static_cast<int>(std::lround(p.x * 2e5f)), static_cast<int>(std::lround(p.y * 2e5f)), static_cast<int>(std::lround(p.z * 2e5f))}; }

// Moves the plates up and closes their sides.
void lift(std::vector<Triangle>& triangles, const std::vector<Patch>& patches) {
    std::map<std::tuple<int, Key, Key>, int> sides;
    std::map<std::pair<int, Key>, Vec3> normals;
    const auto side = [&](const Triangle& t, int k) {
        const Key a = key(t.at[k].position), b = key(t.at[(k + 1) % 3].position);
        return std::tuple{t.plate, std::min(a, b), std::max(a, b)};
    };
    for (const Triangle& t : triangles) {
        if (t.plate < 0) continue;
        for (int k = 0; k < 3; ++k) {
            ++sides[side(t, k)];
            Vec3& n = normals[{t.plate, key(t.at[k].position)}];
            n = n + t.at[k].normal;
        }
    }
    const size_t count = triangles.size();
    for (size_t i = 0; i < count; ++i) {
        const Triangle low = triangles[i];
        if (low.plate < 0) continue;
        const Patch& patch = patches[low.plate];
        const bool ring = length(patch.out) == 0;
        Triangle high = low;
        for (int k = 0; k < 3; ++k) {
            Point& p = high.at[k];
            const Vec3 up = ring ? unit(normals[{low.plate, key(p.position)}]) : patch.out;
            if (!ring) {
                Vec3 to_center = patch.center - p.position;
                to_center = to_center - patch.out * dot(to_center, patch.out);
                p.position = p.position + to_center * patch.shrink;
                if (patch.zone->finish == Finish::Hard) p.normal = unit(p.normal * 0.5f + patch.out * 0.5f);  // stiff
            }
            p.position = p.position + up * patch.zone->raise;
        }
        triangles[i] = high;
        for (int k = 0; k < 3; ++k) {
            if (sides[side(low, k)] > 1) continue;
            const int m = (k + 1) % 3;
            const Vec3 middle = (low.at[k].position + low.at[m].position) * 0.5f, along = low.at[m].position - low.at[k].position;
            const Vec3 up = high.at[k].position - low.at[k].position;
            Vec3 n = unit(cross(along, up));
            const Vec3 third = low.at[(k + 2) % 3].position;
            if (dot(n, middle - third) < 0) n = n * -1.0f;
            Point a = low.at[k], b = low.at[m], c = high.at[m], d = high.at[k];
            a.normal = b.normal = c.normal = d.normal = n;
            const GloveZone* zone = patch.zone;
            triangles.push_back({{a, b, c}, {false, false, false}, zone, low.plate});
            triangles.push_back({{a, c, d}, {false, true, false}, zone, low.plate});
        }
    }
}

}  // namespace

HandMesh dress(const HandMesh& bare, const Glove& glove) {
    if (glove.zones.empty() || bare.inverse_bind.size() != 31) return bare;
    std::vector<Pose> bones;
    for (const Pose& p : bare.inverse_bind) bones.push_back(inverse(p));
    const auto zone = [&](const char* name) {
        const auto it = glove.zones.find(name);
        return it == glove.zones.end() ? nullptr : &it->second;
    };

    // The second axis of a finger bone points out of the back of the finger, or on the other hand into it.
    const Vec3 wrist = bones[kWrist].p;
    Vec3 back = unit(cross(bones[kIndex + 1].p - wrist, bones[kLittle + 1].p - wrist));
    if (dot(back, bones[kIndex + 4].p - bones[kIndex + 1].p) > 0) back = back * -1.0f;  // relaxed fingers bend towards the palm
    const float sign = dot(back, column(bones[kIndex + 1], 1)) > 0 ? 1.0f : -1.0f;
    std::array<Vec3, 31> backs;
    for (int i = 0; i < 31; ++i) backs[i] = i < kThumb ? back : column(bones[i], 1) * sign;
    const auto back_at = [&](const Point& p) {
        Vec3 v;
        for (int k = 0; k < 4; ++k) v = v + backs[p.influence.bone[k]] * p.influence.weight[k];
        return unit(v);
    };
    const auto weight_of = [](const Point& p, int first, int last, int aux) {
        float w = 0;
        for (int k = 0; k < 4; ++k)
            if ((p.influence.bone[k] >= first && p.influence.bone[k] <= last) || p.influence.bone[k] == aux) w += p.influence.weight[k];
        return w;
    };

    std::vector<Patch> patches;
    const auto paint = [&](const char* name, std::vector<Field> inside) {
        if (const GloveZone* z = zone(name)) patches.push_back({z, std::move(inside), {}, {}, 0});
    };
    // An octagon or a strip on the back of the hand or of a finger.
    const auto plate = [&](const char* name, Vec3 from, Vec3 to, Vec3 up, float half, float corner, int first, int last, int aux) {
        const GloveZone* z = zone(name);
        if (!z) return;
        const Vec3 center = (from + to) * 0.5f, along = unit(to - from), out = unit(up - along * dot(up, along)), across = cross(out, along);
        const float reach = length(to - from) / 2;
        Patch p{z, {}, center, out, z->raise > 0 ? std::min(kBevel / std::min(half, reach), 0.35f) : 0};
        p.inside.push_back([=](const Point& q) { return weight_of(q, first, last, aux) - 0.02f; });
        p.inside.push_back([=](const Point& q) { return dot(q.normal, out) - 0.15f; });
        for (const float s : {-1.0f, 1.0f}) {
            p.inside.push_back([=](const Point& q) { return reach - s * dot(q.position - center, along); });
            p.inside.push_back([=](const Point& q) { return half - s * dot(q.position - center, across); });
            if (corner > 0)
                for (const float r : {-1.0f, 1.0f})
                    p.inside.push_back([=](const Point& q) { return reach + half - corner - s * dot(q.position - center, along) - r * dot(q.position - center, across); });
        }
        patches.push_back(std::move(p));
    };

    paint("palm", {[=](const Point& p) { return p.position.z - wrist.z - 0.006f; }, [&](const Point& p) { return -0.25f - dot(p.normal, back_at(p)); }});
    for (int finger = 0; finger < 5; ++finger) {
        const int tip = finger == 0 ? kThumb + 3 : kIndex + (finger - 1) * 5 + 4, first = finger == 0 ? kThumb + 1 : tip - 3;
        const Vec3 last = bones[tip - 1].p, along = bones[tip].p - last;
        paint("fingertips", {[=](const Point& p) { return weight_of(p, first, tip, 26 + finger) - 0.4f; },
                             [=](const Point& p) { return dot(p.position - last, along) / dot(along, along) - 0.25f; }});
    }
    paint("cuff", {[=](const Point& p) { return wrist.z + 0.006f - p.position.z; }});
    paint("strap", {[=](const Point& p) { return p.position.z - wrist.z - 0.006f; }, [=](const Point& p) { return wrist.z + 0.021f - p.position.z; }});

    const Vec3 middle = bones[12].p, forward = unit(middle - wrist), side = unit(cross(back, forward));
    const Vec3 hand = wrist + (bones[kIndex + 1].p + bones[17].p - wrist * 2) * 0.5f;  // between the knuckles of index and ring
    plate("hand_plate", hand - forward * 0.047f, hand - forward * 0.017f, back, 0.021f, 0.008f, 0, 25, -1);
    for (int finger = 0; finger < 4; ++finger) {
        const int first = kIndex + finger * 5;  // of the metacarpal
        const float size = finger == 3 ? 0.85f : 1.0f;
        const Vec3 knuckle = bones[first + 1].p, joint = bones[first + 2].p, second = bones[first + 3].p;
        const Vec3 ahead = unit(unit(knuckle - bones[first].p) + unit(joint - knuckle));
        plate("knuckles", knuckle - ahead * 0.0095f, knuckle + ahead * 0.0085f, backs[first] + backs[first + 1], 0.0078f * size, 0.0035f, 0, 25, -1);
        const auto on = [](Vec3 a, Vec3 b, float t) { return a + (b - a) * t; };
        plate("finger_plates", on(knuckle, joint, 0.42f), on(knuckle, joint, 0.86f), backs[first + 1], 0.0066f * size, 0.0025f, first + 1, first + 4, 27 + finger);
        plate("finger_plates", on(joint, second, 0.25f), on(joint, second, 0.85f), backs[first + 2], 0.0060f * size, 0.0022f, first + 1, first + 4, 27 + finger);
        plate("lines", on(knuckle, joint, 0.50f), on(knuckle, joint, 0.78f), backs[first + 1], 0.0009f, 0, first + 1, first + 4, 27 + finger);
    }
    plate("finger_plates", bones[kThumb + 1].p + (bones[kThumb + 2].p - bones[kThumb + 1].p) * 0.3f, bones[kThumb + 1].p + (bones[kThumb + 2].p - bones[kThumb + 1].p) * 0.85f,
          backs[kThumb + 1], 0.0072f, 0.0028f, kThumb, kThumb + 3, 26);
    for (const float s : {-1.0f, 1.0f}) plate("lines", hand - forward * 0.041f + side * (0.011f * s), hand - forward * 0.023f + side * (0.011f * s), back, 0.001f, 0, 0, 25, -1);

    std::vector<Triangle> triangles;
    for (size_t i = 0; i + 2 < bare.indices.size(); i += 3) {
        Triangle t;
        t.zone = zone("back");
        for (int k = 0; k < 3; ++k) t.at[k] = bare.points[bare.point[bare.indices[i + k]]];
        triangles.push_back(t);
    }
    for (size_t i = 0; i < patches.size(); ++i) apply(triangles, patches[i], static_cast<int>(i));
    lift(triangles, patches);

    HandMesh out;
    out.inverse_bind = bare.inverse_bind;
    std::map<std::tuple<Key, Key>, uint32_t> points;
    std::map<std::tuple<uint32_t, const GloveZone*, int>, uint32_t> corners;
    for (const Triangle& t : triangles)
        for (int k = 0; k < 3; ++k) {
            const Point& p = t.at[k];
            const auto [point, fresh] = points.try_emplace({key(p.position), key(p.normal * 0.005f)}, static_cast<uint32_t>(out.points.size()));
            if (fresh) out.points.push_back(p);
            // A component of `edge` runs from 0 on a side to 1 at the corner opposite to it, see mark_edges; side k+1 is opposite to corner k.
            const auto edge = [&](int opposite) { return t.sharp[(opposite + 1) % 3] && opposite != k ? 0.0f : 1.0f; };
            const Vec3 marks{edge(0), edge(1), edge(2)};
            const int code = (marks.x > 0 ? 1 : 0) + (marks.y > 0 ? 2 : 0) + (marks.z > 0 ? 4 : 0);
            const auto [corner, added] = corners.try_emplace({point->second, t.zone, code}, static_cast<uint32_t>(out.vertices.size()));
            if (added) {
                Vertex v;
                v.u = p.position.y, v.v = p.position.z;  // the weave sticks to the glove
                v.edge = marks;
                v.paint = {t.zone->color.x, t.zone->color.y, t.zone->color.z, static_cast<float>(t.zone->finish)};
                out.vertices.push_back(v);
                out.point.push_back(point->second);
            }
            out.indices.push_back(corner->second);
        }
    return out;
}

}  // namespace anycockpit
