#pragma once

#include "../core/Types.h"
#include "../core/ChipEngine.h"
#include "PixelCanvas.h"
#include <string>
#include <functional>

namespace chippy {

struct ButtonRect {
    int x, y, w, h;
    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

class TrackerUI {
public:
    static constexpr int kWidth = 640;
    static constexpr int kHeight = 400;

    TrackerUI(Song& song, ChipEngine& engine);

    void render(PixelCanvas& canvas);
    void onClick(int x, int y);
    void onKeyChar(char ch);
    void moveCursor(int dRow, int dCh);
    void enterNote(uint8_t note);
    void clearCell();
    void setOctave(int oct);
    int octave() const { return octave_; }
    void setStatus(const std::string& msg) { statusMsg_ = msg; }

    // Platform file-dialog callbacks (implemented by Win32 host)
    std::function<void()> onRequestOpenSong;
    std::function<void()> onRequestLoadSf2;
    std::function<void()> onRequestExportWav;

    void switchConsole(ConsoleType c);
    void toggleAddon(AddonFlags flag);

private:
    static std::string noteToStr(uint8_t note);
    static std::string hex2(uint8_t v);

    Song& song_;
    ChipEngine& engine_;
    std::string statusMsg_ = "READY - LOAD MIDI/NSF/SPC/VGM/HES OR PRESS PLAY";
    int selectedInst_ = 0;
    int channelScroll_ = 0;
    int cursorRow_ = 0;
    int cursorCh_ = 0;
    int octave_ = 4;
};

} // namespace chippy
