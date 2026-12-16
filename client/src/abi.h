#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
namespace native {
template<class R, class... A> R VCall(void* obj, size_t index, A... args) {
    using Fn = R(__thiscall*)(void*, A...);
    return reinterpret_cast<Fn>((*static_cast<void***>(obj))[index])(obj, args...);
}
template<class T> T& At(void* obj, size_t offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(obj) + offset);
}
inline void* Interface(const wchar_t* module, const char* name) {
    auto h = GetModuleHandleW(module);
    auto fn = h ? reinterpret_cast<void*(__cdecl*)(const char*,int*)>(GetProcAddress(h,"CreateInterface")) : nullptr;
    return fn ? fn(name,nullptr) : nullptr;
}
}
