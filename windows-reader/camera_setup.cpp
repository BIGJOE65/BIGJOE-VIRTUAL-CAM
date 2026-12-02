#include "camera_class_id.h"
#include "frame_format.h"
#include "session_token_store.h"
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfvirtualcamera.h>
#include <array>
#include <cstdio>
#include <iterator>
#include <string>
#include <wrl/client.h>

namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t classKey[] = L"Software\\Classes\\CLSID\\{30FE2B6D-A542-4704-B1B5-7071992260B2}";

HRESULT GetModulePath(std::wstring& path) {
    std::array<wchar_t, 32768> buffer{};
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0) return HRESULT_FROM_WIN32(GetLastError());
    if (length == buffer.size()) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    path.assign(buffer.data(), length);
    const auto separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos) return E_INVALIDARG;
    path.resize(separator + 1);
    path += L"BigjoeCameraActivation.dll";
    return S_OK;
}

HRESULT RegisterClass(const std::wstring& serverPath) {
    std::wstring serverKeyPath = classKey;
    serverKeyPath += L"\\InprocServer32";
    HKEY existingServer = nullptr;
    LONG status = RegOpenKeyExW(HKEY_CURRENT_USER, serverKeyPath.c_str(), 0, KEY_QUERY_VALUE, &existingServer);
    if (status == ERROR_SUCCESS) {
        std::array<wchar_t, 32768> existingPath{};
        DWORD type = 0;
        DWORD bytes = static_cast<DWORD>(existingPath.size() * sizeof(wchar_t));
        status = RegQueryValueExW(existingServer, nullptr, nullptr, &type,
            reinterpret_cast<BYTE*>(existingPath.data()), &bytes);
        RegCloseKey(existingServer);
        if (status != ERROR_SUCCESS || type != REG_SZ ||
            _wcsicmp(existingPath.data(), serverPath.c_str()) != 0) {
            return HRESULT_FROM_WIN32(status == ERROR_SUCCESS ? ERROR_ACCESS_DENIED : status);
        }
    } else if (status != ERROR_FILE_NOT_FOUND && status != ERROR_PATH_NOT_FOUND) {
        return HRESULT_FROM_WIN32(status);
    }

    HKEY key = nullptr;
    status = RegCreateKeyExW(HKEY_CURRENT_USER, classKey, 0, nullptr, 0, KEY_WRITE,
                             nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    HKEY server = nullptr;
    status = RegCreateKeyExW(key, L"InprocServer32", 0, nullptr, 0, KEY_SET_VALUE,
                             nullptr, &server, nullptr);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    const DWORD bytes = static_cast<DWORD>((serverPath.size() + 1) * sizeof(wchar_t));
    status = RegSetValueExW(server, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(serverPath.c_str()), bytes);
    if (status == ERROR_SUCCESS) {
        constexpr wchar_t threadingModel[] = L"Both";
        status = RegSetValueExW(server, L"ThreadingModel", 0, REG_SZ,
            reinterpret_cast<const BYTE*>(threadingModel), sizeof(threadingModel));
    }
    RegCloseKey(server);
    return status == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(status);
}

HRESULT UnregisterClass(const std::wstring& serverPath) {
    std::wstring keyPath = classKey;
    keyPath += L"\\InprocServer32";
    HKEY key = nullptr;
    LONG status = RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key);
    if (status == ERROR_FILE_NOT_FOUND) return S_OK;
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);

    std::array<wchar_t, 32768> registered{};
    DWORD type = 0;
    DWORD bytes = static_cast<DWORD>(registered.size() * sizeof(wchar_t));
    status = RegQueryValueExW(key, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(registered.data()), &bytes);
    if (status != ERROR_SUCCESS || type != REG_SZ || _wcsicmp(registered.data(), serverPath.c_str()) != 0) {
        RegCloseKey(key);
        return HRESULT_FROM_WIN32(status == ERROR_SUCCESS ? ERROR_ACCESS_DENIED : status);
    }
    RegCloseKey(key);
    status = RegDeleteTreeW(HKEY_CURRENT_USER, keyPath.c_str());
    if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) return HRESULT_FROM_WIN32(status);
    status = RegDeleteTreeW(HKEY_CURRENT_USER, classKey);
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND ? S_OK : HRESULT_FROM_WIN32(status);
}

HRESULT IsClassRegistered(const std::wstring& serverPath, bool& registered) {
    registered = false;
    std::wstring keyPath = classKey;
    keyPath += L"\\InprocServer32";
    HKEY key = nullptr;
    LONG status = RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_QUERY_VALUE, &key);
    if (status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND) return S_OK;
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);

    std::array<wchar_t, 32768> registeredPath{};
    DWORD type = 0;
    DWORD bytes = static_cast<DWORD>(registeredPath.size() * sizeof(wchar_t));
    status = RegQueryValueExW(key, nullptr, nullptr, &type,
        reinterpret_cast<BYTE*>(registeredPath.data()), &bytes);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS) return HRESULT_FROM_WIN32(status);
    if (type != REG_SZ || _wcsicmp(registeredPath.data(), serverPath.c_str()) != 0) {
        return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
    }
    registered = true;
    return S_OK;
}

HRESULT CreateVirtualCamera(IMFVirtualCamera** camera) {
    return MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource,
        MFVirtualCameraLifetime_System, MFVirtualCameraAccess_CurrentUser,
        L"BIGJOE Virtual Camera", bigjoe::CameraSourceClassString, nullptr, 0, camera);
}

