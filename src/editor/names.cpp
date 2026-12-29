#include "editor/names.h"

#include <algorithm>

#include "controls/control.h"
#include "core/language.h"
#include "editor/assign.h"

namespace anycockpit {

std::string Names::control(const Placement& p) const {
    const std::string name = tr(types.at(p.type).name), label = p.params.value("label", "");
    if (!label.empty()) return name + " " + label;
    int all = 0, number = 0;  // of those that are called the same
    for (const Placement& o : profile.controls)
        if (o.params.value("label", "").empty() && types.at(o.type).name == types.at(p.type).name && (++all, o.id == p.id)) number = all;
    return all > 1 ? name + " " + std::to_string(number) : name;
}

const Placement* Names::owner(const std::string& channel) const {
    for (const Placement& p : profile.controls)
        if (channel.starts_with(p.id + ".")) return &p;
    return nullptr;
}

std::string Names::channel(const std::string& channel) const {
    const Placement* p = owner(channel);
    const auto is = [&](const char* kind) { return channel.find(kind) != std::string::npos; };
    if (!p || (!is(".pos_") && !is(".press_") && !is(".enter_") && !is(".leave_") && !is(".btn_"))) return channel_name(channel);
    const nlohmann::json params = all_params(types.at(p->type), p->params);
    const Behavior& b = behavior(types.at(p->type).behavior);
    const auto marks = params.value("marks", std::vector<std::string>{});
    const size_t n = std::stoul(channel.substr(channel.rfind('_') + 1));
    if (!b.marks || b.marks(params) <= 0 || n < 1 || n > marks.size() || marks[n - 1].empty()) return channel_name(channel);
    return is(".press_") ? tr("{}, press", marks[n - 1]) : is(".enter_") ? tr("{}, arrival", marks[n - 1]) : is(".leave_") ? tr("{}, leaving", marks[n - 1]) : marks[n - 1];
}

std::string Names::stand(const std::string& channel) const {
    const Placement* p = owner(channel);
    if (!p) return tr("{} (is gone)", channel);
    const std::string label = p->params.value("label", "");
    return (label.empty() ? control(*p) : label) + ": " + this->channel(channel);
}

std::string Names::targets(const std::string& channel, const std::vector<Binding>& bindings, const std::string* when) const {
    std::string s;
    std::vector<std::string> by;  // controls it depends on
    for (const Binding& b : bindings) {
        if (b.channel != channel || (when && b.when != *when)) continue;
        if (!when && !b.when.empty()) {
            const Placement* p = owner(b.when);
            const std::string label = p ? p->params.value("label", "") : "?";
            const std::string name = tr("by {}", label.empty() ? control(*p) : label);
            if (std::find(by.begin(), by.end(), name) == by.end()) by.push_back(name);
            continue;
        }
        s += (s.empty() ? "" : ", ") + target_name(b.target) + (b.part > 0 ? " (+)" : b.part < 0 ? " (-)" : "");
    }
    for (const std::string& name : by) s += (s.empty() ? "" : ", ") + name;
    return s.empty() ? tr("not bound") : s;
}

}  // namespace anycockpit
