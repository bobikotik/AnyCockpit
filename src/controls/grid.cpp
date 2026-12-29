// Panel that carries other controls, in cells or anywhere on it. Does nothing itself: see core/grid.h and core/board.h.
#include "controls/behaviors.h"
#include "core/grid.h"
#include "core/language.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {

constexpr Vec3 kLight{0.5f, 0.5f, 0.5f}, kMetal{0.33f, 0.35f, 0.38f}, kBody{0.05f, 0.05f, 0.055f};

class GridPanel final : public IControl {
public:
    explicit GridPanel(const nlohmann::json& p) : grid_(grid_of(p)), label_(p.value("label", "")) {}
    float radius() const override { return grid_.radius() + (grid_.joined && angle_ != 0 ? bracket() : 0); }
    void join(std::optional<float> angle) override { grid_.joined = angle.has_value(), angle_ = angle.value_or(0.0f); }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string&) const override { return {}; }
    void decorate(Decoration& d) const override {
        constexpr float kHalf = Grid::kThickness / 2;
        const float x = grid_.half_x(), z = grid_.half_z();
        d.blocks.push_back({{0, grid_.free ? -kHalf : kHalf, 0}, {x, kHalf, z}, kBody});
        if (grid_.free) {
            constexpr float kInset = 0.012f, kLine = 0.0008f, kStraight = 0.87f;  // the corners are cut off
            for (const float side : {-1.0f, 1.0f}) {  // lines along the edges show how the surface lies
                d.blocks.push_back({{side * (x - kInset), 0.0002f, 0}, {kLine, 0.0002f, z * kStraight}, kLight});
                d.blocks.push_back({{0, 0.0002f, side * (z - kInset)}, {x * kStraight, 0.0002f, kLine}, kLight});
            }
        } else {
            for (int row = 0; row < grid_.rows; ++row)
                for (int column = 0; column < grid_.columns; ++column)
                    d.blocks.push_back({grid_.cell({column, row}) + Vec3{0, Grid::kThickness + 0.0004f, 0},
                                        {Grid::kCellX / 2 - 0.002f, 0.0004f, Grid::kCellZ / 2 - 0.002f}, {0.09f, 0.09f, 0.10f}});
        }
        if (grid_.joined && angle_ != 0) hinge(d);
        // The name of the group stands in a gap of the bar.
        const Vec3 at = grid_.handle();
        const float half = grid_.handle_half(), gap = label_.empty() ? 0 : std::min(half * 0.7f, 0.0045f * static_cast<float>(characters(label_).size()) + 0.004f);
        if (label_.empty()) {
            d.blocks.push_back({at, {half, 0.004f, 0.005f}, kLight});
            return;
        }
        for (const float side : {-1.0f, 1.0f}) d.blocks.push_back({at + Vec3{side * (half + gap) / 2, 0, 0}, {(half - gap) / 2, 0.004f, 0.005f}, kLight});
        d.labels.push_back({label_, at + Vec3{0, 0.004f, 0}, 0.013f, gap * 2 - 0.004f, false, false, true});
    }

private:
    float bracket() const { return std::min(0.07f, grid_.half_z()); }
    // Along the near edge, and on each side a bracket: over what it is joined to, then up to the back of the panel.
    void hinge(Decoration& d) const {
        const Vec3 at{0, -0.003f, grid_.half_z()};
        d.blocks.push_back({at, {grid_.half_x(), 0.004f, 0.005f}, kMetal});
        const float s = bracket(), half = angle_ / 2 / kDegreesPerRadian;
        const Vec3 foot = rotation({1, 0, 0}, -angle_).rotate({0, 0, -s}), back{0, 0, -s};
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 from = at + Vec3{side * (grid_.half_x() - 0.012f), 0, 0};
            d.blocks.push_back({from + foot * 0.5f, {0.005f, 0.0025f, s / 2}, kMetal});
            d.blocks.back().tilt = -angle_;
            d.blocks.push_back({from + (foot + back) * 0.5f, {0.004f, 0.0025f, s * std::sin(std::fabs(half))}, kMetal});
            d.blocks.back().tilt = std::copysign(90.0f, angle_) - angle_ / 2;
        }
    }

    Grid grid_;
    float angle_ = 0;  // to what it is joined to
    std::string label_;
};

}  // namespace

Behavior grid_behavior() {
    return {.name = "grid", .make = make<GridPanel>,
            .settings = {explained({"layout", "Layout", 0, 0, 0, {{"cells", "cells"}, {"anywhere", "free"}}}, "In cells, side by side, or wherever you put it"),
                         {"columns", "Columns", 1, Grid::kMostColumns, 1, {}, "layout", "cells"},
                         {"rows", "Rows", 1, Grid::kMostRows, 1, {}, "layout", "cells"},
                         {"width_cm", "Width, cm", Grid::kLeastCm, Grid::kMostWidthCm, 5, {}, "layout", "free"},
                         {"depth_cm", "Depth, cm", Grid::kLeastCm, Grid::kMostDepthCm, 5, {}, "layout", "free"}}};
}

}  // namespace anycockpit
