// What can take long to find out: whether the drivers are ready, and which profiles there are. It is looked up now and
// then on a thread of its own, so that no frame has to wait for it.
#pragma once

#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "outputs/vjoy.h"

namespace anycockpit {

struct Surroundings {
    DriverState vjoy = DriverState::Missing;
    bool xbox_driver = false;
    std::vector<std::string> profiles;  // names, without .json
};

class Watch {
public:
    explicit Watch(std::filesystem::path profiles);  // has looked once when it returns
    ~Watch();
    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

    Surroundings seen() const;
    void look_again();        // soon, without waiting for it
    void flying(bool on);     // looks less often then, and not at a vJoy that is ready: AnyCockpit itself holds it
    void pause(bool on);      // while the drivers are being set up; returns when nothing is being asked any more

private:
    static Surroundings look(const std::filesystem::path& folder, const Surroundings& last, bool flying);
    void run();

    const std::filesystem::path folder_;
    mutable std::mutex mutex_;
    std::condition_variable wake_, done_;
    Surroundings seen_;
    bool quit_ = false, again_ = false, flying_ = false, paused_ = false, looking_ = false;
    std::thread thread_;  // last: it uses the rest
};

}  // namespace anycockpit
