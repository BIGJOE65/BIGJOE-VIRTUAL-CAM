#include "camera_class_id.h"
#include "mf_camera_source.h"
#include <wrl/implements.h>
#include <new>

namespace {
using namespace Microsoft::WRL;

class CameraFactory final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IClassFactory, FtmBase> {
public:
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;

        try {
            ComPtr<IMFMediaSource> source;
            const HRESULT created = bigjoe::CreateCameraSource(
                [](bigjoe::Pixels&) { return false; }, source.GetAddressOf());
            if (FAILED(created)) return created;
            const HRESULT queried = source->QueryInterface(iid, object);
            if (FAILED(queried)) source->Shutdown();
            return queried;
        } catch (const std::bad_alloc&) {
            return E_OUTOFMEMORY;
        } catch (...) {
            return E_FAIL;
        }
    }

    STDMETHODIMP LockServer(BOOL) override { return S_OK; }
};
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** object) {
    if (!object) return E_POINTER;
    *object = nullptr;
    if (clsid != bigjoe::CameraSourceClass) return CLASS_E_CLASSNOTAVAILABLE;
    auto factory = Make<CameraFactory>();
    return factory ? factory->QueryInterface(iid, object) : E_OUTOFMEMORY;
}

STDAPI DllCanUnloadNow() {
    // The in-process preview may still have background source threads.
    return S_FALSE;
}
