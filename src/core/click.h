// Short synthesized mechanical sounds.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace anycockpit {

constexpr int kSampleRate = 48000;

// A damped knock at `tone` Hz with a noisy attack, mono, peak 1. The higher the tone, the shorter it is.
inline std::vector<float> click_samples(float tone) {
    const float decay = 0.002f + 2.5f / tone;
    std::vector<float> out(static_cast<size_t>(kSampleRate * decay * 7));
    unsigned random = 1;
    float peak = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / kSampleRate, phase = 6.2831853f * tone * t;
        random = random * 1664525u + 1013904223u;
        const float noise = static_cast<float>(random >> 16) / 32768.0f - 1;
        out[i] = std::min(t / 0.0003f, 1.0f) * (0.5f * noise * std::exp(-t / 0.0008f) +
                                                (std::sin(phase) + 0.4f * std::sin(phase * 1.63f)) * std::exp(-t / decay));
        peak = std::max(peak, std::fabs(out[i]));
    }
    for (float& s : out) s /= peak;
    return out;
}

}  // namespace anycockpit
