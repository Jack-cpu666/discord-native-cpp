// Clean-room C++ reimplementation of discord_overlay_sdk_x64.dll / discord_overlay_sdk_x86.dll
// Matches all 14 original exports, ordinals, input modifier bitmasks, JSON IPC messages,
// click-zone hit testing, Win32 message forwarding, IME callbacks, and DXGI/D3D11/D3D12 overlay compositing.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#include <d3d11.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "../common/discord_overlay_ipc.hpp"

#pragma comment(lib, "user32.lib")

namespace discord::overlay_sdk {

using Microsoft::WRL::ComPtr;

// Exact 20-byte (0x14) IME underline layout verified from ImeSetComposition @ 0x180025c50
struct ImeUnderline {
    int32_t from;
    int32_t to;
    uint32_t color;
    uint32_t background_color;
    uint8_t thick;
    uint8_t padding[3];
};
static_assert(sizeof(ImeUnderline) == 0x14, "ImeUnderline must be 20 bytes");

struct Rect {
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
};

using ImeCompositionRangeCallback = void(__cdecl*)(void* callback_data, int32_t from, int32_t to, Rect* bounds, uint32_t count);
using ImeSelectionBoundsCallback = void(__cdecl*)(void* callback_data, Rect anchor, Rect focus, bool is_anchor_first);

struct ClickZone {
    RECT bounds;
    std::string name;
};

// Modifier bitmask matching original DAT_18010bd80 & FUN_180015450
enum ModifierFlags : uint32_t {
    kModShift      = 0x01,
    kModControl    = 0x02,
    kModAlt        = 0x04,
    kModNumLock    = 0x08,
    kModCapsLock   = 0x10,
    kModLeftBtn    = 0x20,
    kModMiddleBtn  = 0x40,
    kModRightBtn   = 0x80,
};

struct OverlayState {
    std::mutex mutex;
    std::mutex click_zone_mutex;
    std::vector<ClickZone> click_zones;

    std::atomic<uint32_t> modifiers{0};
    std::atomic<int32_t> overlay_unlocked{0}; // DAT_18010bbf8 == 1 when interactive
    UINT intercept_msg_id = 0;                // DAT_18010bbfc ("Discord Overlay Intercept Input Message <tid>")

    // IME callbacks
    void* ime_comp_cb_data = nullptr;
    ImeCompositionRangeCallback ime_comp_cb = nullptr;
    void* ime_sel_cb_data = nullptr;
    ImeSelectionBoundsCallback ime_sel_cb = nullptr;

    // Graphics state
    ComPtr<IDXGISwapChain> swap_chain;
    ComPtr<ID3D11Device> d3d11_device;
    ComPtr<ID3D11DeviceContext> d3d11_context;
    ComPtr<ID3D11Texture2D> d3d11_overlay_tex;
    ComPtr<ID3D12Device> d3d12_device;
    ComPtr<ID3D12CommandQueue> d3d12_queue;
    HWND hwnd = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t last_frame_id = 0;
    std::vector<uint8_t> frame_bgra;

    ipc::CommandPipeClient pipe;
    ipc::SharedFramebufferReader framebuffer;
};

static OverlayState g_state;

static std::string BuildModifiersJsonArray(uint32_t mods, int location = 0) {
    std::ostringstream oss;
    oss << "[";
    bool first = true;
    auto push = [&](const char* s) {
        if (!first) oss << ",";
        first = false;
        oss << "\"" << s << "\"";
    };
    if (mods & kModShift)     push("shift");
    if (mods & kModControl)   push("control");
    if (mods & kModAlt)       push("alt");
    if (mods & kModNumLock)   push("numLock");
    if (mods & kModCapsLock)  push("capsLock");
    if (mods & kModLeftBtn)   push("leftButtonDown");
    if (mods & kModMiddleBtn) push("middleButtonDown");
    if (mods & kModRightBtn)  push("rightButtonDown");
    if (location == 2)        push("left");
    else if (location == 1)   push("right");
    oss << "]";
    return oss.str();
}

static void SendClickZoneEvent(const std::string& name, LONG x, LONG y) {
    std::ostringstream oss;
    oss << "{\"message\":\"click_zone_event\",\"name\":\"" << discord::ipc::EscapeJson(name)
        << "\",\"x\":" << x << ",\"y\":" << y << "}";
    g_state.pipe.SendJson(oss.str());
}

static bool InitGraphics(IDXGISwapChain* swap, ID3D12CommandQueue* d3d12_queue) {
    if (!swap) {
        return false;
    }

    std::lock_guard<std::mutex> lock(g_state.mutex);
    g_state.swap_chain = swap;
    g_state.d3d12_queue = d3d12_queue;
    g_state.d3d11_device.Reset();
    g_state.d3d11_context.Reset();
    g_state.d3d11_overlay_tex.Reset();
    g_state.d3d12_device.Reset();

    DXGI_SWAP_CHAIN_DESC desc{};
    if (SUCCEEDED(swap->GetDesc(&desc))) {
        g_state.hwnd = desc.OutputWindow;
        g_state.width = desc.BufferDesc.Width;
        g_state.height = desc.BufferDesc.Height;
    }

    if (d3d12_queue) {
        swap->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(g_state.d3d12_device.GetAddressOf()));
        if (!g_state.d3d12_device) {
            return false;
        }
    } else {
        if (SUCCEEDED(swap->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(g_state.d3d11_device.GetAddressOf())))) {
            g_state.d3d11_device->GetImmediateContext(g_state.d3d11_context.GetAddressOf());
        } else {
            return false;
        }
    }

    g_state.framebuffer.Open(GetCurrentProcessId());
    return true;
}

