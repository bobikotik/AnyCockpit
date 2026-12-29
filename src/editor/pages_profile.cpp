// The tab "Profile": the player's profiles by games, the templates to start from, and which game a profile is for.
#include "editor/editor.h"

#include <algorithm>

#include "core/language.h"
#include "editor/layout.h"

namespace anycockpit {

namespace {
std::string shortened(const std::string& text, size_t most) {  // or it would be too small to read
    const auto all = characters(text);
    if (all.size() <= most) return text;
    std::string s;
    for (size_t i = 0; i + 1 < most; ++i) s += all[i];
    return s + "…";
}
}  // namespace

void Editor::profiles_page() {
    const std::string now = file_name();
    header(is_template(now) ? shown_name() : tr("Profile: {}", shown_name()));
    // The games are folded together but for one.
    struct Line { std::string game; bool title; std::vector<std::string> ids; };
    std::vector<Line> lines;
    const std::vector<std::string> games = library_.games();
    const auto add = [&](const std::string& game) {
        std::vector<std::string> ids;
        for (const std::string& id : library_.names())
            if (game_of(id) == game) ids.push_back(id);
        if (ids.empty()) return;
        if (!games.empty()) lines.push_back({game, true, ids});
        if (!games.empty() && open_game_ != game) return;
        for (size_t i = 0; i < ids.size(); i += 2) lines.push_back({game, false, {ids.begin() + static_cast<std::ptrdiff_t>(i), ids.begin() + static_cast<std::ptrdiff_t>(std::min(i + 2, ids.size()))}});
    };
    for (const std::string& game : games) add(game);
    add("");
    constexpr int kShown = 4;
    const int total = static_cast<int>(lines.size()), top = menu_.scrollbar(kFirstRow, kShown, total);
    const float width = total > kShown ? Menu::kBar : 12.0f;
    for (int row = 0; row < std::min(kShown, total - top); ++row) {
        const Line& line = lines[static_cast<size_t>(top + row)];
        const int at = kFirstRow + row;
        if (line.title) {
            const bool open = open_game_ == line.game;
            menu_.button(at, 0, width, (line.game.empty() ? tr("Without a game") : line.game) + " (" + std::to_string(line.ids.size()) + ")",
                         [this, game = line.game, open] { open_game_ = open ? "/" : game; }, game_of(now) == line.game && !is_template(now), Vec3{0.24f, 0.25f, 0.27f});
            continue;
        }
        const float from = games.empty() ? 0 : 0.6f, part = (width - from) / 2;
        for (size_t k = 0; k < line.ids.size(); ++k) {
            const std::string& id = line.ids[k];
            const std::vector<std::string> own = library_.games_of(id);
            std::string text = title_of(id), names;
            for (const std::string& game : own) names += (names.empty() ? " (" : ", ") + short_name(game);
            const float x = from + part * static_cast<float>(k);
            if (!own.empty() && line.game.empty()) text = shortened(text + names + ")", std::max<size_t>(26, characters(text).size() + 1));
            else if (!own.empty()) text += " •", menu_.hint(at, x, x + part, tr("• is loaded by itself when the game starts"));
            menu_.button(at, x, x + part, text, [this, id] {
                if (id == file_name()) return;
                leave([this, id] { open(id); });
            }, id == now);
        }
    }

    if (game_.empty()) {
        menu_.text(6, 0, 12, tr("No game is running"));
    } else {
        const bool here = library_.profile_for(game_) == now;
        menu_.hint(6, 0, 12, tr("When this game starts, this profile is loaded by itself"));
        menu_.button(6, 0, 12, here ? tr("Kept for {}", short_name(game_)) : tr("Keep for {}", short_name(game_)),
                     [this, here] { keep_for_game(here ? "" : file_name()); }, here);
    }
    const bool mine = !is_template(now);
    menu_.hint(7, 0, 4, tr("A ready cockpit by kind, or an empty one, to make your own of"));
    menu_.button(7, 0, 4, tr("New..."), [this] { go(Page::Templates); });
    // A copy made while a game is running is meant for that game.
    menu_.button(7, 4, 8, game_.empty() ? tr("Save a copy") : tr("Copy for {}", short_name(game_)), [this] { take_new(title_of(file_name()), profile_); });
    menu_.hint(7, 8, 12, tr("The game under which it stands in the list"));
    menu_.button(7, 8, 12, tr("Game: {}", !mine || game_of(now).empty() ? tr("none") : game_of(now)), mine ? Menu::Action([this] { go(Page::Games); }) : nullptr);
    menu_.button(8, 0, 4, unsaved_ ? tr("Back to the saved one") : tr("No changes"), unsaved_ ? Menu::Action([this] { load(file_); }) : nullptr);
    menu_.button(8, 4, 8, tr("Rename"), mine ? Menu::Action([this] {
        go(Page::Name);
        naming_profile_ = true;
        draft_ = title_of(file_name());
        letters_of(draft_);
    }) : nullptr);
    menu_.button(8, 8, 12, tr("Delete"), !mine || (library_.names().size() < 2 && library_.templates().empty()) ? nullptr : Menu::Action([this] {
        ask(tr("Delete {}?", tr("Profile: {}", shown_name())), {tr("The file moves to profiles/deleted")}, tr("Delete"), [this] { remove_profile(); }, Page::Profiles);
    }));
}

// The kinds at the left, those of the chosen one at the right.
void Editor::templates_page() {
    header(tr("What to start with"), Page::Profiles);
    const std::vector<Template>& all = library_.templates();
    const auto any = [&](const std::string& kind) { return std::any_of(all.begin(), all.end(), [&](const Template& t) { return t.kind == kind; }); };
    constexpr float kNames = 3.9f;
    int row = kFirstRow;
    for (const auto& [kind, name] : template_kinds()) {
        if (!any(kind)) continue;
        if (!any(kind_)) kind_ = kind;
        menu_.button(row++, 0, kNames, tr(name), [this, kind = kind] { kind_ = kind, menu_.scroll_to(0); }, kind == kind_);
    }
    std::vector<const Template*> shown;
    for (const Template& t : all)
        if (t.kind == kind_) shown.push_back(&t);
    constexpr int kShown = kRows - 1;
    const int total = static_cast<int>(shown.size()), top = menu_.scrollbar(kFirstRow, kShown, total);
    for (int k = 0; k < std::min(kShown, total - top); ++k) {
        const Template& t = *shown[static_cast<size_t>(top + k)];
        const float to = total > kShown ? Menu::kBar : 12.0f;
        if (!t.about.empty()) menu_.hint(kFirstRow + k, kNames, to, tr(t.about));
        menu_.button(kFirstRow + k, kNames, to, t.about.empty() ? t.name : t.name + ": " + tr(t.about), [this, id = t.id] { leave([this, id] { open(id); }); }, t.id == file_name());
    }
    menu_.button(kFirstRow + kShown, 0, 12, tr("New, empty"), [this] {
        leave([this] {
            Profile empty;
            static_cast<Taste&>(empty) = profile_;
            const auto before = file_;
            take_new("new", empty);
            if (file_ != before) go(Page::Add);
        });
    });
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
        open_game_ = game_of(file_name());
        if (file_ == file) keep_for_game(file_name());
    });
}

void Editor::games_page() {
    const std::string now = file_name();
    if (is_template(now)) return go(Page::Profiles);
    header(tr("Which game is {} for?", title_of(now)), Page::Profiles);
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
        go(Page::Profiles);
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
