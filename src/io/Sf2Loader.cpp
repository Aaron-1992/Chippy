#include "Sf2Loader.h"
#include "../core/ConsoleLimits.h"
#include <fstream>
#include <cstring>
#include <algorithm>
#include <cmath>

namespace chippy {

static uint32_t readLE32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}
static int16_t readLE16s(const uint8_t* p) {
    return static_cast<int16_t>(p[0] | (p[1] << 8));
}

// Authentic SNES BRR block encoder: 16 signed 16-bit PCM samples -> 9 bytes
// Header byte: [range:4][filter:2][loop:1][end:1]
std::vector<uint8_t> Sf2Loader::encodeBRR(const std::vector<int16_t>& pcm, bool loop) {
    if (pcm.empty()) return {};
    size_t numBlocks = (pcm.size() + 15) / 16;
    std::vector<uint8_t> brr;
    brr.reserve(numBlocks * 9);

    for (size_t b = 0; b < numBlocks; ++b) {
        int16_t block[16] = {};
        int maxAbs = 0;
        for (int i = 0; i < 16; ++i) {
            size_t idx = b * 16 + i;
            block[i] = (idx < pcm.size()) ? pcm[idx] : 0;
            maxAbs = std::max(maxAbs, std::abs(static_cast<int>(block[i])));
        }

        // Choose smallest shift range (0..12) so 4-bit signed nibble (-8..7) fits
        int range = 0;
        while (range < 12 && (maxAbs >> range) > 7) range++;

        bool isLast = (b + 1 == numBlocks);
        uint8_t hdr = static_cast<uint8_t>((range << 4) | (0 << 2) | (loop ? 0x02 : 0x00) | (isLast ? 0x01 : 0x00));
        brr.push_back(hdr);

        for (int i = 0; i < 16; i += 2) {
            int n0 = std::clamp(block[i] >> range, -8, 7) & 0x0F;
            int n1 = std::clamp(block[i + 1] >> range, -8, 7) & 0x0F;
            brr.push_back(static_cast<uint8_t>((n0 << 4) | n1));
        }
    }
    return brr;
}

// Authentic SNES BRR decoder with all 4 hardware prediction filters
std::vector<int16_t> Sf2Loader::decodeBRR(const std::vector<uint8_t>& brr) {
    std::vector<int16_t> out;
    size_t numBlocks = brr.size() / 9;
    out.reserve(numBlocks * 16);

    int32_t old1 = 0, old2 = 0;
    for (size_t b = 0; b < numBlocks; ++b) {
        const uint8_t* blk = &brr[b * 9];
        uint8_t hdr = blk[0];
        int range = (hdr >> 4) & 0x0F;
        int filter = (hdr >> 2) & 0x03;

        for (int i = 0; i < 16; ++i) {
            uint8_t byte = blk[1 + (i / 2)];
            int nib = (i % 2 == 0) ? (byte >> 4) : (byte & 0x0F);
            if (nib >= 8) nib -= 16; // signed 4-bit

            int32_t s = (range <= 12) ? (nib << range) >> 1 : ((nib < 0) ? -2048 : 0);
            switch (filter) {
                case 0: break;
                case 1: s += old1 + ((-old1) >> 4); break;
                case 2: s += (old1 << 1) + ((-old1 * 3) >> 5) - old2 + (old2 >> 4); break;
                case 3: s += (old1 << 1) + ((-old1 * 13) >> 6) - old2 + ((old2 * 3) >> 4); break;
            }
            s = std::clamp(s, -32768, 32767);
            old2 = old1;
            old1 = s;
            out.push_back(static_cast<int16_t>(s));
        }
        if (hdr & 0x01) break; // end block
    }
    return out;
}

bool Sf2Loader::loadSoundFontIntoSong(const std::string& path, Song& song, Sf2LoadResult& result, std::string& errOut) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        errOut = "Cannot open SoundFont: " + path;
        return false;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 12 ||
        std::memcmp(data.data(), "RIFF", 4) != 0 ||
        std::memcmp(data.data() + 8, "sfbk", 4) != 0) {
        errOut = "Invalid SF2 file (expected RIFF/sfbk)";
        return false;
    }

    // Locate 'smpl' (16-bit PCM sample pool) and 'shdr' (sample headers) chunks
    const uint8_t* smplPtr = nullptr;
    uint32_t smplSize = 0;
    const uint8_t* shdrPtr = nullptr;
    uint32_t shdrSize = 0;

    size_t pos = 12;
    while (pos + 8 <= data.size()) {
        const char* id = reinterpret_cast<const char*>(&data[pos]);
        uint32_t sz = readLE32(&data[pos + 4]);
        pos += 8;
        if (pos + sz > data.size()) break;

        if (std::memcmp(id, "LIST", 4) == 0 && sz >= 4) {
            size_t sub = pos + 4;
            size_t subEnd = pos + sz;
            while (sub + 8 <= subEnd) {
                const char* sid = reinterpret_cast<const char*>(&data[sub]);
                uint32_t ssz = readLE32(&data[sub + 4]);
                sub += 8;
                if (sub + ssz > subEnd) break;
                if (std::memcmp(sid, "smpl", 4) == 0) {
                    smplPtr = &data[sub]; smplSize = ssz;
                } else if (std::memcmp(sid, "shdr", 4) == 0) {
                    shdrPtr = &data[sub]; shdrSize = ssz;
                }
                sub += (ssz + 1) & ~1u;
            }
        }
        pos += (sz + 1) & ~1u;
    }

    if (!smplPtr || !shdrPtr || shdrSize < 46) {
        errOut = "SF2 missing smpl or shdr chunks";
        return false;
    }

    uint32_t usedAram = calculateAramUsage(song);
    const uint32_t limitAram = 65536;
    result = Sf2LoadResult{};
    result.aramBytesLimit = limitAram;

    uint32_t numSmpl = smplSize / 2;
    size_t numHdrs = shdrSize / 46;

    for (size_t i = 0; i < numHdrs; ++i) {
        const uint8_t* h = shdrPtr + i * 46;
        char nameBuf[21] = {};
        std::memcpy(nameBuf, h, 20);
        if (std::strcmp(nameBuf, "EOS") == 0) break;

        uint32_t start = readLE32(h + 20);
        uint32_t end   = readLE32(h + 24);
        uint32_t srate = readLE32(h + 36);
        uint8_t origKey = h[40];

        if (end <= start || end > numSmpl) continue;
        // Downsample / cap each sample so multiple instruments fit in 64KB ARAM
        uint32_t len = std::min<uint32_t>(end - start, 4096);
        std::vector<int16_t> pcm(len);
        for (uint32_t k = 0; k < len; ++k) {
            pcm[k] = readLE16s(smplPtr + (start + k) * 2);
        }

        auto brr = encodeBRR(pcm, false);
        if (usedAram + brr.size() > limitAram) {
            result.samplesSkippedAramLimit++;
            continue;
        }

        Instrument inst;
        inst.name = nameBuf;
        inst.preferredType = ChannelType::SnesBRR;
        inst.sampleRate = srate ? srate : 22050;
        inst.rootNote = origKey ? origKey : 60;
        inst.brrData = std::move(brr);
        inst.pcmSamples = decodeBRR(inst.brrData);

        usedAram += static_cast<uint32_t>(inst.brrData.size());
        song.instruments.push_back(std::move(inst));
        result.samplesLoaded++;
    }

    song.aramUsedBytes = usedAram;
    result.aramBytesUsed = usedAram;
    return true;
}

} // namespace chippy
