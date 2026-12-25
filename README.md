# CHIPPY — Native Windows C++ Chiptune Tracker

A dark, old-school pixel-art tracker written in **native Windows C++17** (Win32 API + software-rendered 32-bit DIB pixel framebuffer + `winmm` waveOut audio, zero external runtime dependencies).

## Features

- **4 Base Consoles with Real Hardware Limits**
  - **NES (Ricoh 2A03)**: 2 Pulse (12.5/25/50/75% duty, 4-bit volume), 1 Triangle (32-step quantized), 1 Noise (15-bit LFSR), 1 DPCM (1-bit delta) — strict 5-channel base limit.
  - **SNES (SPC700 / S-DSP)**: 8 ADPCM voices with **real 64KB ARAM limit**, SoundFont (`.sf2`) loader, and real **BRR compression** (16 samples → 9 bytes).
  - **Genesis / Mega Drive (YM2612 + SN76489)**: 6 FM 4-operator channels (algorithms 0–7, feedback, multipliers, ADSR) + 3 PSG square + 1 PSG noise with 4-bit logarithmic attenuation.
  - **PC Engine / TurboGrafx-16 (HuC6280)**: 6 channels with 32-sample × 5-bit wavetable RAM + noise mode.
- **Mix-and-Match Addon Chips on ANY Console**
  - VRC6, VRC7, FDS, MMC5, N163, S5B, **Sega CD (RF5C164, 8 PCM)**, **32X Stereo PWM**, **SNES MSU-1**, **PCE CD ADPCM**, and **Konami SCC** — all freely toggleable on any console.
- **Smart MIDI-to-Chiptune Import**
  - Parses Standard MIDI Files (`.mid` / `.midi`, Format 0 & 1), reads General MIDI program numbers and drum channel (ch 10), and automatically creates matching chiptune patches (duty cycle, FM algorithm, 32-sample wavetable, ADSR envelope).
  - Tracks **dropped notes** whenever polyphony exceeds the active console + addon channel limit.
- **Console Game Music Import**
  - `.nsf` (NES Sound Format — auto-enables VRC6/VRC7/FDS/MMC5/N163/S5B flags from header)
  - `.spc` (SNES SPC700 — reads metadata and measures 64KB ARAM usage)
  - `.vgm` (Genesis / SMS / PC Engine / NES / Sega CD — parses YM2612 & SN76489 commands into patterns)
  - `.hes` (PC Engine Sound Format)
- **Dark Pixel-Art UI (No Smoothing)**
  - Crisp 640×400 internal framebuffer with custom 8×8 bitmap font, hard 1px beveled dark panels, integer nearest-neighbor 2× scaling (`StretchDIBits` `COLORONCOLOR`), pattern editor, live phosphor-green oscilloscope, and hardware limit meters.

## Building on Windows

### Option 1: One-click script (MinGW-w64 or MSVC)
```bat
build_windows.bat
```
Outputs `Chippy.exe`.

### Option 2: CMake
```bat
cmake -B build
cmake --build build --config Release
```

## CLI Tool (Windows / Linux / macOS)

```bash
make
./chippy_cli --in song.mid --console snes --sf2 bank.sf2 --addon SEGACD --wav out.wav --bmp ui.bmp
```
