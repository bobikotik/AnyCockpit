// The tab "Cockpit".
#include "editor/editor.h"

#include <algorithm>
#include <map>

#include "controls/control.h"
#include "core/board.h"
#include "core/grid.h"
#include "core/language.h"
#include "editor/changes.h"
#include "editor/layout.h"

namespace anycockpit {

void Editor::main_page() {
    header(is_template(file_name()) ? shown_name() + " *" : "AnyCockpit: " + profile_.name + (unsaved_ ? " *" : ""));
    const bool editing = cockpit_.editing();
    menu_.hint(2, 0, 12, tr("Take controls with the grip and put them where you want them"));
    menu_.button(2, 0, 12, editing ? tr("Arranging is on: the grip moves controls") : tr("Arrange controls"), [this, editing] { cockpit_.set_editing(!editing); }, editing);
    menu_.hint(3, 0, 12, tr("What is moved goes in steps of 5 mm and 5°; no: anywhere"));
    menu_.button(3, 0, 12, snap_ ? tr("Snap to a grid: yes") : tr("Snap to a grid: no"), [this] {
        snap_ = !snap_;
        cockpit_.set_snap(snap_);
    }, snap_);
    if (editing) {
        menu_.text(4, 0, 12, tr("One hand: the whole. The other: a part, or at the edge the size"));
        menu_.text(7, 0, 12, tr("A or X: dock or undock the panel in the hand"));
    }
    menu_.button(5, 0, 12, tr("Add a control"), [this] { go(Page::Add); });
    menu_.button(6, 0, 12, tr("All controls: {}", std::to_string(profile_.controls.size())), [this] { go(Page::Controls); });
    if (!editing) {
        menu_.hint(7, 0, 12, tr("Choose a ready cockpit, change it and save it as yours"));
        menu_.button(7, 0, 12, tr("New profile"), [this] { go(Page::Profiles), open_shelf(Shelf::Templates); });
    }
    menu_.hint(8, 0, 12, tr("Sit as you play and look ahead, then press"));
    menu_.button(8, 0, 12, tr("Put the cockpit in front of me"), [this] { recentre_ = true; });
}

// All of them: every panel is a line of its own, and what stands on it follows as it stands there.
void Editor::controls_list() {
    const auto entry = [this](size_t i, const std::string& text) {
        return Entry{text, [this, i] { cockpit_.select(static_cast<int>(i)); go(Page::Control); }, static_cast<int>(i) == cockpit_.selected()};
    };
    const auto label = [](const Placement& p) { return p.params.value("label", ""); };
    const auto carries = [this](const Placement& p) { return is_grid(cockpit_.types().at(p.type)); };
    struct Line { bool title; std::vector<Entry> entries; };
    std::vector<Line> lines;
    const auto add = [&](const std::string& panel) {
        std::vector<size_t> on;
        for (size_t i = 0; i < profile_.controls.size(); ++i)
            if (const Placement& p = profile_.controls[i]; (p.panel.empty() ? p.board : p.panel) == panel && !carries(p)) on.push_back(i);
        if (!panel.empty())
            std::sort(on.begin(), on.end(), [&](size_t a, size_t b) {
                const Slot p = profile_.controls[a].slot, q = profile_.controls[b].slot;
                return std::pair(p.row, p.column) < std::pair(q.row, q.column);
            });
        for (size_t k = 0; k < on.size(); ++k) {
            const Placement& p = profile_.controls[on[k]];
            if (k % 2 == 0) lines.push_back({false, {}});
            lines.back().entries.push_back(entry(on[k], panel.empty() || label(p).empty() ? display_name(p) : label(p)));
        }
    };
    add("");
    for (size_t i = 0; i < profile_.controls.size(); ++i) {
        const Placement& p = profile_.controls[i];
        if (!carries(p)) continue;
        lines.push_back({true, {entry(i, display_name(p))}});
        add(p.id);
    }
    const int total = static_cast<int>(lines.size()), top = menu_.scrollbar(kFirstRow, kRows, total);
    const float width = total > kRows ? Menu::kBar : 12.0f;
    for (int row = 0; row < std::min(kRows, total - top); ++row) {
        const Line& line = lines[static_cast<size_t>(top + row)];
        for (size_t k = 0; k < line.entries.size(); ++k) {
            const float from = line.title ? 0 : 0.6f, part = line.title ? width : (width - from) / 2, x = from + part * static_cast<float>(k);
            menu_.button(kFirstRow + row, x, x + part, line.entries[k].text, line.entries[k].action, line.entries[k].active,
                         line.title ? std::optional(Vec3{0.24f, 0.25f, 0.27f}) : std::nullopt);
        }
    }
}

// Everything there is, by sections: they stand at the left, and each model of the chosen one has a tile.
void Editor::add_page() {
    const Placement* onto = find_control(profile_, filling_);
    const bool cells = onto && is_grid(cockpit_.types().at(onto->type)) && !grid_of(onto->params).free;
    if (filling_.empty()) header(tr("Add a control"), Page::Main);
    else if (!cells) header(tr("Put on {}", onto ? display_name(*onto) : filling_), Page::Control);
    else header(tr("Free cells: {}", std::to_string(free_cells(profile_, filling_, cockpit_.types()))), Page::Control);

    const auto& types = cockpit_.types();
    std::map<Section, std::vector<const ControlType*>> all;
    for (const Behavior& b : behaviors()) {
        const auto add = [&](const std::string& family) {
            for (const auto& [id, type] : types)
                if (type.behavior == b.name && family_of(id, types) == family && (!cells || joins(type) || b.on_panels)) all[b.section].push_back(&type);
        };
        for (const auto& [id, type] : types)  // the models of one family side by side
            if (type.behavior == b.name && family_of(id, types) == id) add(id);
    }

    constexpr float kNames = 3.9f;
    Section& now = section_[filling_.empty() ? 0 : 1];
    if (!all.count(now) && !all.empty()) now = all.begin()->first;
    int row = kFirstRow;
    for (const auto& [section, name] : sections()) {
        const bool any = all.count(section) > 0;
        menu_.button_with(row++, 0, kNames, any ? all[section].front()->type : "", tr(name),
                          any ? Menu::Action([this, &now, section = section] { now = section, menu_.scroll_to(0); }) : nullptr, section == now);
    }

    constexpr int kColumns = 3, kLines = 2;
    constexpr float kHigh = static_cast<float>(kRows) / kLines;
    const std::vector<const ControlType*>& tiles = all[now];
    const int lines = (static_cast<int>(tiles.size()) + kColumns - 1) / kColumns, top = menu_.scrollbar(kFirstRow, kLines, lines, kHigh);
    const float width = ((lines > kLines ? Menu::kBar : 12.0f) - kNames) / kColumns;
    for (int k = 0; k < kColumns * kLines && top * kColumns + k < static_cast<int>(tiles.size()); ++k) {
        const ControlType& type = *tiles[static_cast<size_t>(top * kColumns + k)];
        const ControlType& family = types.at(family_of(type.type, types));
        const bool one_of_many = std::count_if(types.begin(), types.end(), [&](const auto& t) { return family_of(t.first, types) == family.type; }) > 1;
        Menu::Tile tile{type.type, tr(family.name), one_of_many && !type.variant.empty() ? tr(type.variant) : ""};
        if (const Cells size = type.cells; cells && !joins(type) && size.columns * size.rows > 1)
            tile.more += (tile.more.empty() ? "" : " ") + std::to_string(size.columns) + "×" + std::to_string(size.rows);
        const bool room = !cells || joins(type) || has_room(profile_, filling_, type, types);
        const float x = kNames + width * static_cast<float>(k % kColumns);
        menu_.tile(kFirstRow + kHigh * static_cast<float>(k / kColumns), kHigh, x, x + width, tile,
                   room ? Menu::Action([this, id = type.type] { add_control(id, filling_); }) : nullptr);
    }
}

}  // namespace anycockpit
