# TigleASR

Ultra-lightweight, zero-CRT native Win32 C++20 offline speech recognition & push-to-talk dictation utility for **English** and **Urdu**, powered by [`dkaraush/tinyasr`](https://github.com/dkaraush/tinyasr) (INT4 quantized models + Silero VAD).

## Features

- **Zero-CRT Native Win32 Host**: [`TigleASR.exe`](bin/TigleASR.exe) is ~51 KB, compiled with `/NODEFAULTLIB` and OS DLLs only; [`tinyasr.dll`](bin/tinyasr.dll) (~1.1 MB) is loaded on demand and can be unloaded when idle.
- **Hold-to-Talk & Auto-Paste**: Hold **`Alt + A`** (or hold the **Hold to Dictate** button in the tray panel), speak, and release to automatically transcribe, copy to clipboard, and paste into the active window. Includes a **Hold-Talk / Toggle** mode switch.
- **English & Urdu Support**: Dedicated `English (en)` (`en-es-it-pt.tzf`) and `Urdu (ur)` (`hi-mr-ur.tzf`) language pills that automatically switch models.
- **Live Key Redefinition**: Click **Redefine** in the dark-mode tray panel (or tray menu) to bind any custom hotkey, with conflict detection and `TigleASR.ini` persistence.
- **Audio/Video File Transcription**: Transcribe `.wav`, `.mp3`, `.m4a`, `.aac`, `.flac`, `.ogg`, `.wma`, `.mp4`, or `.mkv` via Windows Media Foundation to `.txt` or timestamped `.srt` subtitles (GUI or CLI).

## CLI Usage

```powershell
.\TigleASR.exe audio.mp3 --lang en
.\TigleASR.exe audio.wav --lang ur --srt
```

## Building from Source

1. Build `tinyasr.dll` (requires Rust):
   ```powershell
   git clone --depth 1 https://github.com/dkaraush/tinyasr.git third_party\tinyasr
   cd third_party\tinyasr
   cargo rustc --release --features c-api --crate-type cdylib
   copy target\release\tinyasr.dll ..\..\bin\tinyasr.dll
   ```
2. Build `TigleASR.exe` (MSVC x64):
   ```powershell
   .\build.bat
   ```
3. Place `silero_vad.onnx`, `tinypar.tpar`, `en-es-it-pt.tzf`, and `hi-mr-ur.tzf` in `bin\models\`.

## License

Licensed under **GNU General Public License v3.0 or later** ([`LICENSE`](LICENSE)), matching [`dkaraush/tinyasr`](https://github.com/dkaraush/tinyasr).
