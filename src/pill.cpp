#include "pill.hpp"
#include "ui_theme.hpp"
#include "strutil.hpp"

namespace TigleASR {

static constexpr const wchar_t* kPillClass = L"TigleASR_PillWnd";
static constexpr UINT_PTR kAnimTimerId = 1;
static constexpr int kShadowPad = 6;
static constexpr int kPillW = 392;
static constexpr int kPillH = 44;
static constexpr int kSurfW = kPillW + kShadowPad * 2;
static constexpr int kSurfH = kPillH + kShadowPad * 2;

// Zero-CRT periodic triangle/sine-like wave in [-1, 1]
static float PseudoSin(float x) {
    // Wrap x to [0, 6.283185f]
    constexpr float kTwoPi = 6.2831853f;
    constexpr float kPi = 3.1415926f;
    while (x >= kTwoPi) x -= kTwoPi;
    while (x < 0.0f) x += kTwoPi;
    if (x > kPi) x -= kTwoPi; // now in [-pi, pi]
    // Bhaskara-like / parabolic sine approximation
    float y = (4.0f / kPi) * x - (4.0f / (kPi * kPi)) * x * (x < 0.0f ? -x : x);
    return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
}

bool StatusPill::Create(HINSTANCE hInst) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kPillClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kPillClass, L"TigleASR Pill",
        WS_POPUP,
        0, 0, kSurfW, kSurfH,
        nullptr, nullptr, hInst, this);
    return hwnd_ != nullptr;
}

