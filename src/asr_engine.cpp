#include "asr_engine.hpp"
#include "config.hpp"

namespace TigleASR {

static void AppendCodepointUtf8(Utf8Buf& buf, unsigned int cp) {
    if (cp < 0x80) {
        buf.AppendChar(static_cast<char>(cp));
    } else if (cp < 0x800) {
        buf.AppendChar(static_cast<char>(0xC0 | (cp >> 6)));
        buf.AppendChar(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        buf.AppendChar(static_cast<char>(0xE0 | (cp >> 12)));
        buf.AppendChar(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        buf.AppendChar(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        buf.AppendChar(static_cast<char>(0xF0 | (cp >> 18)));
        buf.AppendChar(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        buf.AppendChar(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        buf.AppendChar(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

static int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static const char* SkipWs(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    return p;
}

// Parses a JSON string starting at opening quote `"`. Advances p past closing `"`.
static bool ParseJsonString(const char*& p, Utf8Buf& out) {
    p = SkipWs(p);
    if (*p != '"') return false;
    ++p;
    while (*p && *p != '"') {
        if (*p == '\\') {
            ++p;
            char esc = *p;
            if (!esc) break;
            ++p;
            if (esc == '"' || esc == '\\' || esc == '/') out.AppendChar(esc);
            else if (esc == 'n') out.AppendChar('\n');
            else if (esc == 'r') out.AppendChar('\r');
            else if (esc == 't') out.AppendChar('\t');
            else if (esc == 'u') {
                unsigned int cp = 0;
                bool ok = true;
                for (int i = 0; i < 4; ++i) {
                    int hv = p[i] ? HexVal(p[i]) : -1;
                    if (hv < 0) { ok = false; break; }
                    cp = (cp << 4) | static_cast<unsigned int>(hv);
                }
                if (ok) {
                    p += 4;
                    AppendCodepointUtf8(out, cp);
                }
            }
        } else {
            out.AppendChar(*p++);
        }
    }
    if (*p == '"') ++p;
    return true;
}

// Skips any JSON value (object, array, string, number, bool, null).
static void SkipJsonValue(const char*& p) {
    p = SkipWs(p);
    if (*p == '"') {
        Utf8Buf dummy;
        ParseJsonString(p, dummy);
        dummy.Free();
    } else if (*p == '{' || *p == '[') {
        char open = *p++;
        char close = (open == '{') ? '}' : ']';
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '"') {
                Utf8Buf dummy;
                ParseJsonString(p, dummy);
                dummy.Free();
            } else {
                if (*p == open) ++depth;
                else if (*p == close) --depth;
                ++p;
            }
        }
    } else {
        while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
            ++p;
        }
    }
}

static double ParseJsonDouble(const char*& p) {
    p = SkipWs(p);
    bool neg = false;
    if (*p == '-') { neg = true; ++p; }
    double val = 0.0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10.0 + (*p - '0');
        ++p;
    }
    if (*p == '.') {
        ++p;
        double frac = 0.1;
        while (*p >= '0' && *p <= '9') {
            val += (*p - '0') * frac;
            frac *= 0.1;
            ++p;
        }
    }
    return neg ? -val : val;
}

static void AppendWordText(Utf8Buf& dst, const char* word) {
    if (!word || word[0] == '\0') return;
    if (word[0] == '\n') {
        dst.Append(word);
        return;
    }
    if (dst.len > 0) {
        char last = dst.data[dst.len - 1];
        if (last != ' ' && last != '\n' && last != '\t') {
            dst.AppendChar(' ');
        }
    }
    dst.Append(word);
}

// Extracts words from a JSON array: [{"text":"...", "start":..., "end":...}, ...]
static void ExtractWordsArray(const char*& p, Utf8Buf& dst, bool isSrt = false, Utf8Buf* srtOut = nullptr, int* srtIdx = nullptr) {
    p = SkipWs(p);
    if (*p != '[') { SkipJsonValue(p); return; }
    ++p;

    Utf8Buf cueText;
    double cueStart = -1.0;
    double cueEnd = 0.0;
    int cueWords = 0;

    auto flushCue = [&]() {
        if (!isSrt || !srtOut || !srtIdx || cueText.len == 0) return;
        if (cueStart < 0.0) cueStart = 0.0;
        if (cueEnd < cueStart) cueEnd = cueStart + 0.5;
        int sMs = static_cast<int>(cueStart * 1000.0 + 0.5);
        int eMs = static_cast<int>(cueEnd * 1000.0 + 0.5);
        char hdr[96];
        wsprintfA(hdr, "%d\r\n%02d:%02d:%02d,%03d --> %02d:%02d:%02d,%03d\r\n",
                  (*srtIdx)++,
                  sMs / 3600000, (sMs / 60000) % 60, (sMs / 1000) % 60, sMs % 1000,
                  eMs / 3600000, (eMs / 60000) % 60, (eMs / 1000) % 60, eMs % 1000);
        srtOut->Append(hdr);
        srtOut->AppendN(cueText.data, cueText.len);
        srtOut->Append("\r\n\r\n");
        cueText.Clear();
        cueStart = -1.0;
        cueEnd = 0.0;
        cueWords = 0;
    };

    while (*p) {
        p = SkipWs(p);
        if (*p == ']') { ++p; break; }
        if (*p == ',') { ++p; continue; }
        if (*p != '{') { SkipJsonValue(p); continue; }
        ++p;

        Utf8Buf wtext;
        double ws = -1.0, we = -1.0;
        while (*p) {
            p = SkipWs(p);
            if (*p == '}') { ++p; break; }
            if (*p == ',') { ++p; continue; }
            Utf8Buf key;
            if (!ParseJsonString(p, key)) { ++p; continue; }
            p = SkipWs(p);
            if (*p == ':') ++p;
            if (key.data && StrEqA(key.data, "text")) {
                ParseJsonString(p, wtext);
            } else if (key.data && StrEqA(key.data, "start")) {
                ws = ParseJsonDouble(p);
            } else if (key.data && StrEqA(key.data, "end")) {
                we = ParseJsonDouble(p);
            } else {
                SkipJsonValue(p);
            }
            key.Free();
        }

        if (wtext.data && wtext.len > 0) {
            if (isSrt) {
                if (wtext.data[0] == '\n') {
                    flushCue();
                } else {
                    if (cueStart < 0.0 && ws >= 0.0) cueStart = ws;
                    if (we >= 0.0) cueEnd = we;
                    AppendWordText(cueText, wtext.data);
                    ++cueWords;
                    char lastCh = wtext.data[wtext.len - 1];
                    if (cueWords >= 10 || lastCh == '.' || lastCh == '?' || lastCh == '!') {
                        flushCue();
                    }
                }
            } else {
                AppendWordText(dst, wtext.data);
            }
        }
        wtext.Free();
    }

    flushCue();
    cueText.Free();
}

bool AsrEngine::LoadDll(wchar_t* errOut, size_t errCap) {
    if (dll_) return true;

    wchar_t dllPath[MAX_PATH];
    GetExeDir(dllPath, MAX_PATH);
    StrCat(dllPath, MAX_PATH, L"\\tinyasr.dll");

    dll_ = LoadLibraryW(dllPath);
    if (!dll_) {
        dll_ = LoadLibraryW(L"tinyasr.dll");
    }
    if (!dll_) {
        StrCopy(errOut, errCap, L"Failed to load tinyasr.dll next to TigleASR.exe.");
        return false;
    }

    auto resolve = [&](const char* name) -> FARPROC {
        return GetProcAddress(dll_, name);
    };

    pVersion_     = reinterpret_cast<fn_version>(resolve("tinyasr_version"));
    pLoadFile_    = reinterpret_cast<fn_load_file>(resolve("tinyasr_load_file"));
    pSetParaFile_ = reinterpret_cast<fn_set_para_file>(resolve("tinyasr_set_para_file"));
    pFree_        = reinterpret_cast<fn_free>(resolve("tinyasr_free"));
    pLangCount_   = reinterpret_cast<fn_lang_count>(resolve("tinyasr_lang_count"));
    pLang_        = reinterpret_cast<fn_lang>(resolve("tinyasr_lang"));
    pSetThreads_  = reinterpret_cast<fn_set_threads>(resolve("tinyasr_set_threads"));
    pSessNew_     = reinterpret_cast<fn_sess_new>(resolve("tinyasr_session_new"));
    pSessPush_    = reinterpret_cast<fn_sess_push>(resolve("tinyasr_session_push"));
    pSessFinish_  = reinterpret_cast<fn_sess_finish>(resolve("tinyasr_session_finish"));
    pSessFree_    = reinterpret_cast<fn_sess_free>(resolve("tinyasr_session_free"));
    pFileNew_     = reinterpret_cast<fn_file_new>(resolve("tinyasr_file_new"));
    pFilePush_    = reinterpret_cast<fn_file_push>(resolve("tinyasr_file_push"));
    pFileFinish_  = reinterpret_cast<fn_file_finish>(resolve("tinyasr_file_finish"));
    pFileNext_    = reinterpret_cast<fn_file_next>(resolve("tinyasr_file_next"));
    pFileProgress_= reinterpret_cast<fn_file_progress>(resolve("tinyasr_file_progress"));
    pFileFree_    = reinterpret_cast<fn_file_free>(resolve("tinyasr_file_free"));

    if (!pLoadFile_ || !pFree_ || !pSessNew_ || !pSessPush_ || !pSessFinish_ || !pSessFree_ ||
        !pFileNew_ || !pFilePush_ || !pFileFinish_ || !pFileNext_ || !pFileFree_) {
        FreeLibrary(dll_);
        dll_ = nullptr;
        StrCopy(errOut, errCap, L"tinyasr.dll is missing required C-API exports.");
        return false;
    }
    return true;
}

bool AsrEngine::EnsureLoaded(const wchar_t* modelFile, int threads, wchar_t* errOut, size_t errCap) {
    if (!LoadDll(errOut, errCap)) return false;

    if (models_ && StrEqI(loadedModel_, modelFile)) {
        if (pSetThreads_) pSetThreads_(models_, static_cast<uint32_t>(threads));
        return true;
    }

    if (models_) {
        pFree_(models_);
        models_ = nullptr;
        loadedModel_[0] = L'\0';
    }

    wchar_t exeDir[MAX_PATH];
    GetExeDir(exeDir, MAX_PATH);

    wchar_t asrW[MAX_PATH], vadW[MAX_PATH], parW[MAX_PATH];
    wsprintfW(asrW, L"%s\\models\\%s", exeDir, modelFile);
    wsprintfW(vadW, L"%s\\models\\silero_vad.onnx", exeDir);
    wsprintfW(parW, L"%s\\models\\tinypar.tpar", exeDir);

    char asrA[MAX_PATH * 3], vadA[MAX_PATH * 3], parA[MAX_PATH * 3];
    WideToUtf8(asrW, asrA, sizeof(asrA));
    WideToUtf8(vadW, vadA, sizeof(vadA));
    WideToUtf8(parW, parA, sizeof(parA));

    char errA[512] = {};
    models_ = pLoadFile_(asrA, vadA, errA, sizeof(errA));
    if (!models_) {
        if (errA[0]) Utf8ToWide(errA, errOut, static_cast<int>(errCap));
        else StrCopy(errOut, errCap, L"Failed to load ASR model or silero_vad.onnx.");
        return false;
    }

    if (pSetParaFile_ && GetFileAttributesW(parW) != INVALID_FILE_ATTRIBUTES) {
        char parErr[256] = {};
        pSetParaFile_(models_, parA, parErr, sizeof(parErr));
    }

    if (pSetThreads_) {
        pSetThreads_(models_, static_cast<uint32_t>(threads));
    }

    StrCopy(loadedModel_, MAX_PATH, modelFile);
    return true;
}

void AsrEngine::Unload() {
    CancelSession();
    if (warmSession_ && pSessFree_) {
        pSessFree_(warmSession_);
    }
    warmSession_ = nullptr;
    warmLang_[0] = L'\0';
    EndFile();
    if (models_ && pFree_) {
        pFree_(models_);
    }
    models_ = nullptr;
    loadedModel_[0] = L'\0';
    if (dll_) {
        FreeLibrary(dll_);
        dll_ = nullptr;
    }
    committed_.Free();
    partial_.Free();
    lastCommitDelta_.Free();
}

void AsrEngine::ProcessSessionEvents(const char* json) {
    if (!json) return;
    const char* p = SkipWs(json);
    if (*p != '[') return;
    ++p;

    while (*p) {
        p = SkipWs(p);
        if (*p == ']') break;
        if (*p == ',') { ++p; continue; }
        if (*p != '{') { SkipJsonValue(p); continue; }
        ++p;

        Utf8Buf evType;
        Utf8Buf openText, tailText, wordsText;
        while (*p) {
            p = SkipWs(p);
            if (*p == '}') { ++p; break; }
            if (*p == ',') { ++p; continue; }
            Utf8Buf key;
            if (!ParseJsonString(p, key)) { ++p; continue; }
            p = SkipWs(p);
            if (*p == ':') ++p;

            if (key.data && StrEqA(key.data, "type")) {
                ParseJsonString(p, evType);
            } else if (key.data && StrEqA(key.data, "words")) {
                ExtractWordsArray(p, wordsText);
            } else if (key.data && StrEqA(key.data, "open")) {
                ExtractWordsArray(p, openText);
            } else if (key.data && StrEqA(key.data, "tail")) {
                ExtractWordsArray(p, tailText);
            } else {
                SkipJsonValue(p);
            }
            key.Free();
        }

        if (evType.data) {
            if (StrEqA(evType.data, "commit")) {
                if (wordsText.data && wordsText.len > 0) {
                    size_t prevLen = committed_.len;
                    AppendWordText(committed_, wordsText.data);
                    if (committed_.len > prevLen) {
                        lastCommitDelta_.AppendN(committed_.data + prevLen, committed_.len - prevLen);
                    }
                }
                partial_.Clear();
            } else if (StrEqA(evType.data, "replace")) {
                committed_.Clear();
                if (wordsText.data && wordsText.len > 0) {
                    committed_.AppendN(wordsText.data, wordsText.len);
                }
                partial_.Clear();
            } else if (StrEqA(evType.data, "partial")) {
                partial_.Clear();
                if (openText.data && openText.len > 0) AppendWordText(partial_, openText.data);
                if (tailText.data && tailText.len > 0) AppendWordText(partial_, tailText.data);
            }
        }

        evType.Free();
        openText.Free();
        tailText.Free();
        wordsText.Free();
    }
}

void AsrEngine::PrewarmSession(const wchar_t* lang, int beam) {
    if (!models_ || !pSessNew_ || !pSessPush_) return;
    if (warmSession_) {
        if (StrEqI(warmLang_, lang) && warmBeam_ == beam) return;
        pSessFree_(warmSession_);
        warmSession_ = nullptr;
    }
    char langA[64], errA[128] = {};
    WideToUtf8(lang, langA, sizeof(langA));
    warmSession_ = pSessNew_(models_, langA, nullptr, static_cast<uint32_t>(beam), 0, errA, sizeof(errA));
    if (warmSession_) {
        StrCopy(warmLang_, 32, lang);
        warmBeam_ = beam;
        // Prime VAD/fbank state with 150 ms of silence
        float lead[2400] = {};
        pSessPush_(warmSession_, lead, 2400);
    }
}

bool AsrEngine::StartSession(const wchar_t* lang, int beam, wchar_t* errOut, size_t errCap) {
    CancelSession();
    if (!models_) {
        StrCopy(errOut, errCap, L"ASR model not loaded.");
        return false;
    }
    committed_.Clear();
    partial_.Clear();
    if (warmSession_ && StrEqI(warmLang_, lang) && warmBeam_ == beam) {
        session_ = warmSession_;
        warmSession_ = nullptr;
        warmLang_[0] = L'\0';
        return true;
    }
    char langA[64], errA[512] = {};
    WideToUtf8(lang, langA, sizeof(langA));
    session_ = pSessNew_(models_, langA, nullptr, static_cast<uint32_t>(beam), 0, errA, sizeof(errA));
    if (!session_) {
        if (errA[0]) Utf8ToWide(errA, errOut, static_cast<int>(errCap));
        else StrCopy(errOut, errCap, L"Failed to start ASR session.");
        return false;
    }
    float lead[2400] = {};
    pSessPush_(session_, lead, 2400);
    return true;
}

void AsrEngine::PushSessionAudio(const float* pcm, size_t count) {
    lastCommitDelta_.Clear();
    if (!session_ || !pcm || count == 0) return;
    const char* json = pSessPush_(session_, pcm, count);
    ProcessSessionEvents(json);
}

void AsrEngine::FinishSession(Utf8Buf& outFinalText) {
    outFinalText.Clear();
    lastCommitDelta_.Clear();
    if (!session_) return;
    const char* json = pSessFinish_(session_);
    ProcessSessionEvents(json);
    if (committed_.data && committed_.len > 0) {
        outFinalText.AppendN(committed_.data, committed_.len);
    }
    if (partial_.data && partial_.len > 0) {
        AppendWordText(outFinalText, partial_.data);
    }
    pSessFree_(session_);
    session_ = nullptr;
}

void AsrEngine::CancelSession() {
    if (session_ && pSessFree_) {
        pSessFree_(session_);
    }
    session_ = nullptr;
    committed_.Clear();
    partial_.Clear();
    lastCommitDelta_.Clear();
}

void AsrEngine::GetLiveText(Utf8Buf& outText) const {
    outText.Clear();
    if (committed_.data && committed_.len > 0) {
        outText.AppendN(committed_.data, committed_.len);
    }
    if (partial_.data && partial_.len > 0) {
        AppendWordText(outText, partial_.data);
    }
}

bool AsrEngine::StartFile(const wchar_t* lang, int beam, wchar_t* errOut, size_t errCap) {
    EndFile();
    if (!models_) {
        StrCopy(errOut, errCap, L"ASR model not loaded.");
        return false;
    }
    char langA[64], errA[512] = {};
    WideToUtf8(lang, langA, sizeof(langA));
    file_ = pFileNew_(models_, langA, static_cast<uint32_t>(beam), errA, sizeof(errA));
    if (!file_) {
        if (errA[0]) Utf8ToWide(errA, errOut, static_cast<int>(errCap));
        else StrCopy(errOut, errCap, L"Failed to start file transcription.");
        return false;
    }
    return true;
}

void AsrEngine::PushFileAudio(const float* pcm, size_t count) {
    if (file_ && pcm && count > 0) pFilePush_(file_, pcm, count);
}

void AsrEngine::FinishFile() {
    if (file_) pFileFinish_(file_);
}

bool AsrEngine::DrainFileNext(Utf8Buf& outText, bool asSrt, int& srtIndex) {
    if (!file_) return false;
    const char* json = pFileNext_(file_);
    if (!json) return false;
    const char* p = json;
    if (asSrt) {
        Utf8Buf dummy;
        ExtractWordsArray(p, dummy, true, &outText, &srtIndex);
        dummy.Free();
    } else {
        ExtractWordsArray(p, outText, false, nullptr, nullptr);
    }
    return true;
}

float AsrEngine::GetFileProgress() const {
    return (file_ && pFileProgress_) ? pFileProgress_(file_) : -1.0f;
}

void AsrEngine::EndFile() {
    if (file_ && pFileFree_) pFileFree_(file_);
    file_ = nullptr;
}

uint32_t AsrEngine::LangCount() const {
    return (models_ && pLangCount_) ? pLangCount_(models_) : 0;
}

const char* AsrEngine::LangAt(uint32_t idx) const {
    return (models_ && pLang_) ? pLang_(models_, idx) : nullptr;
}

} // namespace TigleASR
