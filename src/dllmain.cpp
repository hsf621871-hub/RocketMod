#include <windows.h>
#include <fstream>
#include <string>
#include <map>

// Reads rocketmod_offline_preset.txt into a simple key=value list
std::map<std::string, std::string> ReadPresetFile(const std::string& path) {
    std::map<std::string, std::string> preset;
    std::ifstream file(path);
    std::string line;

    while (std::getline(file, line)) {
        size_t eqPos = line.find('=');
        if (eqPos != std::string::npos) {
            std::string key = line.substr(0, eqPos);
            std::string val = line.substr(eqPos + 1);
            preset[key] = val;
        }
    }
    return preset;
}

// Runs when the DLL is loaded
DWORD WINAPI MainThread(LPVOID lpParam) {
    // 1. Read the file your Rocket Mod menu created
    auto preset = ReadPresetFile("rocketmod_offline_preset.txt");

    // 2. Quick test popup so you know the DLL read your items correctly
    std::string message = "Loaded Preset: " + preset["name"] + "\n"
                        + "Body: " + preset["body"] + "\n"
                        + "Boost: " + preset["boost"] + "\n"
                        + "Wheels: " + preset["wheels"];

    MessageBoxA(nullptr, message.c_str(), "RocketMod Offline DLL", MB_OK | MB_ICONINFORMATION);

    // 3. TODO: Offline game-engine item swapping hooks go here

    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
    }
    return TRUE;
}
