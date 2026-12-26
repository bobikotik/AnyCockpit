#include <doctest.h>

#include "core/hand.h"

using namespace anycockpit;
using doctest::Approx;

namespace {

// Fingers of 3 cm bones along -Z, each joint bent down by so many degrees.
std::vector<Pose> skeleton(float bent, const Pose& at = {}) {
    std::vector<Pose> bones(bone::kCount, at);
    for (int finger = 0; finger < 5; ++finger) {
        const int first = finger == 0 ? bone::kThumb : bone::kIndex + (finger - 1) * 5, count = finger == 0 ? 4 : 5;
        Pose p = at * translation({0.02f * static_cast<float>(finger), 0, 0});
        for (int i = 0; i < count; ++i) bones[first + i] = p, p = p * rotation({1, 0, 0}, -bent) * translation({0, 0, -0.03f});
    }
    return bones;
}

float gap(const std::vector<Pose>& a, const std::vector<Pose>& b, int from, int to) {
    float most = 0;
    for (int i = from; i <= to; ++i) most = std::max(most, length(a[i].p - b[i].p));
    return most;
}

}  // namespace

TEST_CASE("fingers open with the grip let go, the index finger lies along the ray") {
    const Pose at = translation({0.01f, 0.02f, 0.1f}) * rotation({0, 1, 0}, 10);
    const auto closed = skeleton(50, at), rest = skeleton(8);  // the model may lie elsewhere
    const Vec3 aim = at.rotate(rotation({1, 0, 0}, -37).rotate({0, 0, -1}));
    auto hand = closed;
    open_hand(hand, rest, aim, 0);
    for (int i = bone::kIndex + 1; i < bone::kIndexTip; ++i) {
        const Vec3 part = hand[i + 1].p - hand[i].p;
        CHECK(length(part) == Approx(0.03f));
        CHECK(dot(part, aim) == Approx(0.03f).epsilon(0.001));
    }
    CHECK(gap(hand, skeleton(8, at), bone::kIndexTip + 1, bone::kLittleTip) < 1e-4f);
    CHECK(hand[bone::kWrist].p == closed[bone::kWrist].p);
    for (const Pose& b : hand) CHECK(length(b.rotate({1, 0, 0})) == Approx(1));

    auto squeezed = closed;
    open_hand(squeezed, rest, aim, 1);
    CHECK(gap(squeezed, closed, 0, bone::kCount - 1) == 0);
    auto half = closed;
    open_hand(half, rest, aim, 0.35f);
    CHECK(gap(half, closed, bone::kIndex, bone::kLittleTip) > 0.005f);
    CHECK(gap(half, hand, bone::kIndex, bone::kLittleTip) > 0.005f);
}

TEST_CASE("an open hand without live fingers, without a model and with an odd ray") {
    const auto rest = skeleton(8);
    std::vector<Pose> hand;
    open_hand(hand, rest, {0, 0, -1}, 0);
    REQUIRE(hand.size() == rest.size());
    CHECK(gap(hand, rest, bone::kIndexTip + 1, bone::kLittleTip) < 1e-4f);
    open_hand(hand, rest, {0, 0, 1}, 0);  // backwards: the finger does not break
    CHECK(gap(hand, rest, bone::kIndex, bone::kLittleTip) < 1e-4f);
    hand.clear();
    open_hand(hand, {}, {0, 0, -1}, 0);
    CHECK(hand.empty());
}

namespace {

// A hand without a controller, seen from its own wrist: fingers along -Z, thumb up, so the back of the right one looks to +X.
// Every joint of the index finger and of the others bent by so many degrees.
std::vector<Pose> bare(bool right, float index, float others) {
    std::vector<Pose> bones(bone::kCount);
    const float into_palm = right ? 1.0f : -1.0f;  // about Y
    for (int finger = 0; finger < 4; ++finger) {
        Pose p = translation({0, 0.03f - 0.02f * static_cast<float>(finger), -0.02f});
        for (int i = 0; i < 5; ++i) {
            bones[bone::kIndex + finger * 5 + i] = p;
            p = p * translation({0, 0, i == 0 ? -0.07f : -0.03f}) * rotation({0, 1, 0}, into_palm * (finger ? others : index));
        }
    }
    return bones;
}

}  // namespace

TEST_CASE("a hand without a controller: the palm lies as with a controller") {
    for (const bool right : {false, true}) {
        CAPTURE(right);
        BareHand hand;
        const Pose open = hand.read(bare(right, 5, 5), right, 0).palm, closed = hand.read(bare(right, 80, 80), right, 0).palm;
        CHECK(length(open.p - closed.p) < 1e-4f);  // closing the fist moves nothing
        const Pose fist = closed * rotation({1, 0, 0}, 15.6f);
        CHECK(fist.rotate({0, 0, -1}).y > 0.99f);  // to the thumb
        CHECK(fist.rotate({1, 0, 0}).x > 0.99f);
        CHECK(fist.rotate({0, 1, 0}).z > 0.99f);  // to the wrist: a right-handed frame
        CHECK(closed.p.x * (right ? -1 : 1) > 0.02f);  // in the palm, not behind the hand
    }
}

TEST_CASE("a hand without a controller: fist, pinch and the trigger in a fist") {
    for (const bool right : {false, true}) {
        CAPTURE(right);
        BareHand hand;
        const auto read = [&](float index, float others, float pinch = 0) { return hand.read(bare(right, index, others), right, pinch); };
        CHECK(bend_of(bare(right, 30, 0), bone::kIndex) == Approx(90).epsilon(0.01));
        CHECK(read(10, 10).grip == 0);
        // Pinching with the other fingers half bent is no fist.
        const auto pinched = read(40, 55, 1);
        CHECK(pinched.trigger == 1);
        CHECK(pinched.grip == 0);
        read(10, 10);
        // A fist is closed at once: the thumb on the index finger pulls no trigger.
        const auto fist = read(80, 80, 1);
        CHECK(fist.grip == 1);
        CHECK(fist.trigger == 0);
        CHECK(read(10, 80).trigger == 0);
        CHECK(read(45, 80).trigger == Approx(0.5f).epsilon(0.05));
        CHECK(read(80, 80, 1).trigger == 1);
        CHECK(read(80, 80, 1).grip == 1);
        // The next fist begins anew.
        read(10, 10);
        CHECK(read(80, 80).trigger == 0);
    }
    BareHand hand;
    CHECK(hand.read({}, true, 1).grip == 0);
}
