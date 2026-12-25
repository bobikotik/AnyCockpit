#include "render/model.h"

#include <memory>
#include <stdexcept>

#pragma warning(push, 0)
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#pragma warning(pop)

namespace anycockpit {

namespace {

using File = std::unique_ptr<cgltf_data, decltype(&cgltf_free)>;

File open(const std::filesystem::path& path) {
    cgltf_options options{};
    cgltf_data* data = nullptr;
    // cgltf converts file names from UTF-8 itself on Windows.
    const auto name = path.u8string();
    const char* utf8 = reinterpret_cast<const char*>(name.c_str());
    const auto fail = [&](const char* what) { return std::runtime_error(path.string() + ": " + what); };
    if (cgltf_parse_file(&options, utf8, &data) != cgltf_result_success) throw fail("cannot read this glTF file");
    File file(data, cgltf_free);
    if (cgltf_load_buffers(&options, data, utf8) != cgltf_result_success) throw fail("cannot load its buffers");
    if (cgltf_validate(data) != cgltf_result_success) throw fail("is not valid glTF");
    return file;
}

const cgltf_accessor* find(const cgltf_primitive& p, cgltf_attribute_type type) {
    for (size_t i = 0; i < p.attributes_count; ++i)
        if (p.attributes[i].type == type && p.attributes[i].index == 0) return p.attributes[i].data;
    return nullptr;
}

Vec3 read3(const cgltf_accessor* a, size_t i) {
    float v[3] = {};
    if (a) cgltf_accessor_read_float(a, i, v, 3);
    return {v[0], v[1], v[2]};
}

void read_mesh(const cgltf_primitive& p, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    const auto* position = find(p, cgltf_attribute_type_position);
    const auto* normal = find(p, cgltf_attribute_type_normal);
    if (!position || !normal || p.type != cgltf_primitive_type_triangles)
        throw std::runtime_error("model meshes need triangles with positions and normals");
    vertices.resize(position->count);
    for (size_t i = 0; i < vertices.size(); ++i) vertices[i] = {read3(position, i), read3(normal, i), 0, 0, {1, 1, 1}};
    indices.resize(p.indices ? p.indices->count : vertices.size());
    for (size_t i = 0; i < indices.size(); ++i)
        indices[i] = static_cast<uint32_t>(p.indices ? cgltf_accessor_read_index(p.indices, i) : i);
}

Vec3 normalized(Vec3 v) {
    const float n = length(v);
    return n > 0 ? v * (1 / n) : v;
}

// Column-major glTF matrix. Scale is kept inside `m`.
Pose from_gltf(const float g[16]) {
    Pose p;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) p.m[r][c] = g[c * 4 + r];
    p.p = {g[12], g[13], g[14]};
    return p;
}

}  // namespace

std::vector<ModelPiece> load_model(const std::filesystem::path& path) {
    const File file = open(path);
    std::vector<ModelPiece> pieces;
    for (size_t n = 0; n < file->nodes_count; ++n) {
        const cgltf_node& node = file->nodes[n];
        if (!node.mesh) continue;
        float matrix[16];
        cgltf_node_transform_world(&node, matrix);
        const Pose world = from_gltf(matrix);
        for (size_t i = 0; i < node.mesh->primitives_count; ++i) {
            const cgltf_primitive& p = node.mesh->primitives[i];
            ModelPiece piece;
            piece.node = node.name ? node.name : "";
            read_mesh(p, piece.vertices, piece.indices);
            for (Vertex& v : piece.vertices) v = {world.apply(v.position), normalized(world.rotate(v.normal)), 0, 0, {1, 1, 1}};
            if (p.material && p.material->has_pbr_metallic_roughness) {
                const float* c = p.material->pbr_metallic_roughness.base_color_factor;
                piece.color = {c[0], c[1], c[2], c[3]};
            }
            pieces.push_back(std::move(piece));
        }
    }
    if (pieces.empty()) throw std::runtime_error(path.string() + ": has no meshes");
    return pieces;
}

