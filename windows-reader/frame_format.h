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
}
