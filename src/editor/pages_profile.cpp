// The tab "Profile": the player's profiles by games, the templates to start from, and which game a profile is for.
#include "editor/editor.h"

#include <algorithm>

#include "core/language.h"
#include "editor/layout.h"

namespace anycockpit {

namespace {
constexpr int kColumns = 3, kLines = 2;  // of the tiles
}

// The templates, the profiles for games, those of the running one first, and the rest.
std::vector<std::string> Editor::on_shelf(Shelf shelf) const {
    std::vector<std::string> ids;
    if (shelf == Shelf::Templates) {
        for (const Template& t : library_.templates()) ids.push_back(t.id);
        return ids;
    }
    for (const std::string& id : library_.names())
        if (game_of(id).empty() == (shelf == Shelf::Others)) ids.push_back(id);
    if (!game_.empty()) std::stable_partition(ids.begin(), ids.end(), [running = library_.folder_for(game_)](const std::string& id) { return game_of(id) == running; });
    return ids;
}

void Editor::open_shelf(Shelf shelf) {
    shelf_ = shelf;
    const std::vector<std::string> ids = on_shelf(shelf);
    const auto now = std::find(ids.begin(), ids.end(), file_name());
    menu_.scroll_to(now == ids.end() ? 0 : static_cast<int>(now - ids.begin()) / kColumns);
}

// Like "Add a control": the shelves at the left, each profile of the chosen one has a tile with its picture.
void Editor::profiles_page() {
    const std::string now = file_name();
    header(is_template(now) ? shown_name() : tr("Profile: {}", shown_name()));
    constexpr float kNames = 3.0f, kHigh = static_cast<float>(kRows) / kLines;
    int row = kFirstRow;
    for (const auto& [shelf, name] : {std::pair{Shelf::Templates, tr("Templates")}, {Shelf::Games, tr("Games")}, {Shelf::Others, tr("Others")}})
        menu_.button(row++, 0, kNames, name, shelf != Shelf::Templates && on_shelf(shelf).empty() ? nullptr : Menu::Action([this, shelf = shelf] { open_shelf(shelf); }), shelf == shelf_);
    if (shelf_ == Shelf::Templates) {
        menu_.hint(7, 0, kNames, tr("A new profile without any controls"));
        menu_.button(7, 0, kNames, tr("Empty"), [this] {
            leave([this] {
                Profile empty;
                static_cast<Taste&>(empty) = profile_;
                const auto before = file_;
                take_new("new", empty);
                if (file_ != before) go(Page::Add);
            });
        });
    }
    menu_.hint(8, 0, kNames, tr("Its game, name, copy; delete it"));
    menu_.button(8, 0, kNames, tr("This profile..."), [this] { go(Page::Own); });

    const std::vector<std::string> ids = on_shelf(shelf_);
    const int lines = (static_cast<int>(ids.size()) + kColumns - 1) / kColumns, top = menu_.scrollbar(kFirstRow, kLines, lines, kHigh);
    const float width = ((lines > kLines ? Menu::kBar : 12.0f) - kNames) / kColumns;
    for (int k = 0; k < kColumns * kLines && top * kColumns + k < static_cast<int>(ids.size()); ++k) {
        const std::string& id = ids[static_cast<size_t>(top * kColumns + k)];
        Menu::Tile tile{id, title_of(id), ""};
        std::string games, hint;
        for (const std::string& game : library_.games_of(id)) games += (games.empty() ? "" : ", ") + short_name(game);
        if (!games.empty()) hint = tr("• is loaded by itself with {}", games);
        if (shelf_ == Shelf::Games) tile.name = game_of(id), tile.more = title_of(id);
        if (!games.empty()) (tile.more.empty() ? tile.name : tile.more) += " •";
        for (const Template& t : library_.templates())
            if (t.id == id) tile.name = t.name, tile.more = t.about.empty() ? "" : tr(t.about), hint = tr("Change it and save it as yours: the template stays as it is");
        const float x = kNames + width * static_cast<float>(k % kColumns), y = kFirstRow + kHigh * static_cast<float>(k / kColumns);
        pictured_.push_back(id);
        menu_.hint(y, kHigh, x, x + width, hint);
        menu_.tile(y, kHigh, x, x + width, tile, [this, id] {
            if (id == file_name()) return go(Page::Main);
            leave([this, id] { open(id); });
        }, id == now);
    }
}

void Editor::own_page() {
    const std::string now = file_name();
    const bool mine = !is_template(now);
    header(mine ? tr("Profile: {}", shown_name()) : shown_name(), Page::Profiles);
    if (game_.empty()) {
        menu_.text(2, 0, 12, tr("No game is running"));
    } else {
        const bool here = library_.profile_for(game_) == now;
        menu_.hint(2, 0, 12, tr("When this game starts, this profile is loaded by itself"));
        menu_.button(2, 0, 12, here ? tr("Kept for {}", short_name(game_)) : tr("Keep for {}", short_name(game_)),
                     [this, here] { keep_for_game(here ? "" : file_name()); }, here);
    }
    menu_.hint(3, 0, 12, tr("The game under which it stands in the list"));
    menu_.button(3, 0, 12, tr("Game: {}", game_of(now).empty() ? tr("none") : game_of(now)), [this] { with_own([this] { go(Page::Games); }); });
    menu_.button(4, 0, 12, tr("Rename"), [this] {
        with_own([this] {
            go(Page::Name);
            naming_profile_ = true;
            draft_ = title_of(file_name());
            letters_of(draft_);
        });
    });
    // A copy made while a game is running is meant for that game.
    menu_.button(5, 0, 12, game_.empty() ? tr("Save a copy") : tr("Copy for {}", short_name(game_)), mine ? Menu::Action([this] { take_new(title_of(file_name()), profile_); }) : nullptr);
    menu_.button(6, 0, 12, tr("Drop changes"), unsaved_ ? Menu::Action([this] { load(file_); }) : nullptr);
    menu_.button(8, 0, 12, tr("Delete"), !mine || (library_.names().size() < 2 && library_.templates().empty()) ? nullptr : Menu::Action([this] {
        ask(tr("Delete {}?", tr("Profile: {}", shown_name())), {tr("The file moves to profiles/deleted")}, tr("Delete"), [this] { remove_profile(); }, Page::Own);
    }));
}

// Something is to be done with the file of the profile: a template gets one first.
void Editor::with_own(std::function<void()> then) {
    if (is_template(file_name())) save(file_);
    if (!is_template(file_name())) then();
}

std::string Editor::place_for_new() const { return game_.empty() ? game_of(file_name()) : library_.folder_for(game_); }

void Editor::take_new(const std::string& name, Profile fresh) {
    guarded([&] {
        const bool present = !fresh.controls.empty();  // what is shown now
        const auto file = library_.new_file(place_for_new(), name);
        fresh.name = name_of(file);
        if (!game_.empty()) fresh.games = {game_};
        else if (file_name() != library_.id_of(file) && game_of(file_name()).empty()) fresh.games.clear();  // those of the original
        std::filesystem::create_directories(file.parent_path());
        write_file(file, to_text(fresh));
        if (present) {  // with all that can be undone
            profile_.name = fresh.name, profile_.games = fresh.games;
            file_ = file;
            saved_ = as_saved(), unsaved_ = false;
            say(tr("Saved as {}", shown_name()));
            remember();
        } else {
            load(file);
        }
        library_.refresh();
        if (file_ == file) keep_for_game(file_name());
    });
}

void Editor::games_page() {
    const std::string now = file_name();
    if (is_template(now)) return go(Page::Own);
    header(tr("Which game is {} for?", title_of(now)), Page::Own);
    std::vector<std::string> games = library_.games();
    if (const std::string running = game_.empty() ? "" : library_.folder_for(game_); !running.empty() && std::find(games.begin(), games.end(), running) == games.end()) games.push_back(running);
    std::vector<Entry> entries{{tr("Without a game"), [this] { move_profile(""); }, game_of(now).empty()}};
    for (const std::string& game : games) entries.push_back({game, [this, game] { move_profile(game); }, game == game_of(now)});
    add_list(menu_, entries, 2, kFirstRow, kRows - 1);
    const auto name = [this](NamingGame what, const std::string& draft) {
        return [this, what, draft] {
            go(Page::Name);
            naming_profile_ = true;
            naming_game_ = what;
            draft_ = draft;
            letters_of(draft_);
        };
    };
    menu_.button(kFirstRow + kRows - 1, 0, 6, tr("Another game..."), name(NamingGame::New, ""));
    menu_.button(kFirstRow + kRows - 1, 6, 12, tr("Rename this game"), game_of(now).empty() ? nullptr : Menu::Action(name(NamingGame::Old, game_of(now))));
}

void Editor::move_profile(const std::string& game) {
    guarded([&] {
        file_ = library_.file(library_.move(file_name(), game));
        remember();
        go(Page::Own);
    });
}

void Editor::rename_game(const std::string& name) {
    const std::string id = file_name();
    if (name == game_of(id)) return go(Page::Games);
    guarded([&] {
        library_.rename_game(game_of(id), name);
        file_ = library_.file(name + "/" + title_of(id));
        remember();
        go(Page::Games);
    });
}

}  // namespace anycockpit
