#pragma once
#include <windows.h>

namespace TigleASR {

class StatusPill {
public:
    bool Create(HINSTANCE hInst);
    void Destroy();
    void Show(const wchar_t* title, const wchar_t* text, bool recording);
    void UpdateText(const wchar_t* title, const wchar_t* text, bool recording);
    void SetAudioLevel(int level0to100);
    void Hide();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void Paint(HDC hdc);
    void PositionNearBottomRight();

    HWND hwnd_ = nullptr;
    HFONT titleFont_ = nullptr;
    HFONT textFont_ = nullptr;
    wchar_t title_[64] = {};
    wchar_t text_[512] = {};
    bool recording_ = false;
    int level_ = 0;
};

} // namespace TigleASR
