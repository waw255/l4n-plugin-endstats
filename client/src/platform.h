#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
#include "srcstats/core.h"
namespace native {
struct Settings {
    bool autoSave=false, log=false, useServerStats=true;
    size_t maxRecords=365;
};
Settings LoadSettings(const std::filesystem::path& path);
const Settings& Config();
bool SaveReport(const srcstats::Snapshot& snapshot,const std::filesystem::path& dir,const Settings& settings);
std::filesystem::path ModuleDirectory();
void Log(const char* format, ...);
std::string Timestamp();
bool MatchesClient(HMODULE module);
bool Readable(const void* address, size_t bytes);
void Save(const srcstats::Snapshot& snapshot);
std::wstring Wide(const char* utf8);
}
