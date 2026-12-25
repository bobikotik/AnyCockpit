// What is left behind when the program crashes: a line in the log and a small dump beside it, logs/crash-<time>.dmp.
#pragma once

#include <filesystem>

namespace anycockpit {

// Also releases the keys that the program holds down.
void report_crashes(const std::filesystem::path& folder);

}  // namespace anycockpit
