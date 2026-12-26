// The page on which a control is made to follow a real joystick or throttle.
#include <algorithm>
#include <cmath>

#include "core/language.h"
#include "editor/assign.h"
#include "editor/editor.h"
#include "editor/layout.h"

namespace anycockpit {

namespace {
// What to do with the real one, so that the direction comes out right too.
std::string request(const std::string& follower, bool yoke) {
    if (yoke) return follower == "x" ? tr("Turn the real yoke to the right") : tr("Pull the real yoke towards you");
    if (follower == "x") return tr("Lean the real stick to the right");
    if (follower == "y") return tr("Pull the real stick towards you");
    if (follower == "twist") return tr("Twist the real stick clockwise");
    if (follower == "value") return tr("Move the real lever forward, to more thrust");
    if (follower == "mini_x") return tr("Push the real thumbstick to the right");
    if (follower == "mini_y") return tr("Push the real thumbstick up");
    return tr("Press the real button");
}
}  // namespace

void Editor::follow_page() {
    const Placement p = *selected();
    const auto& i = cockpit_.instances()[cockpit_.selected()];
    header(tr("{}: follows a real one", display_name(p)), Page::Control);
    const auto& sources = i.follow.sources;
    std::vector<Entry> entries;
    for (const std::string& f : i.control->followers()) {
        const auto s = sources.find(f);
        const std::string at = s == sources.end() ? "-" : s->second.axis >= 0 ? tr("axis {}", s->second.name()) : tr("button {}", s->second.name());
        entries.push_back({channel_name(p.id + "." + f) + ": " + at, [this, f] {
            follower_ = follower_ == f ? "" : f;
            search_.reset();
            if (!follower_.empty()) search_.emplace(HeldButtons::is_button(f));
        }, f == follower_});
    }
    const int rows = static_cast<int>(entries.size() + 1) / 2;
    add_list(menu_, entries, 2, kFirstRow, rows);
    const int text = kFirstRow + kRows - 2, last = text + 1;
    if (!follower_.empty()) {
        menu_.text(text, 0, 12, request(follower_, i.control->two_handed()));
        const auto s = sources.find(follower_);
        const bool given = s != sources.end();
        menu_.button(last, 0, 4, tr("Other way round"), !given ? nullptr : Menu::Action([this, turned = given ? s->second : Source{}]() mutable {
            turned.invert = !turned.invert;
            set_source(follower_, &turned);
        }));
        menu_.button(last, 4, 8, tr("Nothing"), !given ? nullptr : Menu::Action([this] { set_source(follower_, nullptr); }));
        menu_.button(last, 8, 12, tr("Cancel"), [this] { follower_.clear(), search_.reset(); });
        return;
    }
    if (sources.empty()) {
        const auto& all = cockpit_.devices();
        menu_.text(text, 0, 12, all.empty() ? tr("No real joystick is connected") : tr("Choose a line, then move the real one"));
        return;
    }
    std::string lost;
    for (const auto& [f, s] : sources)
        if (!find_device(cockpit_.devices(), s)) lost = s.device;
    if (sources.count("value") && rows <= kRows - 3) {
        const auto by = [this, now = i.follow.travel](float step) {
            return [this, to = std::clamp(std::round((now + step) * 20) / 20, 0.3f, 1.0f)] {
                change([&](Profile& q) { q.controls[cockpit_.selected()].params["follows"]["travel"] = std::round(to * 100.0) / 100; });
            };
        };
        add_stepper(menu_, text - 1, tr("Travel, %"), number(std::round(i.follow.travel * 100)), by(-0.05f), by(0.05f));
    }
    menu_.text(text, 0, 12, lost.empty() ? tr("Lay one hand on the real one, press with the other") : tr("Not connected: {}", lost));
    menu_.button(last, 0, 6, tr("Put it into my hand"), [this] { put_into_hand(); });
    menu_.button(last, 6, 12, tr("Do not follow"), [this] {
        change([&](Profile& q) { q.controls[cockpit_.selected()].params.erase("follows"); });
    });
}

void Editor::set_source(const std::string& follower, const Source* source) {
    change([&](Profile& q) {
        nlohmann::json& params = q.controls[cockpit_.selected()].params;
        if (source) {
            params["follows"][follower] = to_json(*source);
            return;
        }
        params["follows"].erase(follower);
        if (follow_from(params).sources.empty()) params.erase("follows");
    });
    follower_.clear(), search_.reset();
}

void Editor::put_into_hand() {
    const int n = cockpit_.selected(), pressing = cockpit_.pressing_menu();
    const auto pose = pressing < 0 ? std::nullopt : cockpit_.into_hand(n, 1 - pressing);
    if (!pose) return say(tr("The other hand is not seen"));
    change([&](Profile& q) {
        Placement& c = q.controls[n];
        c.pose = *pose;
        c.panel.clear(), c.board.clear(), c.mount = {};  // the real one does not stand there
        c.params["follows"]["seat"] = seat_to_json(cockpit_.seat());
    });
}

void Editor::search() {
    if (!search_ || page_ != Page::Follow || !selected()) return;
    if (const auto found = search_->update(cockpit_.devices())) set_source(std::string(follower_), &*found);
}

}  // namespace anycockpit
