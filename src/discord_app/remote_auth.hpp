#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include "models.hpp"

namespace discord {

class RemoteAuthClient {
public:
    using NotifyCallback = std::function<void()>;
    using TokenCallback = std::function<void(const std::string& token)>;

    RemoteAuthClient(AppState& state, NotifyCallback on_ui_dirty, TokenCallback on_token_received);
    ~RemoteAuthClient();

    void Start();
    void Stop();
    bool IsRunning() const { return running_.load(); }

private:
    void RunLoop();
    bool SendJson(const std::string& json_text);

    AppState& state_;
    NotifyCallback on_ui_dirty_;
    TokenCallback on_token_received_;
    std::atomic<bool> running_{false};
    std::thread worker_thread_;
    void* ws_handle_ = nullptr; // HINTERNET
};

} // namespace discord
