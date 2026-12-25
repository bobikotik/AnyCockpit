#include "core/steps.h"

#include <algorithm>
#include <utility>

namespace anycockpit {

namespace {
constexpr float kPress = 0.06f, kPause = 0.05f;  // seconds; both longer than a frame of a slow game
constexpr size_t kMost = 6;                      // sequences waiting
}

std::optional<std::vector<std::vector<Key>>> parse_steps(const std::string& text) {
    std::vector<std::vector<Key>> steps;
    size_t start = 0;
    while (true) {
        const size_t comma = text.find(',', start);
        std::string chord = text.substr(start, comma == std::string::npos ? comma : comma - start);
        chord.erase(std::remove(chord.begin(), chord.end(), ' '), chord.end());
        auto keys = parse_keys(chord);
        if (!keys) return std::nullopt;
        steps.push_back(std::move(*keys));
        if (comma == std::string::npos) return steps;
        start = comma + 1;
    }
}

void StepPlayer::update(const std::map<std::string, float>& signals, float dt) {
    std::vector<std::string> started, ended;
    for (const auto& [address, value] : signals) {
        const bool now = value > 0.5f;
        const auto [it, added] = on_.try_emplace(address, now);
        if (added) {
            if (const auto steps = parse_steps(address)) parsed_[address] = *steps;
        } else if (std::exchange(it->second, now) != now) {
            (now ? started : ended).push_back(address);
        }
    }
    if (!started.empty())
        std::erase_if(queue_, [&](const Playing& p) { return std::find(ended.begin(), ended.end(), p.address) != ended.end(); });
    for (const std::string& address : started)
        if (parsed_.count(address) && queue_.size() < kMost) queue_.push_back({address});

    if (press_left_ > 0) {
        press_left_ -= dt;
        if (press_left_ <= 0) keys_.clear(), pause_left_ = kPause;
        return;
    }
    if (pause_left_ > 0) pause_left_ -= dt;
    if (pause_left_ > 0 || queue_.empty()) return;
    Playing& p = queue_.front();
    const auto& steps = parsed_.at(p.address);
    keys_ = steps[p.step];
    press_left_ = kPress;
    if (++p.step == steps.size()) queue_.erase(queue_.begin());
}

void StepPlayer::reset() {
    on_.clear();
    queue_.clear();
    keys_.clear();
    press_left_ = pause_left_ = 0;
}

}  // namespace anycockpit
