#include <windows.h>
#include <mfapi.h>
#include <mfvirtualcamera.h>
#include <wrl/client.h>
#include <cstdio>
#include <cwchar>

namespace {
constexpr wchar_t CameraName[] = L"BIGJOE Virtual Camera Test Pattern";
constexpr wchar_t SampleSource[] = L"{7B89B92E-FE71-42D0-8A41-E137D06EA184}";

int ReportFailure(const wchar_t* operation, HRESULT result) {
    std::fwprintf(stderr, L"%ls failed (HRESULT 0x%08lX).\n",
                  operation, static_cast<unsigned long>(result));
    return 1;
}

int RunCameraSession() {
    Microsoft::WRL::ComPtr<IMFVirtualCamera> camera;
    HRESULT result = MFCreateVirtualCamera(
        MFVirtualCameraType_SoftwareCameraSource,
        MFVirtualCameraLifetime_Session,
        MFVirtualCameraAccess_CurrentUser,
        CameraName, SampleSource, nullptr, 0, camera.GetAddressOf());
    if (FAILED(result)) return ReportFailure(L"Create virtual camera", result);

    result = camera->Start(nullptr);
    if (FAILED(result)) {
        camera->Remove();
        return ReportFailure(L"Start virtual camera", result);
    }

    std::wprintf(L"Test camera active. Select it in your test app. Press Enter here to remove it.\n");
    std::fflush(stdout);
    std::getchar();

    const HRESULT stopped = camera->Stop();
    const HRESULT removed = camera->Remove();
    if (FAILED(removed)) return ReportFailure(L"Remove virtual camera", removed);
    if (FAILED(stopped)) return ReportFailure(L"Stop virtual camera", stopped);
    std::wprintf(L"Test camera removed.\n");
    return 0;
}
}

int wmain() {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(result)) return ReportFailure(L"Initialize COM", result);
    result = MFStartup(MF_VERSION);
    if (FAILED(result)) {
        CoUninitialize();
        return ReportFailure(L"Start Media Foundation", result);
    }

    const int status = RunCameraSession();
    MFShutdown();
    CoUninitialize();
    return status;
}
