#include <windows.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <commdlg.h>
#include "resource.h"
#include "strutil.hpp"
#include "config.hpp"
#include "asr_engine.hpp"
#include "audio_input.hpp"
#include "pill.hpp"
#include "flyout.hpp"
#include "tray.hpp"

namespace TigleASR {

static constexpr int kHotkeyId = 1;
static constexpr UINT_PTR kHoldTimerId = 1;
static constexpr const wchar_t* kMainClass = L"TigleASR_MainWnd";

static HHOOK g_mouseHook = nullptr;
static HWND  g_hookHwnd = nullptr;
static bool  g_x1Down = false;
static bool  g_x2Down = false;
static bool  g_chordActive = false;
static bool  g_chordUsed = false;

static LRESULT CALLBACK LowLevelMouseProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HC_ACTION && lp) {
        const auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
        if (ms->flags & LLMHF_INJECTED) {
            return CallNextHookEx(g_mouseHook, nCode, wp, lp);
        }
        WORD btn = HIWORD(ms->mouseData);
        if (wp == WM_XBUTTONDOWN && (btn == XBUTTON1 || btn == XBUTTON2)) {
            if (btn == XBUTTON1) g_x1Down = true;
            else g_x2Down = true;

            if (g_x1Down && g_x2Down && !g_chordActive) {
                g_chordActive = true;
                g_chordUsed = true;
                if (g_hookHwnd) PostMessageW(g_hookHwnd, WM_MOUSE_CHORD_START, 0, 0);
            }
            return 1; // defer until release or chord
        } else if (wp == WM_XBUTTONUP && (btn == XBUTTON1 || btn == XBUTTON2)) {
            if (btn == XBUTTON1) g_x1Down = false;
            else g_x2Down = false;

            if (g_chordActive && (!g_x1Down || !g_x2Down)) {
                g_chordActive = false;
                if (g_hookHwnd) PostMessageW(g_hookHwnd, WM_MOUSE_CHORD_STOP, 0, 0);
            }
            if (!g_x1Down && !g_x2Down) {
                if (!g_chordUsed && g_hookHwnd) {
                    PostMessageW(g_hookHwnd, WM_MOUSE_REPLAY, static_cast<WPARAM>(btn), 0);
                }
                g_chordUsed = false;
            }
            return 1;
        }
    }
    return CallNextHookEx(g_mouseHook, nCode, wp, lp);
}

static void SyncMouseHook(HWND hwnd, bool enable) {
    g_hookHwnd = hwnd;
    if (enable && !g_mouseHook) {
        g_x1Down = false;
        g_x2Down = false;
        g_chordActive = false;
        g_chordUsed = false;
        g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, LowLevelMouseProc, GetModuleHandleW(nullptr), 0);
    } else if (!enable && g_mouseHook) {
        UnhookWindowsHookEx(g_mouseHook);
        g_mouseHook = nullptr;
        g_x1Down = false;
        g_x2Down = false;
        g_chordActive = false;
        g_chordUsed = false;
    }
}

struct AppState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HICON hIcon = nullptr;
    AppConfig cfg;
    AsrEngine engine;
    MicCapture mic;
    StatusPill pill;
    FlyoutPanel flyout;
    wchar_t lastTranscript[512] = {};
    bool recording = false;
    ULONGLONG lastSpeechTick = 0;
};

static bool CopyUtf8ToClipboard(HWND hwnd, const char* utf8) {
    if (!utf8 || utf8[0] == '\0') return false;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (wlen <= 0) return false;

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(wlen) * sizeof(wchar_t));
    if (!hMem) return false;
    wchar_t* dst = static_cast<wchar_t*>(GlobalLock(hMem));
    if (!dst) { GlobalFree(hMem); return false; }
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, dst, wlen);
    GlobalUnlock(hMem);

    bool opened = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (OpenClipboard(hwnd)) { opened = true; break; }
        Sleep(10);
    }
    if (!opened) {
        GlobalFree(hMem);
        return false;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
        CloseClipboard();
        GlobalFree(hMem);
        return false;
    }
    CloseClipboard();
    return true;
}

static bool CopyWideToClipboard(HWND hwnd, const wchar_t* text) {
    if (!text || text[0] == L'\0') return false;
    char utf8[2048];
    WideToUtf8(text, utf8, sizeof(utf8));
    return CopyUtf8ToClipboard(hwnd, utf8);
}

