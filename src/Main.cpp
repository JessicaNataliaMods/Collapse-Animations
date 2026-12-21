#include "plugin.h"
#include "ComplexDeaths.h"
#include <Windows.h>
#include <string>

using namespace plugin;

static HMODULE g_hModule = nullptr;

static std::string GetModuleDirectory() {
    char path[MAX_PATH]{};
    if (g_hModule && GetModuleFileNameA(g_hModule, path, MAX_PATH) > 0) {
        std::string s(path);
        size_t slash = s.find_last_of("\\/");
        if (slash != std::string::npos) {
            return s.substr(0, slash + 1);
        }
    }
    return "";
}

class ComplexDeathsPlugin {
public:
    ComplexDeathsPlugin() {
        Events::initRwEvent += []() {
            ComplexDeaths::Get().Init(GetModuleDirectory());
        };

        Events::processScriptsEvent += []() {
            ComplexDeaths::Get().OnProcessScripts();
        };

        Events::pedDtorEvent += [](CPed* ped) {
            ComplexDeaths::Get().OnPedDtor(ped);
        };

        Events::shutdownRwEvent += []() {
            ComplexDeaths::Get().Shutdown();
        };
    }
} g_complexDeathsPlugin;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        g_hModule = hModule;
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}