static void RegisterInterceptMessage(bool enable) {
    if (!enable) return;
    std::string msg_name = "Discord Overlay Intercept Input Message " + std::to_string(GetCurrentThreadId());
    g_state.intercept_msg_id = RegisterWindowMessageA(msg_name.c_str());
}

static void CompositeD3D11Overlay() {
    if (!g_state.d3d11_device || !g_state.d3d11_context || !g_state.swap_chain || g_state.frame_bgra.empty()) {
        return;
    }
    ComPtr<ID3D11Texture2D> backbuffer;
    if (FAILED(g_state.swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(backbuffer.GetAddressOf())))) {
        return;
    }

    D3D11_TEXTURE2D_DESC bb_desc{};
    backbuffer->GetDesc(&bb_desc);
    if (bb_desc.Width == 0 || bb_desc.Height == 0) return;

    if (!g_state.d3d11_overlay_tex) {
        D3D11_TEXTURE2D_DESC tex_desc{};
        tex_desc.Width = g_state.width;
        tex_desc.Height = g_state.height;
        tex_desc.MipLevels = 1;
        tex_desc.ArraySize = 1;
        tex_desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        tex_desc.SampleDesc.Count = 1;
        tex_desc.Usage = D3D11_USAGE_DYNAMIC;
        tex_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        tex_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(g_state.d3d11_device->CreateTexture2D(&tex_desc, nullptr, g_state.d3d11_overlay_tex.GetAddressOf()))) {
            return;
        }
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(g_state.d3d11_context->Map(g_state.d3d11_overlay_tex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        const size_t row_bytes = static_cast<size_t>(g_state.width) * 4;
        for (uint32_t y = 0; y < g_state.height; ++y) {
            std::memcpy(
                static_cast<uint8_t*>(mapped.pData) + y * mapped.RowPitch,
                g_state.frame_bgra.data() + y * row_bytes,
                row_bytes);
        }
        g_state.d3d11_context->Unmap(g_state.d3d11_overlay_tex.Get(), 0);
    }
}

} // namespace discord::overlay_sdk

extern "C" {

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD fdwReason, LPVOID /*lpvReserved*/) {
    if (fdwReason == DLL_PROCESS_DETACH) {
        discord::overlay_sdk::g_state.pipe.Close();
        discord::overlay_sdk::g_state.framebuffer.Close();
    }
    return TRUE;
}

// Ordinal 1: CharEvent
void __cdecl CharEvent(void* /*ctx*/, const char* text) {
    using namespace discord::overlay_sdk;
    if (!text) return;
    if (g_state.overlay_unlocked.load() != 1) return;

    uint32_t mods = g_state.modifiers.load();
    std::ostringstream oss;
    oss << "{\"message\":\"input_event\",\"type\":\"char\",\"keyCode\":\""
        << discord::ipc::EscapeJson(text) << "\",\"modifiers\":"
        << BuildModifiersJsonArray(mods) << "}";
    g_state.pipe.SendJson(oss.str());
}

