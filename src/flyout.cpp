#include "flyout.hpp"
#include "ui_theme.hpp"
#include "strutil.hpp"
#include <dwmapi.h>

namespace TigleASR {

static constexpr const wchar_t* kFlyoutClass = L"TigleASR_FlyoutWnd";
static constexpr int kFlyoutW = 376;
static constexpr int kFlyoutH = 424;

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
    rcDictate_   = {20, 56, 202, 96};
    rcFileTxt_   = {210, 56, 280, 96};
    rcFileSrt_   = {286, 56, 356, 96};

    // Settings card (y=108..258)
    rcLangEn_    = {145, 121, 242, 147};
    rcLangUr_    = {244, 121, 341, 147};
    rcModeHold_  = {145, 169, 242, 195};
    rcModeToggle_= {244, 169, 341, 195};
    rcHotkeyBtn_ = {268, 215, 344, 245};

    // Switch row card (y=268..310)
    rcAutoPaste_ = {20, 268, 132, 310};
    rcCopyClip_  = {132, 268, 244, 310};
    rcUnloadIdle_= {244, 268, 356, 310};

    // Last transcript card (y=320..408)
    rcLastBox_   = {20, 320, 356, 408};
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
    else if (PtInRect(&rcModeHold_, pt))   next = 9002;
    else if (PtInRect(&rcModeToggle_, pt)) next = 9003;
    else if (PtInRect(&rcHotkeyBtn_, pt))  next = 9001;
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
    else if (PtInRect(&rcModeHold_, pt))   { if (cfg_ && !cfg_->holdToTalk) cmd = FLYOUT_HOLD_MODE; }
    else if (PtInRect(&rcModeToggle_, pt)) { if (cfg_ && cfg_->holdToTalk)  cmd = FLYOUT_HOLD_MODE; }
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
    bool isHold = !cfg_ || cfg_->holdToTalk;

    // 1. Anti-aliased Material 3 tonal surfaces & switches (single primary accent)
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

        // Clean base fill (no square outer stroke so Win11 rounded corners stay crisp)
        RECT full = {0, 0, kFlyoutW, kFlyoutH};
        UI::FillRoundRect(g, full, 0.0f, UI::Colors::Surface0());

        // Header mic badge & clean status dot
        UI::FillCircle(g, 32.0f, 30.0f, 12.0f, recording_ ? UI::Colors::DangerTonal() : UI::Colors::PrimaryTonal());
        UI::DrawMicIcon(g, 32.0f, 30.0f, recording_ ? UI::Colors::Danger() : UI::Colors::Primary());

        Gdiplus::Color dotCol = recording_ ? UI::Colors::Danger() : Gdiplus::Color(255, 52, 211, 153);
        if (capturingHotkey_) dotCol = UI::Colors::Primary();
        UI::FillCircle(g, 286.0f, 30.0f, 3.5f, dotCol);

        // Primary Dictate CTA (sole solid amber element)
        Gdiplus::Color dicFill = recording_
            ? ((hoverId_ == FLYOUT_TOGGLE_MIC) ? UI::Colors::DangerHover() : UI::Colors::Danger())
            : ((hoverId_ == FLYOUT_TOGGLE_MIC) ? UI::Colors::PrimaryHover() : UI::Colors::Primary());
        UI::FillRoundRect(g, rcDictate_, 10.0f, dicFill);

        // Secondary file action pills
        UI::FillRoundRect(g, rcFileTxt_, 10.0f, (hoverId_ == FLYOUT_FILE_TXT) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());
        UI::FillRoundRect(g, rcFileSrt_, 10.0f, (hoverId_ == FLYOUT_FILE_SRT) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());

        // Elevated Settings Card (Language, Mode, Hotkey)
        RECT settingsCard = {20, 108, 356, 258};
        UI::FillRoundRect(g, settingsCard, 12.0f, UI::Colors::Surface1());

        Gdiplus::Pen divPen(UI::Colors::Surface2(), 1.0f);
        g.DrawLine(&divPen, 34.0f, 158.0f, 342.0f, 158.0f);
        g.DrawLine(&divPen, 34.0f, 206.0f, 342.0f, 206.0f);