static void SendReturnKey() {
    INPUT in[2] = {};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_RETURN;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = VK_RETURN;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

static void TypeUtf8Text(const char* utf8) {
    if (!utf8 || utf8[0] == '\0') return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (wlen <= 1) return;
    wchar_t* wbuf = static_cast<wchar_t*>(HeapAlloc(GetProcessHeap(), 0, static_cast<SIZE_T>(wlen) * sizeof(wchar_t)));
    if (!wbuf) return;
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, wbuf, wlen);

    INPUT batch[32] = {};
    int count = 0;
    auto flush = [&]() {
        if (count > 0) {
            SendInput(static_cast<UINT>(count), batch, sizeof(INPUT));
            count = 0;
        }
    };

    for (int i = 0; i < wlen - 1; ++i) {
        wchar_t ch = wbuf[i];
        if (ch == L'\r') continue;
        if (ch == L'\n') {
            flush();
            SendReturnKey();
            continue;
        }
        batch[count] = {};
        batch[count].type = INPUT_KEYBOARD;
        batch[count].ki.wScan = ch;
        batch[count].ki.dwFlags = KEYEVENTF_UNICODE;
        ++count;
        batch[count] = {};
        batch[count].type = INPUT_KEYBOARD;
        batch[count].ki.wScan = ch;
        batch[count].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        ++count;
        if (count >= 30) flush();
    }
    flush();
    HeapFree(GetProcessHeap(), 0, wbuf);
}

static bool MatchVoiceCommand(const char* s, const char* cmd) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
    while (*s && *cmd) {
        char a = (*s >= 'A' && *s <= 'Z') ? static_cast<char>(*s - 'A' + 'a') : *s;
        if (a != *cmd) return false;
        ++s; ++cmd;
    }
    if (*cmd != '\0') return false;
    while (*s == ' ' || *s == '.' || *s == ',' || *s == '!' || *s == '?' || *s == '\n' || *s == '\r') ++s;
    return *s == '\0';
}

static void StopDictation(AppState& app);

static void HandleLiveDelta(AppState& app, const Utf8Buf& delta) {
    if (!delta.data || delta.len == 0) return;
    if (MatchVoiceCommand(delta.data, "stop dictation")) {
        StopDictation(app);
        return;
    }
    if (MatchVoiceCommand(delta.data, "new paragraph")) {
        SendReturnKey();
        SendReturnKey();
        return;
    }
    if (MatchVoiceCommand(delta.data, "new line") || MatchVoiceCommand(delta.data, "newline")) {
        SendReturnKey();
        return;
    }
    if (app.cfg.autoPaste) {
        TypeUtf8Text(delta.data);
    }
}

static void SendCtrlV() {
    for (int i = 0; i < 25; ++i) {
        bool modDown = (GetAsyncKeyState(VK_MENU) & 0x8000) ||
                       (GetAsyncKeyState(VK_SHIFT) & 0x8000) ||
                       (GetAsyncKeyState(VK_CONTROL) & 0x8000);
        if (!modDown) break;
        Sleep(20);
    }
    INPUT in[4] = {};
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = VK_CONTROL;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = 'V';
    in[2].type = INPUT_KEYBOARD;
    in[2].ki.wVk = 'V';
    in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3].type = INPUT_KEYBOARD;
    in[3].ki.wVk = VK_CONTROL;
    in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, in, sizeof(INPUT));
}

static bool WriteUtf8File(const wchar_t* path, const char* data, size_t len) {
    HANDLE hFile = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(hFile, data, static_cast<DWORD>(len), &written, nullptr);
    CloseHandle(hFile);
    return ok && written == len;
}

static void BuildOutputPath(const wchar_t* inputPath, bool asSrt, wchar_t* outPath, size_t cap) {
    StrCopy(outPath, cap, inputPath);
    wchar_t* dot = StrFindLast(outPath, L'.');
    wchar_t* slash = StrFindLast(outPath, L'\\');
    if (dot && (!slash || dot > slash)) {
        *dot = L'\0';
    }
    StrCat(outPath, cap, asSrt ? L".srt" : L".txt");
}

static void RefreshReadyTooltip(AppState& app) {
    wchar_t hk[64], tip[128];
    FormatHotkeyName(app.cfg.hotkeyMods, app.cfg.hotkeyVk, hk, 64);
    wsprintfW(tip, L"TigleASR (%s | %s)", app.cfg.language, hk);
    UpdateTrayTooltip(app.hwnd, tip);
}