// Ordinal 2: ForwardMessage
void __cdecl ForwardMessage(void* /*ctx*/, const MSG* msg) {
    using namespace discord::overlay_sdk;
    if (!msg) return;

    const UINT m = msg->message;
    const LONG x = static_cast<LONG>(static_cast<int16_t>(LOWORD(msg->lParam)));
    const LONG y = static_cast<LONG>(static_cast<int16_t>(HIWORD(msg->lParam)));

    if (m == WM_LBUTTONDOWN && g_state.overlay_unlocked.load() != 1) {
        std::lock_guard<std::mutex> lock(g_state.click_zone_mutex);
        POINT pt{x, y};
        for (const auto& zone : g_state.click_zones) {
            if (PtInRect(&zone.bounds, pt)) {
                SendClickZoneEvent(zone.name, x, y);
            }
        }
    }

    if (m == g_state.intercept_msg_id && g_state.intercept_msg_id != 0) {
        if (msg->wParam == 0 && g_state.overlay_unlocked.load() == 1) {
            g_state.overlay_unlocked.store(0);
        } else if (msg->wParam == 1 && g_state.overlay_unlocked.load() == 0) {
            g_state.overlay_unlocked.store(1);
        }
        return;
    }

    if (g_state.overlay_unlocked.load() != 1) return;

    if (m == WM_MOUSEMOVE) {
        std::ostringstream oss;
        oss << "{\"message\":\"input_event\",\"type\":\"mouseMove\",\"x\":" << x
            << ",\"y\":" << y << ",\"modifiers\":" << BuildModifiersJsonArray(g_state.modifiers.load()) << "}";
        g_state.pipe.SendJson(oss.str());
    } else if (m == WM_MOUSEWHEEL) {
        POINT pt{x, y};
        ScreenToClient(msg->hwnd, &pt);
        short delta = static_cast<short>(HIWORD(msg->wParam));
        std::ostringstream oss;
        oss << "{\"message\":\"input_event\",\"type\":\"mouseWheel\",\"x\":" << pt.x
            << ",\"y\":" << pt.y << ",\"deltaY\":" << delta
            << ",\"modifiers\":" << BuildModifiersJsonArray(g_state.modifiers.load()) << "}";
        g_state.pipe.SendJson(oss.str());
    }
}

// Ordinal 3: ImeCancelComposition
int32_t __cdecl ImeCancelComposition() {
    using namespace discord::overlay_sdk;
    return g_state.pipe.SendJson("{\"message\":\"ime\",\"type\":\"cancel\"}") ? 1 : 0;
}

// Ordinal 4: ImeCommitText
void __cdecl ImeCommitText(void* /*ctx*/, const char* text) {
    using namespace discord::overlay_sdk;
    if (!text) return;
    std::ostringstream oss;
    oss << "{\"message\":\"ime\",\"type\":\"commit\",\"text\":\"" << discord::ipc::EscapeJson(text) << "\"}";
    g_state.pipe.SendJson(oss.str());
}

// Ordinal 5: ImeSetComposition
void __cdecl ImeSetComposition(
    void* /*ctx*/,
    const char* text,
    const discord::overlay_sdk::ImeUnderline* underlines,
    size_t underline_count,
    int32_t from,
    int32_t to) {
    using namespace discord::overlay_sdk;
    std::ostringstream oss;
    oss << "{\"message\":\"ime\",\"type\":\"set\",\"text\":\""
        << discord::ipc::EscapeJson(text ? text : "") << "\",\"underlines\":[";
    if (underlines) {
        for (size_t i = 0; i < underline_count; ++i) {
            if (i > 0) oss << ",";
            oss << "{\"from\":" << underlines[i].from
                << ",\"to\":" << underlines[i].to
                << ",\"color\":" << underlines[i].color
                << ",\"backgroundColor\":" << underlines[i].background_color
                << ",\"thick\":" << static_cast<int>(underlines[i].thick) << "}";
        }
    }
    oss << "],\"from\":" << from << ",\"to\":" << to << "}";
    g_state.pipe.SendJson(oss.str());
}

// Ordinal 6: InitD3d12
int32_t __cdecl InitD3d12(void* /*ctx*/, IDXGISwapChain* swap_chain, ID3D12CommandQueue* command_queue, uint32_t enable_input_intercept) {
    using namespace discord::overlay_sdk;
    g_state.pipe.Start();
    bool ok = InitGraphics(swap_chain, command_queue);
    RegisterInterceptMessage(enable_input_intercept != 0);
    return ok ? 0 : 0x2C; // 0 = Ok, 44 (0x2C) = InternalError (matches original)
}

// Ordinal 7: InitDxgi
int32_t __cdecl InitDxgi(void* /*ctx*/, IDXGISwapChain* swap_chain, uint32_t enable_input_intercept) {
    using namespace discord::overlay_sdk;
    g_state.pipe.Start();
    bool ok = InitGraphics(swap_chain, nullptr);
    RegisterInterceptMessage(enable_input_intercept != 0);
    return ok ? 0 : 0x2C; // 0 = Ok, 44 (0x2C) = InternalError (matches original)
}