void StatusPill::Destroy() {
    if (hwnd_) {
        KillTimer(hwnd_, kAnimTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void StatusPill::PositionTopCenter() {
    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - kSurfW) / 2;
    int y = wa.top + 14;
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, kSurfW, kSurfH, SWP_NOACTIVATE);
}

static void UpperLang(const wchar_t* src, wchar_t* dst, size_t cap) {
    if (!src || !src[0]) { StrCopy(dst, cap, L"EN"); return; }
    size_t i = 0;
    while (i + 1 < cap && src[i] != L'\0') {
        wchar_t c = src[i];
        dst[i] = (c >= L'a' && c <= L'z') ? static_cast<wchar_t>(c - L'a' + L'A') : c;
        ++i;
    }
    dst[i] = L'\0';
}

void StatusPill::Show(const wchar_t* text, const wchar_t* langTag, bool recording, bool liveMode) {
    if (!hwnd_) return;
    StrCopy(text_, 512, text ? text : L"");
    UpperLang(langTag, lang_, 16);
    recording_ = recording;
    liveMode_ = liveMode;
    if (!recording) {
        targetLevel_ = 0;
        smoothLevel_ = 0.0f;
    }
    PositionTopCenter();
    RenderLayered();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    SetTimer(hwnd_, kAnimTimerId, 33, nullptr);
}

void StatusPill::UpdateText(const wchar_t* text, const wchar_t* langTag, bool recording, bool liveMode) {
    if (!hwnd_) return;
    StrCopy(text_, 512, text ? text : L"");
    UpperLang(langTag, lang_, 16);
    recording_ = recording;
    liveMode_ = liveMode;
    RenderLayered();
}

void StatusPill::SetAudioLevel(int level0to100) {
    targetLevel_ = ClampInt(level0to100, 0, 100);
}

void StatusPill::Hide() {
    targetLevel_ = 0;
    smoothLevel_ = 0.0f;
    if (hwnd_) {
        KillTimer(hwnd_, kAnimTimerId);
        ShowWindow(hwnd_, SW_HIDE);
    }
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

    if (msg == WM_TIMER && wp == kAnimTimerId) {
        self->phase_ += 0.24f;
        if (self->phase_ > 62.8318f) self->phase_ -= 62.8318f;
        float tgt = static_cast<float>(self->targetLevel_);
        self->smoothLevel_ += (tgt - self->smoothLevel_) * 0.30f;
        self->RenderLayered();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void StatusPill::RenderLayered() {
    if (!hwnd_) return;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kSurfW;
    bmi.bmiHeader.biHeight = -kSurfH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) {
        DeleteDC(memDC);
        ReleaseDC(nullptr, screenDC);
        return;
    }
    HGDIOBJ oldBmp = SelectObject(memDC, bmp);

    {
        Gdiplus::Graphics g(memDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        // Subtle soft shadow
        RECT sh1 = {kShadowPad - 2, kShadowPad, kShadowPad + kPillW + 2, kShadowPad + kPillH + 4};
        UI::FillRoundRect(g, sh1, 24.0f, Gdiplus::Color(48, 0, 0, 0));
        RECT sh2 = {kShadowPad, kShadowPad + 1, kShadowPad + kPillW, kShadowPad + kPillH + 2};
        UI::FillRoundRect(g, sh2, 22.0f, Gdiplus::Color(70, 0, 0, 0));

        // True capsule body
        RECT body = {kShadowPad, kShadowPad, kShadowPad + kPillW, kShadowPad + kPillH};
        UI::DrawRoundRect(g, body, 22.0f,
                          Gdiplus::Color(244, 19, 20, 24),
                          Gdiplus::Color(255, 58, 61, 74), 1.0f);

        // 9-bar live waveform on the left with perceptual speech boost
        static constexpr int kBarCount = 9;
        static constexpr float kEnvelope[kBarCount] = {0.38f, 0.58f, 0.80f, 0.96f, 1.0f, 0.96f, 0.80f, 0.58f, 0.38f};
        float normLvl = smoothLevel_ / 100.0f;
        if (normLvl > 1.0f) normLvl = 1.0f;
        float inv = 1.0f - normLvl;
        float boosted = 1.0f - inv * inv * inv; // cubic ease-out boosts normal speech
        float amp = recording_ ? (0.14f + boosted * 0.86f) : 0.25f;
        float cy = static_cast<float>(kShadowPad) + kPillH * 0.5f;
        float startX = static_cast<float>(kShadowPad) + 18.0f;

        for (int i = 0; i < kBarCount; ++i) {
            float s = PseudoSin(phase_ + static_cast<float>(i) * 0.72f);
            float norm = 0.5f + 0.5f * s;
            float h = 4.0f + (16.0f * kEnvelope[i] * amp * (0.35f + 0.65f * norm));
            if (h > 22.0f) h = 22.0f;
            float bx = startX + static_cast<float>(i) * 5.0f;
            float by = cy - h * 0.5f;
            Gdiplus::GraphicsPath p;
            UI::AddRoundRectPath(p, bx, by, 2.6f, h, 1.3f);
            Gdiplus::Color col = recording_
                ? (liveMode_ ? Gdiplus::Color(255, 16, 185, 129) : Gdiplus::Color(255, 245, 158, 11))
                : Gdiplus::Color(255, 52, 211, 153);
            Gdiplus::SolidBrush br(col);
            g.FillPath(&br, &p);
        }

        // Harmonized EN/UR full-pill badge inset from capsule curve
        RECT langRc = {kShadowPad + kPillW - 44, kShadowPad + 12, kShadowPad + kPillW - 14, kShadowPad + 32};
        UI::FillRoundRect(g, langRc, 10.0f, Gdiplus::Color(255, 34, 36, 44));

        Gdiplus::FontFamily ff(L"Segoe UI");
        Gdiplus::Font langFont(&ff, 9.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush langBr(Gdiplus::Color(255, 156, 163, 175));
        Gdiplus::StringFormat sfCenter;
        sfCenter.SetAlignment(Gdiplus::StringAlignmentCenter);
        sfCenter.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::RectF langRf(static_cast<float>(langRc.left), static_cast<float>(langRc.top),
                              static_cast<float>(langRc.right - langRc.left),
                              static_cast<float>(langRc.bottom - langRc.top));
        g.DrawString(lang_, -1, &langFont, langRf, &sfCenter, &langBr);

        // Live transcript / status text in center
        bool hasWords = text_[0] != L'\0';
        Gdiplus::Font textFont(&ff, 13.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBr(hasWords ? Gdiplus::Color(255, 243, 244, 246)
                                            : Gdiplus::Color(255, 156, 163, 175));
        Gdiplus::StringFormat sfLeft;
        sfLeft.SetAlignment(Gdiplus::StringAlignmentNear);
        sfLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        sfLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        sfLeft.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

        Gdiplus::RectF textRf(static_cast<float>(kShadowPad + 72),
                              static_cast<float>(kShadowPad),
                              static_cast<float>(kPillW - 122),
                              static_cast<float>(kPillH));

        // Measure-to-fit tail slicing: trim leading words until the newest words fit cleanly
        const wchar_t* drawPtr = hasWords ? text_ : L"Listening...";
        wchar_t trimmed[516] = {};
        if (hasWords) {
            Gdiplus::RectF bound;
            Gdiplus::RectF layout(0.0f, 0.0f, 4000.0f, static_cast<float>(kPillH));
            g.MeasureString(drawPtr, -1, &textFont, layout, &sfLeft, &bound);
            if (bound.Width > textRf.Width) {
                const wchar_t* p = drawPtr;
                while (*p) {
                    // Advance to next word boundary
                    while (*p && *p != L' ') ++p;
                    while (*p == L' ') ++p;
                    if (!*p) break;
                    wsprintfW(trimmed, L"\x2026 %s", p);
                    g.MeasureString(trimmed, -1, &textFont, layout, &sfLeft, &bound);
                    if (bound.Width <= textRf.Width) {
                        drawPtr = trimmed;
                        break;
                    }
                }
                if (drawPtr != trimmed && trimmed[0]) {
                    drawPtr = trimmed;
                }
            }
        }
        g.DrawString(drawPtr, -1, &textFont, textRf, &sfLeft, &textBr);
    }

    POINT ptSrc = {0, 0};
    SIZE sz = {kSurfW, kSurfH};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd_, screenDC, nullptr, &sz, memDC, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
}

} // namespace TigleASR
