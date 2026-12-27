#pragma once
#include <windows.h>
#include <gdiplus.h>

namespace TigleASR::UI {

// Google Material 3 inspired Dark Tonal Palette
namespace Colors {
    inline Gdiplus::Color Surface0()      { return Gdiplus::Color(255, 17, 18, 21); }   // #111215 Window base
    inline Gdiplus::Color Surface1()      { return Gdiplus::Color(255, 27, 28, 33); }   // #1B1C21 Elevated card
    inline Gdiplus::Color Surface2()      { return Gdiplus::Color(255, 36, 38, 45); }   // #24262D Interactive fill
    inline Gdiplus::Color SurfaceHover()  { return Gdiplus::Color(255, 48, 50, 59); }   // #30323B Hover state
    inline Gdiplus::Color Outline()       { return Gdiplus::Color(255, 52, 55, 66); }   // #343742 Subtle hairline
    inline Gdiplus::Color Primary()       { return Gdiplus::Color(255, 245, 158, 11); } // #F59E0B Amber accent
    inline Gdiplus::Color PrimaryHover()  { return Gdiplus::Color(255, 251, 191, 36); } // #FBBF24 Amber hover
    inline Gdiplus::Color PrimaryText()   { return Gdiplus::Color(255, 20, 18, 14); }   // #14120E On-amber text
    inline Gdiplus::Color PrimaryTonal()  { return Gdiplus::Color(255, 48, 37, 18); }   // #302512 Tonal chip fill
    inline Gdiplus::Color Danger()        { return Gdiplus::Color(255, 220, 68, 55); }  // #DC4437 Recording/Stop
    inline Gdiplus::Color DangerHover()   { return Gdiplus::Color(255, 239, 83, 68); }
    inline Gdiplus::Color DangerTonal()   { return Gdiplus::Color(255, 58, 24, 24); }
    inline Gdiplus::Color TextPrimary()   { return Gdiplus::Color(255, 243, 244, 246); }// #F3F4F6
    inline Gdiplus::Color TextSecondary() { return Gdiplus::Color(255, 156, 163, 175); }// #9CA3AF
    inline Gdiplus::Color TextMuted()     { return Gdiplus::Color(255, 113, 118, 130); }// #717682
}

inline void AddRoundRectPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    if (r <= 0.0f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

inline void FillRoundRect(Gdiplus::Graphics& g, RECT rc, float radius, Gdiplus::Color fill) {
    Gdiplus::GraphicsPath path;
    AddRoundRectPath(path, static_cast<float>(rc.left), static_cast<float>(rc.top),
                     static_cast<float>(rc.right - rc.left), static_cast<float>(rc.bottom - rc.top), radius);
    Gdiplus::SolidBrush br(fill);
    g.FillPath(&br, &path);
}

inline void DrawRoundRect(Gdiplus::Graphics& g, RECT rc, float radius, Gdiplus::Color fill, Gdiplus::Color border, float borderW = 1.0f) {
    Gdiplus::GraphicsPath path;
    AddRoundRectPath(path, static_cast<float>(rc.left) + 0.5f, static_cast<float>(rc.top) + 0.5f,
                     static_cast<float>(rc.right - rc.left) - 1.0f, static_cast<float>(rc.bottom - rc.top) - 1.0f, radius);
    Gdiplus::SolidBrush br(fill);
    Gdiplus::Pen pen(border, borderW);
    g.FillPath(&br, &path);
    if (borderW > 0.0f) g.DrawPath(&pen, &path);
}

inline void FillCircle(Gdiplus::Graphics& g, float cx, float cy, float r, Gdiplus::Color fill) {
    Gdiplus::SolidBrush br(fill);
    g.FillEllipse(&br, cx - r, cy - r, r * 2.0f, r * 2.0f);
}

inline void DrawMicIcon(Gdiplus::Graphics& g, float cx, float cy, Gdiplus::Color col) {
    Gdiplus::Pen pen(col, 1.7f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    // Capsule
    Gdiplus::GraphicsPath cap;
    AddRoundRectPath(cap, cx - 2.6f, cy - 6.5f, 5.2f, 8.2f, 2.6f);
    Gdiplus::SolidBrush br(col);
    g.FillPath(&br, &cap);
    // Stand arc + stem
    g.DrawArc(&pen, cx - 5.2f, cy - 3.0f, 10.4f, 8.0f, 0.0f, 180.0f);
    g.DrawLine(&pen, cx, cy + 5.0f, cx, cy + 7.5f);
    g.DrawLine(&pen, cx - 3.0f, cy + 7.5f, cx + 3.0f, cy + 7.5f);
}

} // namespace TigleASR::UI