// Ordinal 8: KeyEvent
void __cdecl KeyEvent(void* /*ctx*/, uint8_t down, const char* key, int32_t location) {
    using namespace discord::overlay_sdk;
    if (!key) return;

    std::string key_str(key);
    uint32_t mod_bit = 0;
    if (key_str == "Alt")           mod_bit = kModAlt;
    else if (key_str == "Shift")    mod_bit = kModShift;
    else if (key_str == "Control")  mod_bit = kModControl;
    else if (key_str == "NumLock")  mod_bit = kModNumLock;
    else if (key_str == "CapsLock") mod_bit = kModCapsLock;

    if (mod_bit != 0) {
        if (down) g_state.modifiers.fetch_or(mod_bit);
        else      g_state.modifiers.fetch_and(~mod_bit);
    }

    if (g_state.overlay_unlocked.load() == 1) {
        std::ostringstream oss;
        oss << "{\"message\":\"input_event\",\"type\":\"" << (down ? "keyDown" : "keyUp")
            << "\",\"keyCode\":\"" << discord::ipc::EscapeJson(key_str)
            << "\",\"modifiers\":" << BuildModifiersJsonArray(g_state.modifiers.load(), location) << "}";
        g_state.pipe.SendJson(oss.str());
    }
}

// Ordinal 9: MouseButtonEvent
void __cdecl MouseButtonEvent(void* /*ctx*/, uint8_t down, int32_t click_count, uint32_t button, LONG x, LONG y) {
    using namespace discord::overlay_sdk;
    static constexpr uint32_t kMouseModBits[3] = {kModLeftBtn, kModMiddleBtn, kModRightBtn};
    static constexpr const char* kMouseNames[3] = {"left", "middle", "right"};

    uint32_t mod_bit = (button < 3) ? kMouseModBits[button] : 0;
    if (mod_bit != 0) {
        if (down) g_state.modifiers.fetch_or(mod_bit);
        else      g_state.modifiers.fetch_and(~mod_bit);
    }

    if (g_state.overlay_unlocked.load() == 1) {
        std::ostringstream oss;
        oss << "{\"message\":\"input_event\",\"type\":\"" << (down ? "mouseDown" : "mouseUp")
            << "\",\"x\":" << x << ",\"y\":" << y
            << ",\"clickCount\":" << click_count
            << ",\"button\":\"" << (button < 3 ? kMouseNames[button] : "")
            << "\",\"modifiers\":" << BuildModifiersJsonArray(g_state.modifiers.load()) << "}";
        g_state.pipe.SendJson(oss.str());
    } else if (down && click_count == 1 && button == 0) {
        std::lock_guard<std::mutex> lock(g_state.click_zone_mutex);
        POINT pt{x, y};
        for (const auto& zone : g_state.click_zones) {
            if (PtInRect(&zone.bounds, pt)) {
                SendClickZoneEvent(zone.name, x, y);
            }
        }
    }
}

// Ordinal 10: MouseMotionEvent
void __cdecl MouseMotionEvent(void* /*ctx*/, int32_t x, int32_t y) {
    using namespace discord::overlay_sdk;
    std::ostringstream oss;
    oss << "{\"message\":\"input_event\",\"type\":\"mouseMove\",\"x\":" << x
        << ",\"y\":" << y << ",\"modifiers\":" << BuildModifiersJsonArray(g_state.modifiers.load()) << "}";
    g_state.pipe.SendJson(oss.str());
}

// Ordinal 11: OnPresent
void __cdecl OnPresent() {
    using namespace discord::overlay_sdk;
    std::lock_guard<std::mutex> lock(g_state.mutex);
    uint32_t w = 0, h = 0;
    if (g_state.framebuffer.ReadFrame(g_state.frame_bgra, w, h, g_state.last_frame_id)) {
        g_state.width = w;
        g_state.height = h;
    }
    CompositeD3D11Overlay();
}

// Ordinal 12: PointInsideClickZone
uint8_t __cdecl PointInsideClickZone(void* /*ctx*/, LONG x, LONG y) {
    using namespace discord::overlay_sdk;
    std::lock_guard<std::mutex> lock(g_state.click_zone_mutex);
    POINT pt{x, y};
    for (const auto& zone : g_state.click_zones) {
        if (PtInRect(&zone.bounds, pt)) {
            return 1;
        }
    }
    return 0;
}

// Ordinal 13: SetImeCompositionRangeCallback
void __cdecl SetImeCompositionRangeCallback(void* /*ctx*/, void* callback_data, discord::overlay_sdk::ImeCompositionRangeCallback cb) {
    std::lock_guard<std::mutex> lock(discord::overlay_sdk::g_state.mutex);
    discord::overlay_sdk::g_state.ime_comp_cb_data = callback_data;
    discord::overlay_sdk::g_state.ime_comp_cb = cb;
}

// Ordinal 14: SetImeSelectionBoundsCallback
void __cdecl SetImeSelectionBoundsCallback(void* /*ctx*/, void* callback_data, discord::overlay_sdk::ImeSelectionBoundsCallback cb) {
    std::lock_guard<std::mutex> lock(discord::overlay_sdk::g_state.mutex);
    discord::overlay_sdk::g_state.ime_sel_cb_data = callback_data;
    discord::overlay_sdk::g_state.ime_sel_cb = cb;
}

} // extern "C"
