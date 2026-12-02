#include "camera_class_id.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
using GetClassObject = HRESULT (STDAPICALLTYPE*)(REFCLSID, REFIID, void**);

bool Verify(HMODULE module) {
    const auto getClass = reinterpret_cast<GetClassObject>(GetProcAddress(module, "DllGetClassObject"));
    if (!getClass) return false;
    ComPtr<IClassFactory> factory;
    if (getClass(GUID_NULL, IID_PPV_ARGS(factory.GetAddressOf())) != CLASS_E_CLASSNOTAVAILABLE ||
        FAILED(getClass(bigjoe::CameraSourceClass, IID_PPV_ARGS(factory.GetAddressOf())))) return false;
    ComPtr<IMFMediaSource> source;
    if (FAILED(factory->CreateInstance(nullptr, IID_PPV_ARGS(source.GetAddressOf())))) return false;
    ComPtr<IMFMediaSourceEx> extended;
    ComPtr<IMFAttributes> sourceAttributes;
    ComPtr<IMFAttributes> streamAttributes;
    const bool exposesAttributes = SUCCEEDED(source.As(&extended)) &&
        SUCCEEDED(extended->GetSourceAttributes(sourceAttributes.GetAddressOf())) &&
        SUCCEEDED(extended->GetStreamAttributes(0, streamAttributes.GetAddressOf()));
    DWORD flags = 0;
    ComPtr<IMFPresentationDescriptor> descriptor;
    const bool live = SUCCEEDED(source->GetCharacteristics(&flags)) && (flags & MFMEDIASOURCE_IS_LIVE) &&
        SUCCEEDED(source->CreatePresentationDescriptor(descriptor.GetAddressOf()));
    return SUCCEEDED(source->Shutdown()) && live && exposesAttributes;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2 || FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    const HRESULT started = MFStartup(MF_VERSION);
    bool passed = false;
    if (SUCCEEDED(started)) {
        HMODULE module = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (module) passed = Verify(module);
        MFShutdown();
        if (module) FreeLibrary(module);
    }
    CoUninitialize();
    return passed ? 0 : 1;
}
