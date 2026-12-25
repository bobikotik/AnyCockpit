// glTF loading: control models and the SteamVR hand.
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include "render/renderer.h"

namespace anycockpit {

struct ModelPiece {
    std::string node;  // the glTF node carrying the mesh
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Color color;
};

// Vertices are in model space, node transforms already applied. Throws std::runtime_error.
std::vector<ModelPiece> load_model(const std::filesystem::path& path);

// A mesh bent by the 31 bones of the SteamVR hand skeleton.
struct HandMesh {
    struct Influence {
        std::array<uint16_t, 4> bone{};
        std::array<float, 4> weight{};
    };
    struct Point {
        Vec3 position, normal;  // at rest
        Influence influence;
    };
    std::vector<Point> points;
    std::vector<Vertex> vertices;  // all but position and normal, which come from
    std::vector<uint32_t> point;   // this point
    std::vector<uint32_t> indices;
    std::vector<Pose> inverse_bind;

    // `bones` in hand space; empty: the rest pose.
    std::vector<Vertex> pose(const std::vector<Pose>& bones) const;
    std::vector<Pose> rest_bones() const;
};

// Thumb and index finger closed on something small, the others curled.
struct PinchPose {
    std::vector<Pose> bones;  // relative to the wrist bone
    Vec3 at;                  // between the fingertips
    // Bends live bones to it, `amount` 0..1. Returns the point between the fingertips of the full pinch, in hand space.
    Vec3 blend(std::vector<Pose>& live, float amount) const;
};
PinchPose pinch_pose(const std::vector<Pose>& rest);
HandMesh load_hand(const std::filesystem::path& path);

}  // namespace anycockpit
