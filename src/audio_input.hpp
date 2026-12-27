#pragma once
#include <windows.h>
#include <mmsystem.h>
#include "asr_engine.hpp"

namespace TigleASR {

class MicCapture {
public:
    static constexpr int kSampleRate = 16000;
    static constexpr int kBufSamples = 320; // 20 ms per buffer for ultra-low latency
    static constexpr int kNumBufs = 8;

    bool Prepare(HWND notifyHwnd, wchar_t* errOut, size_t errCap);
    bool Start(HWND notifyHwnd, wchar_t* errOut, size_t errCap);
    void Stop(bool keepPrepared = true);
    void Close();
    bool IsActive() const { return active_; }

    // Called from WndProc on MM_WIM_DATA; converts PCM16 -> float and returns sample count.
    size_t HandleWimData(LPARAM lParam, float* outFloat, size_t outCap, int* outLevel0to100 = nullptr);

private:
    HWAVEIN hWaveIn_ = nullptr;
    WAVEHDR hdrs_[kNumBufs] = {};
    short* bufs_[kNumBufs] = {};
    bool active_ = false;
    bool stopping_ = false;
};

// Decodes any Windows-supported audio/video file to 16 kHz mono float via Media Foundation
// and transcribes it using AsrEngine::StartFile / PushFileAudio / FinishFile / DrainFileNext.
bool TranscribeAudioFile(const wchar_t* filePath, AsrEngine& engine, const wchar_t* lang,
                         int beam, bool asSrt, Utf8Buf& outText, wchar_t* errOut, size_t errCap);

} // namespace TigleASR
