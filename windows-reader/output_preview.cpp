CMakeLists.txt
README.md
camera_activation.cpp
camera_activation.def
camera_activation_test.cpp
camera_class_id.h
camera_session.cpp
frame_format.h
frame_reader.cpp
frame_reader.h
frame_worker.cpp
frame_worker.h
mf_camera_source.cpp
mf_camera_source.h
mf_frame_feed.cpp
mf_frame_feed.h
mf_frame_feed_test.cpp
mf_stream_delivery.cpp
mf_stream_delivery.h
output_preview.cpp
BIGJOE_Windows_AI_Output_Preview.tar.gz
#define NOMINMAX
#include "frame_reader.h"
#include "frame_worker.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <memory>
#include <string>

namespace {
constexpr wchar_t windowClass[] = L"BigjoeOutputPreview";
constexpr wchar_t windowTitle[] = L"BIGJOE AI Output Preview";

struct Preview {
    explicit Preview(const std::wstring& token)
        : worker([this, token](bigjoe::Pixels& output) {
            struct Apartment {
                HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
            };
            thread_local Apartment com;
            const auto result = SUCCEEDED(com.status) ? bigjoe::ReadFrame(token, output) : bigjoe::ReadResult::blank;
            unauthorized.store(result == bigjoe::ReadResult::unauthorized);
            return result == bigjoe::ReadResult::frame;
        }) {}
    bigjoe::Pixels pixels{};
    std::atomic<bool> unauthorized{false};
    bigjoe::FrameWorker worker;
};

void Paint(HWND window, Preview& preview) {
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    RECT area{};
    GetClientRect(window, &area);
    const int width = area.right;
    const int height = area.bottom;
    if (width > 0 && height > 0) {
        const bool live = preview.worker.CopyLatest(preview.pixels);
        const double scale = std::min(static_cast<double>(width) / bigjoe::width,
                                      static_cast<double>(height) / bigjoe::height);
        const int videoWidth = static_cast<int>(bigjoe::width * scale);
        const int videoHeight = static_cast<int>(bigjoe::height * scale);
        const int x = (width - videoWidth) / 2;
        const int y = (height - videoHeight) / 2;
        const HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        const RECT bars[] = {
            {0, 0, width, y}, {0, y + videoHeight, width, height},
            {0, y, x, y + videoHeight}, {x + videoWidth, y, width, y + videoHeight}
        };
        for (const auto& bar : bars) FillRect(dc, &bar, black);
        BITMAPINFO bitmap{};
        bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmap.bmiHeader.biWidth = bigjoe::width;
        bitmap.bmiHeader.biHeight = -static_cast<LONG>(bigjoe::height);
        bitmap.bmiHeader.biPlanes = 1;
        bitmap.bmiHeader.biBitCount = 32;
        bitmap.bmiHeader.biCompression = BI_RGB;
        StretchDIBits(dc, x, y, videoWidth, videoHeight, 0, 0,
            bigjoe::width, bigjoe::height, preview.pixels.data(), &bitmap, DIB_RGB_COLORS, SRCCOPY);
        if (!live) {
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            DrawTextW(dc, preview.unauthorized.load() ? L"Receiver rejected the session token" :
                L"Waiting for fresh AI video", -1, &area, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
        }
    }
    EndPaint(window, &paint);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* preview = reinterpret_cast<Preview*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_CREATE:
        return SetTimer(window, 1, 100, nullptr) ? 0 : -1;
    case WM_TIMER:
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_PAINT:
        if (preview) { Paint(window, *preview); return 0; }
        break;
    case WM_DESTROY:
        KillTimer(window, 1);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

std::wstring ReadToken() {
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(input, &mode) || !SetConsoleMode(input, (mode | ENABLE_LINE_INPUT) & ~ENABLE_ECHO_INPUT)) return {};
    wchar_t buffer[128]{};
    DWORD size = 0;
    std::fputws(L"Receiver session token: ", stdout);
    std::fflush(stdout);
    const BOOL read = ReadConsoleW(input, buffer, static_cast<DWORD>(std::size(buffer) - 1), &size, nullptr);
    SetConsoleMode(input, mode);
    std::fputws(L"\n", stdout);
    while (size && (buffer[size - 1] == L'\r' || buffer[size - 1] == L'\n')) --size;
    std::wstring token;
    if (read && bigjoe::ValidToken(std::wstring_view(buffer, size))) token.assign(buffer, size);
    SecureZeroMemory(buffer, sizeof(buffer));
    return token;
}
}

int wmain() {
    auto token = ReadToken();
    if (token.empty()) {
        std::fputws(L"Enter the receiver's 64-character session token in an interactive console.\n", stderr);
        return 2;
    }
    try {
        const auto preview = std::make_unique<Preview>(token);
        SecureZeroMemory(token.data(), token.size() * sizeof(wchar_t));
        token.clear();
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = instance;
        wc.lpszClassName = windowClass;
        if (!RegisterClassW(&wc)) return 1;
        const HWND window = CreateWindowExW(0, windowClass, windowTitle, WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, 800, 490, nullptr, nullptr, instance, preview.get());
        if (!window) return 1;
        ShowWindow(window, SW_SHOWNORMAL);
        MSG msg{};
        int status = 0;
        while ((status = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (status < 0 && IsWindow(window)) DestroyWindow(window);
        return status < 0 ? 1 : 0;
    } catch (...) {
        std::fputws(L"Could not start the output preview.\n", stderr);
        return 1;
    }
}
