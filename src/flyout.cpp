#include "flyout.hpp"
#include "strutil.hpp"
#include <dwmapi.h>

namespace TigleASR {

static constexpr const wchar_t* kFlyoutClass = L"TigleASR_FlyoutWnd";
static constexpr int kFlyoutW = 356;
static constexpr int kFlyoutH = 330;

static void DrawRoundRect(HDC hdc, RECT rc, int r, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, r, r);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
}

bool FlyoutPanel::Create(HINSTANCE hInst, HWND parentHwnd, const AppConfig* cfg) {
    parent_ = parentHwnd;
    cfg_ = cfg;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kFlyoutClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kFlyoutClass, L"TigleASR",
        WS_POPUP,
        0, 0, kFlyoutW, kFlyoutH,
        nullptr, nullptr, hInst, this);
    if (!hwnd_) return false;

    DWORD pref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33, &pref, sizeof(pref));

    titleFont_ = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    bodyFont_  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    smallFont_ = CreateFontW(-11, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    // Precompute layout rects
    rcDictate_   = {16, 54, 212, 92};
    rcFileTxt_   = {220, 54, 280, 92};
    rcFileSrt_   = {286, 54, 340, 92};

    rcLangEn_    = {110, 110, 222, 142};
    rcLangUr_    = {230, 110, 340, 142};

    rcHotkeyBtn_ = {256, 158, 340, 190};

    rcHoldMode_  = {16, 208, 92, 238};
    rcAutoPaste_ = {98, 208, 174, 238};
    rcCopyClip_  = {180, 208, 256, 238};
    rcUnloadIdle_= {262, 208, 340, 238};

    rcLastBox_   = {16, 254, 340, 314};
    return true;
}

void FlyoutPanel::Destroy() {
    if (hwnd_) { DestroyWindow(hwnd_); hwnd_ = nullptr; }
    if (titleFont_) { DeleteObject(titleFont_); titleFont_ = nullptr; }
    if (bodyFont_)  { DeleteObject(bodyFont_);  bodyFont_ = nullptr; }
    if (smallFont_) { DeleteObject(smallFont_); smallFont_ = nullptr; }
}

void FlyoutPanel::PositionAboveTray() {
    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.right - kFlyoutW - 12;
    int y = wa.bottom - kFlyoutH - 12;
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, kFlyoutW, kFlyoutH, SWP_SHOWWINDOW);
}

