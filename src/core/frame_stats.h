// How smoothly it runs, summed up from time to time.
#pragma once

#include <algorithm>
#include <optional>
#include <vector>

namespace anycockpit {

struct FrameReport {
    float fps = 0, worst_ms = 0;
    float gpu_ms = 0;  // the median: single frames may include the work of other programs
    int frames = 0, late = 0;
};

class FrameStats {
public:
    explicit FrameStats(float every) : every_(every) {}
    void pass(float dt) { elapsed_ += dt; }  // also while nothing is shown
    void add(float dt, float display_hz, float gpu_ms) {
        ++frames_;
        gpu_.push_back(gpu_ms);
        worst_ = std::max(worst_, dt);
        if (dt * display_hz > 1.5f) ++late_;
    }
    float gpu_ms() const {
        if (gpu_.empty()) return 0;
        std::vector<float> v = gpu_;
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    }
    std::optional<FrameReport> take() {  // when it is time, and begins anew then
        if (elapsed_ < every_) return std::nullopt;
        const FrameReport r{static_cast<float>(frames_) / elapsed_, worst_ * 1000, gpu_ms(), frames_, late_};
        *this = FrameStats(every_);
        return r;
    }

private:
    float every_, elapsed_ = 0, worst_ = 0;
    int frames_ = 0, late_ = 0;
    std::vector<float> gpu_;
};

}  // namespace anycockpit
