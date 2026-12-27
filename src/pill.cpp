#include "pill.hpp"
#include "ui_theme.hpp"
#include "strutil.hpp"
#include <dwmapi.h>

namespace TigleASR {

static constexpr const wchar_t* kPillClass = L"TigleASR_PillWnd";
static constexpr int kPillW = 384;
static constexpr int kPillH = 74;

bool StatusPill::Create(HINSTANCE hInst) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kPillClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kPillClass, L"TigleASR Status",
        WS_POPUP,
        0, 0, kPillW, kPillH,
        nullptr, nullptr, hInst, this);
    if (!hwnd_) return false;

    DWORD pref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33, &pref, sizeof(pref));

    titleFont_ = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    textFont_ = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    return true;
}

void StatusPill::Destroy() {
    if (hwnd_) { DestroyWindow(hwnd_); hwnd_ = nullptr; }
    if (titleFont_) { DeleteObject(titleFont_); titleFont_ = nullptr; }
    if (textFont_) { DeleteObject(textFont_); textFont_ = nullptr; }
}

void StatusPill::PositionNearBottomRight() {
    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.right - kPillW - 16;
    int y = wa.bottom - kPillH - 16;
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, kPillW, kPillH, SWP_NOACTIVATE);
}

void StatusPill::Show(const wchar_t* title, const wchar_t* text, bool recording) {
    if (!hwnd_) return;
    StrCopy(title_, 64, title ? title : L"");
    StrCopy(text_, 512, text ? text : L"");
    recording_ = recording;
    if (!recording) level_ = 0;
    PositionNearBottomRight();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void StatusPill::UpdateText(const wchar_t* title, const wchar_t* text, bool recording) {
    if (!hwnd_) return;
    StrCopy(title_, 64, title ? title : L"");
    StrCopy(text_, 512, text ? text : L"");
    recording_ = recording;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void StatusPill::SetAudioLevel(int level0to100) {
    int clamped = ClampInt(level0to100, 0, 100);
    // Smooth rise/decay
    level_ = (clamped > level_) ? ((level_ + clamped * 2) / 3) : ((level_ * 2 + clamped) / 3);
    if (hwnd_ && IsWindowVisible(hwnd_)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void StatusPill::Hide() {
    level_ = 0;
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

LRESULT CALLBACK StatusPill::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    StatusPill* self = reinterpret_cast<StatusPill*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<StatusPill*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            self->Paint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void StatusPill::Paint(HDC hdc) {
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, kPillW, kPillH);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        RECT full = {0, 0, kPillW, kPillH};
        UI::DrawRoundRect(g, full, 0.0f, UI::Colors::Surface0(), UI::Colors::Outline(), 1.0f);

        // Tonal circular mic badge
        Gdiplus::Color badgeBg = recording_ ? UI::Colors::PrimaryTonal() : UI::Colors::Surface2();
        Gdiplus::Color badgeFg = recording_ ? UI::Colors::Primary() : UI::Colors::TextSecondary();
        UI::FillCircle(g, 24.0f, 23.0f, 12.0f, badgeBg);
        UI::DrawMicIcon(g, 24.0f, 23.0f, badgeFg);

        // 5-bar live audio level meter on the right
        if (recording_) {
            static constexpr int kWeights[5] = {45, 80, 100, 75, 40};
            for (int i = 0; i < 5; ++i) {
                int h = 4 + (level_ * kWeights[i] * 14) / 10000;
                if (h > 18) h = 18;
                int x = kPillW - 44 + i * 6;
                int y = 23 - h / 2;
                RECT barRc = {x, y, x + 3, y + h};
                Gdiplus::Color barCol = (level_ > 10) ? UI::Colors::Primary() : UI::Colors::Outline();
                UI::FillRoundRect(g, barRc, 1.5f, barCol);
            }
        }
    }

    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(243, 244, 246));
    HGDIOBJ oldFont = SelectObject(mem, titleFont_);
    RECT trc = {44, 13, kPillW - 52, 33};
    DrawTextW(mem, title_, -1, &trc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SetTextColor(mem, RGB(156, 163, 175));
    SelectObject(mem, textFont_);
    RECT brc = {16, 41, kPillW - 16, kPillH - 12};
    DrawTextW(mem, text_[0] ? text_ : L"Speak now...", -1, &brc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(mem, oldFont);
    BitBlt(hdc, 0, 0, kPillW, kPillH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace TigleASR
