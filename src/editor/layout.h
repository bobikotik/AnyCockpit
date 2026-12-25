// Pieces that the pages of the menu are made of.
#pragma once

#include <string>
#include <vector>

#include "editor/menu.h"

namespace anycockpit {

constexpr int kTitleRow = 1, kFirstRow = 2, kRows = 7, kLastRow = Menu::kRows - 1;  // tabs, title, a page, what is always there

struct Entry {
    std::string text;
    Menu::Action action;
    bool active = false;
};
struct Group {
    std::string title;
    std::vector<Entry> entries;
};

// Both scroll if there is no room for everything.
void add_list(Menu& menu, const std::vector<Entry>& entries, int columns, int first_row, int rows);
void add_groups(Menu& menu, const std::vector<Group>& all, int first_row, int rows);
void add_stepper(Menu& menu, int row, const std::string& name, const std::string& value, Menu::Action less, Menu::Action more, float width = 12);

std::string number(float v);  // as short as possible, at most two decimals

}  // namespace anycockpit
