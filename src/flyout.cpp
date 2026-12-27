#include "flyout.hpp"
#include "ui_theme.hpp"
#include "strutil.hpp"
#include <dwmapi.h>

namespace TigleASR {

static constexpr const wchar_t* kFlyoutClass = L"TigleASR_FlyoutWnd";
static constexpr int kFlyoutW = 348;
static constexpr int kFlyoutH = 468;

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

    // Spacious 20px outer padding, 308px content width
    rcDictate_   = {20, 56, 328, 98};
    rcFileTxt_   = {20, 106, 170, 136};
    rcFileSrt_   = {178, 106, 328, 136};

    // Unified Settings Card (y=148..358, 5 full-width 42px rows)
    rcLangEn_    = {166, 156, 240, 182};
    rcLangUr_    = {242, 156, 316, 182};
    rcHotkeyBtn_ = {254, 198, 316, 224};
    rcMouseChord_= {20, 232, 328, 274};
    rcModeHold_  = {166, 282, 214, 308};
    rcModeToggle_= {216, 282, 266, 308};
    rcModeLive_  = {268, 282, 316, 308};
    rcAutoPaste_ = {20, 316, 328, 358};

    // Last Transcript Card (y=370..450)
    rcLastBox_   = {20, 370, 328, 450};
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
    else if (PtInRect(&rcMouseChord_, pt)) next = FLYOUT_MOUSE_CHORD;
    else if (PtInRect(&rcModeHold_, pt))   next = FLYOUT_MODE_HOLD;
    else if (PtInRect(&rcModeToggle_, pt)) next = FLYOUT_MODE_TOGGLE;
    else if (PtInRect(&rcModeLive_, pt))   next = FLYOUT_MODE_LIVE;
    else if (PtInRect(&rcAutoPaste_, pt))  next = FLYOUT_AUTO_PASTE;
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
        if (cfg_ && cfg_->holdToTalk && !cfg_->liveMode && !recording_) {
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
    else if (PtInRect(&rcMouseChord_, pt)) cmd = FLYOUT_MOUSE_CHORD;
    else if (PtInRect(&rcModeHold_, pt))   cmd = FLYOUT_MODE_HOLD;
    else if (PtInRect(&rcModeToggle_, pt)) cmd = FLYOUT_MODE_TOGGLE;
    else if (PtInRect(&rcModeLive_, pt))   cmd = FLYOUT_MODE_LIVE;
    else if (PtInRect(&rcAutoPaste_, pt))  cmd = FLYOUT_AUTO_PASTE;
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

    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        RECT full = {0, 0, kFlyoutW, kFlyoutH};
        UI::FillRoundRect(g, full, 0.0f, UI::Colors::Surface0());

        // Header mic badge
        UI::FillCircle(g, 32.0f, 30.0f, 12.0f, recording_ ? UI::Colors::DangerTonal() : UI::Colors::PrimaryTonal());
        UI::DrawMicIcon(g, 32.0f, 30.0f, recording_ ? UI::Colors::Danger() : UI::Colors::Primary());

        // Hero Dictate CTA
        Gdiplus::Color dicFill = recording_
            ? ((hoverId_ == FLYOUT_TOGGLE_MIC) ? UI::Colors::DangerHover() : UI::Colors::Danger())
            : ((hoverId_ == FLYOUT_TOGGLE_MIC) ? UI::Colors::PrimaryHover() : UI::Colors::Primary());
        UI::FillRoundRect(g, rcDictate_, 11.0f, dicFill);

        // Secondary File Actions
        UI::FillRoundRect(g, rcFileTxt_, 9.0f, (hoverId_ == FLYOUT_FILE_TXT) ? UI::Colors::SurfaceHover() : UI::Colors::Surface1());
        UI::FillRoundRect(g, rcFileSrt_, 9.0f, (hoverId_ == FLYOUT_FILE_SRT) ? UI::Colors::SurfaceHover() : UI::Colors::Surface1());

        // Unified Settings Card
        RECT card = {20, 148, 328, 358};
        UI::FillRoundRect(g, card, 14.0f, UI::Colors::Surface1());

        // Hover highlights for full-width switch rows
        auto drawRowHover = [&](RECT r, int id) {
            if (hoverId_ == id) {
                RECT hi = {r.left + 4, r.top + 2, r.right - 4, r.bottom - 2};
                UI::FillRoundRect(g, hi, 10.0f, UI::Colors::Surface2());
            }
        };
        drawRowHover(rcMouseChord_, FLYOUT_MOUSE_CHORD);
        drawRowHover(rcAutoPaste_,  FLYOUT_AUTO_PASTE);

        // Subtle dividers
        Gdiplus::Pen divPen(UI::Colors::Surface2(), 1.0f);
        static constexpr int kDivY[] = {190, 232, 274, 316};
        for (int y : kDivY) {
            g.DrawLine(&divPen, 34.0f, static_cast<float>(y), 314.0f, static_cast<float>(y));
        }

        // Language Segmented Control
        RECT segLang = {163, 153, 319, 185};
        UI::FillRoundRect(g, segLang, 9.0f, UI::Colors::Surface0());
        if (isEn) UI::FillRoundRect(g, rcLangEn_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == FLYOUT_LANG_EN) UI::FillRoundRect(g, rcLangEn_, 7.0f, UI::Colors::Surface2());
        if (isUr) UI::FillRoundRect(g, rcLangUr_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == FLYOUT_LANG_UR) UI::FillRoundRect(g, rcLangUr_, 7.0f, UI::Colors::Surface2());

        // Hotkey Keycap + Change
        RECT hkBox = {163, 198, 248, 224};
        UI::DrawRoundRect(g, hkBox, 7.0f, UI::Colors::Surface0(),
                          capturingHotkey_ ? UI::Colors::Primary() : UI::Colors::Outline(), 1.0f);
        UI::FillRoundRect(g, rcHotkeyBtn_, 7.0f, (hoverId_ == 9001) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());

        // Mode 3-Way Segmented Control (Hold | Toggle | Live)
        bool isLive = cfg_ && cfg_->liveMode;
        bool isHold = !isLive && (!cfg_ || cfg_->holdToTalk);
        bool isToggle = !isLive && !isHold;
        RECT segMode = {163, 279, 319, 311};
        UI::FillRoundRect(g, segMode, 9.0f, UI::Colors::Surface0());
        if (isHold) UI::FillRoundRect(g, rcModeHold_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == FLYOUT_MODE_HOLD) UI::FillRoundRect(g, rcModeHold_, 7.0f, UI::Colors::Surface2());
        if (isToggle) UI::FillRoundRect(g, rcModeToggle_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == FLYOUT_MODE_TOGGLE) UI::FillRoundRect(g, rcModeToggle_, 7.0f, UI::Colors::Surface2());
        if (isLive) UI::FillRoundRect(g, rcModeLive_, 7.0f, Gdiplus::Color(255, 22, 68, 52));
        else if (hoverId_ == FLYOUT_MODE_LIVE) UI::FillRoundRect(g, rcModeLive_, 7.0f, UI::Colors::Surface2());

        // Pill Switches for Rows 3 and 5
        auto drawRowSwitch = [&](RECT row, bool on) {
            RECT track = {row.right - 46, row.top + 13, row.right - 14, row.top + 29};
            UI::FillRoundRect(g, track, 8.0f, on ? UI::Colors::Primary() : UI::Colors::SurfaceHover());
            float thumbX = on ? static_cast<float>(track.right - 8) : static_cast<float>(track.left + 8);
            UI::FillCircle(g, thumbX, static_cast<float>(track.top + 8), 5.5f,
                           on ? Gdiplus::Color(255, 255, 255, 255) : UI::Colors::TextSecondary());
        };
        drawRowSwitch(rcMouseChord_, cfg_ && cfg_->mouseChord);
        drawRowSwitch(rcAutoPaste_,  cfg_ && cfg_->autoPaste);

        // Last Transcript Card
        UI::FillRoundRect(g, rcLastBox_, 14.0f, UI::Colors::Surface1());
        if (lastText_[0]) {
            RECT copyPill = {rcLastBox_.right - 58, rcLastBox_.top + 8, rcLastBox_.right - 12, rcLastBox_.top + 26};
            UI::FillRoundRect(g, copyPill, 6.0f, (hoverId_ == FLYOUT_COPY_LAST) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());
        }
    }

