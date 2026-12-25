#pragma once

#include <filesystem>
#include <string>

namespace anycockpit {

std::wstring exe_dir();                  // with a trailing backslash
std::filesystem::path app_root();        // where assets, profiles and logs are: next to the program, or the repository
// Creates the folder. The logs of the last runs are kept: name.1.log is the one before, up to 3. Also echoes to the console, if there is one.
void log_open(const std::filesystem::path& path);
void logf(const char* format, ...);
void log_details(bool on);
void detailf(const char* format, ...);  // what matters only when looking for a fault

}  // namespace anycockpit