static void SetLanguageAndModel(AppState& app, const wchar_t* lang) {
    StrCopy(app.cfg.language, 32, lang);
    StrCopy(app.cfg.modelFile, MAX_PATH, ModelForLanguage(lang));
    SaveConfigString(L"Language", app.cfg.language);
    SaveConfigString(L"ModelFile", app.cfg.modelFile);

    if (!app.cfg.unloadOnIdle && !app.recording) {
        app.flyout.SetStatusText(L"Loading...");
        wchar_t err[256] = {};
        if (!app.engine.EnsureLoaded(app.cfg.modelFile, app.cfg.threads, err, 256)) {
            app.flyout.SetStatusText(L"Model Error");
            ShowTrayBalloon(app.hwnd, L"TigleASR Model Error", err, NIIF_ERROR);
        } else {
            app.flyout.SetStatusText(L"Ready");
            app.engine.PrewarmSession(app.cfg.language, app.cfg.beam);
        }
    } else {
        app.flyout.Refresh();
    }
    RefreshReadyTooltip(app);
}

static void StartDictation(AppState& app, bool hideFlyout, bool startHoldTimer) {
    if (app.recording) return;
    wchar_t err[256] = {};

    if (hideFlyout) app.flyout.Hide();
    app.pill.Show(L"Loading model...", app.cfg.language, false);
    if (!app.engine.EnsureLoaded(app.cfg.modelFile, app.cfg.threads, err, 256)) {
        app.pill.Hide();
        app.flyout.SetStatusText(L"Model Error");
        ShowTrayBalloon(app.hwnd, L"TigleASR Error", err, NIIF_ERROR);
        return;
    }
    if (!app.engine.StartSession(app.cfg.language, app.cfg.beam, err, 256)) {
        app.pill.Hide();
        ShowTrayBalloon(app.hwnd, L"TigleASR Error", err, NIIF_ERROR);
        return;
    }
    if (!app.mic.Start(app.hwnd, err, 256)) {
        app.engine.CancelSession();
        app.pill.Hide();
        ShowTrayBalloon(app.hwnd, L"TigleASR Mic Error", err, NIIF_ERROR);
        return;
    }
    app.recording = true;
    app.lastSpeechTick = GetTickCount64();
    app.flyout.SetRecording(true);
    app.pill.Show(app.cfg.liveMode ? L"Live listening..." : L"Listening...", app.cfg.language, true, app.cfg.liveMode);
    UpdateTrayTooltip(app.hwnd, L"TigleASR (Recording...)");
    if (startHoldTimer) {
        SetTimer(app.hwnd, kHoldTimerId, 40, nullptr);
    }
}

static void StopDictation(AppState& app) {
    if (!app.recording) return;
    KillTimer(app.hwnd, kHoldTimerId);
    app.recording = false;
    app.mic.Stop();
    app.pill.UpdateText(L"Finalizing...", app.cfg.language, false);

    // Flush 250 ms of trailing silence so quick phrases ("yeah proceed") close cleanly in VAD
    float silence[800] = {};
    for (int i = 0; i < 5; ++i) {
        app.engine.PushSessionAudio(silence, 800);
    }

    Utf8Buf finalText;
    app.engine.FinishSession(finalText);
    app.pill.Hide();
    app.flyout.SetRecording(false);
    RefreshReadyTooltip(app);

    if (finalText.data && finalText.len > 0) {
        Utf8ToWide(finalText.data, app.lastTranscript, 512);
        app.flyout.SetLastTranscript(app.lastTranscript);
        if (app.cfg.copyClipboard || (app.cfg.autoPaste && !app.cfg.liveMode)) {
            CopyUtf8ToClipboard(app.hwnd, finalText.data);
        }
        if (app.cfg.liveMode) {
            const Utf8Buf& rem = app.engine.GetLastCommitDelta();
            if (rem.len > 0) HandleLiveDelta(app, rem);
        } else if (app.cfg.autoPaste) {
            SendCtrlV();
        }
    }
    finalText.Free();

    if (app.cfg.unloadOnIdle) {
        app.engine.Unload();
    } else {
        app.engine.PrewarmSession(app.cfg.language, app.cfg.beam);
    }
}

