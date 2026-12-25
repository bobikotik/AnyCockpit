#include "editor/layout.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace anycockpit {

std::string number(float v) {
    char text[32];
    std::snprintf(text, sizeof text, "%.2f", v);
    std::string s = text;
    if (s == "-0.00") s = "0.00";
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}

void add_list(Menu& menu, const std::vector<Entry>& entries, int columns, int first_row, int rows) {
    const int lines = (static_cast<int>(entries.size()) + columns - 1) / columns, top = menu.scrollbar(first_row, rows, lines);
    const float width = (lines > rows ? Menu::kBar : 12.0f) / static_cast<float>(columns);
    for (int i = 0; i < columns * rows; ++i) {
        const size_t n = static_cast<size_t>(top * columns + i);
        if (n >= entries.size()) break;
        const float x = static_cast<float>(i % columns) * width;
        menu.button(first_row + i / columns, x, x + width, entries[n].text, entries[n].action, entries[n].active);
    }
}

// The name of a group stands to the left of its entries, again in the first line if they began above it.
void add_groups(Menu& menu, const std::vector<Group>& all, int first_row, int rows) {
    std::vector<std::pair<const Group*, size_t>> lines;  // and the first entry
    for (const Group& g : all)
        for (size_t i = 0; i == 0 || i < g.entries.size(); i += 2) lines.push_back({&g, i});
    const int total = static_cast<int>(lines.size()), top = menu.scrollbar(first_row, rows, total);
    constexpr float kName = 2.8f;
    const float width = ((total > rows ? Menu::kBar : 12.0f) - kName) / 2;
    for (int row = 0; row < std::min(rows, total - top); ++row) {
        const auto [group, first] = lines[static_cast<size_t>(top + row)];
        if (first == 0 || row == 0) menu.text(first_row + row, 0, kName, group->title);
        for (size_t i = first; i < std::min(first + 2, group->entries.size()); ++i) {
            const float x = kName + width * static_cast<float>(i - first);
            menu.button(first_row + row, x, x + width, group->entries[i].text, group->entries[i].action, group->entries[i].active);
        }
    }
}

void add_stepper(Menu& menu, int row, const std::string& name, const std::string& value, Menu::Action less, Menu::Action more, float width) {
    const float part = width / 8;
    menu.text(row, 0, 4 * part, name);
    menu.button(row, 4 * part, 5 * part, "-", std::move(less));
    menu.text(row, 5 * part, 7 * part, value);
    menu.button(row, 7 * part, width, "+", std::move(more));
}

}  // namespace anycockpit
