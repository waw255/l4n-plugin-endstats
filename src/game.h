#pragma once
#include <windows.h>
#include <string>
#include "srcstats/core.h"
namespace native {
struct Game {
    std::uintptr_t base = 0;
    void* surface = nullptr;
    void* localize = nullptr;
    void* engine = nullptr;
    void* engineVgui = nullptr;
    bool Install(HMODULE module);
    bool MenuVisible() const;
    void Command(const char* command) const;
    std::wstring Localize(const char* token) const;
};
extern Game game;
}
