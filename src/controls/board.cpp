// A table and a plate at an angle. They do nothing themselves: see core/board.h.
#include "controls/behaviors.h"
#include "core/board.h"

#include <algorithm>

namespace anycockpit {

namespace {

class Surface final : public IControl {
public:
    explicit Surface(const nlohmann::json& p) : board_(board_of(p)) {}
    float radius() const override { return board_.radius(); }
    std::optional<Vec3> middle() const override { return board_.face().p; }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string&) const override { return {}; }
    void decorate(Decoration& d) const override {
        const Pose face = board_.face();
        const auto on_face = [&](Vec3 at, Vec3 half, Vec3 color) {
            d.blocks.push_back({face.apply(at), half, color});
            d.blocks.back().tilt = board_.angle;
        };
        constexpr float kHalf = Board::kThickness / 2, kInset = 0.012f, kLine = 0.0008f, kStraight = 0.87f;  // the corners are cut off
        const Vec3 body{0.05f, 0.05f, 0.055f}, metal{0.33f, 0.35f, 0.38f}, light{0.5f, 0.5f, 0.5f};
        const float x = board_.half_x(), z = board_.half_z();
        on_face({0, -kHalf, 0}, {x, kHalf, z}, body);
        for (const float side : {-1.0f, 1.0f}) {  // a line along the edges shows how the surface lies
            on_face({side * (x - kInset), 0.0002f, 0}, {kLine, 0.0002f, z * kStraight}, light);
            on_face({0, 0.0002f, side * (z - kInset)}, {x * kStraight, 0.0002f, kLine}, light);
        }
        d.blocks.push_back({board_.bar(), {board_.bar_half(), 0.004f, 0.005f}, light});
        d.blocks.back().tilt = board_.angle;
        if (!board_.hinged || board_.angle == 0) return;
        d.blocks.push_back({{0, -kHalf, 0}, {x, 0.005f, 0.005f}, metal});  // the hinge
        // On each side a bracket: along the foot, then up to the back of the plate.
        const float down = std::fabs(board_.angle) / kDegreesPerRadian, sign = board_.angle < 0 ? -1.0f : 1.0f, foot = std::min(0.07f, board_.depth * 0.5f);
        const Vec3 end{0, 0, -foot}, back = face.apply({0, 0, board_.half_z() - foot});
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 at{side * (x - 0.02f), -kHalf, 0};
            d.blocks.push_back({at + end * 0.5f, {0.005f, 0.0025f, foot / 2}, metal});
            d.blocks.push_back({at + (end + back) * 0.5f, {0.004f, 0.0025f, foot * std::sin(down / 2)}, metal});
            d.blocks.back().tilt = sign * 90 + board_.angle / 2;
        }
    }

private:
    Board board_;
};

}  // namespace

Behavior board_behavior() {
    return {.name = "board", .make = make<Surface>, .place = translation({0, -0.55f, -0.42f}),
            .settings = {{"width_cm", "Width, cm", 10, 150, 5}, {"depth_cm", "Depth, cm", 10, 100, 5}, {"angle_deg", "Angle, °", -90, 90, 15, {}, "form", "plate"}},
            .more = {"form"},
            .on_panels = false,
            .reference = "- `form` — it belongs to the model: `\"table\"`, whose place is the middle of its surface; `\"plate\"`, which rises by `angle_deg` from its near edge, "
                         "and its place is the middle of that edge\n"};
}

}  // namespace anycockpit
