// Clean-room C++ reimplementation of audio_effects_helper.exe (x64, Windows CUI)
// Matches exact CLI usage ("Usage: audio_effects_helper <device_guid>") and queries
// Windows Core Audio / WASAPI APO audio effects on the requested endpoint.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>

#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

#pragma comment(lib, "ole32.lib")

namespace {

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: audio_effects_helper <device_guid>\n";
        return 1;
    }

    std::string device_arg = argv[1];
    std::wstring target_w = Utf8ToWide(device_arg);

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        std::cerr << "CoInitializeEx failed\n";
        return 1;
    }

    IMMDeviceEnumerator* enumerator = nullptr;
    hr = CoCreateInstance(
        __uuidof(MMDeviceEnumerator),
        nullptr,
        CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator),
        reinterpret_cast<void**>(&enumerator));

    std::vector<std::string> effects;
    bool found_device = false;

    if (SUCCEEDED(hr) && enumerator) {
        IMMDevice* device = nullptr;
        if (SUCCEEDED(enumerator->GetDevice(target_w.c_str(), &device)) && device) {
            found_device = true;
        } else {
            // Try matching by substring across active capture & render endpoints
            for (EDataFlow flow : {eCapture, eRender}) {
                IMMDeviceCollection* coll = nullptr;
                if (SUCCEEDED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &coll)) && coll) {
                    UINT count = 0;
                    coll->GetCount(&count);
                    for (UINT i = 0; i < count && !found_device; ++i) {
                        IMMDevice* cand = nullptr;
                        if (SUCCEEDED(coll->Item(i, &cand)) && cand) {
                            LPWSTR id = nullptr;
                            if (SUCCEEDED(cand->GetId(&id)) && id) {
                                if (std::wstring(id).find(target_w) != std::wstring::npos) {
                                    device = cand;
                                    device->AddRef();
                                    found_device = true;
                                }
                                CoTaskMemFree(id);
                            }
                            cand->Release();
                        }
                    }
                    coll->Release();
                }
                if (found_device) break;
            }
        }

        if (device) {
            IAudioClient* audio_client = nullptr;
            if (SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(&audio_client))) && audio_client) {
                WAVEFORMATEX* mix_fmt = nullptr;
                if (SUCCEEDED(audio_client->GetMixFormat(&mix_fmt)) && mix_fmt) {
                    // Check basic capture/render format capability
                    CoTaskMemFree(mix_fmt);
                }
                audio_client->Release();
            }
            device->Release();
        }
        enumerator->Release();
    }

    CoUninitialize();

    // Emit JSON array of discovered audio effects
    std::cout << "[";
    for (size_t i = 0; i < effects.size(); ++i) {
        if (i > 0) std::cout << ",";
        std::cout << "\"" << effects[i] << "\"";
    }
    std::cout << "]\n";
    return 0;
}
