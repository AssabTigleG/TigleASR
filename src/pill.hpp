#pragma once
#include <windows.h>

namespace TigleASR {

class StatusPill {
public:
    bool Create(HINSTANCE hInst);
    void Destroy();
    void Show(const wchar_t* text, const wchar_t* langTag, bool recording, bool liveMode = false);
    void UpdateText(const wchar_t* text, const wchar_t* langTag, bool recording, bool liveMode = false);
    void SetAudioLevel(int level0to100);
    void Hide();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void RenderLayered();
    void PositionTopCenter();

    HWND hwnd_ = nullptr;
    wchar_t text_[512] = {};
    wchar_t lang_[16] = L"EN";
    bool recording_ = false;
    bool liveMode_ = false;
    int targetLevel_ = 0;
    float smoothLevel_ = 0.0f;
    float phase_ = 0.0f;
};

} // namespace TigleASR
