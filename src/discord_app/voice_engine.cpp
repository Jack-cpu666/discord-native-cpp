// Native Windows WASAPI microphone capture & device enumeration + Local discord-ipc-0 RPC server.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmsystem.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "json.hpp"
#include "voice_engine.hpp"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winmm.lib")

namespace discord {

namespace {

static std::string WideToUtf8(const wchar_t* w) {
    if (!w) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string out(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), len, nullptr, nullptr);
    return out;
}

static std::vector<std::string> EnumEndpoints(EDataFlow flow) {
    std::vector<std::string> names;
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator))) || !enumerator) {
        return names;
    }
    IMMDeviceCollection* coll = nullptr;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &coll)) && coll) {
        UINT count = 0;
        coll->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* dev = nullptr;
            if (SUCCEEDED(coll->Item(i, &dev)) && dev) {
                IPropertyStore* props = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props)) && props) {
                    PROPVARIANT pv;
                    PropVariantInit(&pv);
                    if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
                        names.push_back(WideToUtf8(pv.pwszVal));
                    }
                    PropVariantClear(&pv);
                    props->Release();
                }
                dev->Release();
            }
        }
        coll->Release();
    }
    enumerator->Release();
    return names;
}

#pragma pack(push, 1)
struct RpcIpcHeader {
    uint32_t opcode;
    uint32_t length;
};
#pragma pack(pop)

} // namespace

VoiceAndRpcEngine::VoiceAndRpcEngine(AppState& state, NotifyCallback on_ui_dirty)
    : state_(state), on_ui_dirty_(std::move(on_ui_dirty)) {}

VoiceAndRpcEngine::~VoiceAndRpcEngine() {
    Stop();
}

void VoiceAndRpcEngine::Start() {
    running_ = true;
    RefreshAudioDevices();
    rpc_thread_ = std::thread(&VoiceAndRpcEngine::LocalRpcServerLoop, this);
}

void VoiceAndRpcEngine::Stop() {
    running_ = false;
    voice_active_ = false;
    if (rpc_thread_.joinable()) {
        CancelSynchronousIo(reinterpret_cast<HANDLE>(rpc_thread_.native_handle()));
        HANDLE dummy = CreateFileA("\\\\.\\pipe\\discord-ipc-0", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (dummy != INVALID_HANDLE_VALUE) CloseHandle(dummy);
        rpc_thread_.join();
    }
    if (capture_thread_.joinable()) capture_thread_.join();
}

void VoiceAndRpcEngine::RefreshAudioDevices() {
    auto inputs = EnumEndpoints(eCapture);
    auto outputs = EnumEndpoints(eRender);
    if (inputs.empty()) inputs.push_back("Default Microphone");
    if (outputs.empty()) outputs.push_back("Default Speakers");

    std::lock_guard<std::mutex> lock(state_.mutex);
    state_.audio_input_devices = std::move(inputs);
    state_.audio_output_devices = std::move(outputs);
}

void VoiceAndRpcEngine::PlaySoundCue(const std::wstring& cue_name) {
    if (sounds_dir_.empty()) return;
    std::wstring full = sounds_dir_ + L"\\" + cue_name + L".wav";
    PlaySoundW(full.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

void VoiceAndRpcEngine::PlayUiChime(bool connect) {
    PlaySoundCue(connect ? L"voice_join" : L"voice_leave");
}

void VoiceAndRpcEngine::JoinVoiceChannel(const std::string& guild_id, const std::string& channel_id, const std::string& channel_name) {
    LeaveVoiceChannel();
    {
        std::lock_guard<std::mutex> lock(state_.mutex);
        state_.voice_guild_id = guild_id;
        state_.voice_channel_id = channel_id;
        state_.voice_channel_name = channel_name;
        for (auto& g : state_.guilds) {
            if (g.id == guild_id) {
                for (auto& c : g.channels) {
                    if (c.id == channel_id) {
                        bool present = false;
                        for (const auto& p : c.voice_participants) {
                            if (p == state_.me.display_name) present = true;
                        }
                        if (!present) c.voice_participants.push_back(state_.me.display_name);
                    }
                }
            }
        }
    }
    voice_active_ = true;
    capture_thread_ = std::thread(&VoiceAndRpcEngine::CaptureLoop, this);
    PlayUiChime(true);
    if (on_ui_dirty_) on_ui_dirty_();
}

void VoiceAndRpcEngine::LeaveVoiceChannel() {
    voice_active_ = false;
    if (capture_thread_.joinable()) capture_thread_.join();
    {
        std::lock_guard<std::mutex> lock(state_.mutex);
        if (!state_.voice_channel_id.empty()) {
            for (auto& g : state_.guilds) {
                for (auto& c : g.channels) {
                    if (c.id == state_.voice_channel_id) {
                        auto& vp = c.voice_participants;
                        vp.erase(std::remove(vp.begin(), vp.end(), state_.me.display_name), vp.end());
                    }
                }
            }
            PlayUiChime(false);
        }
        state_.voice_guild_id.clear();
        state_.voice_channel_id.clear();
        state_.voice_channel_name.clear();
        state_.mic_level = 0.0f;
        state_.is_speaking = false;
    }
    if (on_ui_dirty_) on_ui_dirty_();
}

void VoiceAndRpcEngine::CaptureLoop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioClient* audio_client = nullptr;
    IAudioCaptureClient* capture_client = nullptr;
    WAVEFORMATEX* mix_fmt = nullptr;

    bool initialized = false;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                   __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator))) && enumerator) {
        if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture, eCommunications, &device)) && device) {
            if (SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                           reinterpret_cast<void**>(&audio_client))) && audio_client) {
                if (SUCCEEDED(audio_client->GetMixFormat(&mix_fmt)) && mix_fmt) {
                    if (SUCCEEDED(audio_client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 1000000, 0, mix_fmt, nullptr))) {
                        if (SUCCEEDED(audio_client->GetService(__uuidof(IAudioCaptureClient),
                                                               reinterpret_cast<void**>(&capture_client))) && capture_client) {
                            if (SUCCEEDED(audio_client->Start())) {
                                initialized = true;
                            }
                        }
                    }
                }
            }
        }
    }

    while (running_ && voice_active_) {
        float rms = 0.0f;
        if (initialized && capture_client && mix_fmt) {
            UINT32 packet_len = 0;
            while (SUCCEEDED(capture_client->GetNextPacketSize(&packet_len)) && packet_len > 0) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (SUCCEEDED(capture_client->GetBuffer(&data, &frames, &flags, nullptr, nullptr))) {
                    if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && data && frames > 0 && mix_fmt->wBitsPerSample == 32) {
                        const float* samples = reinterpret_cast<const float*>(data);
                        size_t total = static_cast<size_t>(frames) * mix_fmt->nChannels;
                        double sum_sq = 0.0;
                        for (size_t i = 0; i < total; ++i) {
                            sum_sq += static_cast<double>(samples[i]) * samples[i];
                        }
                        rms = static_cast<float>(std::sqrt(sum_sq / static_cast<double>(total)));
                    }
                    capture_client->ReleaseBuffer(frames);
                }
            }
        }

        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(state_.mutex);
            float effective = (state_.self_mute || state_.self_deaf) ? 0.0f : (std::min)(1.0f, rms * 6.0f);
            bool speaking = effective > 0.06f;
            if (std::fabs(state_.mic_level - effective) > 0.02f || state_.is_speaking != speaking) {
                state_.mic_level = effective;
                state_.is_speaking = speaking;
                changed = true;
            }
        }
        if (changed && on_ui_dirty_) on_ui_dirty_();
        Sleep(40);
    }

    if (audio_client) {
        audio_client->Stop();
        audio_client->Release();
    }
    if (capture_client) capture_client->Release();
    if (mix_fmt) CoTaskMemFree(mix_fmt);
    if (device) device->Release();
    if (enumerator) enumerator->Release();
    CoUninitialize();
}

