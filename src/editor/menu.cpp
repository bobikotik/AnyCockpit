#include "editor/menu.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "core/language.h"

namespace anycockpit {

namespace {
constexpr float kColumn = (Menu::kWidth - 0.012f) / 12;
constexpr float kText = 0.0095f;

Pad area(float row, float from, float to, float rows = 1) {
    const float gap = 0.0015f, x = -Menu::kWidth / 2 + 0.006f;
    Pad p;
    p.center = {x + (from + to) / 2 * kColumn, 0, -Menu::kHeight / 2 + 0.006f + (row + rows / 2) * Menu::kRow};
    p.half_x = (to - from) / 2 * kColumn - gap;
    p.half_z = rows * Menu::kRow / 2 - gap;
    return p;
}

// The space at which a long name is best divided into two lines; npos: it is short, or a single word.
size_t middle_gap(const std::string& name) {
    constexpr size_t kShort = 14;  // letters; of UTF-8 only the first bytes count
    const auto letters = [](const std::string& s) { return static_cast<int>(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; })); };
    size_t best = std::string::npos;
    if (letters(name) <= static_cast<int>(kShort)) return best;
    int uneven = 1000;
    for (size_t at = name.find(' '); at != std::string::npos; at = name.find(' ', at + 1))
        if (const int off = std::abs(letters(name.substr(0, at)) - letters(name.substr(at + 1))); off < uneven) uneven = off, best = at;
    return best;
}
}  // namespace

WristButton::WristButton() {
    Pad p;
    p.half_x = 0.022f;
    p.half_z = 0.013f;
    p.finger_only = true;  // a ray would hit it by accident
    pads_ = {p};
}

void WristButton::decorate(Decoration& d) const {
    d.blocks.push_back({{0, -0.0012f, 0}, {pads_[0].half_x, 0.0012f, pads_[0].half_z}, {0.35f, 0.35f, 0.35f}, 0});
    d.labels.push_back({tr("MENU"), {0, 0.0006f, 0}, 0.0105f});
}

void Menu::clear() {
    bar_ = -1;
    lines_ = visible_ = 0;
    pads_.clear();
    actions_.clear();
    names_.clear();
    hints_.clear();
    shown_ = {};
    Pad sheet;
    sheet.half_x = kWidth / 2;
    sheet.half_z = kHeight / 2;
    sheet.inert = true;
    pads_.push_back(sheet);
    shown_.blocks.push_back({{0, -0.004f, 0}, {kWidth / 2, 0.0006f, kHeight / 2}, {0.03f, 0.03f, 0.035f}});
    shown_.blocks.push_back({kCarry, {kCarryHalf, 0.003f, 0.004f}, {0.5f, 0.5f, 0.5f}, -1, bar_lit_});
}

void Menu::button(int row, float from, float to, const std::string& text, Action action, bool active, std::optional<Vec3> color) {
    const Pad p = area(static_cast<float>(row), from, to);
    if (action) {
        const int index = static_cast<int>(pads_.size()) - 1;  // before the sheet
        pads_.insert(pads_.end() - 1, p);
        actions_.push_back(std::move(action));
        names_.push_back(text);
        shown_.blocks.push_back({{p.center.x, -0.001f, p.center.z}, {p.half_x, 0.001f, p.half_z}, color.value_or(Vec3{0.06f, 0.065f, 0.075f}), index, active});
    }
    shown_.labels.push_back({text, {p.center.x, 0.0006f, p.center.z}, kText, p.half_x * 2 - 0.003f, active, color && dot(*color, {0.21f, 0.72f, 0.07f}) > 0.6f});
}

int Menu::scrollbar(int row, int rows, int total, float height) {
    top_ = std::clamp(top_, 0, std::max(0, total - rows));
    lines_ = total;
    visible_ = rows;
    if (total <= rows) return top_;
    const Pad p = area(static_cast<float>(row), kBar, 12, static_cast<float>(rows) * height);
    bar_ = static_cast<int>(pads_.size()) - 1;
    pads_.insert(pads_.end() - 1, p);
    actions_.push_back(nullptr);
    names_.push_back("scroll");
    shown_.blocks.push_back({{p.center.x, -0.0014f, p.center.z}, {p.half_x, 0.0006f, p.half_z}, {0.06f, 0.065f, 0.075f}, bar_});
    const float grip = p.half_z * static_cast<float>(rows) / static_cast<float>(total);
    const float along = static_cast<float>(top_) / static_cast<float>(total - rows);
    shown_.blocks.push_back({{p.center.x, 0, p.center.z + (along * 2 - 1) * (p.half_z - grip)}, {p.half_x - 0.002f, 0.001f, grip - 0.001f}, {0.5f, 0.5f, 0.5f}, bar_});
    return top_;
}

void Menu::drag(int pad, Vec3 at) {
    if (pad != bar_ || lines_ <= visible_) return;
    const Pad& p = pads_[pad];
    const float grip = p.half_z * static_cast<float>(visible_) / static_cast<float>(lines_);
    const float along = std::clamp((at.z - p.center.z) / (p.half_z - grip) / 2 + 0.5f, 0.0f, 1.0f);
    top_ = static_cast<int>(std::lround(along * static_cast<float>(lines_ - visible_)));
}

