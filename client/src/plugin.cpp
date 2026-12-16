#include <windows.h>
#include <atomic>
#include <cstring>
#include "l4n_plugin.h"
#include "game.h"
#include "platform.h"

namespace {
class Plugin final : public IL4NPlugin {
    std::atomic<bool> installed_{false};
public:
    const char* GetName() override { return "l4n_srcstats"; }
    const char* GetVersion() override { return "0.3.0"; }
    void OnModuleLoaded(const char* name, std::uintptr_t handle) override {
        if (name && (strcmp(name,"client")==0 || strcmp(name,"client.dll")==0)) {
            Install(reinterpret_cast<HMODULE>(handle));
        }
    }
    void OnGameLaunch() override { Install(GetModuleHandleW(L"client.dll")); }
    void Install(HMODULE module) {
        if (!module || installed_.exchange(true)) return;
        native::Log("l4n_srcstats 0.3.0 initializing (native four-row columns)");
        if (!native::game.Install(module)) native::Log("disabled; original client behavior retained");
    }
};
}
extern "C" __declspec(dllexport) IL4NPlugin* GetL4NPluginInstance() {
    static Plugin plugin;
    return &plugin;
}