void VoiceAndRpcEngine::LocalRpcServerLoop() {
    while (running_) {
        HANDLE pipe = CreateNamedPipeA(
            "\\\\.\\pipe\\discord-ipc-0",
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            4,
            65536,
            65536,
            0,
            nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            for (int i = 0; i < 20 && running_; ++i) Sleep(100);
            continue;
        }

        BOOL connected = ConnectNamedPipe(pipe, nullptr) ? TRUE : (GetLastError() == ERROR_PIPE_CONNECTED);
        if (connected && running_) {
            while (running_) {
                RpcIpcHeader hdr{};
                DWORD read_bytes = 0;
                if (!ReadFile(pipe, &hdr, sizeof(hdr), &read_bytes, nullptr) || read_bytes != sizeof(hdr)) {
                    break;
                }
                if (hdr.length > 1024 * 1024) break;
                std::string body(hdr.length, '\0');
                if (hdr.length > 0 && (!ReadFile(pipe, body.data(), hdr.length, &read_bytes, nullptr) || read_bytes != hdr.length)) {
                    break;
                }

                if (hdr.opcode == 0) { // HANDSHAKE -> reply READY
                    std::string ready_resp;
                    {
                        std::lock_guard<std::mutex> lock(state_.mutex);
                        Json resp = Json::MakeObject();
                        resp["cmd"] = "DISPATCH";
                        resp["evt"] = "READY";
                        Json data = Json::MakeObject();
                        data["v"] = 1;
                        Json user = Json::MakeObject();
                        user["id"] = state_.me.id;
                        user["username"] = state_.me.username;
                        user["discriminator"] = state_.me.discriminator;
                        data["user"] = std::move(user);
                        resp["data"] = std::move(data);
                        ready_resp = resp.Dump();
                    }
                    RpcIpcHeader out_hdr{1, static_cast<uint32_t>(ready_resp.size())};
                    DWORD written = 0;
                    WriteFile(pipe, &out_hdr, sizeof(out_hdr), &written, nullptr);
                    WriteFile(pipe, ready_resp.data(), static_cast<DWORD>(ready_resp.size()), &written, nullptr);
                } else if (hdr.opcode == 1) { // FRAME (e.g., SET_ACTIVITY)
                    Json req = Json::ParseOrNull(body);
                    if (req["cmd"].AsString() == "SET_ACTIVITY") {
                        std::string details = req["args"]["activity"]["details"].AsString();
                        std::string state_txt = req["args"]["activity"]["state"].AsString();
                        {
                            std::lock_guard<std::mutex> lock(state_.mutex);
                            state_.rpc_activity_name = details.empty() ? state_txt : details;
                            state_.rpc_activity_details = state_txt;
                        }
                        if (on_ui_dirty_) on_ui_dirty_();
                    }
                } else if (hdr.opcode == 3) { // PING -> PONG
                    RpcIpcHeader pong{4, hdr.length};
                    DWORD written = 0;
                    WriteFile(pipe, &pong, sizeof(pong), &written, nullptr);
                    if (!body.empty()) WriteFile(pipe, body.data(), hdr.length, &written, nullptr);
                } else if (hdr.opcode == 2) {
                    break;
                }
            }
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}

} // namespace discord