static void ToggleDictation(AppState& app) {
    if (!app.recording) StartDictation(app, true, false);
    else StopDictation(app);
}

static void HandleTranscribeFile(AppState& app, bool asSrt) {
    app.flyout.Hide();
    wchar_t filePath[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = app.hwnd;
    ofn.lpstrFilter = L"Audio/Video Files\0*.wav;*.mp3;*.m4a;*.aac;*.flac;*.ogg;*.wma;*.mp4;*.mkv\0All Files\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = asSrt ? L"Select Audio File for SRT Subtitles" : L"Select Audio File to Transcribe";

    if (!GetOpenFileNameW(&ofn)) return;

    wchar_t err[256] = {};
    app.pill.Show(L"Transcribing file...", app.cfg.language, false);
    if (!app.engine.EnsureLoaded(app.cfg.modelFile, app.cfg.threads, err, 256)) {
        app.pill.Hide();
        ShowTrayBalloon(app.hwnd, L"TigleASR Error", err, NIIF_ERROR);
        return;
    }

    Utf8Buf outText;
    bool ok = TranscribeAudioFile(filePath, app.engine, app.cfg.language, app.cfg.beam, asSrt, outText, err, 256);
    app.pill.Hide();

    if (!ok) {
        outText.Free();
        ShowTrayBalloon(app.hwnd, L"Transcription Failed", err, NIIF_ERROR);
        return;
    }

    wchar_t outPath[MAX_PATH];
    BuildOutputPath(filePath, asSrt, outPath, MAX_PATH);
    bool saved = WriteUtf8File(outPath, outText.data ? outText.data : "", outText.len);
    if (outText.data && outText.len > 0) {
        Utf8ToWide(outText.data, app.lastTranscript, 512);
        app.flyout.SetLastTranscript(app.lastTranscript);
        if (app.cfg.copyClipboard) {
            CopyUtf8ToClipboard(app.hwnd, outText.data);
        }
    }
    outText.Free();

    if (app.cfg.unloadOnIdle) {
        app.engine.Unload();
    } else {
        app.engine.PrewarmSession(app.cfg.language, app.cfg.beam);
    }

    if (saved) {
        wchar_t msg[320];
        wsprintfW(msg, L"Saved transcript to:\n%s", outPath);
        ShowTrayBalloon(app.hwnd, L"TigleASR Complete", msg, NIIF_INFO);
    } else {
        ShowTrayBalloon(app.hwnd, L"Save Failed", L"Could not write output file.", NIIF_ERROR);
    }
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AppState* app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        app = static_cast<AppState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        return TRUE;
    }
    if (!app) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_MOUSE_CHORD_START:
            if (app->cfg.mouseChord && !app->recording) {
                StartDictation(*app, true, false);
            }
            return 0;

        case WM_MOUSE_CHORD_STOP:
            if (app->recording) {
                StopDictation(*app);
            }
            return 0;

        case WM_MOUSE_REPLAY: {
            DWORD btn = static_cast<DWORD>(wp);
            mouse_event(MOUSEEVENTF_XDOWN, 0, 0, btn, 0);
            mouse_event(MOUSEEVENTF_XUP, 0, 0, btn, 0);
            return 0;
        }

        case WM_HOTKEY:
            if (wp == kHotkeyId) {
                if (app->cfg.holdToTalk && !app->cfg.liveMode) {
                    if (!app->recording) StartDictation(*app, true, true);
                } else {
                    ToggleDictation(*app);
                }
            }
            return 0;

        case WM_TIMER:
            if (wp == kHoldTimerId && app->recording) {
                bool keyDown = (GetAsyncKeyState(static_cast<int>(app->cfg.hotkeyVk)) & 0x8000) != 0;
                if (!keyDown) {
                    StopDictation(*app);
                }
            }
            return 0;

        case WM_HOTKEY_REDEFINED: {
            UINT newMods = static_cast<UINT>(wp);
            UINT newVk = static_cast<UINT>(lp);
            UnregisterHotKey(hwnd, kHotkeyId);
            if (RegisterHotKey(hwnd, kHotkeyId, newMods, newVk)) {
                app->cfg.hotkeyMods = newMods;
                app->cfg.hotkeyVk = newVk;
                SaveConfigInt(L"HotkeyMods", static_cast<int>(newMods));
                SaveConfigInt(L"HotkeyVk", static_cast<int>(newVk));
                app->flyout.SetStatusText(L"Hotkey Saved");
                RefreshReadyTooltip(*app);
            } else {
                // Restore previous hotkey and notify user
                RegisterHotKey(hwnd, kHotkeyId, app->cfg.hotkeyMods, app->cfg.hotkeyVk);
                app->flyout.SetStatusText(L"Hotkey In Use");
                ShowTrayBalloon(hwnd, L"Hotkey Conflict", L"That key combination is already used by another app.", NIIF_WARNING);
            }
            return 0;
        }

        case MM_WIM_DATA: {
            if (app->recording) {
                float pcm[MicCapture::kBufSamples];
                int level = 0;
                size_t n = app->mic.HandleWimData(lp, pcm, MicCapture::kBufSamples, &level);
                app->pill.SetAudioLevel(level);
                if (n > 0) {
                    app->engine.PushSessionAudio(pcm, n);
                    if (app->cfg.liveMode) {
                        if (level > 8) app->lastSpeechTick = GetTickCount64();
                        if (GetTickCount64() - app->lastSpeechTick > 30000ULL) {
                            StopDictation(*app);
                            return 0;
                        }
                        const Utf8Buf& delta = app->engine.GetLastCommitDelta();
                        if (delta.len > 0) {
                            HandleLiveDelta(*app, delta);
                            if (!app->recording) return 0;
                        }
                    }
                    Utf8Buf live;
                    app->engine.GetLiveText(live);
                    if (live.data && live.len > 0) {
                        wchar_t wlive[512];
                        const char* ptr = live.data;
                        if (live.len > 220) {
                            ptr += (live.len - 220);
                            while (*ptr && (static_cast<unsigned char>(*ptr) & 0xC0) == 0x80) ++ptr;
                        }
                        Utf8ToWide(ptr, wlive, 512);
                        app->pill.UpdateText(wlive, app->cfg.language, true, app->cfg.liveMode);
                    }
                    live.Free();
                }
            }
            return 0;
        }

        case WM_TRAYICON:
            if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                app->flyout.Hide();
                ShowTrayMenu(hwnd, app->cfg, app->recording);
            } else if (lp == WM_LBUTTONUP) {
                app->flyout.Toggle();
            } else if (lp == WM_LBUTTONDBLCLK) {
                ToggleDictation(*app);
            }
            return 0;

        case WM_COMMAND: {
            UINT cmd = LOWORD(wp);
            if (cmd == ID_TRAY_OPEN_PANEL) {
                app->flyout.Show();
            } else if (cmd == ID_TRAY_TOGGLE_MIC || cmd == FLYOUT_TOGGLE_MIC) {
                ToggleDictation(*app);
            } else if (cmd == FLYOUT_START_MIC) {
                StartDictation(*app, false, false);
            } else if (cmd == FLYOUT_STOP_MIC) {
                StopDictation(*app);
            } else if (cmd == ID_TRAY_HOLD_TO_TALK || cmd == FLYOUT_MODE_HOLD) {
                app->cfg.holdToTalk = true;
                app->cfg.liveMode = false;
                SaveConfigInt(L"HoldToTalk", 1);
                SaveConfigInt(L"LiveMode", 0);
                app->flyout.Refresh();
            } else if (cmd == FLYOUT_MODE_TOGGLE) {
                app->cfg.holdToTalk = false;
                app->cfg.liveMode = false;
                SaveConfigInt(L"HoldToTalk", 0);
                SaveConfigInt(L"LiveMode", 0);
                app->flyout.Refresh();
            } else if (cmd == ID_TRAY_LIVE_MODE || cmd == FLYOUT_MODE_LIVE) {
                app->cfg.liveMode = true;
                app->cfg.holdToTalk = false;
                SaveConfigInt(L"LiveMode", 1);
                SaveConfigInt(L"HoldToTalk", 0);
                app->flyout.Refresh();
            } else if (cmd == ID_TRAY_MOUSE_CHORD || cmd == FLYOUT_MOUSE_CHORD) {
                app->cfg.mouseChord = !app->cfg.mouseChord;
                SaveConfigInt(L"MouseChord", app->cfg.mouseChord ? 1 : 0);
                SyncMouseHook(hwnd, app->cfg.mouseChord);
                app->flyout.Refresh();
            } else if (cmd == ID_TRAY_TRANSCRIBE_TXT || cmd == FLYOUT_FILE_TXT) {
                HandleTranscribeFile(*app, false);
            } else if (cmd == ID_TRAY_TRANSCRIBE_SRT || cmd == FLYOUT_FILE_SRT) {
                HandleTranscribeFile(*app, true);
            } else if (cmd == ID_TRAY_LANG_EN || cmd == FLYOUT_LANG_EN) {
                SetLanguageAndModel(*app, L"en");
            } else if (cmd == ID_TRAY_LANG_UR || cmd == FLYOUT_LANG_UR) {
                SetLanguageAndModel(*app, L"ur");
            } else if (cmd == ID_TRAY_REDEFINE_HK) {
                app->flyout.BeginHotkeyCapture();
            } else if (cmd == ID_TRAY_AUTO_PASTE || cmd == FLYOUT_AUTO_PASTE) {
                app->cfg.autoPaste = !app->cfg.autoPaste;
                SaveConfigInt(L"AutoPaste", app->cfg.autoPaste ? 1 : 0);
                app->flyout.Refresh();
            } else if (cmd == ID_TRAY_COPY_CLIP || cmd == FLYOUT_COPY_CLIP) {
                app->cfg.copyClipboard = !app->cfg.copyClipboard;
                SaveConfigInt(L"CopyClipboard", app->cfg.copyClipboard ? 1 : 0);
                app->flyout.Refresh();
            } else if (cmd == ID_TRAY_UNLOAD_IDLE || cmd == FLYOUT_UNLOAD_IDLE) {
                app->cfg.unloadOnIdle = !app->cfg.unloadOnIdle;
                SaveConfigInt(L"UnloadOnIdle", app->cfg.unloadOnIdle ? 1 : 0);
                if (app->cfg.unloadOnIdle && !app->recording) app->engine.Unload();
                app->flyout.Refresh();
            } else if (cmd == FLYOUT_COPY_LAST) {
                if (app->lastTranscript[0] && CopyWideToClipboard(hwnd, app->lastTranscript)) {
                    app->flyout.SetStatusText(L"Copied!");
                }
            } else if (cmd == ID_TRAY_STARTUP) {
                app->cfg.startWithWindows = !app->cfg.startWithWindows;
                SetStartupEnabled(app->cfg.startWithWindows);
            } else if (cmd == ID_TRAY_OPEN_MODELS) {
                wchar_t dir[MAX_PATH];
                GetExeDir(dir, MAX_PATH);
                StrCat(dir, MAX_PATH, L"\\models");
                ShellExecuteW(hwnd, L"open", dir, nullptr, nullptr, SW_SHOWNORMAL);
            } else if (cmd == ID_TRAY_EXIT) {
                DestroyWindow(hwnd);
            }
            return 0;
        }

        case WM_DESTROY:
            SyncMouseHook(hwnd, false);
            UnregisterHotKey(hwnd, kHotkeyId);
            app->mic.Close();
            app->engine.Unload();
            app->flyout.Destroy();
            app->pill.Destroy();
            RemoveTrayIcon(hwnd);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void PrintConsole(const wchar_t* text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!hOut || hOut == INVALID_HANDLE_VALUE) return;
    char utf8[2048];
    int n = WideToUtf8(text, utf8, sizeof(utf8));
    if (n > 0) {
        DWORD written = 0;
        WriteFile(hOut, utf8, static_cast<DWORD>(n), &written, nullptr);
    }
}

