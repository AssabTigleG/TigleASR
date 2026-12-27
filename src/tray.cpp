#include "tray.hpp"
#include "strutil.hpp"
#include <shellapi.h>

namespace TigleASR {

static constexpr UINT kTrayId = 1;

void AddTrayIcon(HWND hwnd, HICON hIcon, const AppConfig& cfg) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayId;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = hIcon;
    wchar_t hk[64];
    FormatHotkeyName(cfg.hotkeyMods, cfg.hotkeyVk, hk, 64);
    wsprintfW(nid.szTip, L"TigleASR (%s)", hk);
    Shell_NotifyIconW(NIM_ADD, &nid);
}

void RemoveTrayIcon(HWND hwnd) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

void UpdateTrayTooltip(HWND hwnd, const wchar_t* tip) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayId;
    nid.uFlags = NIF_TIP;
    StrCopy(nid.szTip, 128, tip);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void ShowTrayBalloon(HWND hwnd, const wchar_t* title, const wchar_t* msg, DWORD flags) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kTrayId;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = flags;
    StrCopy(nid.szInfoTitle, 64, title);
    StrCopy(nid.szInfo, 256, msg);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void ShowTrayMenu(HWND hwnd, const AppConfig& cfg, bool isRecording) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    wchar_t hk[64], dicLabel[96];
    FormatHotkeyName(cfg.hotkeyMods, cfg.hotkeyVk, hk, 64);
    wsprintfW(dicLabel, L"%s (%s)", isRecording ? L"Stop Dictation" : L"Start Dictation", hk);

    AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN_PANEL, L"Open Control Panel");
    AppendMenuW(menu, MF_STRING, ID_TRAY_TOGGLE_MIC, dicLabel);
    AppendMenuW(menu, MF_STRING, ID_TRAY_TRANSCRIBE_TXT, L"Transcribe Audio File (.txt)...");
    AppendMenuW(menu, MF_STRING, ID_TRAY_TRANSCRIBE_SRT, L"Transcribe Audio to Subtitles (.srt)...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU langMenu = CreatePopupMenu();
    AppendMenuW(langMenu, MF_STRING | (StrEqI(cfg.language, L"en") ? MF_CHECKED : 0), ID_TRAY_LANG_EN, L"English (en)");
    AppendMenuW(langMenu, MF_STRING | (StrEqI(cfg.language, L"ur") ? MF_CHECKED : 0), ID_TRAY_LANG_UR, L"Urdu (ur)");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(langMenu), L"Language");

    AppendMenuW(menu, MF_STRING, ID_TRAY_REDEFINE_HK, L"Redefine Hotkey...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (cfg.holdToTalk && !cfg.liveMode ? MF_CHECKED : 0), ID_TRAY_HOLD_TO_TALK, L"Hold-to-Talk Mode (Release to Paste)");
    AppendMenuW(menu, MF_STRING | (cfg.liveMode ? MF_CHECKED : 0), ID_TRAY_LIVE_MODE, L"Live Mode (Continuous Typing)");
    AppendMenuW(menu, MF_STRING | (cfg.mouseChord ? MF_CHECKED : 0), ID_TRAY_MOUSE_CHORD, L"Mouse Back + Forward Hold-to-Talk");
    AppendMenuW(menu, MF_STRING | (cfg.autoPaste ? MF_CHECKED : 0), ID_TRAY_AUTO_PASTE, L"Auto-Paste After Dictation");
    AppendMenuW(menu, MF_STRING | (cfg.copyClipboard ? MF_CHECKED : 0), ID_TRAY_COPY_CLIP, L"Copy to Clipboard");
    AppendMenuW(menu, MF_STRING | (cfg.unloadOnIdle ? MF_CHECKED : 0), ID_TRAY_UNLOAD_IDLE, L"Unload Model When Idle");
    AppendMenuW(menu, MF_STRING | (cfg.startWithWindows ? MF_CHECKED : 0), ID_TRAY_STARTUP, L"Start with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN_MODELS, L"Open Models Folder");
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit TigleASR");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

} // namespace TigleASR
