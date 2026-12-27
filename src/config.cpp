#include "config.hpp"
#include "strutil.hpp"

namespace TigleASR {

static constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static constexpr const wchar_t* kRunName = L"TigleASR";

void GetExeDir(wchar_t* outDir, size_t cap) {
    GetModuleFileNameW(nullptr, outDir, static_cast<DWORD>(cap));
    wchar_t* slash = StrFindLast(outDir, L'\\');
    if (slash) *slash = L'\0';
}

void GetIniPath(wchar_t* outPath, size_t cap) {
    GetExeDir(outPath, cap);
    StrCat(outPath, cap, L"\\TigleASR.ini");
}

void LoadConfig(AppConfig& cfg) {
    wchar_t ini[MAX_PATH];
    GetIniPath(ini, MAX_PATH);

    cfg.hotkeyMods = static_cast<UINT>(GetPrivateProfileIntW(L"TigleASR", L"HotkeyMods", MOD_ALT, ini));
    cfg.hotkeyVk = static_cast<UINT>(GetPrivateProfileIntW(L"TigleASR", L"HotkeyVk", 'A', ini));
    GetPrivateProfileStringW(L"TigleASR", L"Language", L"en", cfg.language, 32, ini);
    GetPrivateProfileStringW(L"TigleASR", L"ModelFile", ModelForLanguage(cfg.language), cfg.modelFile, MAX_PATH, ini);
    cfg.holdToTalk = GetPrivateProfileIntW(L"TigleASR", L"HoldToTalk", 1, ini) != 0;
    cfg.liveMode = GetPrivateProfileIntW(L"TigleASR", L"LiveMode", 0, ini) != 0;
    cfg.mouseChord = GetPrivateProfileIntW(L"TigleASR", L"MouseChord", 1, ini) != 0;
    cfg.autoPaste = GetPrivateProfileIntW(L"TigleASR", L"AutoPaste", 1, ini) != 0;
    cfg.copyClipboard = GetPrivateProfileIntW(L"TigleASR", L"CopyClipboard", 1, ini) != 0;
    cfg.unloadOnIdle = GetPrivateProfileIntW(L"TigleASR", L"UnloadOnIdle", 0, ini) != 0;
    cfg.threads = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleASR", L"Threads", 4, ini)), 1, 16);
    cfg.beam = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleASR", L"Beam", 4, ini)), 1, 8);
    cfg.startWithWindows = IsStartupEnabled();
}

static void IntToWStr(int v, wchar_t* buf, size_t cap) {
    if (cap < 2) return;
    wsprintfW(buf, L"%d", v);
}

void SaveConfigInt(const wchar_t* key, int val) {
    wchar_t ini[MAX_PATH];
    GetIniPath(ini, MAX_PATH);
    wchar_t buf[32];
    IntToWStr(val, buf, 32);
    WritePrivateProfileStringW(L"TigleASR", key, buf, ini);
}

void SaveConfigString(const wchar_t* key, const wchar_t* val) {
    wchar_t ini[MAX_PATH];
    GetIniPath(ini, MAX_PATH);
    WritePrivateProfileStringW(L"TigleASR", key, val, ini);
}

const wchar_t* ModelForLanguage(const wchar_t* lang) {
    if (lang && StrEqI(lang, L"ur")) return L"hi-mr-ur.tzf";
    return L"en-es-it-pt.tzf";
}

void FormatHotkeyName(UINT mods, UINT vk, wchar_t* out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = L'\0';
    if (mods & MOD_CONTROL) StrCat(out, cap, L"Ctrl + ");
    if (mods & MOD_ALT)     StrCat(out, cap, L"Alt + ");
    if (mods & MOD_SHIFT)   StrCat(out, cap, L"Shift + ");
    if (mods & MOD_WIN)     StrCat(out, cap, L"Win + ");

    wchar_t keyName[64] = {};
    if (vk == VK_SPACE) {
        StrCopy(keyName, 64, L"Space");
    } else if (vk >= VK_F1 && vk <= VK_F24) {
        wsprintfW(keyName, L"F%u", vk - VK_F1 + 1);
    } else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        keyName[0] = static_cast<wchar_t>(vk);
        keyName[1] = L'\0';
    } else {
        UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        if (sc == 0 || GetKeyNameTextW(static_cast<LONG>(sc << 16), keyName, 64) == 0) {
            wsprintfW(keyName, L"0x%02X", vk);
        }
    }
    StrCat(out, cap, keyName);
}

bool IsStartupEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    LONG res = RegQueryValueExW(hKey, kRunName, nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return res == ERROR_SUCCESS && size > 0;
}

bool SetStartupEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        wchar_t quoted[MAX_PATH + 4];
        wsprintfW(quoted, L"\"%s\"", exePath);
        DWORD bytes = static_cast<DWORD>((StrLen(quoted) + 1) * sizeof(wchar_t));
        ok = RegSetValueExW(hKey, kRunName, 0, REG_SZ, reinterpret_cast<const BYTE*>(quoted), bytes) == ERROR_SUCCESS;
    } else {
        LONG res = RegDeleteValueW(hKey, kRunName);
        ok = (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    return ok;
}

} // namespace TigleASR
