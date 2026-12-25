#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <commdlg.h>
#include <atomic>
#include <thread>
#include <vector>
#include <string>

#include "../core/Types.h"
#include "../core/ConsoleLimits.h"
#include "../core/ChipEngine.h"
#include "../io/MidiParser.h"
#include "../io/Sf2Loader.h"
#include "../io/GameMusicImporter.h"
#include "../io/WavWriter.h"
#include "../ui/PixelCanvas.h"
#include "../ui/TrackerUI.h"

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

using namespace chippy;

static constexpr int kScale = 2;
static constexpr int kWinW = TrackerUI::kWidth * kScale;
static constexpr int kWinH = TrackerUI::kHeight * kScale;

static Song gSong;
static ChipEngine gEngine(44100);
static PixelCanvas gCanvas(TrackerUI::kWidth, TrackerUI::kHeight);
static TrackerUI* gUI = nullptr;
static std::atomic<bool> gAudioRunning{true};

static std::string wideToUtf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(sz - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, s.data(), sz, nullptr, nullptr);
    return s;
}

static bool openFileDialog(HWND hwnd, const wchar_t* filter, std::string& outPath) {
    wchar_t fileBuf[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        outPath = wideToUtf8(fileBuf);
        return true;
    }
    return false;
}

static bool saveFileDialog(HWND hwnd, const wchar_t* filter, const wchar_t* defExt, std::string& outPath) {
    wchar_t fileBuf[MAX_PATH] = L"output.wav";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_OVERWRITEPROMPT;
    if (GetSaveFileNameW(&ofn)) {
        outPath = wideToUtf8(fileBuf);
        return true;
    }
    return false;
}

static void initDemoSong() {
    gSong = Song{};
    gSong.title = "CHIPPY DEMO";
    gSong.console = ConsoleType::NES;
    gSong.bpm = 138;
    gSong.channels = buildChannelList(gSong.console, gSong.addons);
    gSong.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(80, false, ConsoleType::NES));
    gSong.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(33, false, ConsoleType::NES));
    gSong.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(0, true, ConsoleType::NES));

    Pattern pat;
    pat.name = "DEMO";
    pat.rows = 32;
    pat.channels = static_cast<int>(gSong.channels.size());
    pat.cells.resize(pat.rows * pat.channels);

    const uint8_t melody[] = {60,64,67,72, 71,67,64,60, 62,65,69,74, 72,67,64,67};
    const uint8_t bass[]   = {36,0,36,0, 43,0,43,0, 41,0,41,0, 43,0,43,0};
    for (int i = 0; i < 16; ++i) {
        int r = i * 2;
        pat.at(r, 0) = { melody[i], 0, 110, 0, 0 };
        if (bass[i] > 0) pat.at(r, 2) = { bass[i], 1, 120, 0, 0 };
        if (i % 2 == 0)  pat.at(r, 3) = { 36, 2, 100, 0, 0 };
    }
    gSong.patterns.push_back(std::move(pat));
    gSong.orderList.push_back(0);
    gEngine.setSong(&gSong);
}

