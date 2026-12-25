#include <iostream>
#include <string>
#include <cstring>

#include "../core/Types.h"
#include "../core/ConsoleLimits.h"
#include "../core/ChipEngine.h"
#include "../io/MidiParser.h"
#include "../io/Sf2Loader.h"
#include "../io/GameMusicImporter.h"
#include "../io/WavWriter.h"
#include "../ui/PixelCanvas.h"
#include "../ui/TrackerUI.h"

using namespace chippy;

static ConsoleType parseConsole(const std::string& s) {
    if (s == "snes") return ConsoleType::SNES;
    if (s == "genesis" || s == "gen") return ConsoleType::Genesis;
    if (s == "pce" || s == "pcengine") return ConsoleType::PCEngine;
    return ConsoleType::NES;
}

int main(int argc, char** argv) {
    std::string inputPath;
    std::string sf2Path;
    std::string wavOut;
    std::string bmpOut;
    ConsoleType console = ConsoleType::NES;
    uint32_t addons = ADDON_NONE;
    int duration = 8;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--in" && i + 1 < argc) inputPath = argv[++i];
        else if (a == "--sf2" && i + 1 < argc) sf2Path = argv[++i];
        else if (a == "--wav" && i + 1 < argc) wavOut = argv[++i];
        else if (a == "--bmp" && i + 1 < argc) bmpOut = argv[++i];
        else if (a == "--console" && i + 1 < argc) console = parseConsole(argv[++i]);
        else if (a == "--addon" && i + 1 < argc) {
            std::string ad = argv[++i];
            for (const auto& info : kAllAddons) {
                if (ad == info.shortName) addons |= info.flag;
            }
        }
        else if (a == "--seconds" && i + 1 < argc) duration = std::stoi(argv[++i]);
    }

    Song song;
    song.console = console;
    song.addons = addons;

    if (!inputPath.empty()) {
        std::string err;
        if (!GameMusicImporter::importAuto(inputPath, song, err)) {
            std::cerr << "Import failed: " << err << "\n";
            return 1;
        }
    } else {
        song.title = "CHIPPY DEMO";
        song.bpm = 138;
        song.channels = buildChannelList(console, addons);
        song.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(80, false, console));
        song.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(33, false, console));
        song.instruments.push_back(MidiParser::createChiptuneInstrumentForGM(0, true, console));
        Pattern pat;
        pat.name = "DEMO";
        pat.rows = 32;
        pat.channels = static_cast<int>(song.channels.size());
        pat.cells.resize(pat.rows * pat.channels);
        const uint8_t mel[] = {60,64,67,72, 71,67,64,60, 62,65,69,74, 72,67,64,67};
        for (int i = 0; i < 16; ++i) {
            pat.at(i * 2, 0) = { mel[i], 0, 110, 0, 0 };
            if (pat.channels > 2) pat.at(i * 2, 2) = { static_cast<uint8_t>(36 + (i % 4) * 2), 1, 120, 0, 0 };
            if (pat.channels > 3 && i % 2 == 0) pat.at(i * 2, 3) = { 36, 2, 100, 0, 0 };
        }
        song.patterns.push_back(std::move(pat));
        song.orderList.push_back(0);
    }

    if (!sf2Path.empty()) {
        Sf2LoadResult res;
        std::string err;
        if (!Sf2Loader::loadSoundFontIntoSong(sf2Path, song, res, err)) {
            std::cerr << "SF2 load failed: " << err << "\n";
            return 1;
        }
        std::cout << "SF2 loaded: " << res.samplesLoaded << " BRR samples, skipped="
                  << res.samplesSkippedAramLimit << ", ARAM=" << res.aramBytesUsed << "/65536\n";
    }

    auto spec = getHardwareSpec(song.console);
    std::cout << "Chippy CLI | Title: " << song.title
              << " | Console: " << consoleName(song.console)
              << " (" << spec.audioChipName << ")"
              << " | Channels: " << song.channels.size()
              << " | Instruments: " << song.instruments.size()
              << " | DroppedNotes: " << song.droppedNotes
              << " | ARAM: " << song.aramUsedBytes << "/65536 B\n";

    if (!wavOut.empty()) {
        std::string err;
        if (!WavWriter::exportSongToWav(song, wavOut, duration, 44100, err)) {
            std::cerr << "WAV export failed: " << err << "\n";
            return 1;
        }
        std::cout << "Exported WAV: " << wavOut << "\n";
    }

    if (!bmpOut.empty()) {
        ChipEngine engine(44100);
        engine.setSong(&song);
        engine.setPlaying(true);
        std::vector<int16_t> warm(2048);
        engine.renderStereo(warm.data(), 1024);

        TrackerUI ui(song, engine);
        PixelCanvas canvas(TrackerUI::kWidth, TrackerUI::kHeight);
        ui.render(canvas);
        if (!canvas.saveBMP(bmpOut)) {
            std::cerr << "BMP export failed: " << bmpOut << "\n";
            return 1;
        }
        std::cout << "Exported BMP: " << bmpOut << "\n";
    }

    return 0;
}
