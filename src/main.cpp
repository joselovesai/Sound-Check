#include <windows.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <string>
#include <string_view>

using Microsoft::WRL::ComPtr;

// Enumerate endpoints without opening a recording stream.
HRESULT countInputs(UINT& count) {
    ComPtr<IMMDeviceEnumerator> devices;
    HRESULT result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                      CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&devices));
    if (FAILED(result)) return result;
    ComPtr<IMMDeviceCollection> inputs;
    result = devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &inputs);
    if (FAILED(result)) return result;
    return inputs->GetCount(&count);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int) {
    UINT count = 0;
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(result)) {
        result = countInputs(count);
        CoUninitialize();
    }
    if (std::wstring_view(arguments) != L"--self-test") {
        const std::wstring status = SUCCEEDED(result)
            ? L"Available audio inputs: " + std::to_wstring(count)
            : L"Windows could not list audio inputs. Check the Windows Audio service.";
        MessageBoxW(nullptr, (status + L"\nMonitoring is off.").c_str(),
                    L"SoundCheck | Device check", MB_OK | (FAILED(result) ? MB_ICONWARNING : MB_ICONINFORMATION));
    }
    return FAILED(result) ? 1 : 0;
}
