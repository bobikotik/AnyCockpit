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
            leave([this, name] { open(name); });
        }, name == file_name()});
    }
    add_list(menu_, entries, 2, kFirstRow, 4);

    if (game_.empty()) {
        menu_.text(6, 0, 12, tr("No game is running"));
    } else {
        const bool here = library_.profile_for(game_) == file_name();
        menu_.hint(6, 0, 12, tr("When this game starts, this profile is loaded by itself"));
        menu_.button(6, 0, 12, here ? tr("Kept for {}", short_name(game_)) : tr("Keep for {}", short_name(game_)),
                     [this, here] { keep_for_game(here ? "" : file_name()); }, here);
    }
    // A copy made while a game is running is meant for that game.
    menu_.button(7, 0, 4, game_.empty() ? tr("Save a copy") : tr("Copy for {}", short_name(game_)), [this] {
        const auto file = library_.new_file(game_.empty() ? file_name() : short_name(game_));
        profile_.name = name_of(file);
        profile_.games.clear();  // those of the original
        if (!game_.empty()) profile_.games = {game_};
        save(file);
        library_.refresh();
        if (file_ == file) keep_for_game(name_of(file));
    });
    menu_.button(7, 4, 8, tr("New, empty"), [this] {
        leave([this] { guarded([&] {
            const auto file = library_.new_file(game_.empty() ? "new" : short_name(game_));
            Profile empty;
            empty.name = name_of(file);
            if (!game_.empty()) empty.games = {game_};
            static_cast<Taste&>(empty) = profile_;
            write_file(file, to_text(empty));
            load(file);
            keep_for_game(name_of(file));
            go(Page::Add);
        }); });
    });
    menu_.button(8, 0, 8, unsaved_ ? tr("Back to the saved one") : tr("No changes"), unsaved_ ? Menu::Action([this] { load(file_); }) : nullptr);
    menu_.button(7, 8, 12, tr("Rename"), [this] {
        go(Page::Name);
        naming_profile_ = true;
        draft_ = file_name();
        letters_of(draft_);
    });
    menu_.button(8, 8, 12, tr("Delete"), library_.names().size() < 2 ? nullptr : Menu::Action([this] {
        ask(tr("Delete {}?", tr("Profile: {}", file_name())), {tr("The file moves to profiles/deleted")}, tr("Delete"), [this] { remove_profile(); }, Page::Profiles);
    }));
}

}  // namespace anycockpit
