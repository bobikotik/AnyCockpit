#include "platform/log.h"

#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mutex>

namespace anycockpit {

namespace {
std::FILE* g_file = nullptr;
std::mutex g_mutex;
std::atomic<bool> g_details = false;

void write(const char* format, va_list args) {
    char text[1024];
    std::vsnprintf(text, sizeof text, format, args);
    SYSTEMTIME t;
    GetLocalTime(&t);
    const std::lock_guard lock(g_mutex);
    for (std::FILE* out : {stdout, g_file}) {
        if (!out) continue;
        std::fprintf(out, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
        std::fflush(out);
    }
}
}  // namespace

std::wstring exe_dir() {
    wchar_t buffer[1024];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, 1024);
    const std::wstring path(buffer, n);
    return path.substr(0, path.find_last_of(L"\\/") + 1);
}

std::filesystem::path app_root() {
    const std::filesystem::path here = exe_dir();
    std::error_code ignored;
    return std::filesystem::exists(here / "assets", ignored) ? here : (here / "../..").lexically_normal();
}

void log_open(const std::filesystem::path& path) {
    std::error_code ignored;
    std::filesystem::create_directories(path.parent_path(), ignored);
    const auto old = [&](int n) {
        auto name = path.stem();
        name += "." + std::to_string(n);
        name += path.extension();
        return path.parent_path() / name;
    };
    constexpr int kKept = 3;
    for (int n = kKept; n > 0; --n) std::filesystem::rename(n > 1 ? old(n - 1) : path, old(n), ignored);
    g_file = _wfopen(path.c_str(), L"w");
}

void logf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    write(format, args);
    va_end(args);
}

void log_details(bool on) { g_details = on; }

void detailf(const char* format, ...) {
    if (!g_details) return;
    va_list args;
    va_start(args, format);
    write(format, args);
    va_end(args);
}

}  // namespace anycockpit
