#include "editor/sheet.h"

#include <algorithm>
#include <cmath>

#include "core/language.h"
#include "editor/assign.h"
#include "editor/changes.h"
#include "editor/names.h"

namespace anycockpit {

const Sheet::Control* Sheet::find(const std::string& id) const {
    const auto it = std::find_if(controls.begin(), controls.end(), [&](const Control& c) { return c.id == id; });
    return it == controls.end() ? nullptr : &*it;
}

std::shared_ptr<const Sheet> make_sheet(const Profile& profile, const Cockpit& cockpit) {
    const ControlTypes& types = cockpit.types();
    const Names names{profile, types};
    const std::vector<Binding> bindings = cockpit.bindings(profile);
    std::map<std::string, std::vector<Sheet::Bound>> bound;  // by channel
    for (const Binding& b : bindings)
        bound[b.channel].push_back({b.when, b.when.empty() ? "" : names.stand(b.when), b.target, target_name(b.target) + (b.part > 0 ? " (+)" : b.part < 0 ? " (-)" : ""), b.part, b.invert});

    std::map<std::string, Sheet::Control> all;
    std::map<std::string, Size2> least;
    for (size_t n = 0; n < profile.controls.size(); ++n) {
        const Placement& p = profile.controls[n];
        const ControlType& type = types.at(p.type);
        const Behavior& b = behavior(type.behavior);
        const Cockpit::Instance& i = cockpit.instances()[n];
        Sheet::Control c{p.id, p.type, type.behavior, names.control(p), tr(type.name), p.params.value("label", ""), all_params(type, p.params)};
        if (const auto models = models_of(p.type, types); models.size() > 1)
            for (const std::string& id : models) c.models.emplace_back(id, tr(types.at(id).variant.empty() ? types.at(id).name : types.at(id).variant));
        c.marks = b.marks ? b.marks(c.params) : 0;
        c.keyboard = !i.control->default_bindings(p.id).empty();
        c.follows = i.follows();
        if (!c.follows)
            for (const Tunable& t : i.control->tunables()) c.tunables.emplace_back(t, t.key == "mini" ? tr("Thumbstick") : channel_name("." + t.key));
        if (p.cover) c.cover = p.cover->style == Style::Hologram ? kHologram : p.cover->material;
        c.on_panel = !p.panel.empty();
        c.on = c.on_panel ? p.panel : p.board;
        c.slot = p.slot;
        if (!p.board.empty()) c.edge = p.mount.edge;
        c.model = {p.type, tr(type.name), "", type.cells, b.on_panels, joins(type)};
        if (is_grid(type)) c.grid = grid_of(c.params);
        c.board = board_of(p, types);
        c.needed_by = dependents(profile, p.id);
        if (!c.keyboard) {
            Channels channels;
            i.control->publish(p.id, channels);
            for (const auto& [name, channel] : channels) {
                if (!is_unused(name, c.params)) c.lines.push_back({name, names.channel(name), bound[name]});
            }
            std::stable_sort(c.lines.begin(), c.lines.end(), [](const auto& x, const auto& y) { return channel_rank(x.channel) < channel_rank(y.channel); });
        }
        const auto shown = std::count_if(c.lines.begin(), c.lines.end(), [](const Sheet::Line& l) { return !l.bound.empty(); });
        Size2 size{shown > 0 ? 240.0f : 150.0f, 36 + kSheetLine * static_cast<float>(shown)};
        if (c.keyboard) size = {260, 80};
        least[p.id] = size;
        all.emplace(p.id, std::move(c));
    }
    auto sheet = std::make_shared<Sheet>();
    const Unfolded flat = unfold(profile, types, least);
    sheet->width = flat.width, sheet->height = flat.height;
    sheet->catalogue = catalogue(types);
    for (const Figure& f : flat.figures) {
        sheet->controls.push_back(std::move(all.at(f.id)));
        sheet->controls.back().place = f;
    }
    return sheet;
}

}  // namespace anycockpit
