// Native Windows WASAPI Voice Audio Engine + Local discord-ipc-0 RPC Server
// Enumerates audio devices, captures real microphone RMS for speaking indicators,
// and listens on \\.\pipe\discord-ipc-0 for discord_game_sdk Rich Presence clients.
#pragma once

#include <atomic>
#include <functional>
#include <thread>
#include "models.hpp"

namespace discord {

class VoiceAndRpcEngine {
public:
    using NotifyCallback = std::function<void()>;

    VoiceAndRpcEngine(AppState& state, NotifyCallback on_ui_dirty);
    ~VoiceAndRpcEngine();

    void Start();
    void Stop();
    void RefreshAudioDevices();

    void JoinVoiceChannel(const std::string& guild_id, const std::string& channel_id, const std::string& channel_name);
    void LeaveVoiceChannel();
    void SetSoundsDir(const std::wstring& dir) { sounds_dir_ = dir; }
    void PlaySoundCue(const std::wstring& cue_name);
    void PlayUiChime(bool connect);

private:
    void CaptureLoop();
    void LocalRpcServerLoop();

    AppState& state_;
    NotifyCallback on_ui_dirty_;
    std::wstring sounds_dir_;
    std::atomic<bool> running_{false};
    std::atomic<bool> voice_active_{false};
    std::thread capture_thread_;
    std::thread rpc_thread_;
};

} // namespace discord
