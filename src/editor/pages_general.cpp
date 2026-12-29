// The tab "Settings": what is neither about one control nor about looks.
#include "editor/editor.h"

#include <algorithm>
#include <cmath>

#include "core/language.h"
#include "editor/layout.h"

namespace anycockpit {

void Editor::general_page() {
    header(tr("Settings"));
    const auto adjust = [this](float Profile::*field, float by, float high) {
        return [this, field, by, high] {
            change([&](Profile& p) { p.*field = std::round(std::clamp(p.*field + by, 0.0f, high) * 100) / 100; });
        };
    };
    const auto percent = [](float v) { return number(std::round(v * 100)) + "%"; };
    int row = kFirstRow;
    menu_.text(row++, 0, 12, tr("Kept in this profile:"));
    menu_.hint(row, 0, 12, tr("Clicks and stops of the cockpit, felt in the hand; 0: off"));
    add_stepper(menu_, row++, tr("Vibration"), percent(profile_.haptics), adjust(&Profile::haptics, -0.1f, 2), adjust(&Profile::haptics, 0.1f, 2));
    if (std::any_of(profile_.bindings.begin(), profile_.bindings.end(), [](const Binding& b) { return b.target.starts_with("xbox:"); })) {
        menu_.hint(row, 0, 12, tr("What the game sends to the gamepad, felt by the hand on a control"));
        add_stepper(menu_, row++, tr("Vibration of the game"), percent(profile_.game_vibration), adjust(&Profile::game_vibration, -0.1f, 1), adjust(&Profile::game_vibration, 0.1f, 1));
    }
    add_stepper(menu_, row++, tr("Click sound"), percent(profile_.sound), adjust(&Profile::sound, -0.1f, 1), adjust(&Profile::sound, 0.1f, 1));
    const bool both = profile_.hide_both_controllers;
    menu_.hint(row, 0, 12, tr("Against hands of the game that do things of their own"));
    menu_.button(row, 0, 12, both ? tr("Hide both hands from the game in flight") : tr("Hide only the hand on a control"), [this] {
        change([](Profile& p) { p.hide_both_controllers = !p.hide_both_controllers; });
    }, both);
    menu_.text(7, 0, 12, tr("For the whole program:"));
    const auto all = languages();
    const auto now = std::find_if(all.begin(), all.end(), [&](const Language& l) { return l.code == library_.memory.language; });
    menu_.button(8, 0, 12, now == all.end() ? tr("Language: as in Windows") : tr("Language: {}", now->name), [this, all, now = now - all.begin()] {
        const size_t next = now == static_cast<std::ptrdiff_t>(all.size()) ? 0 : static_cast<size_t>(now) + 1;
        set_language(next < all.size() ? all[next].code : "");
    });
}

}  // namespace anycockpit