        // Segmented track: Language
        RECT segLang = {142, 118, 344, 150};
        UI::FillRoundRect(g, segLang, 9.0f, UI::Colors::Surface0());
        if (isEn) UI::FillRoundRect(g, rcLangEn_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == FLYOUT_LANG_EN) UI::FillRoundRect(g, rcLangEn_, 7.0f, UI::Colors::Surface2());
        if (isUr) UI::FillRoundRect(g, rcLangUr_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == FLYOUT_LANG_UR) UI::FillRoundRect(g, rcLangUr_, 7.0f, UI::Colors::Surface2());
        UI::FillCircle(g, static_cast<float>((isEn ? rcLangEn_ : rcLangUr_).left + 14), 134.0f, 3.0f, UI::Colors::Primary());

        // Segmented track: Mode (Hold | Toggle)
        RECT segMode = {142, 166, 344, 198};
        UI::FillRoundRect(g, segMode, 9.0f, UI::Colors::Surface0());
        if (isHold) UI::FillRoundRect(g, rcModeHold_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == 9002) UI::FillRoundRect(g, rcModeHold_, 7.0f, UI::Colors::Surface2());
        if (!isHold) UI::FillRoundRect(g, rcModeToggle_, 7.0f, UI::Colors::SurfaceHover());
        else if (hoverId_ == 9003) UI::FillRoundRect(g, rcModeToggle_, 7.0f, UI::Colors::Surface2());
        UI::FillCircle(g, static_cast<float>((isHold ? rcModeHold_ : rcModeToggle_).left + 14), 182.0f, 3.0f, UI::Colors::Primary());

        // Hotkey keycap + Change button
        RECT hkBox = {142, 215, 262, 245};
        UI::DrawRoundRect(g, hkBox, 8.0f, UI::Colors::Surface0(),
                          capturingHotkey_ ? UI::Colors::Primary() : UI::Colors::Outline(), 1.0f);
        UI::FillRoundRect(g, rcHotkeyBtn_, 8.0f, (hoverId_ == 9001) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());

        // Toggle Switches Card
        RECT swCard = {20, 268, 356, 310};
        UI::FillRoundRect(g, swCard, 12.0f, UI::Colors::Surface1());
        auto drawSwitch = [&](RECT cell, int id, bool on) {
            if (hoverId_ == id) {
                RECT hi = {cell.left + 3, cell.top + 3, cell.right - 3, cell.bottom - 3};
                UI::FillRoundRect(g, hi, 9.0f, UI::Colors::Surface2());
            }
            RECT track = {cell.right - 36, cell.top + 14, cell.right - 10, cell.top + 28};
            UI::FillRoundRect(g, track, 7.0f, on ? UI::Colors::Primary() : UI::Colors::SurfaceHover());
            float thumbX = on ? static_cast<float>(track.right - 7) : static_cast<float>(track.left + 7);
            UI::FillCircle(g, thumbX, static_cast<float>(track.top + 7), 5.0f,
                           on ? UI::Colors::PrimaryText() : UI::Colors::TextSecondary());
        };
        drawSwitch(rcAutoPaste_,  FLYOUT_AUTO_PASTE,  cfg_ && cfg_->autoPaste);
        drawSwitch(rcCopyClip_,   FLYOUT_COPY_CLIP,   cfg_ && cfg_->copyClipboard);
        drawSwitch(rcUnloadIdle_, FLYOUT_UNLOAD_IDLE, cfg_ && cfg_->unloadOnIdle);

