// Words set into a rectangle as large as they go, on one line or several.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace anycockpit {

struct Lettering {
    std::vector<std::string> lines;
    float height = 0;  // of a line
};
// `measure`: how wide a text is with a height of 1. No letter is higher than `highest`, and there are three lines at most.
Lettering set_into(const std::string& text, float width, float height, float highest, const std::function<float(const std::string&)>& measure);

}  // namespace anycockpit
