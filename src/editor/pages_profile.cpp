// The tab "Profile".
#include "editor/editor.h"

#include <algorithm>

#include "core/language.h"
#include "editor/layout.h"

namespace anycockpit {

void Editor::profiles_page() {
    header(tr("Profile: {}", file_name()));
    std::vector<Entry> entries;
    for (const std::string& name : library_.names()) {
        std::string games;
        for (const std::string& game : library_.games_of(name)) games += (games.empty() ? " (" : ", ") + short_name(game);
        std::string text = name + games + (games.empty() ? "" : ")");
        if (const auto all = characters(text); all.size() > 26 && all.size() > characters(name).size()) {  // it would be too small to read
            text.clear();
            for (size_t i = 0; i < std::max<size_t>(25, characters(name).size()); ++i) text += all[i];
            text += "…";
        }
        entries.push_back({text, [this, name] {
            if (name == file_name()) return;
            if (unsaved_) say(tr("Save first"));
            else open(name);
        }, name == file_name()});
    }
    add_list(menu_, entries, 2, kFirstRow, 3);

    if (game_.empty()) {
        menu_.text(5, 0, 12, tr("No game is running"));
    } else {
        const bool here = library_.profile_for(game_) == file_name();
        menu_.button(5, 0, 12, here ? tr("Kept for {}", short_name(game_)) : tr("Keep for {}", short_name(game_)),
                     [this, here] { keep_for_game(here ? "" : file_name()); }, here);
    }
    // A copy made while a game is running is meant for that game.
    menu_.button(6, 0, 4, game_.empty() ? tr("Save a copy") : tr("Copy for {}", short_name(game_)), [this] {
        const auto file = library_.new_file(game_.empty() ? file_name() : short_name(game_));
        profile_.name = name_of(file);
        profile_.games.clear();  // those of the original
        if (!game_.empty()) profile_.games = {game_};
        save(file);
        library_.refresh();
        if (file_ == file) keep_for_game(name_of(file));
    });
    menu_.button(6, 4, 8, tr("New, empty"), [this] {
        if (unsaved_) return say(tr("Save first"));
        guarded([&] {
            const auto file = library_.new_file(game_.empty() ? "new" : short_name(game_));
            Profile empty;
            empty.name = name_of(file);
            if (!game_.empty()) empty.games = {game_};
            empty.haptics = profile_.haptics;
            empty.game_vibration = profile_.game_vibration;
            empty.sound = profile_.sound;
            empty.cover = profile_.cover;
            empty.gloves = profile_.gloves;
            empty.glove_paint = profile_.glove_paint;
            empty.glove_opacity = profile_.glove_opacity, empty.glove_opacity_held = profile_.glove_opacity_held;
            empty.watch = profile_.watch;
            empty.color = profile_.color;
            empty.backlight = profile_.backlight;
            empty.opacity = profile_.opacity;
            empty.reveal = profile_.reveal;
            write_file(file, to_text(empty));
            load(file);
            keep_for_game(name_of(file));
            go(Page::Add);
        });
    });
    menu_.button(7, 0, 4, unsaved_ ? tr("Back to the saved one") : tr("No changes"), unsaved_ ? Menu::Action([this] { load(file_); }) : nullptr);
    menu_.button(6, 8, 12, tr("Rename"), [this] {
        go(Page::Name);
        naming_profile_ = true;
        draft_ = file_name();
        letters_of(draft_);
    });
    menu_.button(7, 8, 12, tr("Delete"), library_.names().size() < 2 ? nullptr : Menu::Action([this] {
        ask(tr("Delete {}?", tr("Profile: {}", file_name())), {tr("The file moves to profiles/deleted")}, tr("Delete"), [this] { remove_profile(); }, Page::Profiles);
    }));
    const auto all = languages();
    const auto now = std::find_if(all.begin(), all.end(), [&](const Language& l) { return l.code == library_.memory.language; });
    menu_.button(7, 4, 8, now == all.end() ? tr("Language: as in Windows") : tr("Language: {}", now->name), [this, all, now = now - all.begin()] {
        const size_t next = now == static_cast<std::ptrdiff_t>(all.size()) ? 0 : static_cast<size_t>(now) + 1;
        set_language(next < all.size() ? all[next].code : "");
    });
    const bool both = profile_.hide_both_controllers;
    menu_.button(8, 0, 12, both ? tr("Hide both hands from the game in flight") : tr("Hide only the hand on a control"), [this] {
        change([](Profile& p) { p.hide_both_controllers = !p.hide_both_controllers; });
    }, both);
}

}  // namespace anycockpit