namespace {
// The file has the fingers along +Z and the wrist at the origin; the live skeleton turns it round.
const Pose kAtRest = translation({0, 0, 0.16f}) * rotation({0, 1, 0}, 180);
constexpr int kWrist = 1, kThumb = 2, kIndex = 6, kLittle = 21;  // first bones; a finger has its tip as the last one
constexpr float kDeep = 0.008f;    // from the tips to where the lever lies
constexpr float kApart = 0.021f;  // metres between the tip bones: a lever and the flesh of two fingers

Vec3 across(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

// Turns the bones from `first` to `last` about the joint `first`.
void bend(std::vector<Pose>& bones, int first, int last, Vec3 axis, float degrees) {
    const Vec3 joint = bones[first].p;
    const Pose turn = translation(joint) * rotation(axis, degrees) * translation(joint * -1.0f);
    for (int i = first; i <= last; ++i) bones[i] = turn * bones[i];
}

// Brings the tip to a place by turning every joint a little at a time.
void reach(std::vector<Pose>& bones, int first, int tip, Vec3 to) {
    for (int round = 0; round < 30; ++round)
        for (int joint = tip - 1; joint >= first; --joint) {
            const Vec3 now = normalized(bones[tip].p - bones[joint].p), wanted = normalized(to - bones[joint].p);
            const Vec3 axis = across(now, wanted);
            const float sine = length(axis);
            if (sine < 1e-4f) continue;
            bend(bones, joint, tip, axis * (1 / sine), std::atan2(sine, dot(now, wanted)) * 57.29578f * 0.5f);
        }
}
}  // namespace

HandMesh load_hand(const std::filesystem::path& path) {
    const File file = open(path);
    if (file->skins_count != 1 || file->meshes_count != 1 || file->meshes[0].primitives_count != 1 ||
        file->skins[0].joints_count != 31 || !file->skins[0].inverse_bind_matrices)
        throw std::runtime_error(path.string() + ": not a SteamVR hand model");
    HandMesh h;
    const cgltf_primitive& p = file->meshes[0].primitives[0];
    read_mesh(p, h.vertices, h.indices);
    const auto* joints = find(p, cgltf_attribute_type_joints);
    const auto* weights = find(p, cgltf_attribute_type_weights);
    if (!joints || !weights) throw std::runtime_error(path.string() + ": has no bone weights");
    for (size_t i = 0; i < h.vertices.size(); ++i) {
        HandMesh::Influence influence;
        cgltf_uint bone[4] = {};
        cgltf_accessor_read_uint(joints, i, bone, 4);
        cgltf_accessor_read_float(weights, i, influence.weight.data(), 4);
        // Valve's files are scaled so that the squares add up to 1; the weights themselves have to.
        auto& weight = influence.weight;
        const float sum = weight[0] + weight[1] + weight[2] + weight[3];
        if (!(sum > 0)) throw std::runtime_error(path.string() + ": a vertex has no bone weights");
        for (float& w : weight) w /= sum;
        for (int k = 0; k < 4; ++k) {
            if (bone[k] >= 31) throw std::runtime_error(path.string() + ": bad bone index");
            influence.bone[k] = static_cast<uint16_t>(bone[k]);
        }
        h.points.push_back({h.vertices[i].position, h.vertices[i].normal, influence});
        h.point.push_back(static_cast<uint32_t>(i));
    }
    for (size_t i = 0; i < 31; ++i) {
        float matrix[16];
        cgltf_accessor_read_float(file->skins[0].inverse_bind_matrices, i, matrix, 16);
        h.inverse_bind.push_back(from_gltf(matrix));
    }
    return h;
}

std::vector<Pose> HandMesh::rest_bones() const {
    std::vector<Pose> bones;
    for (const Pose& p : inverse_bind) bones.push_back(kAtRest * inverse(p));
    return bones;
}

PinchPose pinch_pose(const std::vector<Pose>& rest) {
    std::vector<Pose> bones = rest;
    const Vec3 wrist = bones[kWrist].p, index = bones[kIndex + 1].p - wrist, little = bones[kLittle + 1].p - wrist;
    Vec3 palm = normalized(across(index, little));  // out of the palm; the thumb is on that side
    if (dot(palm, bones[kThumb + 3].p - bones[kIndex + 1].p) < 0) palm = palm * -1.0f;
    for (int finger = 0; finger < 4; ++finger) {
        const int first = kIndex + finger * 5, tip = first + 4;
        const Vec3 along = normalized(bones[tip].p - bones[first + 1].p), axis = normalized(across(along, palm));
        const float curl = finger == 0 ? 0 : 8.0f * static_cast<float>(finger);  // the little finger the most
        bend(bones, first + 1, tip, axis, 42 + curl);
        bend(bones, first + 2, tip, axis, finger == 0 ? 38 : 48 + curl);
        bend(bones, first + 3, tip, axis, finger == 0 ? 14.0f : 30.0f);
    }
    // The thumb comes to the soft side of the index finger, and both meet halfway.
    const int index_tip = kIndex + 4, thumb_tip = kThumb + 3;
    const Vec3 between = (bones[index_tip].p * 0.65f) + bones[thumb_tip].p * 0.35f;
    const Vec3 side = normalized(bones[thumb_tip].p - bones[index_tip].p);
    reach(bones, kThumb, thumb_tip, between + side * (kApart / 2));
    reach(bones, kIndex + 1, index_tip, between - side * (kApart / 2));
    PinchPose pinch;
    const Pose from = inverse(bones[kWrist]);
    for (const Pose& b : bones) pinch.bones.push_back(from * b);
    const Vec3 tips = (bones[thumb_tip].p + bones[index_tip].p) * 0.5f, joints = (bones[thumb_tip - 1].p + bones[index_tip - 1].p) * 0.5f;
    pinch.at = from.apply(tips + normalized(joints - tips) * kDeep);
    return pinch;
}

Vec3 PinchPose::blend(std::vector<Pose>& live, float amount) const {
    const Pose wrist = live.at(kWrist);
    for (size_t i = kThumb; i < live.size(); ++i) {
        const Pose to = wrist * bones[i];
        Pose& b = live[i];
        const auto column = [&](int c) {
            return Vec3{b.m[0][c], b.m[1][c], b.m[2][c]} * (1 - amount) + Vec3{to.m[0][c], to.m[1][c], to.m[2][c]} * amount;
        };
        const Vec3 x = normalized(column(0)), z = normalized(across(x, column(1))), y = across(z, x);
        const Vec3 axes[] = {x, y, z};
        for (int c = 0; c < 3; ++c) b.m[0][c] = axes[c].x, b.m[1][c] = axes[c].y, b.m[2][c] = axes[c].z;
        b.p = b.p * (1 - amount) + to.p * amount;
    }
    return wrist.apply(at);
}

std::vector<Vertex> HandMesh::pose(const std::vector<Pose>& bones) const {
    std::vector<Pose> skin(inverse_bind.size(), kAtRest);
    if (bones.size() == skin.size())
        for (size_t i = 0; i < bones.size(); ++i) skin[i] = bones[i] * inverse_bind[i];
    std::vector<std::pair<Vec3, Vec3>> moved(points.size());
    for (size_t i = 0; i < points.size(); ++i) {
        Vec3 p, n;
        for (int k = 0; k < 4; ++k) {
            const float w = points[i].influence.weight[k];
            if (w <= 0) continue;
            const Pose& s = skin[points[i].influence.bone[k]];
            p = p + s.apply(points[i].position) * w;
            n = n + s.rotate(points[i].normal) * w;
        }
        moved[i] = {p, normalized(n)};
    }
    std::vector<Vertex> out = vertices;
    for (size_t i = 0; i < out.size(); ++i) out[i].position = moved[point[i]].first, out[i].normal = moved[point[i]].second;
    return out;
}

}  // namespace anycockpit
