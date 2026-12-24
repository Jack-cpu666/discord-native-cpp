// Compile-time Debug Mode toggle for Discord Native C++.
// Flip ENABLE_DEBUG to `true` to enable:
//   - On-screen Debug HUD (FPS, RAM MB, Gateway ping/state, CDN image cache count, active IDs, hit region)
//   - Verbose file & OutputDebugStringA logging to `discord_debug.log` (REST, Gateway, Images, UI events)
// Flip ENABLE_DEBUG to `false` for a completely clean, 1-to-1 Discord UI with zero debug overlays.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>

namespace discord::debug {

// >>> TOGGLE DEBUG MODE HERE (true = ON, false = OFF) <<<
inline constexpr bool ENABLE_DEBUG = false;

inline void Log(const char* category, const std::string& msg) {
    if constexpr (!ENABLE_DEBUG) {
        (void)category;
        (void)msg;
        return;
    } else {
        static std::mutex log_mu;
        std::lock_guard<std::mutex> lock(log_mu);
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char prefix[64]{};
        std::snprintf(prefix, sizeof(prefix), "[%02d:%02d:%02d.%03d][%s] ",
                      st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, category);
        std::string line = std::string(prefix) + msg + "\n";
        OutputDebugStringA(line.c_str());
        std::ofstream ofs("discord_debug.log", std::ios::app);
        if (ofs) ofs << line;
    }
}

} // namespace discord::debug
