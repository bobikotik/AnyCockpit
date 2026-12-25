#include "app/watch.h"

#include <chrono>

#include "core/config.h"
#include "outputs/output.h"

namespace anycockpit {

namespace {
constexpr std::chrono::seconds kEvery{3}, kEveryInFlight{10};
}

Watch::Watch(std::filesystem::path profiles) : folder_(std::move(profiles)), seen_(look(folder_, {}, false)), thread_([this] { run(); }) {}

Watch::~Watch() {
    {
        const std::lock_guard lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

Surroundings Watch::look(const std::filesystem::path& folder, const Surroundings& last, bool flying) {
    Surroundings s;
    s.vjoy = flying && last.vjoy == DriverState::Ready ? DriverState::Ready : vjoy_state();
    s.xbox_driver = last.xbox_driver || xbox_driver_present();
    s.profiles = profile_names(folder);
    return s;
}

void Watch::run() {
    std::unique_lock lock(mutex_);
    while (!quit_) {
        wake_.wait_for(lock, flying_ ? kEveryInFlight : kEvery, [this] { return quit_ || again_; });
        again_ = false;
        if (quit_ || paused_) continue;
        looking_ = true;
        const Surroundings last = seen_;
        const bool flying = flying_;
        lock.unlock();
        Surroundings now = look(folder_, last, flying);
        lock.lock();
        seen_ = std::move(now);
        looking_ = false;
        done_.notify_all();
    }
}

Surroundings Watch::seen() const {
    const std::lock_guard lock(mutex_);
    return seen_;
}

void Watch::look_again() {
    {
        const std::lock_guard lock(mutex_);
        again_ = true;
    }
    wake_.notify_all();
}

void Watch::flying(bool on) {
    const std::lock_guard lock(mutex_);
    flying_ = on;
}

void Watch::pause(bool on) {
    std::unique_lock lock(mutex_);
    paused_ = on;
    if (on) done_.wait(lock, [this] { return !looking_; });
    else again_ = true, wake_.notify_all();
}

}  // namespace anycockpit
