#pragma once
#include <windows.h>

namespace TigleASR {

inline size_t StrLen(const wchar_t* s) {
    if (!s) return 0;
    size_t n = 0;
    while (s[n] != L'\0') ++n;
    return n;
}

inline size_t StrLenA(const char* s) {
    if (!s) return 0;
    size_t n = 0;
    while (s[n] != '\0') ++n;
    return n;
}

inline void StrCopy(wchar_t* dst, size_t dstCount, const wchar_t* src) {
    if (!dst || dstCount == 0) return;
    if (!src) { dst[0] = L'\0'; return; }
    size_t i = 0;
    while (i + 1 < dstCount && src[i] != L'\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = L'\0';
}

inline void StrCopyA(char* dst, size_t dstCount, const char* src) {
    if (!dst || dstCount == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < dstCount && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

inline void StrCat(wchar_t* dst, size_t dstCount, const wchar_t* src) {
    if (!dst || !src || dstCount == 0) return;
    size_t d = StrLen(dst);
    size_t i = 0;
    while (d + i + 1 < dstCount && src[i] != L'\0') {
        dst[d + i] = src[i];
        ++i;
    }
    dst[d + i] = L'\0';
}

inline void StrCatA(char* dst, size_t dstCount, const char* src) {
    if (!dst || !src || dstCount == 0) return;
    size_t d = StrLenA(dst);
    size_t i = 0;
    while (d + i + 1 < dstCount && src[i] != '\0') {
        dst[d + i] = src[i];
        ++i;
    }
    dst[d + i] = '\0';
}

inline wchar_t ToLowerW(wchar_t c) {
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
}

inline bool StrEqI(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return a == b;
    while (*a && *b && ToLowerW(*a) == ToLowerW(*b)) { ++a; ++b; }
    return ToLowerW(*a) == ToLowerW(*b);
}

inline bool StrEqA(const char* a, const char* b) {
    if (!a || !b) return a == b;
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == *b;
}

inline bool StrStartsWithA(const char* s, const char* prefix) {
    if (!s || !prefix) return false;
    while (*prefix) {
        if (*s != *prefix) return false;
        ++s; ++prefix;
    }
    return true;
}

inline bool StrEndsWithI(const wchar_t* s, const wchar_t* suffix) {
    size_t sl = StrLen(s);
    size_t su = StrLen(suffix);
    if (su > sl) return false;
    return StrEqI(s + sl - su, suffix);
}

inline wchar_t* StrFindLast(wchar_t* s, wchar_t ch) {
    if (!s) return nullptr;
    wchar_t* last = nullptr;
    while (*s) {
        if (*s == ch) last = s;
        ++s;
    }
    return last;
}

inline int ParseInt(const wchar_t* s, bool* ok = nullptr) {
    if (!s || *s == L'\0') { if (ok) *ok = false; return 0; }
    bool neg = false;
    if (*s == L'-') { neg = true; ++s; }
    else if (*s == L'+') { ++s; }
    if (*s < L'0' || *s > L'9') { if (ok) *ok = false; return 0; }
    int v = 0;
    while (*s >= L'0' && *s <= L'9') {
        v = v * 10 + (*s - L'0');
        ++s;
    }
    if (ok) *ok = (*s == L'\0');
    return neg ? -v : v;
}

inline int ClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline int WideToUtf8(const wchar_t* w, char* out, int outCap) {
    if (!w || !out || outCap <= 0) return 0;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, outCap, nullptr, nullptr);
    if (n <= 0) { out[0] = '\0'; return 0; }
    return n - 1;
}

inline int Utf8ToWide(const char* u, wchar_t* out, int outCap) {
    if (!u || !out || outCap <= 0) return 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, out, outCap);
    if (n <= 0) { out[0] = L'\0'; return 0; }
    return n - 1;
}

// Dynamic zero-CRT UTF-8 growable buffer using HeapAlloc.
struct Utf8Buf {
    char* data = nullptr;
    size_t len = 0;
    size_t cap = 0;

    void Free() {
        if (data) {
            HeapFree(GetProcessHeap(), 0, data);
            data = nullptr;
        }
        len = 0;
        cap = 0;
    }

    void Clear() {
        len = 0;
        if (data && cap > 0) data[0] = '\0';
    }

    bool Reserve(size_t need) {
        if (need <= cap) return true;
        size_t newCap = cap ? cap : 512;
        while (newCap < need) newCap *= 2;
        HANDLE heap = GetProcessHeap();
        char* p = data ? static_cast<char*>(HeapReAlloc(heap, 0, data, newCap))
                       : static_cast<char*>(HeapAlloc(heap, 0, newCap));
        if (!p) return false;
        data = p;
        cap = newCap;
        return true;
    }

    bool AppendN(const char* s, size_t n) {
        if (!s || n == 0) return true;
        if (!Reserve(len + n + 1)) return false;
        memcpy(data + len, s, n);
        len += n;
        data[len] = '\0';
        return true;
    }

    bool Append(const char* s) {
        return s ? AppendN(s, StrLenA(s)) : true;
    }

    bool AppendChar(char c) {
        if (!Reserve(len + 2)) return false;
        data[len++] = c;
        data[len] = '\0';
        return true;
    }
};

} // namespace TigleASR