void FlyoutPanel::Show() {
    if (!hwnd_) return;
    capturingHotkey_ = false;
    PositionAboveTray();
    SetForegroundWindow(hwnd_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void FlyoutPanel::Hide() {
    capturingHotkey_ = false;
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

bool FlyoutPanel::IsVisible() const {
    return hwnd_ && IsWindowVisible(hwnd_);
}

void FlyoutPanel::Toggle() {
    if (IsVisible()) Hide();
    else Show();
}

void FlyoutPanel::Refresh() {
    if (hwnd_ && IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
}

void FlyoutPanel::SetRecording(bool rec) {
    recording_ = rec;
    StrCopy(status_, 64, rec ? L"Listening" : L"Ready");
    Refresh();
}

void FlyoutPanel::SetStatusText(const wchar_t* status) {
    StrCopy(status_, 64, status ? status : L"Ready");
    Refresh();
}

void FlyoutPanel::SetLastTranscript(const wchar_t* text) {
    StrCopy(lastText_, 512, text ? text : L"");
    Refresh();
}

void FlyoutPanel::BeginHotkeyCapture() {
    if (!IsVisible()) Show();
    capturingHotkey_ = true;
    Refresh();
}

void FlyoutPanel::HandleMouseMove(int x, int y) {
    POINT pt = {x, y};
    int next = 0;
    if      (PtInRect(&rcDictate_, pt))    next = FLYOUT_TOGGLE_MIC;
    else if (PtInRect(&rcFileTxt_, pt))    next = FLYOUT_FILE_TXT;
    else if (PtInRect(&rcFileSrt_, pt))    next = FLYOUT_FILE_SRT;
    else if (PtInRect(&rcLangEn_, pt))     next = FLYOUT_LANG_EN;
    else if (PtInRect(&rcLangUr_, pt))     next = FLYOUT_LANG_UR;
    else if (PtInRect(&rcHotkeyBtn_, pt))  next = 9001;
    else if (PtInRect(&rcHoldMode_, pt))   next = FLYOUT_HOLD_MODE;
    else if (PtInRect(&rcAutoPaste_, pt))  next = FLYOUT_AUTO_PASTE;
    else if (PtInRect(&rcCopyClip_, pt))   next = FLYOUT_COPY_CLIP;
    else if (PtInRect(&rcUnloadIdle_, pt)) next = FLYOUT_UNLOAD_IDLE;
    else if (PtInRect(&rcLastBox_, pt))    next = FLYOUT_COPY_LAST;

    if (next != hoverId_) {
        hoverId_ = next;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void FlyoutPanel::HandleClick(int x, int y) {
    POINT pt = {x, y};
    if (capturingHotkey_) {
        capturingHotkey_ = false;
        Refresh();
        return;
    }

    if (PtInRect(&rcHotkeyBtn_, pt)) {
        capturingHotkey_ = true;
        Refresh();
        return;
    }

    UINT cmd = 0;
    if (PtInRect(&rcDictate_, pt)) {
        if (cfg_ && cfg_->holdToTalk && !recording_) {
            holdingButton_ = true;
            SetCapture(hwnd_);
            if (parent_) PostMessageW(parent_, WM_COMMAND, MAKEWPARAM(FLYOUT_START_MIC, 0), 0);
            return;
        }
        cmd = FLYOUT_TOGGLE_MIC;
    }
    else if (PtInRect(&rcFileTxt_, pt))    cmd = FLYOUT_FILE_TXT;
    else if (PtInRect(&rcFileSrt_, pt))    cmd = FLYOUT_FILE_SRT;
    else if (PtInRect(&rcLangEn_, pt))     cmd = FLYOUT_LANG_EN;
    else if (PtInRect(&rcLangUr_, pt))     cmd = FLYOUT_LANG_UR;
    else if (PtInRect(&rcHoldMode_, pt))   cmd = FLYOUT_HOLD_MODE;
    else if (PtInRect(&rcAutoPaste_, pt))  cmd = FLYOUT_AUTO_PASTE;
    else if (PtInRect(&rcCopyClip_, pt))   cmd = FLYOUT_COPY_CLIP;
    else if (PtInRect(&rcUnloadIdle_, pt)) cmd = FLYOUT_UNLOAD_IDLE;
    else if (PtInRect(&rcLastBox_, pt))    cmd = FLYOUT_COPY_LAST;

    if (cmd && parent_) {
        PostMessageW(parent_, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
    }
}

LRESULT CALLBACK FlyoutPanel::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    FlyoutPanel* self = reinterpret_cast<FlyoutPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<FlyoutPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_ERASEBKGND:
            return 1;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && !self->capturingHotkey_) {
                self->Hide();
            }
            return 0;

        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            self->HandleMouseMove(static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
            return 0;
        }

        case WM_MOUSELEAVE:
            self->hoverId_ = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_LBUTTONDOWN:
            self->HandleClick(static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)));
            return 0;

        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (self->holdingButton_) {
                self->holdingButton_ = false;
                if (msg == WM_LBUTTONUP) ReleaseCapture();
                if (self->parent_) PostMessageW(self->parent_, WM_COMMAND, MAKEWPARAM(FLYOUT_STOP_MIC, 0), 0);
            }
            return 0;

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (self->capturingHotkey_) {
                UINT vk = static_cast<UINT>(wp);
                if (vk == VK_ESCAPE) {
                    self->capturingHotkey_ = false;
                    self->Refresh();
                    return 0;
                }
                if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
                    vk == VK_SHIFT   || vk == VK_LSHIFT   || vk == VK_RSHIFT   ||
                    vk == VK_MENU    || vk == VK_LMENU    || vk == VK_RMENU    ||
                    vk == VK_LWIN    || vk == VK_RWIN) {
                    return 0;
                }
                UINT mods = 0;
                if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
                if (GetKeyState(VK_MENU)    & 0x8000) mods |= MOD_ALT;
                if (GetKeyState(VK_SHIFT)   & 0x8000) mods |= MOD_SHIFT;

                self->capturingHotkey_ = false;
                self->Refresh();
                if (self->parent_) {
                    PostMessageW(self->parent_, WM_APP + 2, static_cast<WPARAM>(mods), static_cast<LPARAM>(vk));
                }
                return 0;
            }
            if (wp == VK_ESCAPE) {
                self->Hide();
                return 0;
            }
            break;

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

void FlyoutPanel::Paint(HDC hdc) {
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, kFlyoutW, kFlyoutH);
    HGDIOBJ oldBmp = SelectObject(mem, bmp);

    const COLORREF cBg      = RGB(20, 20, 24);
    const COLORREF cCard    = RGB(32, 32, 38);
    const COLORREF cHover   = RGB(44, 44, 52);
    const COLORREF cBorder  = RGB(54, 54, 64);
    const COLORREF cAccent  = RGB(245, 158, 11);
    const COLORREF cRec     = RGB(220, 68, 55);
    const COLORREF cText    = RGB(244, 244, 245);
    const COLORREF cMuted   = RGB(161, 161, 170);

    RECT full = {0, 0, kFlyoutW, kFlyoutH};
    DrawRoundRect(mem, full, 0, cBg, cBorder);

    SetBkMode(mem, TRANSPARENT);

    // Header
    HBRUSH dotBr = CreateSolidBrush(recording_ ? cRec : cAccent);
    HPEN dotPen = CreatePen(PS_SOLID, 1, recording_ ? cRec : cAccent);
    HGDIOBJ oldBr = SelectObject(mem, dotBr);
    HGDIOBJ oldPen = SelectObject(mem, dotPen);
    Ellipse(mem, 16, 18, 28, 30);
    SelectObject(mem, oldBr);
    SelectObject(mem, oldPen);
    DeleteObject(dotBr);
    DeleteObject(dotPen);

    HGDIOBJ oldFont = SelectObject(mem, titleFont_);
    SetTextColor(mem, cText);
    RECT hdrRc = {36, 13, 210, 36};
    DrawTextW(mem, L"TigleASR", -1, &hdrRc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    // Status pill
    RECT stRc = {230, 14, 340, 34};
    DrawRoundRect(mem, stRc, 10, cCard, recording_ ? cRec : cBorder);
    SelectObject(mem, smallFont_);
    SetTextColor(mem, recording_ ? RGB(254, 202, 202) : cMuted);
    DrawTextW(mem, status_, -1, &stRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Primary Dictate Button
    COLORREF dicFill = recording_ ? cRec : cAccent;
    if (hoverId_ == FLYOUT_TOGGLE_MIC) {
        dicFill = recording_ ? RGB(239, 83, 68) : RGB(251, 176, 40);
    }
    DrawRoundRect(mem, rcDictate_, 8, dicFill, dicFill);
    SelectObject(mem, bodyFont_);
    SetTextColor(mem, recording_ ? cText : RGB(18, 18, 20));
    const wchar_t* dicLbl = recording_
        ? ((cfg_ && cfg_->holdToTalk) ? L"Release to Paste" : L"Stop Dictation")
        : ((cfg_ && cfg_->holdToTalk) ? L"Hold to Dictate" : L"Start Dictation");
    DrawTextW(mem, dicLbl, -1, &rcDictate_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // File TXT / SRT Buttons
    DrawRoundRect(mem, rcFileTxt_, 8, hoverId_ == FLYOUT_FILE_TXT ? cHover : cCard, cBorder);
    SetTextColor(mem, cText);
    DrawTextW(mem, L".TXT", -1, &rcFileTxt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    DrawRoundRect(mem, rcFileSrt_, 8, hoverId_ == FLYOUT_FILE_SRT ? cHover : cCard, cBorder);
    DrawTextW(mem, L".SRT", -1, &rcFileSrt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Language Row
    SetTextColor(mem, cMuted);
    RECT lblLang = {16, 110, 106, 142};
    DrawTextW(mem, L"Language", -1, &lblLang, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    bool isEn = !cfg_ || StrEqI(cfg_->language, L"en");
    bool isUr = cfg_ && StrEqI(cfg_->language, L"ur");

    DrawRoundRect(mem, rcLangEn_, 8, isEn ? cAccent : (hoverId_ == FLYOUT_LANG_EN ? cHover : cCard), isEn ? cAccent : cBorder);
    SetTextColor(mem, isEn ? RGB(18, 18, 20) : cText);
    DrawTextW(mem, L"English", -1, &rcLangEn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    DrawRoundRect(mem, rcLangUr_, 8, isUr ? cAccent : (hoverId_ == FLYOUT_LANG_UR ? cHover : cCard), isUr ? cAccent : cBorder);
    SetTextColor(mem, isUr ? RGB(18, 18, 20) : cText);
    DrawTextW(mem, L"Urdu", -1, &rcLangUr_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Hotkey Row
    RECT lblHk = {16, 158, 90, 190};
    SetTextColor(mem, cMuted);
    DrawTextW(mem, L"Hotkey", -1, &lblHk, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT hkBox = {92, 158, 248, 190};
    DrawRoundRect(mem, hkBox, 8, cCard, capturingHotkey_ ? cAccent : cBorder);
    wchar_t hkText[64] = {};
    if (capturingHotkey_) {
        StrCopy(hkText, 64, L"Press keys...");
        SetTextColor(mem, cAccent);
    } else if (cfg_) {
        FormatHotkeyName(cfg_->hotkeyMods, cfg_->hotkeyVk, hkText, 64);
        SetTextColor(mem, cText);
    }
    DrawTextW(mem, hkText, -1, &hkBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    DrawRoundRect(mem, rcHotkeyBtn_, 8, hoverId_ == 9001 ? cHover : cCard, cBorder);
    SetTextColor(mem, cText);
    DrawTextW(mem, capturingHotkey_ ? L"Cancel" : L"Redefine", -1, &rcHotkeyBtn_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Option Pills
    auto drawOpt = [&](RECT rc, int id, const wchar_t* label, bool on) {
        COLORREF fill = on ? RGB(45, 36, 20) : (hoverId_ == id ? cHover : cCard);
        COLORREF brd  = on ? cAccent : cBorder;
        DrawRoundRect(mem, rc, 8, fill, brd);
        SelectObject(mem, smallFont_);
        SetTextColor(mem, on ? cAccent : cMuted);
        DrawTextW(mem, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    drawOpt(rcHoldMode_,   FLYOUT_HOLD_MODE,   L"Hold-Talk",   cfg_ && cfg_->holdToTalk);
    drawOpt(rcAutoPaste_,  FLYOUT_AUTO_PASTE,  L"Auto-Paste",  cfg_ && cfg_->autoPaste);
    drawOpt(rcCopyClip_,   FLYOUT_COPY_CLIP,   L"Clipboard",   cfg_ && cfg_->copyClipboard);
    drawOpt(rcUnloadIdle_, FLYOUT_UNLOAD_IDLE, L"Unload",      cfg_ && cfg_->unloadOnIdle);

    // Last Transcript Preview Card
    DrawRoundRect(mem, rcLastBox_, 8, hoverId_ == FLYOUT_COPY_LAST ? cHover : cCard, cBorder);
    RECT txtIn = {rcLastBox_.left + 10, rcLastBox_.top + 8, rcLastBox_.right - 10, rcLastBox_.bottom - 8};
    SelectObject(mem, bodyFont_);
    SetTextColor(mem, lastText_[0] ? cText : cMuted);
    DrawTextW(mem, lastText_[0] ? lastText_ : L"Last transcript appears here (click to copy)",
              -1, &txtIn, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);

    SelectObject(mem, oldFont);
    BitBlt(hdc, 0, 0, kFlyoutW, kFlyoutH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace TigleASR
