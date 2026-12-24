// Shared IPC & Shared-Memory Framebuffer layer for discord_overlay_sdk and DiscordHook.
// Uses exact original Discord kernel object / named pipe names:
//   - DiscordOverlay_Framebuffer_Memory_<pid>
//   - DiscordVideoHook_Framebuffer_Memory_<pid>
//   - DiscordOverlay_Framebuffer_Mutex_<pid>
//   - \\.\pipe\DiscordHook_CommandPipe_<pid>
//   - \\.\pipe\DiscordHook_Info_<pid>
//   - \\.\pipe\DiscordHook_Log_<pid>

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace discord::ipc {

// Shared framebuffer header matching DiscordOverlay_Framebuffer_Memory_<pid>
struct OverlayFramebufferHeader {
    uint32_t magic;        // 'DSCO' or version tag
    uint32_t frame_count;
    uint32_t width;
    uint32_t height;
    uint32_t dirty_x;
    uint32_t dirty_y;
    uint32_t dirty_w;
    uint32_t dirty_h;
    // Followed immediately by width * height * 4 bytes of BGRA8 pixel data
};

inline std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

class CommandPipeClient {
public:
    CommandPipeClient() = default;
    ~CommandPipeClient() { Close(); }

    void Start(DWORD pid = GetCurrentProcessId()) {
        std::lock_guard<std::mutex> lock(mu_);
        if (running_) return;
        pid_ = pid;
        pipe_name_ = "\\\\.\\pipe\\DiscordHook_CommandPipe_" + std::to_string(pid_);
        running_ = true;
    }

    void Close() {
        std::lock_guard<std::mutex> lock(mu_);
        running_ = false;
        if (pipe_ != INVALID_HANDLE_VALUE) {
            CloseHandle(pipe_);
            pipe_ = INVALID_HANDLE_VALUE;
        }
    }

    bool SendJson(const std::string& json) {
        std::lock_guard<std::mutex> lock(mu_);
        if (!running_) {
            pid_ = GetCurrentProcessId();
            pipe_name_ = "\\\\.\\pipe\\DiscordHook_CommandPipe_" + std::to_string(pid_);
            running_ = true;
        }
        if (pipe_ == INVALID_HANDLE_VALUE) {
            pipe_ = CreateFileA(
                pipe_name_.c_str(),
                GENERIC_READ | GENERIC_WRITE,
                0,
                nullptr,
                OPEN_EXISTING,
                0,
                nullptr);
            if (pipe_ == INVALID_HANDLE_VALUE) {
                return false;
            }
        }
        // Framed length-prefixed JSON payload
        uint32_t len = static_cast<uint32_t>(json.size());
        DWORD written = 0;
        if (!WriteFile(pipe_, &len, sizeof(len), &written, nullptr) ||
            !WriteFile(pipe_, json.data(), len, &written, nullptr)) {
            CloseHandle(pipe_);
            pipe_ = INVALID_HANDLE_VALUE;
            return false;
        }
        return true;
    }

    const std::string& PipeName() const { return pipe_name_; }

private:
    std::mutex mu_;
    DWORD pid_ = 0;
    std::string pipe_name_;
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
    bool running_ = false;
};

class SharedFramebufferReader {
public:
    ~SharedFramebufferReader() { Close(); }

    bool Open(DWORD pid = GetCurrentProcessId()) {
        Close();
        std::string mem_name = "DiscordOverlay_Framebuffer_Memory_" + std::to_string(pid);
        std::string mtx_name = "DiscordOverlay_Framebuffer_Mutex_" + std::to_string(pid);

        mutex_ = OpenMutexA(SYNCHRONIZE, FALSE, mtx_name.c_str());
        mapping_ = OpenFileMappingA(FILE_MAP_READ, FALSE, mem_name.c_str());
        if (!mapping_) {
            Close();
            return false;
        }
        view_ = MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0);
        if (!view_) {
            Close();
            return false;
        }
        return true;
    }

    void Close() {
        if (view_) {
            UnmapViewOfFile(view_);
            view_ = nullptr;
        }
        if (mapping_) {
            CloseHandle(mapping_);
            mapping_ = nullptr;
        }
        if (mutex_) {
            CloseHandle(mutex_);
            mutex_ = nullptr;
        }
    }

    bool ReadFrame(std::vector<uint8_t>& bgra_out, uint32_t& width_out, uint32_t& height_out, uint32_t& last_frame) {
        if (!view_) return false;
        if (mutex_) {
            if (WaitForSingleObject(mutex_, 5) != WAIT_OBJECT_0) {
                return false;
            }
        }
        bool updated = false;
        const auto* hdr = static_cast<const OverlayFramebufferHeader*>(view_);
        if (hdr->width > 0 && hdr->height > 0 && hdr->width <= 8192 && hdr->height <= 8192 &&
            hdr->frame_count != last_frame) {
            const size_t bytes = static_cast<size_t>(hdr->width) * hdr->height * 4;
            bgra_out.resize(bytes);
            std::memcpy(bgra_out.data(), hdr + 1, bytes);
            width_out = hdr->width;
            height_out = hdr->height;
            last_frame = hdr->frame_count;
            updated = true;
        }
        if (mutex_) {
            ReleaseMutex(mutex_);
        }
        return updated;
    }

private:
    HANDLE mapping_ = nullptr;
    HANDLE mutex_ = nullptr;
    void* view_ = nullptr;
};

} // namespace discord::ipc
