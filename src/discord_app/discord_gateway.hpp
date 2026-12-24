// Real Discord Gateway v10 WebSocket client (wss://gateway.discord.gg/?v=10&encoding=json)
// Uses native Windows WinHTTP WebSocket API for real-time events, heartbeats, Identify/Resume,
// Voice State Update (op 4), and Presence Update (op 3).
#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include "json.hpp"
#include "models.hpp"

namespace discord {

class DiscordGatewayClient {
public:
    using NotifyCallback = std::function<void()>;

    DiscordGatewayClient(AppState& state, NotifyCallback on_ui_dirty);
    ~DiscordGatewayClient();

    void Start(const std::string& token);
    void Stop();

    void SendVoiceStateUpdate(const std::string& guild_id, const std::string& channel_id, bool self_mute, bool self_deaf);
    void SendPresenceUpdate(PresenceStatus status, const std::string& activity_name);
    void SubscribeGuildChannelMembers(const std::string& guild_id, const std::string& channel_id);

    static bool ApplyGuildMemberListUpdate(AppState& state, const Json& d);

    bool IsConnected() const { return connected_.load(); }

private:
    void RunLoop();
    void HeartbeatLoop();
    bool SendJson(const Json& payload);
    void HandlePacket(const Json& pkt);
    void HandleDispatch(const std::string& event_name, const Json& d);

    AppState& state_;
    NotifyCallback on_ui_dirty_;

    std::string token_;
    std::string session_id_;
    std::atomic<bool> running_{false};
    std::atomic<bool> connected_{false};
    std::atomic<int64_t> last_seq_{-1};
    std::atomic<int> heartbeat_interval_ms_{41250};
    std::chrono::steady_clock::time_point last_heartbeat_sent_;

    std::mutex ws_send_mutex_;
    void* ws_handle_ = nullptr; // HINTERNET
    std::thread worker_thread_;
    std::thread heartbeat_thread_;
};

} // namespace discord
