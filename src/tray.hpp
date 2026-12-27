#pragma once
#include <windows.h>
#include "config.hpp"

namespace TigleASR {

static constexpr UINT WM_TRAYICON = WM_APP + 1;
static constexpr UINT WM_HOTKEY_REDEFINED = WM_APP + 2;
static constexpr UINT WM_MOUSE_CHORD_START = WM_APP + 3;
static constexpr UINT WM_MOUSE_CHORD_STOP  = WM_APP + 4;
static constexpr UINT WM_MOUSE_REPLAY      = WM_APP + 5;

enum TrayCmd : UINT {
    ID_TRAY_OPEN_PANEL     = 1000,
    ID_TRAY_TOGGLE_MIC     = 1001,
    ID_TRAY_TRANSCRIBE_TXT = 1002,
    ID_TRAY_TRANSCRIBE_SRT = 1003,
    ID_TRAY_LANG_EN        = 1004,
    ID_TRAY_LANG_UR        = 1005,
    ID_TRAY_REDEFINE_HK    = 1006,
    ID_TRAY_HOLD_TO_TALK   = 1007,
    ID_TRAY_MOUSE_CHORD    = 1008,
    ID_TRAY_AUTO_PASTE     = 1009,
    ID_TRAY_COPY_CLIP      = 1010,
    ID_TRAY_UNLOAD_IDLE    = 1011,
    ID_TRAY_STARTUP        = 1012,
    ID_TRAY_OPEN_MODELS    = 1013,
    ID_TRAY_EXIT           = 1014,
    ID_TRAY_LIVE_MODE      = 1015,
};

void AddTrayIcon(HWND hwnd, HICON hIcon, const AppConfig& cfg);
void RemoveTrayIcon(HWND hwnd);
void UpdateTrayTooltip(HWND hwnd, const wchar_t* tip);
void ShowTrayBalloon(HWND hwnd, const wchar_t* title, const wchar_t* msg, DWORD flags = NIIF_INFO);
void ShowTrayMenu(HWND hwnd, const AppConfig& cfg, bool isRecording);

} // namespace TigleASR