        // Last Transcript Card
        UI::FillRoundRect(g, rcLastBox_, 12.0f, UI::Colors::Surface1());
        if (lastText_[0]) {
            RECT copyPill = {rcLastBox_.right - 58, rcLastBox_.top + 8, rcLastBox_.right - 12, rcLastBox_.top + 26};
            UI::FillRoundRect(g, copyPill, 6.0f, (hoverId_ == FLYOUT_COPY_LAST) ? UI::Colors::SurfaceHover() : UI::Colors::Surface2());
        }
    }

    // 2. Crisp ClearType Text via GDI
    SetBkMode(mem, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(mem, titleFont_);
    SetTextColor(mem, RGB(243, 244, 246));
    RECT hdrRc = {52, 18, 220, 42};
    DrawTextW(mem, L"TigleASR", -1, &hdrRc, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(mem, smallFont_);
    RECT stRc = {294, 18, 356, 42};
    SetTextColor(mem, recording_ ? RGB(252, 165, 165) : RGB(156, 163, 175));
    DrawTextW(mem, status_, -1, &stRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Primary CTA + File buttons
    SelectObject(mem, bodyFont_);
    SetTextColor(mem, recording_ ? RGB(255, 255, 255) : RGB(20, 18, 14));
    const wchar_t* dicLbl = recording_
        ? ((cfg_ && cfg_->holdToTalk) ? L"Release to Paste" : L"Stop Dictation")
        : ((cfg_ && cfg_->holdToTalk) ? L"Hold to Dictate" : L"Start Dictation");
    DrawTextW(mem, dicLbl, -1, &rcDictate_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(229, 231, 235));
    DrawTextW(mem, L"Transcribe", -1, &rcFileTxt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(mem, L"Subtitles", -1, &rcFileSrt_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Settings Labels
    SetTextColor(mem, RGB(156, 163, 175));
    RECT lblLang = {34, 118, 134, 150};
    DrawTextW(mem, L"Language", -1, &lblLang, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT lblMode = {34, 166, 134, 198};
    DrawTextW(mem, L"Mode", -1, &lblMode, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT lblHk = {34, 215, 134, 245};
    DrawTextW(mem, L"Hotkey", -1, &lblHk, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, isEn ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"English", -1, &rcLangEn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(mem, isUr ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"Urdu", -1, &rcLangUr_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, isHold ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"Hold", -1, &rcModeHold_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(mem, !isHold ? RGB(243, 244, 246) : RGB(156, 163, 175));
    DrawTextW(mem, L"Toggle", -1, &rcModeToggle_, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    RECT hkBox = {142, 215, 262, 245};
    wchar_t hkText[64] = {};
    if (capturingHotkey_) {
        StrCopy(hkText, 64, L"Press keys...");
        SetTextColor(mem, RGB(245, 158, 11));
    } else if (cfg_) {
        FormatHotkeyName(cfg_->hotkeyMods, cfg_->hotkeyVk, hkText, 64);
        SetTextColor(mem, RGB(243, 244, 246));
    }
    DrawTextW(mem, hkText, -1, &hkBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    SetTextColor(mem, RGB(229, 231, 235));
    DrawTextW(mem, capturingHotkey_ ? L"Cancel" : L"Change", -1, &rcHotkeyBtn_,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Switch Labels
    SelectObject(mem, smallFont_);
    auto drawSwLabel = [&](RECT cell, const wchar_t* lbl, bool on) {
        RECT trc = {cell.left + 10, cell.top, cell.right - 38, cell.bottom};
        SetTextColor(mem, on ? RGB(243, 244, 246) : RGB(156, 163, 175));
        DrawTextW(mem, lbl, -1, &trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    drawSwLabel(rcAutoPaste_,  L"Auto-Paste", cfg_ && cfg_->autoPaste);
    drawSwLabel(rcCopyClip_,   L"Clipboard",  cfg_ && cfg_->copyClipboard);
    drawSwLabel(rcUnloadIdle_, L"Unload",     cfg_ && cfg_->unloadOnIdle);

    // Last Transcript Card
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
    RECT txtIn = {rcLastBox_.left + 14, rcLastBox_.top + 32, rcLastBox_.right - 14, rcLastBox_.bottom - 10};
    DrawTextW(mem, lastText_[0] ? lastText_ : L"Hold Alt + A or press Hold to Dictate...",
              -1, &txtIn, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_EDITCONTROL | DT_NOPREFIX);

    SelectObject(mem, oldFont);
    BitBlt(hdc, 0, 0, kFlyoutW, kFlyoutH, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

} // namespace TigleASR
