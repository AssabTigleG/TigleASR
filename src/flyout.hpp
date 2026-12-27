#pragma once
#include <windows.h>
#include "config.hpp"

namespace TigleASR {

enum FlyoutAction : UINT {
    FLYOUT_TOGGLE_MIC = 2001,
    FLYOUT_FILE_TXT   = 2002,
    FLYOUT_FILE_SRT   = 2003,
    FLYOUT_LANG_EN    = 2004,
    FLYOUT_LANG_UR    = 2005,
    FLYOUT_AUTO_PASTE = 2006,
    FLYOUT_COPY_CLIP  = 2007,
    FLYOUT_UNLOAD_IDLE= 2008,
    FLYOUT_COPY_LAST  = 2009,
    FLYOUT_HOTKEY_CHANGED = 2010, // WPARAM = mods, LPARAM = vk
    FLYOUT_START_MIC  = 2011,
    FLYOUT_STOP_MIC   = 2012,
    FLYOUT_HOLD_MODE  = 2013,
    FLYOUT_MOUSE_CHORD= 2014,
    FLYOUT_MODE_HOLD  = 2015,
    FLYOUT_MODE_TOGGLE= 2016,
    FLYOUT_MODE_LIVE  = 2017,
};

class FlyoutPanel {
public:
    bool Create(HINSTANCE hInst, HWND parentHwnd, const AppConfig* cfg);
    void Destroy();
    void Toggle();
    void Show();
    void Hide();
    bool IsVisible() const;
    void Refresh();
    void SetRecording(bool rec);
    void SetStatusText(const wchar_t* status);
    void SetLastTranscript(const wchar_t* text);
    void BeginHotkeyCapture();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void Paint(HDC hdc);
    void HandleClick(int x, int y);
    void HandleMouseMove(int x, int y);
    void PositionAboveTray();

    HWND hwnd_ = nullptr;
    HWND parent_ = nullptr;
    const AppConfig* cfg_ = nullptr;

    HFONT titleFont_ = nullptr;
    HFONT bodyFont_ = nullptr;
    HFONT smallFont_ = nullptr;

    bool recording_ = false;
    bool capturingHotkey_ = false;
    bool holdingButton_ = false;
    int hoverId_ = 0;

    wchar_t status_[64] = L"Ready";
    wchar_t lastText_[512] = L"";

    // Hit-test rectangles
    RECT rcDictate_ = {};
    RECT rcFileTxt_ = {};
    RECT rcFileSrt_ = {};
    RECT rcLangEn_ = {};
    RECT rcLangUr_ = {};
    RECT rcHotkeyBtn_ = {};
    RECT rcMouseChord_ = {};
    RECT rcModeHold_ = {};
    RECT rcModeToggle_ = {};
    RECT rcModeLive_ = {};
    RECT rcAutoPaste_ = {};
    RECT rcLastBox_ = {};
};

} // namespace TigleASR