static int RunCliMode(int argc, wchar_t** argv) {
    AttachConsole(ATTACH_PARENT_PROCESS);
    AppConfig cfg;
    LoadConfig(cfg);

    const wchar_t* inputPath = nullptr;
    bool asSrt = false;
    bool modelOverridden = false;
    for (int i = 1; i < argc; ++i) {
        if (StrEqI(argv[i], L"--srt")) {
            asSrt = true;
        } else if (StrEqI(argv[i], L"--lang") && i + 1 < argc) {
            StrCopy(cfg.language, 32, argv[++i]);
            if (!modelOverridden) StrCopy(cfg.modelFile, MAX_PATH, ModelForLanguage(cfg.language));
        } else if (StrEqI(argv[i], L"--model") && i + 1 < argc) {
            StrCopy(cfg.modelFile, MAX_PATH, argv[++i]);
            modelOverridden = true;
        } else if (argv[i][0] != L'-') {
            inputPath = argv[i];
        }
    }

    if (!inputPath) {
        PrintConsole(L"Usage: TigleASR.exe <audio_file> [--lang en|ur] [--srt]\r\n");
        return 1;
    }

    AsrEngine engine;
    wchar_t err[256] = {};
    if (!engine.EnsureLoaded(cfg.modelFile, cfg.threads, err, 256)) {
        PrintConsole(L"[ERROR] ");
        PrintConsole(err);
        PrintConsole(L"\r\n");
        return 1;
    }

    Utf8Buf outText;
    if (!TranscribeAudioFile(inputPath, engine, cfg.language, cfg.beam, asSrt, outText, err, 256)) {
        outText.Free();
        engine.Unload();
        PrintConsole(L"[ERROR] ");
        PrintConsole(err);
        PrintConsole(L"\r\n");
        return 1;
    }

    wchar_t outPath[MAX_PATH];
    BuildOutputPath(inputPath, asSrt, outPath, MAX_PATH);
    WriteUtf8File(outPath, outText.data ? outText.data : "", outText.len);

    PrintConsole(L"Saved: ");
    PrintConsole(outPath);
    PrintConsole(L"\r\n");
    if (outText.data && outText.len > 0) {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        if (hOut && hOut != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(hOut, outText.data, static_cast<DWORD>(outText.len), &written, nullptr);
            WriteFile(hOut, "\r\n", 2, &written, nullptr);
        }
    }

    outText.Free();
    engine.Unload();
    return 0;
}

} // namespace TigleASR

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    using namespace TigleASR;

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc >= 2) {
        int rc = RunCliMode(argc, argv);
        LocalFree(argv);
        return rc;
    }
    if (argv) LocalFree(argv);

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\TigleASR_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    AppState* app = static_cast<AppState*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(AppState)));
    if (!app) return 1;

    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartupInput gdipIn;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdipIn, nullptr);

    app->hInst = hInst;
    LoadConfig(app->cfg);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kMainClass;
    RegisterClassExW(&wc);

    app->hwnd = CreateWindowExW(0, kMainClass, L"TigleASR", 0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, hInst, app);
    if (!app->hwnd) {
        Gdiplus::GdiplusShutdown(gdiplusToken);
    HeapFree(GetProcessHeap(), 0, app);
        return 1;
    }

    app->hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_TIGLEASR));
    AddTrayIcon(app->hwnd, app->hIcon, app->cfg);
    app->pill.Create(hInst);
    app->flyout.Create(hInst, app->hwnd, &app->cfg);
    RefreshReadyTooltip(*app);
    SyncMouseHook(app->hwnd, app->cfg.mouseChord);

    if (!RegisterHotKey(app->hwnd, kHotkeyId, app->cfg.hotkeyMods, app->cfg.hotkeyVk)) {
        wchar_t hk[64], msg[160];
        FormatHotkeyName(app->cfg.hotkeyMods, app->cfg.hotkeyVk, hk, 64);
        wsprintfW(msg, L"Could not register %s (already in use). Click tray icon -> Redefine.", hk);
        app->flyout.SetStatusText(L"Hotkey Conflict");
        ShowTrayBalloon(app->hwnd, L"TigleASR Hotkey", msg, NIIF_WARNING);
    }

    if (!app->cfg.unloadOnIdle) {
        wchar_t err[256] = {};
        if (!app->engine.EnsureLoaded(app->cfg.modelFile, app->cfg.threads, err, 256)) {
            app->flyout.SetStatusText(L"Model Warning");
            ShowTrayBalloon(app->hwnd, L"TigleASR Model Warning", err, NIIF_WARNING);
        } else {
            app->engine.PrewarmSession(app->cfg.language, app->cfg.beam);
            wchar_t micErr[128] = {};
            app->mic.Prepare(app->hwnd, micErr, 128);
        }
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    HeapFree(GetProcessHeap(), 0, app);
    if (hMutex) CloseHandle(hMutex);
    return static_cast<int>(msg.wParam);
}

extern "C" int WINAPI wWinMainCRTStartup() {
    ExitProcess(static_cast<UINT>(wWinMain(GetModuleHandleW(nullptr), nullptr, nullptr, SW_SHOWDEFAULT)));
}
