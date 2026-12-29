#include "editor/catalogue.h"

#include <algorithm>

#include "core/board.h"
#include "core/language.h"
#include "editor/changes.h"

namespace anycockpit {

std::vector<ModelGroup> catalogue(const ControlTypes& types) {
    std::vector<ModelGroup> all;
    for (const auto& [section, name] : sections()) all.push_back({section, tr(name), {}});
    for (const Behavior& b : behaviors()) {
        std::vector<Model>& models = std::find_if(all.begin(), all.end(), [&](const ModelGroup& s) { return s.section == b.section; })->models;
        for (const auto& [family, first] : types) {
            if (first.behavior != b.name || family_of(family, types) != family) continue;
            const size_t from = models.size();
            for (const auto& [id, type] : types)
                if (type.behavior == b.name && family_of(id, types) == family) models.push_back({id, tr(first.name), type.variant.empty() ? "" : tr(type.variant), type.cells, b.on_panels, joins(type)});
            if (models.size() == from + 1) models.back().variant.clear();
        }
    }
    return all;
}

}  // namespace anycockpit