void Menu::scroll(int hand, float stick_y, float dt) {
    constexpr float kDead = 0.35f, kFastest = 16;  // lines a second
    float& push = push_[hand];
    if (std::fabs(stick_y) < kDead || lines_ <= visible_) {
        push = 0;
        return;
    }
    const float way = stick_y > 0 ? -1.0f : 1.0f;
    if (push == 0) push = way;  // the first line at once
    const float strength = (std::fabs(stick_y) - kDead) / (1 - kDead);
    push += way * (2 + strength * strength * (kFastest - 2)) * dt;
    const int whole = static_cast<int>(push);
    if (whole == 0) return;
    push -= static_cast<float>(whole);
    if (push == 0) push = way * 1e-4f;  // still pushed
    const int before = top_;
    top_ = std::clamp(top_ + whole, 0, lines_ - visible_);
    if (top_ != before) felt_[hand] = haptic::step(0.2f);
}

void Menu::tile(float row, float rows, float from, float to, const Tile& t, Action action, bool active) {
    constexpr float kLine = 0.0115f, kEdge = 0.004f;
    const Pad p = area(row, from, to, rows);
    const bool can = static_cast<bool>(action);
    const int index = can ? static_cast<int>(pads_.size()) - 1 : -1;
    if (can) {
        pads_.insert(pads_.end() - 1, p);
        actions_.push_back(std::move(action));
        names_.push_back(t.more.empty() ? t.name : t.name + ", " + t.more);
        shown_.blocks.push_back({{p.center.x, -0.001f, p.center.z}, {p.half_x, 0.001f, p.half_z}, {0.06f, 0.065f, 0.075f}, index, active});
    }
    const float bottom = p.center.z + p.half_z - kEdge, room = 2 * p.half_x - 0.003f;
    std::string first = t.name, second = t.more;
    float height = kText * 0.85f;
    if (const size_t gap = middle_gap(t.name); second.empty() && gap != std::string::npos) first = t.name.substr(0, gap), second = t.name.substr(gap + 1), height = kText;
    shown_.labels.push_back({first, {p.center.x, 0.0006f, bottom - 1.5f * kLine}, kText, room, active});
    if (!second.empty()) shown_.labels.push_back({second, {p.center.x, 0.0006f, bottom - 0.5f * kLine}, height, room, active});
    const float top = p.center.z - p.half_z + kEdge, low = bottom - 2 * kLine - kEdge;
    shown_.miniatures.push_back({t.type, {p.center.x, 0.0005f, (top + low) / 2}, p.half_x - kEdge, (low - top) / 2, index});
}

void Menu::button_with(int row, float from, float to, const std::string& type, const std::string& text, Action action, bool active) {
    const float after = from + kRow / kColumn;
    const bool can = static_cast<bool>(action);
    button(row, from, to, text, std::move(action), active);
    const Pad name = area(static_cast<float>(row), after, to), place = area(static_cast<float>(row), from, after);
    shown_.labels.back().at.x = name.center.x, shown_.labels.back().fit = 2 * name.half_x;
    if (can) shown_.miniatures.push_back({type, {place.center.x, 0.0005f, place.center.z}, place.half_x * 0.8f, place.half_z * 0.8f, static_cast<int>(pads_.size()) - 2});
}

void Menu::text(int row, float from, float to, const std::string& text) { button(row, from, to, text, nullptr); }

void Menu::hint(float row, float rows, float from, float to, const std::string& text) {
    if (!text.empty()) hints_.push_back({area(row, from, to, rows), text});
}

std::string Menu::hint_at(Vec3 at) const {
    for (const auto& [where, text] : hints_)
        if (std::fabs(at.x - where.center.x) <= where.half_x && std::fabs(at.z - where.center.z) <= where.half_z) return text;
    return "";
}

void Menu::graph(int row, float from, float to, const std::function<float(float)>& y, float x) {
    const Pad top = area(static_cast<float>(row), from, to);
    const float half = top.half_x, middle_z = top.center.z - top.half_z + half;
    const auto at = [&](float u, float v, float height) { return Vec3{top.center.x + (u * 2 - 1) * half, height, middle_z - (v * 2 - 1) * half}; };
    const auto put = [&](Vec3 center, float half_x, float half_z, Vec3 color, bool active = false) {
        shown_.blocks.push_back({center, {half_x, 0.0003f, half_z}, color, -1, active});
    };
    constexpr int kSteps = 48;
    constexpr float kThin = 0.0004f;
    const Vec3 faint{0.12f, 0.12f, 0.13f}, line{0.6f, 0.6f, 0.6f};
    for (const float side : {0.0f, 0.5f, 1.0f}) {
        put(at(side, 0.5f, -0.001f), kThin, half, faint);
        put(at(0.5f, side, -0.001f), half, kThin, faint);
    }
    for (int i = 0; i < kSteps; ++i) {  // upright pieces that touch each other
        const float u = (static_cast<float>(i) + 0.5f) / kSteps, step = 0.5f / kSteps;
        const float low = y(u - step), high = y(u + step);
        put(at(u, (low + high) / 2, 0), half / kSteps, std::max(half * std::fabs(high - low), 0.0007f), line);
    }
    if (x > 0) put(at(x, y(x), 0.0006f), 0.0022f, 0.0022f, line, true);
}

void Menu::press(int pad) {
    if (pad >= 0 && pad < static_cast<int>(actions_.size())) pressed_ = actions_[pad];
}

int Menu::pad_of(const std::string& text) const {
    const auto it = std::find(names_.begin(), names_.end(), text);
    return it == names_.end() ? -1 : static_cast<int>(it - names_.begin());
}

bool Menu::has(const std::string& text) const {
    return std::any_of(shown_.labels.begin(), shown_.labels.end(), [&](const Label& l) { return l.text.find(text) != std::string::npos; });
}

}  // namespace anycockpit
