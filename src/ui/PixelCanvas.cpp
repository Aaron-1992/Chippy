#include "PixelCanvas.h"
#include "../core/BitmapFont.h"
#include <algorithm>
#include <fstream>
#include <cmath>

namespace chippy {

PixelCanvas::PixelCanvas(int width, int height)
    : width_(width), height_(height), pixels_(width * height, 0xFF000000u) {}

void PixelCanvas::clear(uint32_t color) {
    std::fill(pixels_.begin(), pixels_.end(), color);
}

void PixelCanvas::setPixel(int x, int y, uint32_t color) {
    if (x >= 0 && x < width_ && y >= 0 && y < height_) {
        pixels_[y * width_ + x] = color;
    }
}

void PixelCanvas::fillRect(int x, int y, int w, int h, uint32_t color) {
    int x0 = std::max(0, x);
    int y0 = std::max(0, y);
    int x1 = std::min(width_, x + w);
    int y1 = std::min(height_, y + h);
    for (int py = y0; py < y1; ++py) {
        uint32_t* row = &pixels_[py * width_];
        for (int px = x0; px < x1; ++px) {
            row[px] = color;
        }
    }
}

void PixelCanvas::drawRect(int x, int y, int w, int h, uint32_t color) {
    fillRect(x, y, w, 1, color);
    fillRect(x, y + h - 1, w, 1, color);
    fillRect(x, y, 1, h, color);
    fillRect(x + w - 1, y, 1, h, color);
}

void PixelCanvas::drawBevelPanel(int x, int y, int w, int h, uint32_t bg, uint32_t hi, uint32_t lo) {
    fillRect(x, y, w, h, bg);
    // Crisp 1px hard retro bevel (no rounded corners, no shadows)
    fillRect(x, y, w, 1, hi);
    fillRect(x, y, 1, h, hi);
    fillRect(x, y + h - 1, w, 1, lo);
    fillRect(x + w - 1, y, 1, h, lo);
}

void PixelCanvas::drawText(int x, int y, const std::string& text, uint32_t color, int scale) {
    int cx = x;
    for (char ch : text) {
        if (ch == '\n') {
            y += 9 * scale;
            cx = x;
            continue;
        }
        const uint8_t* glyph = getGlyph8x8(ch);
        for (int row = 0; row < 8; ++row) {
            uint8_t bits = glyph[row];
            for (int col = 0; col < 8; ++col) {
                if (bits & (0x80 >> col)) {
                    if (scale == 1) setPixel(cx + col, y + row, color);
                    else fillRect(cx + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
        cx += 8 * scale;
    }
}

void PixelCanvas::drawLine(int x0, int y0, int x1, int y1, uint32_t color) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        setPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void PixelCanvas::drawProgressBar(int x, int y, int w, int h, float ratio, uint32_t fg, uint32_t bg, uint32_t border) {
    fillRect(x, y, w, h, bg);
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    int fw = static_cast<int>((w - 2) * ratio);
    if (fw > 0) fillRect(x + 1, y + 1, fw, h - 2, fg);
    drawRect(x, y, w, h, border);
}

bool PixelCanvas::saveBMP(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    uint32_t rowBytes = static_cast<uint32_t>(width_) * 3;
    uint32_t pad = (4 - (rowBytes % 4)) % 4;
    uint32_t dataSize = (rowBytes + pad) * static_cast<uint32_t>(height_);
    uint32_t fileSize = 54 + dataSize;

    auto w16 = [&](uint16_t v) { f.put(v & 0xFF); f.put((v >> 8) & 0xFF); };
    auto w32 = [&](uint32_t v) { f.put(v & 0xFF); f.put((v >> 8) & 0xFF); f.put((v >> 16) & 0xFF); f.put((v >> 24) & 0xFF); };

    f.write("BM", 2);
    w32(fileSize); w32(0); w32(54);
    w32(40); w32(width_); w32(height_); w16(1); w16(24);
    w32(0); w32(dataSize); w32(2835); w32(2835); w32(0); w32(0);

    for (int y = height_ - 1; y >= 0; --y) {
        for (int x = 0; x < width_; ++x) {
            uint32_t c = pixels_[y * width_ + x];
            f.put(static_cast<char>(c & 0xFF));         // B
            f.put(static_cast<char>((c >> 8) & 0xFF));  // G
            f.put(static_cast<char>((c >> 16) & 0xFF)); // R
        }
        for (uint32_t p = 0; p < pad; ++p) f.put(0);
    }
    return true;
}

} // namespace chippy
