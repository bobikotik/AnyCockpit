#include "app/crash.h"

#include <windows.h>

#include <dbghelp.h>

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "platform/log.h"
#include "outputs/output.h"

namespace anycockpit {

namespace {

constexpr size_t kKept = 3;  // older dumps are deleted
constexpr DWORD kTerminated = 0xE0A11C0C;  // our own code for an exception that nobody caught

wchar_t g_dump[1024];  // prepared beforehand: a crashing program should do as little as possible
LONG g_crashed = 0;

LONG WINAPI on_crash(EXCEPTION_POINTERS* e) {
    if (InterlockedExchange(&g_crashed, 1)) return EXCEPTION_CONTINUE_SEARCH;
    emergency_release_keys();  // vJoy frees its device itself
    const HANDLE file = CreateFileW(g_dump, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), e, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &info, nullptr, nullptr);
        CloseHandle(file);
    }
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH] = L"?";
    const auto at = reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress);
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(at), &module))
        GetModuleFileNameW(module, path, MAX_PATH);
    const wchar_t* slash = wcsrchr(path, L'\\');
    logf("Crash: exception 0x%08lX in %ls+0x%llX", e->ExceptionRecord->ExceptionCode, slash ? slash + 1 : path,
         static_cast<unsigned long long>(at - reinterpret_cast<uintptr_t>(module)));
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

void report_crashes(const std::filesystem::path& folder) {
    std::error_code ignored;
    std::filesystem::create_directories(folder, ignored);
    std::vector<std::filesystem::path> old;
    for (const auto& e : std::filesystem::directory_iterator(folder, ignored))
        if (e.path().extension() == ".dmp" && e.path().filename().wstring().rfind(L"crash-", 0) == 0) old.push_back(e.path());
    std::sort(old.begin(), old.end());  // the time is in the name
    for (size_t i = 0; i + kKept - 1 < old.size(); ++i) std::filesystem::remove(old[i], ignored);

    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[64];
    swprintf_s(name, L"crash-%04d%02d%02d-%02d%02d%02d.dmp", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    wcsncpy_s(g_dump, (folder / name).c_str(), _TRUNCATE);
    SetUnhandledExceptionFilter(on_crash);
    // Not std::set_terminate(): here that is only for the thread that calls it.
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::signal(SIGABRT, [](int) { RaiseException(kTerminated, EXCEPTION_NONCONTINUABLE, 0, nullptr); });
}

}  // namespace anycockpit
