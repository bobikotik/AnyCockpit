#include "core/lettering.h"

#include <algorithm>

namespace anycockpit {

Lettering set_into(const std::string& text, float width, float height, float highest, const std::function<float(const std::string&)>& measure) {
    std::vector<std::string> words;
    for (size_t from = 0; from < text.size();) {
        const size_t to = std::min(text.find(' ', from), text.size());
        if (to > from) words.push_back(text.substr(from, to - from));
        from = to + 1;
    }
    Lettering best;
    std::vector<std::string> lines;
    const std::function<void(size_t)> go_on = [&](size_t from) {
        if (from == words.size()) {
            float high = std::min(highest, height / static_cast<float>(lines.size()));
            for (const std::string& line : lines)
                if (const float wide = measure(line); wide > 0) high = std::min(high, width / wide);
            if (high > best.height * 1.001f || (high > best.height * 0.999f && lines.size() < best.lines.size())) best = {lines, high};
            return;
        }
        if (lines.size() == 3) return;
        lines.emplace_back();
        std::string line;
        for (size_t to = from; to < words.size(); ++to) {
            line += (line.empty() ? "" : " ") + words[to];
            lines.back() = line;
            go_on(to + 1);
        }
        lines.pop_back();
    };
    if (!words.empty()) go_on(0);
    return best;
}

}  // namespace anycockpit
