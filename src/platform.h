#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
#include "srcstats/core.h"
namespace native {
std::filesystem::path ModuleDirectory();
void Log(const char* format, ...);
std::string Timestamp();
bool MatchesClient(HMODULE module);
bool Readable(const void* address, size_t bytes);
void Save(const srcstats::Snapshot& snapshot);
std::wstring Wide(const char* utf8);
}
