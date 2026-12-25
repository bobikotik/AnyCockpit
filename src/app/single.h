// Two copies would draw everything twice and send every key twice.
#pragma once

#include <windows.h>

namespace anycockpit {

class SingleInstance {
public:
    // Asks a running copy to quit and takes its place; false if it does not quit.
    bool take_over() {
        quit_ = CreateEventW(nullptr, TRUE, FALSE, L"Local\\AnyCockpit.Quit");
        const HANDLE running = CreateMutexW(nullptr, FALSE, L"Local\\AnyCockpit.Running");  // held until the process ends
        if (!quit_ || !running) return true;
        if (WaitForSingleObject(running, 0) != WAIT_TIMEOUT) return true;
        SetEvent(quit_);
        const bool gone = WaitForSingleObject(running, 5000) != WAIT_TIMEOUT;
        ResetEvent(quit_);
        return gone;
    }
    bool asked_to_quit() const { return quit_ && WaitForSingleObject(quit_, 0) == WAIT_OBJECT_0; }

private:
    HANDLE quit_ = nullptr;
};

}  // namespace anycockpit
