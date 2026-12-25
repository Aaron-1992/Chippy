#include "TrackerUI.h"
#include "../core/ConsoleLimits.h"
#include "../core/BuiltinSnesBank.h"
#include <algorithm>
#include <cstdio>

namespace chippy {

// Dark old-school tracker palette (inspired by FamiTracker / ProTracker Dark / DOS)
static constexpr uint32_t kBg       = PixelCanvas::rgb(12, 12, 16);
static constexpr uint32_t kPanel    = PixelCanvas::rgb(22, 22, 28);
static constexpr uint32_t kPanelDk  = PixelCanvas::rgb(14, 14, 19);
static constexpr uint32_t kHi       = PixelCanvas::rgb(68, 72, 92);
static constexpr uint32_t kLo       = PixelCanvas::rgb(6, 6, 9);
static constexpr uint32_t kText     = PixelCanvas::rgb(210, 214, 224);
static constexpr uint32_t kDim      = PixelCanvas::rgb(104, 108, 128);
static constexpr uint32_t kAmber    = PixelCanvas::rgb(255, 184, 52);
static constexpr uint32_t kGreen    = PixelCanvas::rgb(82, 255, 122);
static constexpr uint32_t kCyan     = PixelCanvas::rgb(78, 218, 255);
static constexpr uint32_t kRed      = PixelCanvas::rgb(255, 72, 72);
static constexpr uint32_t kActiveBg = PixelCanvas::rgb(44, 56, 84);
static constexpr uint32_t kBeatBg   = PixelCanvas::rgb(26, 26, 36);
static constexpr uint32_t kSelBg    = PixelCanvas::rgb(52, 96, 64);

TrackerUI::TrackerUI(Song& song, ChipEngine& engine) : song_(song), engine_(engine) {}

std::string TrackerUI::hex2(uint8_t v) {
    char b[4];
    std::snprintf(b, sizeof(b), "%02X", v);
    return b;
}

std::string TrackerUI::noteToStr(uint8_t note) {
    if (note == 0)   return "---";
    if (note == 255) return "===";
    static const char* kNames[12] = {"C-","C#","D-","D#","E-","F-","F#","G-","G#","A-","A#","B-"};
    int oct = (note / 12) - 1;
    char b[8];
    std::snprintf(b, sizeof(b), "%s%d", kNames[note % 12], oct);
    return b;
}

void TrackerUI::switchConsole(ConsoleType c) {
    song_.console = c;
    song_.channels = buildChannelList(song_.console, song_.addons);
    for (auto& pat : song_.patterns) {
        int newCh = static_cast<int>(song_.channels.size());
        std::vector<PatternCell> newCells(pat.rows * newCh);
        int copyCh = std::min(pat.channels, newCh);
        for (int r = 0; r < pat.rows; ++r) {
            for (int ch = 0; ch < copyCh; ++ch) {
                newCells[r * newCh + ch] = pat.at(r, ch);
            }
        }
        pat.channels = newCh;
        pat.cells = std::move(newCells);
    }
    if (c == ConsoleType::SNES) {
        bool hasBrr = false;
        for (const auto& inst : song_.instruments) {
            if (!inst.brrData.empty()) { hasBrr = true; break; }
        }
        if (!hasBrr) {
            loadBuiltinSnesBank(song_);
        }
    }
    engine_.setSong(&song_);
    statusMsg_ = std::string("CONSOLE: ") + consoleName(c);
}

void TrackerUI::toggleAddon(AddonFlags flag) {
    song_.addons ^= flag;
    switchConsole(song_.console);
    statusMsg_ = "ADDONS UPDATED - CHANNELS: " + std::to_string(song_.channels.size());
}

void TrackerUI::moveCursor(int dRow, int dCh) {
    if (song_.patterns.empty() || song_.orderList.empty()) return;
    int pi = song_.orderList[engine_.currentOrder() % song_.orderList.size()];
    if (pi < 0 || pi >= static_cast<int>(song_.patterns.size())) return;
    const Pattern& pat = song_.patterns[pi];

    cursorRow_ = std::clamp(cursorRow_ + dRow, 0, pat.rows - 1);
    cursorCh_ = std::clamp(cursorCh_ + dCh, 0, std::max(0, static_cast<int>(song_.channels.size()) - 1));
    if (cursorCh_ < channelScroll_) channelScroll_ = cursorCh_;
    if (cursorCh_ >= channelScroll_ + 6) channelScroll_ = cursorCh_ - 5;
}

void TrackerUI::enterNote(uint8_t note) {
    if (song_.patterns.empty() || song_.orderList.empty()) return;
    int pi = song_.orderList[engine_.currentOrder() % song_.orderList.size()];
    if (pi < 0 || pi >= static_cast<int>(song_.patterns.size())) return;
    Pattern& pat = song_.patterns[pi];
    if (cursorRow_ >= pat.rows || cursorCh_ >= pat.channels) return;

    PatternCell& cell = pat.at(cursorRow_, cursorCh_);
    cell.note = note;
    if (note > 0 && note < 128) {
        cell.instrument = static_cast<uint8_t>(selectedInst_);
        cell.volume = 112;
        engine_.triggerNotePreview(cursorCh_, note, static_cast<uint8_t>(selectedInst_));
        statusMsg_ = "NOTE " + noteToStr(note) + " -> CH" + std::to_string(cursorCh_ + 1);
    } else if (note == 255) {
        statusMsg_ = "NOTE OFF -> CH" + std::to_string(cursorCh_ + 1);
    }
    moveCursor(1, 0);
}

void TrackerUI::clearCell() {
    if (song_.patterns.empty() || song_.orderList.empty()) return;
    int pi = song_.orderList[engine_.currentOrder() % song_.orderList.size()];
    if (pi < 0 || pi >= static_cast<int>(song_.patterns.size())) return;
    Pattern& pat = song_.patterns[pi];
    if (cursorRow_ >= pat.rows || cursorCh_ >= pat.channels) return;
    pat.at(cursorRow_, cursorCh_) = PatternCell{};
    statusMsg_ = "CLEARED ROW " + hex2(static_cast<uint8_t>(cursorRow_));
}

void TrackerUI::setOctave(int oct) {
    octave_ = std::clamp(oct, 1, 7);
    statusMsg_ = "OCTAVE: " + std::to_string(octave_);
}

void TrackerUI::onKeyChar(char ch) {
    if (ch == '[' || ch == '-') { setOctave(octave_ - 1); return; }
    if (ch == ']' || ch == '=') { setOctave(octave_ + 1); return; }
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');

    // Tracker piano keyboard layout (Z/X/C = lower octave, Q/W/E = upper octave)
    int semi = -1;
    int octOff = 0;
    switch (ch) {
        case 'z': semi = 0; break;  case 's': semi = 1; break;
        case 'x': semi = 2; break;  case 'd': semi = 3; break;
        case 'c': semi = 4; break;  case 'v': semi = 5; break;
        case 'g': semi = 6; break;  case 'b': semi = 7; break;
        case 'h': semi = 8; break;  case 'n': semi = 9; break;
        case 'j': semi = 10; break; case 'm': semi = 11; break;
        case 'q': semi = 0; octOff = 1; break;  case '2': semi = 1; octOff = 1; break;
        case 'w': semi = 2; octOff = 1; break;  case '3': semi = 3; octOff = 1; break;
        case 'e': semi = 4; octOff = 1; break;  case 'r': semi = 5; octOff = 1; break;
        case '5': semi = 6; octOff = 1; break;  case 't': semi = 7; octOff = 1; break;
        case '6': semi = 8; octOff = 1; break;  case 'y': semi = 9; octOff = 1; break;
        case '7': semi = 10; octOff = 1; break; case 'u': semi = 11; octOff = 1; break;
        default: break;
    }
    if (semi >= 0) {
        int note = (octave_ + octOff + 1) * 12 + semi;
        if (note >= 1 && note <= 127) enterNote(static_cast<uint8_t>(note));
    }
}

void TrackerUI::render(PixelCanvas& c) {
    c.clear(kBg);

    // ── Top Header Bar ────────────────────────────────────────────────────────
    c.drawBevelPanel(0, 0, kWidth, 26, kPanel, kHi, kLo);
    c.drawText(6, 9, "CHIPPY", kAmber, 1);
    c.drawText(60, 9, "v1.0", kDim, 1);

    // Console switcher buttons
    const char* cLabels[4] = {"NES", "SNES", "GEN", "PCE"};
    for (int i = 0; i < 4; ++i) {
        int bx = 104 + i * 44;
        bool active = (static_cast<int>(song_.console) == i);
        c.drawBevelPanel(bx, 4, 42, 18, active ? kSelBg : kPanelDk, kHi, kLo);
        c.drawText(bx + 5, 9, cLabels[i], active ? kGreen : kText, 1);
    }

    // Action buttons
    bool playing = engine_.isPlaying();
    c.drawBevelPanel(292, 4, 52, 18, playing ? kRed : kSelBg, kHi, kLo);
    c.drawText(299, 9, playing ? "STOP" : "PLAY", kText, 1);

    c.drawBevelPanel(348, 4, 88, 18, kPanelDk, kHi, kLo);
    c.drawText(354, 9, "LOAD SONG", kCyan, 1);

    c.drawBevelPanel(440, 4, 84, 18, kPanelDk, kHi, kLo);
    c.drawText(446, 9, "LOAD SF2", kAmber, 1);

    c.drawBevelPanel(528, 4, 106, 18, kPanelDk, kHi, kLo);
    c.drawText(534, 9, "EXPORT WAV", kGreen, 1);

    // ── Left Sidebar: Addons + Hardware Limits + Instruments ──────────────────
    // Addons Panel
    c.drawBevelPanel(2, 28, 146, 134, kPanel, kHi, kLo);
    c.drawText(8, 34, "ADDONS (ALL SYS)", kAmber, 1);
    for (size_t i = 0; i < kAllAddons.size(); ++i) {
        int col = static_cast<int>(i % 2);
        int row = static_cast<int>(i / 2);
        int bx = 6 + col * 70;
        int by = 46 + row * 18;
        bool on = (song_.addons & kAllAddons[i].flag) != 0;
        c.drawBevelPanel(bx, by, 68, 16, on ? kSelBg : kPanelDk, kHi, kLo);
        c.drawText(bx + 4, by + 4, kAllAddons[i].shortName, on ? kGreen : kDim, 1);
    }

    // Hardware Limits Panel
    auto spec = getHardwareSpec(song_.console);
    c.drawBevelPanel(2, 164, 146, 86, kPanel, kHi, kLo);
    c.drawText(8, 170, "HW LIMITS", kCyan, 1);
    c.drawText(8, 182, "CH:" + std::to_string(song_.channels.size()) +
                      " BPM:" + std::to_string(song_.bpm), kText, 1);
    c.drawText(8, 194, "BITS:" + std::to_string(spec.volumeBits) +
                      " DROP:" + std::to_string(song_.droppedNotes),
               song_.droppedNotes > 0 ? kRed : kGreen, 1);
    c.drawText(8, 208, "SNES 64K ARAM:", kAmber, 1);
    float aramRatio = static_cast<float>(song_.aramUsedBytes) / 65536.0f;
    c.drawProgressBar(8, 220, 134, 10, aramRatio,
                      aramRatio > 0.9f ? kRed : kGreen, kPanelDk, kHi);
    c.drawText(8, 234, std::to_string(song_.aramUsedBytes) + "/65536 B", kDim, 1);

    // Instruments List Panel
    c.drawBevelPanel(2, 252, 146, 128, kPanel, kHi, kLo);
    c.drawText(8, 258, "INSTRUMENTS (" + std::to_string(song_.instruments.size()) + ")", kAmber, 1);
    for (int i = 0; i < static_cast<int>(song_.instruments.size()) && i < 10; ++i) {
        int iy = 270 + i * 10;
        if (i == selectedInst_) c.fillRect(4, iy - 1, 142, 10, kActiveBg);
        std::string nm = hex2(static_cast<uint8_t>(i)) + " " + song_.instruments[i].name.substr(0, 13);
        c.drawText(6, iy, nm, i == selectedInst_ ? kGreen : kText, 1);
    }

    // ── Main Pattern Editor ───────────────────────────────────────────────────
    int patX = 150, patY = 28, patW = 488, patH = 290;
    c.drawBevelPanel(patX, patY, patW, patH, kPanelDk, kHi, kLo);

    int visibleCh = std::min(6, std::max(0, static_cast<int>(song_.channels.size()) - channelScroll_));
    const int chW = 74;
    c.drawText(patX + 4, patY + 4, "ROW", kDim, 1);
    for (int vc = 0; vc < visibleCh; ++vc) {
        int chIdx = vc + channelScroll_;
        const auto& ci = song_.channels[chIdx];
        int cx = patX + 34 + vc * chW;
        c.drawBevelPanel(cx, patY + 2, chW - 2, 14, ci.muted ? kPanel : (ci.isAddon ? PixelCanvas::rgb(46, 36, 68) : kActiveBg), kHi, kLo);
        c.drawText(cx + 4, patY + 5, ci.name.substr(0, 4) + (ci.muted ? " M" : ""), ci.muted ? kRed : (ci.isAddon ? kAmber : kCyan), 1);
    }

    int curRow = engine_.currentRow();
    int curOrd = engine_.currentOrder();
    const Pattern* pat = nullptr;
    if (!song_.orderList.empty() && !song_.patterns.empty()) {
        int pi = song_.orderList[curOrd % song_.orderList.size()];
        if (pi >= 0 && pi < static_cast<int>(song_.patterns.size())) pat = &song_.patterns[pi];
    }

    int visibleRows = 26;
    int startRow = std::max(0, curRow - visibleRows / 2);
    for (int r = 0; r < visibleRows; ++r) {
        int rowIdx = startRow + r;
        int ry = patY + 18 + r * 10;
        if (pat && rowIdx >= pat->rows) break;

        if (rowIdx == curRow) c.fillRect(patX + 2, ry, patW - 4, 10, kActiveBg);
        else if (rowIdx % 4 == 0) c.fillRect(patX + 2, ry, patW - 4, 10, kBeatBg);

        c.drawText(patX + 6, ry + 1, hex2(static_cast<uint8_t>(rowIdx)), (rowIdx % 4 == 0) ? kAmber : kDim, 1);

        if (pat) {
            for (int vc = 0; vc < visibleCh; ++vc) {
                int chIdx = vc + channelScroll_;
                if (chIdx >= pat->channels) break;
                const PatternCell& cell = pat->at(rowIdx, chIdx);
                int cx = patX + 34 + vc * chW;
                if (rowIdx == cursorRow_ && chIdx == cursorCh_) {
                    c.drawRect(cx, ry, chW - 2, 10, kAmber);
                }
                std::string ns = noteToStr(cell.note);
                std::string is = (cell.note > 0 && cell.note < 128) ? hex2(cell.instrument) : "..";
                std::string vs = (cell.volume != 255) ? hex2(cell.volume) : "..";
                c.drawText(cx + 2, ry + 1, ns + " " + is + " " + vs,
                           (cell.note == 255) ? kRed : (cell.note > 0 ? kGreen : kDim), 1);
            }
        }
    }

    // Channel scroll buttons
    c.drawBevelPanel(patX + patW - 36, patY + 2, 16, 14, kPanel, kHi, kLo);
    c.drawText(patX + patW - 32, patY + 5, "<", kText, 1);
    c.drawBevelPanel(patX + patW - 18, patY + 2, 16, 14, kPanel, kHi, kLo);
    c.drawText(patX + patW - 14, patY + 5, ">", kText, 1);

    // ── Bottom-Right Oscilloscope ─────────────────────────────────────────────
    int scX = 150, scY = 320, scW = 488, scH = 60;
    c.drawBevelPanel(scX, scY, scW, scH, kPanelDk, kHi, kLo);
    c.drawText(scX + 6, scY + 4, "SCOPE", kDim, 1);
    int midY = scY + scH / 2 + 2;
    c.drawLine(scX + 2, midY, scX + scW - 3, midY, PixelCanvas::rgb(32, 42, 36));
    const auto& scope = engine_.getScopeBuffer();
    int prevX = scX + 4, prevY = midY;
    for (int i = 0; i < 256; ++i) {
        int px = scX + 4 + (i * (scW - 8)) / 255;
        int py = midY - (scope[i] * (scH / 2 - 8)) / 32768;
        if (i > 0) c.drawLine(prevX, prevY, px, py, kGreen);
        prevX = px; prevY = py;
    }

    // ── Status Bar ────────────────────────────────────────────────────────────
    c.drawBevelPanel(0, 382, kWidth, 18, kPanel, kHi, kLo);
    c.drawText(6, 387, statusMsg_.substr(0, 76), kCyan, 1);
}

void TrackerUI::onClick(int x, int y) {
    // Console buttons
    for (int i = 0; i < 4; ++i) {
        ButtonRect r{104 + i * 44, 4, 42, 18};
        if (r.contains(x, y)) {
            switchConsole(static_cast<ConsoleType>(i));
            return;
        }
    }
    // PLAY / STOP
    if (ButtonRect{292, 4, 52, 18}.contains(x, y)) {
        engine_.setPlaying(!engine_.isPlaying());
        statusMsg_ = engine_.isPlaying() ? "PLAYING..." : "STOPPED";
        return;
    }
    // LOAD SONG
    if (ButtonRect{348, 4, 88, 18}.contains(x, y)) {
        if (onRequestOpenSong) onRequestOpenSong();
        return;
    }
    // LOAD SF2
    if (ButtonRect{440, 4, 84, 18}.contains(x, y)) {
        if (onRequestLoadSf2) onRequestLoadSf2();
        return;
    }
    // EXPORT WAV
    if (ButtonRect{528, 4, 106, 18}.contains(x, y)) {
        if (onRequestExportWav) onRequestExportWav();
        return;
    }
    // Addon toggles
    for (size_t i = 0; i < kAllAddons.size(); ++i) {
        int col = static_cast<int>(i % 2);
        int row = static_cast<int>(i / 2);
        if (ButtonRect{6 + col * 70, 46 + row * 18, 68, 16}.contains(x, y)) {
            toggleAddon(kAllAddons[i].flag);
            return;
        }
    }
    // Channel scroll
    if (ButtonRect{150 + 488 - 36, 30, 16, 14}.contains(x, y)) {
        channelScroll_ = std::max(0, channelScroll_ - 1);
        return;
    }
    if (ButtonRect{150 + 488 - 18, 30, 16, 14}.contains(x, y)) {
        if (channelScroll_ + 6 < static_cast<int>(song_.channels.size())) channelScroll_++;
        return;
    }
    // Channel mute toggles
    int visibleCh = std::min(6, std::max(0, static_cast<int>(song_.channels.size()) - channelScroll_));
    for (int vc = 0; vc < visibleCh; ++vc) {
        if (ButtonRect{150 + 34 + vc * 74, 30, 72, 14}.contains(x, y)) {
            song_.channels[vc + channelScroll_].muted = !song_.channels[vc + channelScroll_].muted;
            return;
        }
    }
}

} // namespace chippy
