#pragma once
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace bigjoe {
constexpr unsigned width = 640;
constexpr unsigned height = 360;
constexpr unsigned stride = width * 4;
constexpr std::size_t maxJpegBytes = 512 * 1024;
constexpr auto maxRequestAge = std::chrono::milliseconds(1200);
using Pixels = std::array<std::uint8_t, stride * height>;

constexpr bool ValidToken(std::wstring_view token) {
    if (token.size() != 64) return false;
    for (const wchar_t ch : token) {
        if (!(ch >= L'0' && ch <= L'9') && !(ch >= L'a' && ch <= L'f')) return false;
    }
    return true;
}

inline void Blank(Pixels& pixels) {
    pixels.fill(0);
    for (std::size_t index = 3; index < pixels.size(); index += 4) pixels[index] = 255;
}

inline void DiscloseAiOutput(Pixels& pixels) {
    constexpr unsigned left = 8;
    constexpr unsigned top = height - 28;
    constexpr unsigned bannerWidth = 202;
    for (unsigned y = top; y < height - 5; ++y) {
        for (unsigned x = left; x < left + bannerWidth; ++x) {
            const auto offset = (static_cast<std::size_t>(y) * width + x) * 4;
            pixels[offset] = 24;
            pixels[offset + 1] = 31;
            pixels[offset + 2] = 40;
            pixels[offset + 3] = 255;
        }
    }

    constexpr std::string_view disclosure = "BIGJOE AI OUTPUT";
    constexpr unsigned scale = 2;
    unsigned cursor = left + 6;
    const unsigned glyphTop = top + 5;
    for (const char letter : disclosure) {
        std::array<std::uint8_t, 7> rows{};
        switch (letter) {
        case 'A': rows = {14, 17, 17, 31, 17, 17, 17}; break;
        case 'B': rows = {30, 17, 17, 30, 17, 17, 30}; break;
        case 'E': rows = {31, 16, 16, 30, 16, 16, 31}; break;
        case 'G': rows = {14, 17, 16, 23, 17, 17, 15}; break;
        case 'I': rows = {31, 4, 4, 4, 4, 4, 31}; break;
        case 'J': rows = {7, 2, 2, 2, 18, 18, 12}; break;
        case 'O': rows = {14, 17, 17, 17, 17, 17, 14}; break;
        case 'P': rows = {30, 17, 17, 30, 16, 16, 16}; break;
        case 'T': rows = {31, 4, 4, 4, 4, 4, 4}; break;
        case 'U': rows = {17, 17, 17, 17, 17, 17, 14}; break;
        default: break;
        }
        for (unsigned row = 0; row < rows.size(); ++row) {
            for (unsigned column = 0; column < 5; ++column) {
                if ((rows[row] & (1u << (4 - column))) == 0) continue;
                for (unsigned dy = 0; dy < scale; ++dy) {
                    for (unsigned dx = 0; dx < scale; ++dx) {
                        const auto offset = (static_cast<std::size_t>(glyphTop + row * scale + dy) *
                            width + cursor + column * scale + dx) * 4;
                        pixels[offset] = 255;
                        pixels[offset + 1] = 255;
                        pixels[offset + 2] = 255;
                        pixels[offset + 3] = 255;
                    }
                }
            }
        }
        cursor += letter == ' ' ? 6 : 12;
    }
}
}
