#include "session_token_store.h"
#include "frame_format.h"
#include <windows.h>
#include <dpapi.h>
#include <array>
#include <iterator>
#include <vector>

namespace bigjoe {
namespace {
constexpr wchar_t productDirectory[] = L"\\BIGJOE\\VirtualCam";
constexpr wchar_t tokenFile[] = L"\\receiver-token.bin";
constexpr wchar_t entropyText[] = L"BIGJOE Virtual Camera session token v1";

HRESULT TokenPath(std::wstring& path, bool createDirectory) {
    std::array<wchar_t, MAX_PATH> localAppData{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData.data(),
                                                  static_cast<DWORD>(localAppData.size()));
    if (length == 0 || length >= localAppData.size()) {
        return HRESULT_FROM_WIN32(length == 0 ? GetLastError() : ERROR_INSUFFICIENT_BUFFER);
    }

    std::wstring directory(localAppData.data(), length);
    directory += productDirectory;
    if (createDirectory && !CreateDirectoryW(directory.c_str(), nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    path = directory + tokenFile;
    return S_OK;
}

HRESULT Protect(std::wstring_view token, DATA_BLOB& encrypted) {
    std::string bytes;
    bytes.reserve(token.size());
    for (const wchar_t character : token) bytes.push_back(static_cast<char>(character));
    DATA_BLOB input{static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(bytes.data())};
    DATA_BLOB entropy{static_cast<DWORD>((std::size(entropyText) - 1) * sizeof(wchar_t)),
                      reinterpret_cast<BYTE*>(const_cast<wchar_t*>(entropyText))};
    const BOOL protectedData = CryptProtectData(&input, L"BIGJOE Virtual Camera token",
        &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &encrypted);
    SecureZeroMemory(bytes.data(), bytes.size());
    return protectedData ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

HRESULT Unprotect(DATA_BLOB& encrypted, std::wstring& token) {
    DATA_BLOB decrypted{};
    DATA_BLOB entropy{static_cast<DWORD>((std::size(entropyText) - 1) * sizeof(wchar_t)),
                      reinterpret_cast<BYTE*>(const_cast<wchar_t*>(entropyText))};
    if (!CryptUnprotectData(&encrypted, nullptr, &entropy, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &decrypted)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    const auto clear = [&] {
        if (decrypted.pbData) {
            SecureZeroMemory(decrypted.pbData, decrypted.cbData);
            LocalFree(decrypted.pbData);
        }
    };
    if (decrypted.cbData != 64) {
        clear();
        return E_INVALIDARG;
    }
    std::wstring result;
    result.reserve(decrypted.cbData);
    for (DWORD i = 0; i < decrypted.cbData; ++i) {
        result.push_back(static_cast<wchar_t>(decrypted.pbData[i]));
    }
    clear();
    if (!ValidToken(result)) return E_INVALIDARG;
    token.swap(result);
    return S_OK;
}
}

HRESULT StoreSessionToken(std::wstring_view token) {
    if (!ValidToken(token)) return E_INVALIDARG;
    DATA_BLOB encrypted{};
    HRESULT hr = Protect(token, encrypted);
    if (FAILED(hr)) return hr;
    std::wstring path;
    hr = TokenPath(path, true);
    if (FAILED(hr)) {
        SecureZeroMemory(encrypted.pbData, encrypted.cbData);
        LocalFree(encrypted.pbData);
        return hr;
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        hr = HRESULT_FROM_WIN32(GetLastError());
    } else {
        DWORD written = 0;
        const BOOL success = WriteFile(file, encrypted.pbData, encrypted.cbData, &written, nullptr);
        hr = success && written == encrypted.cbData ? S_OK :
            HRESULT_FROM_WIN32(success ? ERROR_WRITE_FAULT : GetLastError());
        if (SUCCEEDED(hr) && !FlushFileBuffers(file)) hr = HRESULT_FROM_WIN32(GetLastError());
        CloseHandle(file);
    }
    SecureZeroMemory(encrypted.pbData, encrypted.cbData);
    LocalFree(encrypted.pbData);
    return hr;
}

HRESULT LoadSessionToken(std::wstring& token) {
    std::wstring path;
    HRESULT hr = TokenPath(path, false);
    if (FAILED(hr)) return hr;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(GetLastError());
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) {
        hr = HRESULT_FROM_WIN32(GetLastError());
        CloseHandle(file);
        return hr;
    }
    if (size.QuadPart <= 0 || size.QuadPart > 4096) {
        hr = HRESULT_FROM_WIN32(ERROR_FILE_INVALID);
        CloseHandle(file);
        return hr;
    }
    std::vector<BYTE> bytes(static_cast<std::size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL success = ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
    hr = success && read == static_cast<DWORD>(bytes.size()) ? S_OK :
        HRESULT_FROM_WIN32(success ? ERROR_HANDLE_EOF : GetLastError());
    CloseHandle(file);
    if (FAILED(hr)) {
        SecureZeroMemory(bytes.data(), bytes.size());
        return hr;
    }
    DATA_BLOB encrypted{static_cast<DWORD>(bytes.size()), bytes.data()};
    hr = Unprotect(encrypted, token);
    SecureZeroMemory(bytes.data(), bytes.size());
    return hr;
}

HRESULT DeleteSessionToken() {
    std::wstring path;
    const HRESULT hr = TokenPath(path, false);
    if (FAILED(hr)) return hr;
    if (DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND) return S_OK;
    return HRESULT_FROM_WIN32(GetLastError());
}
}
