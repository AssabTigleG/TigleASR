#include "audio_input.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

namespace TigleASR {

bool MicCapture::Prepare(HWND notifyHwnd, wchar_t* errOut, size_t errCap) {
    if (hWaveIn_) return true;

    WAVEFORMATEX wfx = {};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 1;
    wfx.nSamplesPerSec = kSampleRate;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 2;
    wfx.nAvgBytesPerSec = kSampleRate * 2;

    MMRESULT res = waveInOpen(&hWaveIn_, WAVE_MAPPER, &wfx,
                              reinterpret_cast<DWORD_PTR>(notifyHwnd), 0, CALLBACK_WINDOW);
    if (res != MMSYSERR_NOERROR || !hWaveIn_) {
        StrCopy(errOut, errCap, L"No microphone available or failed to open audio input.");
        hWaveIn_ = nullptr;
        return false;
    }

    HANDLE heap = GetProcessHeap();
    for (int i = 0; i < kNumBufs; ++i) {
        bufs_[i] = static_cast<short*>(HeapAlloc(heap, HEAP_ZERO_MEMORY, kBufSamples * sizeof(short)));
        if (!bufs_[i]) {
            Close();
            StrCopy(errOut, errCap, L"Out of memory allocating audio buffers.");
            return false;
        }
        hdrs_[i] = {};
        hdrs_[i].lpData = reinterpret_cast<LPSTR>(bufs_[i]);
        hdrs_[i].dwBufferLength = kBufSamples * sizeof(short);
        waveInPrepareHeader(hWaveIn_, &hdrs_[i], sizeof(WAVEHDR));
    }
    return true;
}

bool MicCapture::Start(HWND notifyHwnd, wchar_t* errOut, size_t errCap) {
    if (active_) Stop(true);
    if (!Prepare(notifyHwnd, errOut, errCap)) return false;

    stopping_ = false;
    for (int i = 0; i < kNumBufs; ++i) {
        hdrs_[i].dwBytesRecorded = 0;
        waveInAddBuffer(hWaveIn_, &hdrs_[i], sizeof(WAVEHDR));
    }

    if (waveInStart(hWaveIn_) != MMSYSERR_NOERROR) {
        Close();
        StrCopy(errOut, errCap, L"Failed to start microphone capture.");
        return false;
    }

    active_ = true;
    return true;
}

void MicCapture::Stop(bool keepPrepared) {
    stopping_ = true;
    active_ = false;
    if (hWaveIn_) {
        waveInStop(hWaveIn_);
        waveInReset(hWaveIn_);
    }
    if (!keepPrepared) Close();
}

void MicCapture::Close() {
    stopping_ = true;
    active_ = false;
    if (hWaveIn_) {
        waveInStop(hWaveIn_);
        waveInReset(hWaveIn_);
        for (int i = 0; i < kNumBufs; ++i) {
            if (hdrs_[i].dwFlags & WHDR_PREPARED) {
                waveInUnprepareHeader(hWaveIn_, &hdrs_[i], sizeof(WAVEHDR));
            }
        }
        waveInClose(hWaveIn_);
        hWaveIn_ = nullptr;
    }
    HANDLE heap = GetProcessHeap();
    for (int i = 0; i < kNumBufs; ++i) {
        if (bufs_[i]) {
            HeapFree(heap, 0, bufs_[i]);
            bufs_[i] = nullptr;
        }
        hdrs_[i] = {};
    }
}

size_t MicCapture::HandleWimData(LPARAM lParam, float* outFloat, size_t outCap, int* outLevel0to100) {
    WAVEHDR* hdr = reinterpret_cast<WAVEHDR*>(lParam);
    if (!hdr || !active_ || stopping_) return 0;

    size_t samples = hdr->dwBytesRecorded / sizeof(short);
    if (samples > outCap) samples = outCap;
    const short* pcm = reinterpret_cast<const short*>(hdr->lpData);
    int peak = 0;
    for (size_t i = 0; i < samples; ++i) {
        int s = pcm[i];
        int a = s < 0 ? -s : s;
        if (a > peak) peak = a;
        outFloat[i] = static_cast<float>(s) * (1.0f / 32768.0f);
    }
    if (outLevel0to100) {
        int lvl = (peak * 100) / 14000; // boost normal speech visibility
        if (lvl > 100) lvl = 100;
        *outLevel0to100 = lvl;
    }

    if (active_ && !stopping_ && hWaveIn_) {
        hdr->dwBytesRecorded = 0;
        waveInAddBuffer(hWaveIn_, hdr, sizeof(WAVEHDR));
    }
    return samples;
}

bool TranscribeAudioFile(const wchar_t* filePath, AsrEngine& engine, const wchar_t* lang,
                         int beam, bool asSrt, Utf8Buf& outText, wchar_t* errOut, size_t errCap) {
    outText.Clear();
    if (!engine.StartFile(lang, beam, errOut, errCap)) {
        return false;
    }

    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool didCo = SUCCEEDED(hrCo);

    HRESULT hrMf = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(hrMf)) {
        if (didCo) CoUninitialize();
        engine.EndFile();
        StrCopy(errOut, errCap, L"Failed to initialize Windows Media Foundation.");
        return false;
    }

