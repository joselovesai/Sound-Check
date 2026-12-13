#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
using namespace std::chrono_literals;

inline void check(HRESULT hr) {
    if (FAILED(hr)) throw hr;
}

struct Apartment {
    Apartment() { check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)); }
    ~Apartment() { CoUninitialize(); }
};
inline ComPtr<IMMDeviceEnumerator> enumerator() {
    ComPtr<IMMDeviceEnumerator> devices;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&devices)));
    return devices;
}

struct Input {
    std::wstring id, name;
    bool operator==(const Input&) const = default;
};
inline std::vector<Input> inputs() {
    auto devices = enumerator();
    ComPtr<IMMDeviceCollection> list;
    check(devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &list));
    UINT count;
    check(list->GetCount(&count));
    std::vector<Input> result;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        check(list->Item(i, &device));
        ComPtr<IPropertyStore> properties;
        check(device->OpenPropertyStore(STGM_READ, &properties));
        LPWSTR id;
        check(device->GetId(&id));
        PROPVARIANT value{};
        properties->GetValue(PKEY_Device_FriendlyName, &value);
        result.push_back({id, value.vt == VT_LPWSTR ? value.pwszVal : L"Audio input"});
        CoTaskMemFree(id);
        PropVariantClear(&value);
    }
    return result;
}

constexpr unsigned rate = 16000;
struct Frame { short left, right; };
struct History {
    std::vector<Frame> data = std::vector<Frame>(30 * rate);
    size_t total = 0;
    void append(const short* samples, UINT count, unsigned channels) {
        for (UINT i = 0; i < count; ++i) {
            Frame frame{};
            if (samples) frame = {samples[i*channels], samples[i*channels+channels-1]};
            data[total++ % data.size()] = frame;
        }
    }
    Frame back(size_t offset) const { return data[(total-1-offset) % data.size()]; }
    std::vector<short> mono() const {
        std::vector<short> audio(std::min(total, data.size()));
        double left = 0, right = 0, sum = 0;
        for (size_t i = 0; i < audio.size(); ++i) {
            auto frame = back(i);
            left += double(frame.left)*frame.left;
            right += double(frame.right)*frame.right;
            double both = double(frame.left)+frame.right;
            sum += both*both;
        }
        // Avoid losing speech to a dead channel or opposite polarities.
        bool useOne = std::min(left,right)*16 < std::max(left,right) ||
                      sum < 0.10*(left+right);
        for (size_t i = 0; i < audio.size(); ++i) {
            auto frame = back(audio.size()-1-i);
            if (useOne) audio[i] = left >= right ? frame.left : frame.right;
            else audio[i] = short((int(frame.left)+frame.right)/2);
        }
        return audio;
    }
};

#include "diagnostics.h"

struct Monitor {
    std::mutex lock;
    History history;
    Diagnostics diagnostics;
    unsigned channels = 0;
    HRESULT status = S_FALSE;
    unsigned gaps = 0;
    std::jthread worker;
    void stop() {
        if (worker.joinable()) {
            worker.request_stop();
            worker.join();
        }
    }
    void start(std::wstring id) {
        stop();
        history = {};
        diagnostics = {};
        gaps = channels = 0;
        status = S_FALSE;
        worker = std::jthread([this,id](std::stop_token cancel) {
            try {
                Apartment apartment;
                capture(id, cancel);
            } catch (HRESULT error) {
                std::lock_guard guard(lock);
                if (history.total) diagnostics.flag(Lost,history.total,history);
                status = error;
            }
        });
    }
    void capture(const std::wstring& id, std::stop_token cancel) {
        auto devices = enumerator();
        ComPtr<IMMDevice> device;
        check(devices->GetDevice(id.c_str(), &device));
        auto openStream = [&](bool raw, WORD& count) {
            ComPtr<IAudioClient> client;
            check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client));
            ComPtr<IAudioClient2> advanced;
            if (raw) {
                check(client.As(&advanced));
                AudioClientProperties properties{sizeof(AudioClientProperties), FALSE,
                                                 AudioCategory_Other, AUDCLNT_STREAMOPTIONS_RAW};
                check(advanced->SetClientProperties(&properties));
            }
            WAVEFORMATEX* mix;
            check(client->GetMixFormat(&mix));
            count = mix->nChannels >= 2 ? 2 : 1;
            CoTaskMemFree(mix);
            // Windows resamples the shared input before delivering signed PCM.
            WAVEFORMATEX format{WAVE_FORMAT_PCM,count,rate,rate*count*2,WORD(count*2),16,0};
            check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                  AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                  5000000,0,&format,nullptr));
            return client;
        };
        WORD count = 0;
        ComPtr<IAudioClient> client;
        try {
            client = openStream(true, count);
        } catch (HRESULT) {
            client = openStream(false, count);
        }
        ComPtr<IAudioCaptureClient> stream;
        check(client->GetService(IID_PPV_ARGS(&stream)));
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        check(client->Start());
        auto lastPacket = std::chrono::steady_clock::now();
        while (!cancel.stop_requested()) {
            BYTE* bytes = nullptr;
            UINT frames = 0;
            DWORD flags = 0;
            HRESULT hr = stream->GetBuffer(&bytes,&frames,&flags,nullptr,nullptr);
            check(hr);
            if (hr == AUDCLNT_S_BUFFER_EMPTY) {
                if (std::chrono::steady_clock::now()-lastPacket > 3s)
                    throw HRESULT_FROM_WIN32(ERROR_TIMEOUT);
                std::this_thread::sleep_for(5ms);
                continue;
            }
            lastPacket = std::chrono::steady_clock::now();
            {
                std::lock_guard guard(lock);
                bool gap = history.total && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY);
                if (gap) ++gaps;
                history.append(flags & AUDCLNT_BUFFERFLAGS_SILENT ? nullptr :
                               reinterpret_cast<short*>(bytes), frames, count);
                diagnostics.analyze(history,count,gap);
                channels = count;
                status = S_OK;
            }
            check(stream->ReleaseBuffer(frames));
        }
        client->Stop();
    }
};
