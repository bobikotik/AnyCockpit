// Keyboard: one channel per key, bound to the same key by default. A key is down while it is being pressed.
// Shift, Ctrl and Alt tapped alone stay down for the next key; tapping again cancels.
#include "controls/behaviors.h"

#include <algorithm>

#include "core/keys.h"

namespace anycockpit {

namespace {

class Keyboard final : public IControl {
public:
    explicit Keyboard(const nlohmann::json& p) {
        const float pitch = p.value("pitch", 0.0235f), top = p.value("top", 0.015f);
        const auto& rows = p.at("rows");
        const auto width = [](const nlohmann::json& k) { return k.is_array() && k.size() > 1 ? k[1].get<float>() : 1.0f; };
        float widest = 0;
        for (const auto& row : rows) {
            float w = 0;
            for (const auto& k : row) w += width(k);
            widest = std::max(widest, w);
        }
        float z = -static_cast<float>(rows.size() - 1) * pitch / 2;
        for (const auto& row : rows) {
            float x = -widest * pitch / 2;
            for (const auto& k : row) {
                const float w = width(k) * pitch;
                KeyCap key;
                key.name = (k.is_array() ? k.at(0) : k).get<std::string>();
                key.label = k.is_array() && k.size() > 2 ? k[2].get<std::string>() : key.name;
                if (!key.name.empty()) {
                    if (!parse_keys(key.name)) throw std::runtime_error("keyboard: unknown key '" + key.name + "'");
                    key.modifier = key.name.find("Shift") != std::string::npos || key.name.find("Ctrl") != std::string::npos ||
                                   key.name.find("Alt") != std::string::npos;
                    keys_.push_back(key);
                    pads_.push_back({{x + w / 2, top, z}, w / 2 - 0.001f, pitch / 2 - 0.001f});
                }
                x += w;
            }
            z += pitch;
        }
    }
    const std::vector<Pad>& pads() const override { return pads_; }
    void press(int pad) override {
        KeyCap& k = keys_.at(pad);
        k.down = true;
        if (k.modifier) {
            k.cancels = k.latched;
            k.latched = true;
            k.used = false;
        } else {
            for (KeyCap& m : keys_)
                if (m.modifier && m.latched) m.used = true;
        }
    }
    void unpress(int pad) override {
        KeyCap& k = keys_.at(pad);
        k.down = false;
        if (k.modifier) {
            if (k.cancels || k.used) k.latched = false;  // tapped again, or held as on a real keyboard
            return;
        }
        for (const KeyCap& other : keys_)
            if (!other.modifier && other.down) return;
        for (KeyCap& m : keys_)
            if (m.modifier && !m.down) m.latched = false;
    }
    void sink(int pad, float metres) override { keys_.at(pad).sink = std::clamp(metres, 0.0015f, 0.006f); }
    void publish(const std::string& id, Channels& channels) const override {
        for (const KeyCap& k : keys_)
            channels[id + "." + k.name] = {ChannelKind::Button, k.down || k.latched ? 1.0f : 0.0f};
    }
    std::vector<Binding> default_bindings(const std::string& id) const override {
        std::vector<Binding> b;
        for (const KeyCap& k : keys_) b.push_back({id + "." + k.name, "key:" + k.name});
        return b;
    }
    Pose part(const std::string&) const override { return {}; }
    void decorate(Decoration& d) const override {
        for (size_t i = 0; i < keys_.size(); ++i) {
            const Pad& p = pads_[i];
            const KeyCap& k = keys_[i];
            constexpr float kHalfHeight = 0.0012f;
            const float y = p.center.y - (k.down ? k.sink : 0.0f);
            d.blocks.push_back({{p.center.x, y - kHalfHeight, p.center.z}, {p.half_x, kHalfHeight, p.half_z},
                                k.down || k.latched ? Vec3{0.05f, 0.32f, 0.55f} : k.modifier ? Vec3{0.035f, 0.04f, 0.05f} : Vec3{0.06f, 0.065f, 0.075f},
                                static_cast<int>(i), k.down || k.latched});
            d.labels.push_back({k.label, {p.center.x, y + 0.0004f, p.center.z}, k.label.size() > 1 && k.label[0] > 0 ? 0.0095f : 0.0135f, 0, k.down || k.latched});
        }
    }

private:
    struct KeyCap {
        std::string name, label;
        bool modifier = false, down = false, latched = false, used = false, cancels = false;
        float sink = 0;
    };
    std::vector<KeyCap> keys_;
    std::vector<Pad> pads_;
};

}  // namespace

Behavior keyboard_behavior() { return {.name = "keyboard", .make = make<Keyboard>, .section = Section::Keyboards}; }

}  // namespace anycockpit
