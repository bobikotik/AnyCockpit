// Panel with cells for buttons and switches. Does nothing itself: see core/grid.h.
#include "controls/behaviors.h"
#include "core/grid.h"
#include "core/language.h"

#include <algorithm>

namespace anycockpit {

namespace {

class GridPanel final : public IControl {
public:
    explicit GridPanel(const nlohmann::json& p) : grid_(grid_of(p)), label_(p.value("label", "")) {}
    float radius() const override { return grid_.radius(); }
    void publish(const std::string&, Channels&) const override {}
    Pose part(const std::string&) const override { return {}; }
    void decorate(Decoration& d) const override {
        constexpr float kHalf = Grid::kThickness / 2;
        d.blocks.push_back({{0, kHalf, 0}, {grid_.half_x(), kHalf, grid_.half_z()}, {0.05f, 0.05f, 0.055f}});
        for (int row = 0; row < grid_.rows; ++row)
            for (int column = 0; column < grid_.columns; ++column)
                d.blocks.push_back({grid_.cell({column, row}) + Vec3{0, Grid::kThickness + 0.0004f, 0},
                                    {Grid::kCellX / 2 - 0.002f, 0.0004f, Grid::kCellZ / 2 - 0.002f}, {0.09f, 0.09f, 0.10f}});
        // The name of the group stands in a gap of the bar.
        const Vec3 at = grid_.handle();
        const float half = grid_.handle_half(), gap = label_.empty() ? 0 : std::min(half * 0.7f, 0.0045f * static_cast<float>(characters(label_).size()) + 0.004f);
        if (label_.empty()) {
            d.blocks.push_back({at, {half, 0.004f, 0.005f}, {0.5f, 0.5f, 0.5f}});
            return;
        }
        for (const float side : {-1.0f, 1.0f}) d.blocks.push_back({at + Vec3{side * (half + gap) / 2, 0, 0}, {(half - gap) / 2, 0.004f, 0.005f}, {0.5f, 0.5f, 0.5f}});
        d.labels.push_back({label_, at + Vec3{0, 0.004f, 0}, 0.013f, gap * 2 - 0.004f, false, false, true});
    }

private:
    Grid grid_;
    std::string label_;
};

}  // namespace

Behavior grid_behavior() {
    return {.name = "grid", .make = make<GridPanel>,
            .settings = {{"columns", "Columns", 1, Grid::kMostColumns, 1}, {"rows", "Rows", 1, Grid::kMostRows, 1}}};
}

}  // namespace anycockpit
