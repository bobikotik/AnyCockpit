// Address: key names, e.g. "LCtrl+G", see core/keys.h, or several presses in a row, "Home, PageUp", see core/steps.h. Keys go to the active window as scan codes.
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <set>

#include "platform/log.h"
#include "core/keys.h"
#include "core/steps.h"
#include "outputs/make.h"

namespace anycockpit {

namespace {

// The keys held down. Global and without locks or memory of its own, so that a crash handler can use it on any thread.
std::atomic<bool> g_down[512];

std::atomic<bool>& down(const Key& key) { return g_down[(key.scan & 0xFF) | (key.extended ? 0x100 : 0)]; }
Key key_at(int n) { return {static_cast<unsigned short>(n & 0xFF), n > 0xFF}; }

bool send(const Key& key, bool down) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wScan = key.scan;
    i.ki.dwFlags = KEYEVENTF_SCANCODE | (key.extended ? KEYEVENTF_EXTENDEDKEY : 0u) | (down ? 0u : KEYEVENTF_KEYUP);
    return SendInput(1, &i, sizeof i) == 1;
}

class KeyboardOutput final : public IOutput {
public:
    ~KeyboardOutput() override { release_all(); }
    std::string scheme() const override { return "key"; }

    void apply(const std::map<std::string, float>& state) override {
        std::vector<Key> order;  // modifiers come first in a chord and must be pressed first
        std::set<Key> wanted;
        std::map<std::string, float> sequences;
        for (const auto& [chord, value] : state) {
            if (chord.find(',') != std::string::npos) {
                sequences[chord] = value;
                continue;
            }
            const auto [it, added] = chords_.try_emplace(chord);
            if (added) {
                const auto keys = parse_keys(chord);
                if (keys) it->second = *keys;
                else logf("Keyboard: unknown key in 'key:%s'", chord.c_str());
            }
            if (value <= 0.5f) continue;
            for (const Key& k : it->second)
                if (wanted.insert(k).second) order.push_back(k);
        }
        const auto now = std::chrono::steady_clock::now();
        steps_.update(sequences, std::min(std::chrono::duration<float>(now - last_).count(), 0.1f));
        last_ = now;
        for (const Key& k : steps_.down())
            if (wanted.insert(k).second) order.push_back(k);
        for (int n = 0; n < 512; ++n)
            if (g_down[n] && !wanted.count(key_at(n))) send(key_at(n), false), g_down[n] = false;
        for (const Key& k : order) {
            if (down(k)) continue;
            if (send(k, true)) {
                down(k) = true;
            } else if (!std::exchange(warned_, true)) {
                logf("Keyboard: Windows blocked the key press. If the game runs as administrator, start AnyCockpit as administrator too");
            }
        }
    }

    void release_all() override {
        steps_.reset();
        emergency_release_keys();
    }

private:
    std::map<std::string, std::vector<Key>> chords_;
    StepPlayer steps_;
    std::chrono::steady_clock::time_point last_ = std::chrono::steady_clock::now();
    bool warned_ = false;
};

}  // namespace

void emergency_release_keys() {
    for (int n = 0; n < 512; ++n)
        if (g_down[n].exchange(false)) send(key_at(n), false);
}

std::unique_ptr<IOutput> make_keyboard_output() { return std::make_unique<KeyboardOutput>(); }

std::vector<std::unique_ptr<IOutput>> make_outputs() {
    std::vector<std::unique_ptr<IOutput>> all;
    all.push_back(make_vjoy_output());
    all.push_back(make_xbox_output());
    all.push_back(make_keyboard_output());
    return all;
}

}  // namespace anycockpit