    // 2. ClearType Text
    SetBkMode(mem, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(mem, titleFont_);
    SetTextColor(mem, RGB(243, 244, 246));
    RECT hdrRc = {52, 18, 220, 42};
    DrawTextW(mem, L"TigleASR", -1, &hdrRc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(mem, smallFont_);
    RECT stRc = {220, 18, 328, 42};
    SetTextColor(mem, recording_ ? RGB(252, 165, 165) : (capturingHotkey_ ? RGB(245, 158, 11) : RGB(156, 163, 175)));
    DrawTextW(mem, status_, -1, &stRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Hero CTA & Secondary Buttons
    SelectObject(mem, bodyFont_);
    SetTextColor(mem, recording_ ? RGB(255, 255, 255) : RGB(20, 18, 14));
    const wchar_t* dicLbl = recording_
        ? ((cfg_ && cfg_->liveMode) ? L"Stop Live" : ((cfg_ && cfg_->holdToTalk) ? L"Release to Paste" : L"Stop Dictation"))
        : ((cfg_ && cfg_->liveMode) ? L"Start Live" : ((cfg_ && cfg_->holdToTalk) ? L"Hold to Dictate" : L"Start Dictation"));
    DrawTextW(mem, dicLbl, -1, &rcDictate_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(209, 213, 219));
    DrawTextW(mem, L"Transcribe File", -1, &rcFileTxt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(mem, L"Export Subtitles", -1, &rcFileSrt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Settings Rows Labels
    auto drawRowLbl = [&](int top, int bottom, const wchar_t* text) {
        RECT r = {34, top, 160, bottom};
        SetTextColor(mem, RGB(209, 213, 219));
        DrawTextW(mem, text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    drawRowLbl(148, 190, L"Language");
    drawRowLbl(190, 232, L"Hotkey");
    drawRowLbl(232, 274, L"Mouse Back + Fwd");
    drawRowLbl(274, 316, L"Mode");
    drawRowLbl(316, 358, L"Auto-Paste");

    bool isLive = cfg_ && cfg_->liveMode;
    bool isHold = !isLive && (!cfg_ || cfg_->holdToTalk);
    bool isToggle = !isLive && !isHold;
    SelectObject(mem, smallFont_);
    SetTextColor(mem, isHold ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"Hold", -1, &rcModeHold_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(mem, isToggle ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"Toggle", -1, &rcModeToggle_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(mem, isLive ? RGB(52, 211, 153) : RGB(156, 163, 175));
    DrawTextW(mem, L"Live", -1, &rcModeLive_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(mem, bodyFont_);

    SetTextColor(mem, isEn ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"English", -1, &rcLangEn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(mem, isUr ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"Urdu", -1, &rcLangUr_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT hkBox = {163, 198, 248, 224};
    wchar_t hkText[64] = {};
    if (capturingHotkey_) {
        StrCopy(hkText, 64, L"Press key...");
        SetTextColor(mem, RGB(245, 158, 11));
    } else if (cfg_) {
        FormatHotkeyName(cfg_->hotkeyMods, cfg_->hotkeyVk, hkText, 64);
        SetTextColor(mem, RGB(243, 244, 246));
    }
    DrawTextW(mem, hkText, -1, &hkBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(229, 231, 235));
    DrawTextW(mem, capturingHotkey_ ? L"Cancel" : L"Change", -1, &rcHotkeyBtn_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Last Transcript Card
    SelectObject(mem, smallFont_);
    SetTextColor(mem, RGB(113, 118, 130));
    RECT capLeft = {rcLastBox_.left + 14, rcLastBox_.top + 10, rcLastBox_.right - 70, rcLastBox_.top + 24};
    DrawTextW(mem, L"LAST TRANSCRIPT", -1, &capLeft, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    if (lastText_[0]) {
        RECT copyPill = {rcLastBox_.right - 58, rcLastBox_.top + 8, rcLastBox_.right - 12, rcLastBox_.top + 26};
        SetTextColor(mem, (hoverId_ == FLYOUT_COPY_LAST) ? RGB(243, 244, 246) : RGB(156, 163, 175));
        DrawTextW(mem, L"Copy", -1, &copyPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    SelectObject(mem, bodyFont_);
    SetTextColor(mem, lastText_[0] ? RGB(229, 231, 235) : RGB(113, 118, 130));
    RECT txtIn = {rcLastBox_.left + 14, rcLastBox_.top + 31, rcLastBox_.right - 14, rcLastBox_.bottom - 10};
    DrawTextW(mem, lastText_[0] ? lastText_ : L"Hold Alt + A or Mouse Back + Fwd...",
              -1, &txtIn, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_EDITCONTROL | DT_NOPREFIX);

    SelectObject(mem, oldFont);
    BitBlt(hdc, 0, 0, kFlyoutW, kFlyoutH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace TigleASR
