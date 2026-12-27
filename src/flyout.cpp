#include "flyout.hpp"
#include "ui_theme.hpp"
#include "strutil.hpp"
#include <dwmapi.h>

namespace TigleASR {

static constexpr const wchar_t* kFlyoutClass = L"TigleASR_FlyoutWnd";
static constexpr int kFlyoutW = 376;
static constexpr int kFlyoutH = 382;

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
    bodyFont_  = CreateFontW(-13, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    smallFont_ = CreateFontW(-11, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    // Layout geometry (20px outer padding, Material 3 spacing)
    rcDictate_   = {20, 58, 228, 98};
    rcFileTxt_   = {236, 58, 292, 98};
    rcFileSrt_   = {300, 58, 356, 98};

    // Segmented language control inside settings card (y=110..216)
    rcLangEn_    = {146, 124, 243, 152};
    rcLangUr_    = {245, 124, 342, 152};

    // Hotkey row inside settings card
    rcHotkeyBtn_ = {264, 174, 344, 204};

    // Behavior filter chips
    rcHoldMode_  = {20, 228, 99, 258};
    rcAutoPaste_ = {105, 228, 191, 258};
    rcCopyClip_  = {197, 228, 279, 258};
    rcUnloadIdle_= {285, 228, 356, 258};

    // Last transcript card
    rcLastBox_   = {20, 272, 356, 364};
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
            if (LOWORD(wp) == WA_INACTIVE && !self->capturingHotkey_ && !self->holdingButton_) {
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

    bool isEn = !cfg_ || StrEqI(cfg_->language, L"en");
    bool isUr = cfg_ && StrEqI(cfg_->language, L"ur");

    // 1. Anti-aliased Material 3 shapes & tonal surfaces via GDI+
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        // Window base
        RECT full = {0, 0, kFlyoutW, kFlyoutH};
        UI::DrawRoundRect(g, full, 0.0f, UI::Colors::Surface0(), UI::Colors::Outline(), 1.0f);

        // Header mic badge
        UI::FillCircle(g, 32.0f, 30.0f, 12.0f, recording_ ? UI::Colors::DangerTonal() : UI::Colors::PrimaryTonal());
        UI::DrawMicIcon(g, 32.0f, 30.0f, recording_ ? UI::Colors::Danger() : UI::Colors::Primary());

        // Status pill
        RECT stRc = {254, 19, 356, 41};
        UI::FillRoundRect(g, stRc, 11.0f, recording_ ? UI::Colors::DangerTonal() : UI::Colors::Surface1());

        // Primary Dictate CTA
        Gdiplus::Color dicFill = recording_
            ? ((hoverId_ == FLYOUT_TOGGLE_MIC) ? UI::Colors::DangerHover() : UI::Colors::Danger())
            : ((hoverId_ == FLYOUT_TOGGLE_MIC) ? UI::Colors::PrimaryHover() : UI::Colors::Primary());
        UI::FillRoundRect(g, rcDictate_, 10.0f, dicFill);

        // Secondary file action pills
        UI::FillRoundRect(g, rcFileTxt_, 10.0f, (hoverId_ == FLYOUT_FILE_TXT) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());
        UI::FillRoundRect(g, rcFileSrt_, 10.0f, (hoverId_ == FLYOUT_FILE_SRT) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());

        // Elevated Settings Card (Language + Hotkey)
        RECT settingsCard = {20, 110, 356, 216};
        UI::FillRoundRect(g, settingsCard, 12.0f, UI::Colors::Surface1());

        // Subtle divider inside settings card
        Gdiplus::Pen divPen(UI::Colors::Surface2(), 1.0f);
        g.DrawLine(&divPen, 34.0f, 163.0f, 342.0f, 163.0f);

        // Segmented track for Language
        RECT segTrack = {142, 120, 346, 156};
        UI::FillRoundRect(g, segTrack, 10.0f, UI::Colors::Surface0());
        if (isEn) {
            UI::FillRoundRect(g, rcLangEn_, 8.0f, UI::Colors::Primary());
        } else if (hoverId_ == FLYOUT_LANG_EN) {
            UI::FillRoundRect(g, rcLangEn_, 8.0f, UI::Colors::Surface2());
        }
        if (isUr) {
            UI::FillRoundRect(g, rcLangUr_, 8.0f, UI::Colors::Primary());
        } else if (hoverId_ == FLYOUT_LANG_UR) {
            UI::FillRoundRect(g, rcLangUr_, 8.0f, UI::Colors::Surface2());
        }

        // Hotkey keycap + Redefine button
        RECT hkBox = {142, 174, 256, 204};
        UI::DrawRoundRect(g, hkBox, 8.0f, UI::Colors::Surface0(),
                          capturingHotkey_ ? UI::Colors::Primary() : UI::Colors::Outline(), 1.0f);
        UI::FillRoundRect(g, rcHotkeyBtn_, 8.0f, (hoverId_ == 9001) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());

        // Behavior filter chips
        auto drawChipBg = [&](RECT rc, int id, bool on) {
            if (on) {
                UI::DrawRoundRect(g, rc, 9.0f, UI::Colors::PrimaryTonal(), UI::Colors::Primary(), 1.0f);
            } else {
                UI::FillRoundRect(g, rc, 9.0f, (hoverId_ == id) ? UI::Colors::SurfaceHover() : UI::Colors::Surface1());
            }
        };
        drawChipBg(rcHoldMode_,   FLYOUT_HOLD_MODE,   cfg_ && cfg_->holdToTalk);
        drawChipBg(rcAutoPaste_,  FLYOUT_AUTO_PASTE,  cfg_ && cfg_->autoPaste);
        drawChipBg(rcCopyClip_,   FLYOUT_COPY_CLIP,   cfg_ && cfg_->copyClipboard);
        drawChipBg(rcUnloadIdle_, FLYOUT_UNLOAD_IDLE, cfg_ && cfg_->unloadOnIdle);

        // Last Transcript Card
        UI::DrawRoundRect(g, rcLastBox_, 12.0f,
                          (hoverId_ == FLYOUT_COPY_LAST) ? UI::Colors::Surface2() : UI::Colors::Surface1(),
                          UI::Colors::Outline(), 1.0f);
    }

    // 2. Crisp ClearType Text via GDI
    SetBkMode(mem, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(mem, titleFont_);
    SetTextColor(mem, RGB(243, 244, 246));
    RECT hdrRc = {52, 18, 240, 42};
    DrawTextW(mem, L"TigleASR", -1, &hdrRc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    // Status pill text
    SelectObject(mem, smallFont_);
    RECT stRc = {254, 19, 356, 41};
    SetTextColor(mem, recording_ ? RGB(252, 165, 165) : RGB(156, 163, 175));
    DrawTextW(mem, status_, -1, &stRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Primary CTA + File buttons
    SelectObject(mem, bodyFont_);
    SetTextColor(mem, recording_ ? RGB(255, 255, 255) : RGB(20, 18, 14));
    const wchar_t* dicLbl = recording_
        ? ((cfg_ && cfg_->holdToTalk) ? L"Release to Paste" : L"Stop Dictation")
        : ((cfg_ && cfg_->holdToTalk) ? L"Hold to Dictate" : L"Start Dictation");
    DrawTextW(mem, dicLbl, -1, &rcDictate_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(243, 244, 246));
    DrawTextW(mem, L".TXT", -1, &rcFileTxt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(mem, L".SRT", -1, &rcFileSrt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Settings Card Labels
    SetTextColor(mem, RGB(156, 163, 175));
    RECT lblLang = {34, 120, 134, 156};
    DrawTextW(mem, L"Language", -1, &lblLang, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, isEn ? RGB(20, 18, 14) : RGB(243, 244, 246));
    DrawTextW(mem, L"English", -1, &rcLangEn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, isUr ? RGB(20, 18, 14) : RGB(243, 244, 246));
    DrawTextW(mem, L"Urdu", -1, &rcLangUr_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(156, 163, 175));
    RECT lblHk = {34, 174, 134, 204};
    DrawTextW(mem, L"Hotkey", -1, &lblHk, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT hkBox = {142, 174, 256, 204};
    wchar_t hkText[64] = {};
    if (capturingHotkey_) {
        StrCopy(hkText, 64, L"Press keys...");
        SetTextColor(mem, RGB(245, 158, 11));
    } else if (cfg_) {
        FormatHotkeyName(cfg_->hotkeyMods, cfg_->hotkeyVk, hkText, 64);
        SetTextColor(mem, RGB(243, 244, 246));
    }
    DrawTextW(mem, hkText, -1, &hkBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(243, 244, 246));
    DrawTextW(mem, capturingHotkey_ ? L"Cancel" : L"Redefine", -1, &rcHotkeyBtn_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Filter Chips Text
    SelectObject(mem, smallFont_);
    auto drawChipText = [&](RECT rc, const wchar_t* lbl, bool on) {
        SetTextColor(mem, on ? RGB(251, 191, 36) : RGB(156, 163, 175));
        DrawTextW(mem, lbl, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    drawChipText(rcHoldMode_,   L"Hold-Talk",  cfg_ && cfg_->holdToTalk);
    drawChipText(rcAutoPaste_,  L"Auto-Paste", cfg_ && cfg_->autoPaste);
    drawChipText(rcCopyClip_,   L"Clipboard",  cfg_ && cfg_->copyClipboard);
    drawChipText(rcUnloadIdle_, L"Unload",     cfg_ && cfg_->unloadOnIdle);

    // Last Transcript Card Header + Body (no mid-line clipping)
    SetTextColor(mem, RGB(113, 118, 130));
    RECT capLeft = {rcLastBox_.left + 14, rcLastBox_.top + 9, rcLastBox_.right - 96, rcLastBox_.top + 24};
    DrawTextW(mem, L"LAST TRANSCRIPT", -1, &capLeft, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    if (lastText_[0]) {
        RECT capRight = {rcLastBox_.right - 94, rcLastBox_.top + 9, rcLastBox_.right - 14, rcLastBox_.top + 24};
        SetTextColor(mem, (hoverId_ == FLYOUT_COPY_LAST) ? RGB(245, 158, 11) : RGB(113, 118, 130));
        DrawTextW(mem, L"Click to copy", -1, &capRight, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    }

    SelectObject(mem, bodyFont_);
    SetTextColor(mem, lastText_[0] ? RGB(229, 231, 235) : RGB(113, 118, 130));
    RECT txtIn = {rcLastBox_.left + 14, rcLastBox_.top + 28, rcLastBox_.right - 14, rcLastBox_.bottom - 10};
    DrawTextW(mem, lastText_[0] ? lastText_ : L"Hold Alt + A or press Hold to Dictate...",
              -1, &txtIn, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_EDITCONTROL | DT_NOPREFIX);

    SelectObject(mem, oldFont);
    BitBlt(hdc, 0, 0, kFlyoutW, kFlyoutH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace TigleASR
