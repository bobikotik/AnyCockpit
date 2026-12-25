// Vibration effects. Every kind of event has its own feel, so that it can be told apart without looking.
#pragma once

#include <algorithm>

#include "core/math.h"

namespace anycockpit {

struct Haptic {
    float seconds = 0, hz = 0, strength = 0;  // strength 0..1; 0: nothing
    float tone = 0;                           // Hz of the click that is heard with it; 0: silent
};

namespace haptic {
// Pressing is a firm knock and letting go a lighter, higher one, as with a real button.
constexpr Haptic kPress{0.022f, 170, 0.90f, 1500}, kRelease{0.012f, 260, 0.40f, 2300};
constexpr Haptic kHat{0.015f, 220, 0.55f, 1900};
constexpr Haptic kHover{0.010f, 300, 0.15f};  // a free hand came over another key
constexpr Haptic kGrab{0.035f, 120, 0.80f, 320}, kLetGo{0.018f, 160, 0.35f, 420};
constexpr Haptic kStop{0.040f, 90, 1.00f, 220};  // the mechanism hit its end
constexpr Haptic kNotch{0.025f, 150, 0.75f, 1000};
constexpr Haptic kCentre{0.015f, 200, 0.45f};
// The centre lock of a stick: one axis came to zero, all of them did, the stick left the centre.
constexpr Haptic kAxisLock{0.012f, 220, 0.35f}, kLock{0.030f, 130, 0.85f, 700}, kUnlock{0.010f, 260, 0.30f};
constexpr Haptic step(float strength) { return {0.010f, 240, strength}; }  // fine clicks while something moves
}  // namespace haptic

inline Haptic strongest(Haptic a, Haptic b) { return b.strength > a.strength ? b : a; }

// Clicks once for every `step` of movement. Trembling in place gives nothing.
class Ratchet {
public:
    explicit Ratchet(float step) : step_(step) {}
    void reset(Vec3 at) { last_ = at; }
    bool update(Vec3 at) {
        if (length(at - last_) < step_) return false;
        last_ = at;
        return true;
    }

private:
    float step_;
    Vec3 last_;
};

// End stop of an axis -1..1 (or 0..1 with only the ends that exist): fires on arrival, re-arms after moving away.
class EndStop {
public:
    void reset(float value) { at_ = beyond(value, 1); }
    bool update(float value) {
        const bool was = at_;
        at_ = beyond(value, at_ ? 0.93f : 1.0f);
        return at_ && !was;
    }

private:
    static bool beyond(float value, float limit) { return value >= limit || value <= -limit; }
    bool at_ = false;
};

// The centre lock of an axis: caught within `width` of zero, lost a little further out, so that trembling on the edge is silent.
class CentreLock {
public:
    void reset(bool caught) { caught_ = caught; }
    bool update(float value, float width) {
        const float at = value < 0 ? -value : value;
        return caught_ = at <= (caught_ ? width * 1.35f : width);
    }
    bool caught() const { return caught_; }

private:
    bool caught_ = true;
};

// What a game asks of the two motors of a gamepad, 0..1.
struct Rumble {
    float heavy = 0, light = 0;
};

// The motors differ by how they feel: the heavy one growls, the light one buzzes.
inline Haptic feel_of(Rumble r, float strength) {
    const float both = r.heavy + r.light;
    if (both <= 0) return {};
    return {0.05f, 80 + 120 * r.light / both, std::min(std::max(r.heavy, 0.7f * r.light) * strength, 1.0f)};
}

// A new pulse replaces the running one, so a weak one must not cut a strong one short. What the game wants goes on behind:
// a pulse of the cockpit always interrupts it, however weak, and it continues after that.
class HapticPlayer {
public:
    Haptic next(Haptic wanted, float dt, Haptic game = {}) {  // what to start now; strength 0: nothing
        left_ -= dt, game_left_ -= dt;
        if (wanted.strength > 0 && (left_ <= 0 || wanted.strength >= playing_)) {
            left_ = wanted.seconds, playing_ = wanted.strength;
            game_left_ = 0;
            return wanted;
        }
        if (left_ > 0 || game.strength <= 0) return {};
        // Renewed a little before it ends, or there would be gaps, and at once when it changes.
        if (game_left_ > 1.5f * dt && std::fabs(game.strength - game_playing_) < 0.08f) return {};
        game_left_ = game.seconds, game_playing_ = game.strength;
        return game;
    }

private:
    float left_ = 0, playing_ = 0, game_left_ = 0, game_playing_ = 0;
};

}  // namespace anycockpit
