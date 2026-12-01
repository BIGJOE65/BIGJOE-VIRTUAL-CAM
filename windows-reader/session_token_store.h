#pragma once

#include <windows.h>
#include <string>
#include <string_view>

namespace bigjoe {
HRESULT StoreSessionToken(std::wstring_view token);
HRESULT LoadSessionToken(std::wstring& token);
HRESULT DeleteSessionToken();
}
