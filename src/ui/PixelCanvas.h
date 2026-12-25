#pragma once

#include <cstdint>
#include <vector>
#include <string>

namespace chippy {

// 32-bit BGRA pixel canvas (matches Win32 DIB directly with zero conversion)
class PixelCanvas {
public:
    PixelCanvas(int width, int height);

    int width() const { return width_; }
    int height() const { return height_; }
    uint32_t* data() { return pixels_.data(); }
    const uint32_t* data() const { return pixels_.data(); }

    void clear(uint32_t color);
    void setPixel(int x, int y, uint32_t color);
    void fillRect(int x, int y, int w, int h, uint32_t color);
    void drawRect(int x, int y, int w, int h, uint32_t color);
    void drawBevelPanel(int x, int y, int w, int h, uint32_t bg, uint32_t hi, uint32_t lo);
    void drawText(int x, int y, const std::string& text, uint32_t color, int scale = 1);
    void drawLine(int x0, int y0, int x1, int y1, uint32_t color);
    void drawProgressBar(int x, int y, int w, int h, float ratio, uint32_t fg, uint32_t bg, uint32_t border);

    // Optional: save screenshot to uncompressed BMP for headless preview
    bool saveBMP(const std::string& path) const;

    static constexpr uint32_t rgb(uint8_t r, uint8_t g, uint8_t b) {
        return 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | b;
    }

private:
    int width_;
    int height_;
    std::vector<uint32_t> pixels_;
};

} // namespace chippy
