// The window on the desktop: what works, which profile is loaded, and its settings.
#pragma once

#include <atomic>
#include <mutex>
#include <string>

#include "app/engine.h"

namespace anycockpit {

// How the connection to SteamVR stands; written by the thread that runs the engine.
struct Connection {
    enum class State { Waiting, Connecting, Connected, Closing };
    std::atomic<State> state = State::Waiting;
    std::atomic<bool> finished = false;  // the thread has ended by itself

    void set_error(const std::string& text) { const std::lock_guard lock(mutex_); error_ = text; }
    std::string error() const { const std::lock_guard lock(mutex_); return error_; }

private:
    mutable std::mutex mutex_;
    std::string error_;
};

bool show_running_window();  // of another copy
// Shows the window until it is closed or `asked_to_quit` says so.
void window_loop(Engine& engine, Connection& connection, const std::filesystem::path& root, const std::function<bool()>& asked_to_quit);
void show_error(const std::string& text);

}  // namespace anycockpit
