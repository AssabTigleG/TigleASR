#pragma once
#include <windows.h>
#include <stdint.h>
#include "strutil.hpp"

namespace TigleASR {

struct tinyasr_models;
struct tinyasr_session;
struct tinyasr_file;

class AsrEngine {
public:
    bool EnsureLoaded(const wchar_t* modelFile, int threads, wchar_t* errOut, size_t errCap);
    void Unload();
    bool IsLoaded() const { return models_ != nullptr; }

    // Live session API
    void PrewarmSession(const wchar_t* lang, int beam);
    bool StartSession(const wchar_t* lang, int beam, wchar_t* errOut, size_t errCap);
    void PushSessionAudio(const float* pcm, size_t count);
    void FinishSession(Utf8Buf& outFinalText);
    void CancelSession();
    void GetLiveText(Utf8Buf& outText) const;
    const Utf8Buf& GetLastCommitDelta() const { return lastCommitDelta_; }

    // File transcription API (16 kHz mono float chunks)
    bool StartFile(const wchar_t* lang, int beam, wchar_t* errOut, size_t errCap);
    void PushFileAudio(const float* pcm, size_t count);
    void FinishFile();
    // Drains next JSON array; appends plain text or SRT cues. Returns false when no more chunks ready.
    bool DrainFileNext(Utf8Buf& outText, bool asSrt, int& srtIndex);
    float GetFileProgress() const;
    void EndFile();

    // Enumerate languages supported by currently loaded model
    uint32_t LangCount() const;
    const char* LangAt(uint32_t idx) const;

private:
    bool LoadDll(wchar_t* errOut, size_t errCap);
    void ProcessSessionEvents(const char* json);

    HMODULE dll_ = nullptr;
    tinyasr_models* models_ = nullptr;
    tinyasr_session* session_ = nullptr;
    tinyasr_session* warmSession_ = nullptr;
    wchar_t warmLang_[32] = {};
    int warmBeam_ = 0;
    tinyasr_file* file_ = nullptr;
    wchar_t loadedModel_[MAX_PATH] = {};

    Utf8Buf committed_;
    Utf8Buf partial_;
    Utf8Buf lastCommitDelta_;

    // Resolved C API function pointers
    using fn_version = uint32_t (*)(void);
    using fn_load_file = tinyasr_models* (*)(const char*, const char*, char*, size_t);
    using fn_set_para_file = int (*)(tinyasr_models*, const char*, char*, size_t);
    using fn_free = void (*)(tinyasr_models*);
    using fn_lang_count = uint32_t (*)(const tinyasr_models*);
    using fn_lang = const char* (*)(const tinyasr_models*, uint32_t);
    using fn_set_threads = void (*)(tinyasr_models*, uint32_t);
    using fn_sess_new = tinyasr_session* (*)(const tinyasr_models*, const char*, double(*)(void), uint32_t, int, char*, size_t);
    using fn_sess_push = const char* (*)(tinyasr_session*, const float*, size_t);
    using fn_sess_finish = const char* (*)(tinyasr_session*);
    using fn_sess_free = void (*)(tinyasr_session*);
    using fn_file_new = tinyasr_file* (*)(const tinyasr_models*, const char*, uint32_t, char*, size_t);
    using fn_file_push = void (*)(tinyasr_file*, const float*, size_t);
    using fn_file_finish = void (*)(tinyasr_file*);
    using fn_file_next = const char* (*)(tinyasr_file*);
    using fn_file_progress = float (*)(const tinyasr_file*);
    using fn_file_free = void (*)(tinyasr_file*);

    fn_version pVersion_ = nullptr;
    fn_load_file pLoadFile_ = nullptr;
    fn_set_para_file pSetParaFile_ = nullptr;
    fn_free pFree_ = nullptr;
    fn_lang_count pLangCount_ = nullptr;
    fn_lang pLang_ = nullptr;
    fn_set_threads pSetThreads_ = nullptr;
    fn_sess_new pSessNew_ = nullptr;
    fn_sess_push pSessPush_ = nullptr;
    fn_sess_finish pSessFinish_ = nullptr;
    fn_sess_free pSessFree_ = nullptr;
    fn_file_new pFileNew_ = nullptr;
    fn_file_push pFilePush_ = nullptr;
    fn_file_finish pFileFinish_ = nullptr;
    fn_file_next pFileNext_ = nullptr;
    fn_file_progress pFileProgress_ = nullptr;
    fn_file_free pFileFree_ = nullptr;
};

} // namespace TigleASR
