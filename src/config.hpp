#pragma once
#include <windows.h>

namespace TigleASR {

struct AppConfig {
    UINT hotkeyMods = MOD_ALT;
    UINT hotkeyVk = 'A'; // Alt + A default
    wchar_t language[32] = L"en";
    wchar_t modelFile[MAX_PATH] = L"en-es-it-pt.tzf";
    bool holdToTalk = true;
    bool liveMode = false; // Continuous real-time typing mode
    bool mouseChord = true; // Hold Mouse Back + Forward (X1+X2) simultaneously
    bool autoPaste = true;
    bool copyClipboard = true;
    bool unloadOnIdle = false;
    bool startWithWindows = false;
    int threads = 4;
    int beam = 4;
};

void FormatHotkeyName(UINT mods, UINT vk, wchar_t* out, size_t cap);
const wchar_t* ModelForLanguage(const wchar_t* lang);

void GetExeDir(wchar_t* outDir, size_t cap);
void GetIniPath(wchar_t* outPath, size_t cap);
void LoadConfig(AppConfig& cfg);
void SaveConfigInt(const wchar_t* key, int val);
void SaveConfigString(const wchar_t* key, const wchar_t* val);
bool IsStartupEnabled();
bool SetStartupEnabled(bool enable);

} // namespace TigleASR