    IMFSourceReader* reader = nullptr;
    HRESULT hr = MFCreateSourceReaderFromURL(filePath, nullptr, &reader);
    if (FAILED(hr) || !reader) {
        MFShutdown();
        if (didCo) CoUninitialize();
        engine.EndFile();
        StrCopy(errOut, errCap, L"Could not open audio file.");
        return false;
    }

    // Select only first audio stream
    reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), TRUE);

    IMFMediaType* outType = nullptr;
    hr = MFCreateMediaType(&outType);
    if (SUCCEEDED(hr)) {
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        outType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        outType->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 1);
        outType->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 16000);
        outType->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        outType->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 2);
        outType->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 32000);
        hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, outType);
        outType->Release();
    }

    if (FAILED(hr)) {
        reader->Release();
        MFShutdown();
        if (didCo) CoUninitialize();
        engine.EndFile();
        StrCopy(errOut, errCap, L"Unsupported audio format or missing codec.");
        return false;
    }

    int srtIdx = 1;
    static constexpr size_t kChunkFloats = 16000; // 1 second
    float* floatBuf = static_cast<float*>(HeapAlloc(GetProcessHeap(), 0, kChunkFloats * sizeof(float)));

    bool decodeOk = (floatBuf != nullptr);
    while (decodeOk) {
        DWORD flags = 0;
        IMFSample* sample = nullptr;
        hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM),
                                0, nullptr, &flags, nullptr, &sample);
        if (FAILED(hr)) {
            decodeOk = false;
            break;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (sample) sample->Release();
            break;
        }
        if (sample) {
            IMFMediaBuffer* buf = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
                BYTE* data = nullptr;
                DWORD len = 0;
                if (SUCCEEDED(buf->Lock(&data, nullptr, &len)) && data && len >= 2) {
                    const short* pcm = reinterpret_cast<const short*>(data);
                    size_t totalSamples = len / sizeof(short);
                    size_t offset = 0;
                    while (offset < totalSamples) {
                        size_t n = totalSamples - offset;
                        if (n > kChunkFloats) n = kChunkFloats;
                        for (size_t i = 0; i < n; ++i) {
                            floatBuf[i] = static_cast<float>(pcm[offset + i]) * (1.0f / 32768.0f);
                        }
                        engine.PushFileAudio(floatBuf, n);
                        while (engine.DrainFileNext(outText, asSrt, srtIdx)) {}
                        offset += n;
                    }
                    buf->Unlock();
                }
                buf->Release();
            }
            sample->Release();
        }
    }

    if (floatBuf) HeapFree(GetProcessHeap(), 0, floatBuf);
    reader->Release();
    MFShutdown();
    if (didCo) CoUninitialize();

    if (decodeOk) {
        engine.FinishFile();
        while (engine.DrainFileNext(outText, asSrt, srtIdx)) {}
    }
    engine.EndFile();
    return decodeOk;
}

} // namespace TigleASR