HRESULT ReadToken(std::wstring& token) {
    const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD originalMode = 0;
    if (input == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);

    if (!GetConsoleMode(input, &originalMode) && GetFileType(input) == FILE_TYPE_PIPE) {
        std::array<char, 128> buffer{};
        DWORD length = 0;
        DWORD readError = ERROR_SUCCESS;
        while (length < buffer.size() - 1) {
            DWORD count = 0;
            if (!ReadFile(input, buffer.data() + length,
                          static_cast<DWORD>(buffer.size() - 1 - length), &count, nullptr)) {
                readError = GetLastError();
                if (readError == ERROR_BROKEN_PIPE) readError = ERROR_SUCCESS;
                break;
            }
            if (count == 0) break;
            length += count;
        }
        if (length == buffer.size() - 1 && readError == ERROR_SUCCESS) {
            SecureZeroMemory(buffer.data(), buffer.size());
            return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }
        while (length && (buffer[length - 1] == '\r' || buffer[length - 1] == '\n')) --length;
        bool valid = readError == ERROR_SUCCESS && length == 64;
        for (DWORD i = 0; valid && i < length; ++i) {
            const char ch = buffer[i];
            valid = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        }
        if (valid) {
            token.reserve(length);
            for (DWORD i = 0; i < length; ++i) token.push_back(static_cast<wchar_t>(buffer[i]));
        }
        SecureZeroMemory(buffer.data(), buffer.size());
        return readError == ERROR_SUCCESS ? (valid ? S_OK : E_INVALIDARG) :
            HRESULT_FROM_WIN32(readError);
    }

    if (!GetConsoleMode(input, &originalMode)) {
        return HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);
    }
    if (!SetConsoleMode(input, (originalMode | ENABLE_LINE_INPUT) & ~ENABLE_ECHO_INPUT)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    std::array<wchar_t, 128> buffer{};
    std::fputws(L"Paste the 64-character BIGJOE receiver session token (input hidden): ", stdout);
    std::fflush(stdout);
    DWORD length = 0;
    const BOOL read = ReadConsoleW(input, buffer.data(), static_cast<DWORD>(buffer.size() - 1), &length, nullptr);
    const DWORD readError = read ? ERROR_SUCCESS : GetLastError();
    SetConsoleMode(input, originalMode);
    std::fputws(L"\n", stdout);
    while (length && (buffer[length - 1] == L'\r' || buffer[length - 1] == L'\n')) --length;
    if (read && bigjoe::ValidToken(std::wstring_view(buffer.data(), length))) {
        token.assign(buffer.data(), length);
    }
    SecureZeroMemory(buffer.data(), sizeof(buffer));
    if (!read) return HRESULT_FROM_WIN32(readError);
    return token.empty() ? E_INVALIDARG : S_OK;
}

HRESULT Install() {
    std::wstring token;
    HRESULT hr = ReadToken(token);
    if (SUCCEEDED(hr)) hr = bigjoe::StoreSessionToken(token);
    if (!token.empty()) SecureZeroMemory(token.data(), token.size() * sizeof(wchar_t));
    if (FAILED(hr)) return hr;

    std::wstring serverPath;
    hr = GetModulePath(serverPath);
    if (SUCCEEDED(hr)) hr = RegisterClass(serverPath);
    ComPtr<IMFVirtualCamera> camera;
    if (SUCCEEDED(hr)) hr = CreateVirtualCamera(camera.GetAddressOf());
    if (SUCCEEDED(hr)) hr = camera->Start(nullptr);
    if (FAILED(hr)) {
        if (camera) camera->Remove();
        if (!serverPath.empty()) UnregisterClass(serverPath);
        bigjoe::DeleteSessionToken();
        return hr;
    }
    std::fputws(L"BIGJOE Virtual Camera is registered for this Windows user. It appears in camera selectors as \"BIGJOE Virtual Camera Windows Virtual Camera\".\n"
                L"The frame includes a visible BIGJOE AI OUTPUT disclosure. Select your physical microphone separately in your calling app.\n", stdout);
    return S_OK;
}

HRESULT Uninstall() {
    std::wstring serverPath;
    HRESULT hr = GetModulePath(serverPath);
    bool registered = false;
    if (SUCCEEDED(hr)) hr = IsClassRegistered(serverPath, registered);
    if (SUCCEEDED(hr) && registered) {
        ComPtr<IMFVirtualCamera> camera;
        hr = CreateVirtualCamera(camera.GetAddressOf());
        if (SUCCEEDED(hr)) {
            hr = camera->Remove();
            if (FAILED(hr) && hr != MF_E_NOT_FOUND && hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) return hr;
            hr = camera->Shutdown();
        }
    }
    if (SUCCEEDED(hr)) hr = UnregisterClass(serverPath);
    if (FAILED(hr)) return hr;
    hr = bigjoe::DeleteSessionToken();
    if (FAILED(hr)) return hr;
    std::fputws(L"BIGJOE Virtual Camera registration and saved token were removed for this Windows user.\n", stdout);
    return S_OK;
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2 || (wcscmp(argv[1], L"--install") != 0 && wcscmp(argv[1], L"--uninstall") != 0)) {
        std::fputws(L"Usage: BigjoeVirtualCameraSetup.exe --install | --uninstall\n"
                    L"Install prompts for the session token without echo and stores it with Windows DPAPI.\n", stderr);
        return 2;
    }
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com)) {
        std::fwprintf(stderr, L"COM initialization failed: 0x%08lX\n", static_cast<unsigned long>(com));
        return 1;
    }
    HRESULT hr = MFStartup(MF_VERSION);
    if (SUCCEEDED(hr)) {
        hr = wcscmp(argv[1], L"--install") == 0 ? Install() : Uninstall();
        MFShutdown();
    }
    CoUninitialize();
    if (FAILED(hr)) std::fwprintf(stderr, L"Camera setup failed: 0x%08lX\n", static_cast<unsigned long>(hr));
    return FAILED(hr) ? 1 : 0;
}
