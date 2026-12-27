#include "pill.hpp"
#include "strutil.hpp"
#include <dwmapi.h>

namespace TigleASR {

static constexpr const wchar_t* kPillClass = L"TigleASR_PillWnd";
static constexpr int kPillW = 360;
static constexpr int kPillH = 68;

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

    // Rounded corners on Windows 11
    DWORD pref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &pref, sizeof(pref));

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

void StatusPill::Hide() {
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

    RECT rc = {0, 0, kPillW, kPillH};
    HBRUSH bg = CreateSolidBrush(RGB(22, 22, 26));
    FillRect(mem, &rc, bg);
    DeleteObject(bg);

    HPEN border = CreatePen(PS_SOLID, 1, RGB(52, 52, 60));
    HGDIOBJ oldPen = SelectObject(mem, border);
    HGDIOBJ oldBr = SelectObject(mem, GetStockObject(NULL_BRUSH));
    Rectangle(mem, 0, 0, kPillW, kPillH);
    SelectObject(mem, oldBr);
    SelectObject(mem, oldPen);
    DeleteObject(border);

    // Status dot (amber when recording, emerald when processing)
    COLORREF dotCol = recording_ ? RGB(245, 158, 11) : RGB(52, 211, 153);
    HBRUSH dotBr = CreateSolidBrush(dotCol);
    HPEN dotPen = CreatePen(PS_SOLID, 1, dotCol);
    oldBr = SelectObject(mem, dotBr);
    oldPen = SelectObject(mem, dotPen);
    Ellipse(mem, 14, 15, 24, 25);
    SelectObject(mem, oldBr);
    SelectObject(mem, oldPen);
    DeleteObject(dotBr);
    DeleteObject(dotPen);

    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(244, 244, 245));
    HGDIOBJ oldFont = SelectObject(mem, titleFont_);
    RECT trc = {32, 11, kPillW - 14, 30};
    DrawTextW(mem, title_, -1, &trc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SetTextColor(mem, RGB(180, 180, 190));
    SelectObject(mem, textFont_);
    RECT brc = {14, 33, kPillW - 14, kPillH - 10};
    DrawTextW(mem, text_[0] ? text_ : L"Speak now...", -1, &brc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(mem, oldFont);
    BitBlt(hdc, 0, 0, kPillW, kPillH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace TigleASR
