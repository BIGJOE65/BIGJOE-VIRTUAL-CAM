#include "frame_reader.h"
#include <windows.h>
#include <cstdio>

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    bigjoe::Pixels pixels;
    const auto valid = bigjoe::ReadFrame(std::wstring(64, L'a'), pixels);
    const bool red = pixels[2] > 200 && pixels[1] < 40 && pixels[0] < 40 && pixels[3] == 255;
    const auto corrupt = bigjoe::ReadFrame(std::wstring(64, L'b'), pixels);
    const bool blank = pixels[0] == 0 && pixels[1] == 0 && pixels[2] == 0 && pixels[3] == 255;
    const auto blocked = bigjoe::ReadFrame(std::wstring(64, L'c'), pixels);
    const auto empty = bigjoe::ReadFrame(std::wstring(64, L'd'), pixels);
    const auto wrongType = bigjoe::ReadFrame(std::wstring(64, L'e'), pixels);
    const bool wrongTypeBlank = pixels[0] == 0 && pixels[1] == 0 && pixels[2] == 0 && pixels[3] == 255;
    CoUninitialize();

    if (valid != bigjoe::ReadResult::frame || !red ||
        corrupt != bigjoe::ReadResult::blank || !blank ||
        blocked != bigjoe::ReadResult::unauthorized || empty != bigjoe::ReadResult::blank ||
        wrongType != bigjoe::ReadResult::blank || !wrongTypeBlank) {
        std::fprintf(stderr, "Reader failed: valid=%d red=%d corrupt=%d blank=%d auth=%d empty=%d wrong-type=%d blank=%d\n",
                     int(valid), red, int(corrupt), blank, int(blocked), int(empty),
                     int(wrongType), wrongTypeBlank);
        return 2;
    }
    std::puts("Windows reader decoded JPEG and handled corrupt, unauthorized and missing frames.");
    return 0;
}