static void audioThreadProc() {
    WAVEFORMATEX wfx = {};
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = 44100;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 4;
    wfx.nAvgBytesPerSec = 44100 * 4;

    HWAVEOUT hwo = nullptr;
    if (waveOutOpen(&hwo, WAVE_MAPPER, &wfx, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        return;
    }

    constexpr int kBufFrames = 1024;
    constexpr int kNumBufs = 3;
    std::vector<int16_t> pcm[kNumBufs];
    WAVEHDR hdr[kNumBufs] = {};

    for (int i = 0; i < kNumBufs; ++i) {
        pcm[i].assign(kBufFrames * 2, 0);
        hdr[i].lpData = reinterpret_cast<LPSTR>(pcm[i].data());
        hdr[i].dwBufferLength = kBufFrames * 4;
        waveOutPrepareHeader(hwo, &hdr[i], sizeof(WAVEHDR));
        waveOutWrite(hwo, &hdr[i], sizeof(WAVEHDR));
    }

    while (gAudioRunning.load()) {
        for (int i = 0; i < kNumBufs; ++i) {
            if (hdr[i].dwFlags & WHDR_DONE) {
                gEngine.renderStereo(pcm[i].data(), kBufFrames);
                waveOutWrite(hwo, &hdr[i], sizeof(WAVEHDR));
            }
        }
        Sleep(2);
    }

    waveOutReset(hwo);
    for (int i = 0; i < kNumBufs; ++i) {
        waveOutUnprepareHeader(hwo, &hdr[i], sizeof(WAVEHDR));
    }
    waveOutClose(hwo);
}

static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_LBUTTONDOWN: {
            int px = LOWORD(lp) / kScale;
            int py = HIWORD(lp) / kScale;
            if (gUI) gUI->onClick(px, py);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN: {
            if (!gUI) return 0;
            if (wp == VK_SPACE) {
                gEngine.setPlaying(!gEngine.isPlaying());
                gUI->setStatus(gEngine.isPlaying() ? "PLAYING..." : "STOPPED");
            } else if (wp == VK_UP)    { gUI->moveCursor(-1, 0); }
            else if (wp == VK_DOWN)    { gUI->moveCursor(1, 0); }
            else if (wp == VK_LEFT)    { gUI->moveCursor(0, -1); }
            else if (wp == VK_RIGHT)   { gUI->moveCursor(0, 1); }
            else if (wp == VK_PRIOR)   { gUI->moveCursor(-8, 0); }
            else if (wp == VK_NEXT)    { gUI->moveCursor(8, 0); }
            else if (wp == VK_DELETE || wp == VK_BACK) { gUI->clearCell(); }
            else if (wp == VK_INSERT)  { gUI->enterNote(255); }
            else if (wp == VK_F1)      { gUI->switchConsole(ConsoleType::NES); }
            else if (wp == VK_F2)      { gUI->switchConsole(ConsoleType::SNES); }
            else if (wp == VK_F3)      { gUI->switchConsole(ConsoleType::Genesis); }
            else if (wp == VK_F4)      { gUI->switchConsole(ConsoleType::PCEngine); }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_CHAR: {
            if (gUI && wp >= 32 && wp < 127 && wp != ' ') {
                gUI->onKeyChar(static_cast<char>(wp));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_TIMER: {
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (gUI) gUI->render(gCanvas);

            BITMAPINFO bmi = {};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = TrackerUI::kWidth;
            bmi.bmiHeader.biHeight = -TrackerUI::kHeight; // top-down
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            // Integer nearest-neighbor pixel-art scaling (no smoothing!)
            SetStretchBltMode(hdc, COLORONCOLOR);
            StretchDIBits(hdc, 0, 0, kWinW, kWinH,
                          0, 0, TrackerUI::kWidth, TrackerUI::kHeight,
                          gCanvas.data(), &bmi, DIB_RGB_COLORS, SRCCOPY);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DESTROY: {
            gAudioRunning.store(false);
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nShow) {
    initDemoSong();
    TrackerUI ui(gSong, gEngine);
    gUI = &ui;

    const wchar_t* kCls = L"ChippyTrackerWnd";
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kCls;
    RegisterClassExW(&wc);

    RECT rc = {0, 0, kWinW, kWinH};
    AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

    HWND hwnd = CreateWindowExW(
        0, kCls, L"CHIPPY - Native Chiptune Tracker (NES / SNES / GENESIS / PCE)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInst, nullptr);

    ui.onRequestOpenSong = [hwnd, &ui]() {
        std::string path;
        if (openFileDialog(hwnd,
            L"All Supported\0*.mid;*.midi;*.nsf;*.spc;*.vgm;*.hes\0MIDI\0*.mid;*.midi\0Console Music\0*.nsf;*.spc;*.vgm;*.hes\0\0",
            path)) {
            std::string err;
            Song loaded;
            loaded.console = gSong.console;
            loaded.addons = gSong.addons;
            if (GameMusicImporter::importAuto(path, loaded, err)) {
                gSong = std::move(loaded);
                gEngine.setSong(&gSong);
                ui.setStatus("LOADED: " + gSong.title + " | CH:" + std::to_string(gSong.channels.size()) +
                             " DROP:" + std::to_string(gSong.droppedNotes));
            } else {
                ui.setStatus("ERR: " + err);
            }
        }
    };

    ui.onRequestLoadSf2 = [hwnd, &ui]() {
        std::string path;
        if (openFileDialog(hwnd, L"SoundFont (*.sf2)\0*.sf2\0All Files\0*.*\0\0", path)) {
            Sf2LoadResult res;
            std::string err;
            if (Sf2Loader::loadSoundFontIntoSong(path, gSong, res, err)) {
                ui.setStatus("SF2: +" + std::to_string(res.samplesLoaded) + " BRR, SKIP:" +
                             std::to_string(res.samplesSkippedAramLimit) + " ARAM:" +
                             std::to_string(res.aramBytesUsed) + "/65536");
            } else {
                ui.setStatus("SF2 ERR: " + err);
            }
        }
    };

    ui.onRequestExportWav = [hwnd, &ui]() {
        std::string path;
        if (saveFileDialog(hwnd, L"WAV Audio (*.wav)\0*.wav\0\0", L"wav", path)) {
            std::string err;
            if (WavWriter::exportSongToWav(gSong, path, 20, 44100, err)) {
                ui.setStatus("EXPORTED WAV: " + path);
            } else {
                ui.setStatus("WAV ERR: " + err);
            }
        }
    };

    ShowWindow(hwnd, nShow);
    SetTimer(hwnd, 1, 33, nullptr); // ~30fps crisp UI refresh

    std::thread audioThread(audioThreadProc);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    gAudioRunning.store(false);
    if (audioThread.joinable()) audioThread.join();
    return 0;
}

#endif // _WIN32
