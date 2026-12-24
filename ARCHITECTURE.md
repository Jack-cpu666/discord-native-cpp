# Architecture Overview

**Discord Native C++** is structured as a zero-dependency C++20 Win32 workspace producing 17 native binaries (`1` main desktop application, `9` x64/x86 SDK/Hook/Overlay/WER/Aegis DLLs, and `7` Win32 helper executables) totaling **4.68 MB** on disk.

---

## 1. Main Desktop Client (`src/discord_app/`)

| File | Responsibility |
| :--- | :--- |
| `main.cpp` | Win32 window host, custom non-client chrome (`WM_NCHITTEST`), tray icon, 60fps animation & caret timers, input/keyboard/mouse/drag-selection/clipboard/SAPI TTS routing, `--screen` offline fixture modes, and async task orchestration |
| `models.hpp` | Thread-safe `AppState`, `User`, `Guild`, `GuildFolder`, `Channel`, `Message`, `Embed`, `Reaction`, `MessageButton`, permission bitmask solver (`SortAndFilterGuildChannels`), and deterministic offline fixture workspace |
| `ui_renderer.hpp` / `ui_renderer.cpp` | Direct2D + DirectWrite renderer: titlebar, guild rail & folders, server banners & Boost Goal bar, channel sidebar, Friends & Message Requests views, full-width chat area, DirectWrite rich Markdown & drag-selection registry, adaptive hover toolbar, message context menu, Member List, Quick Switcher, New Message modal, and Debug HUD |
| `settings_renderer.cpp` / `user_settings.hpp` | Complete 21-tab Settings modal (Profiles through Game Overlay), layout-derived scroll-spy anchors, live sidebar search, and `%LOCALAPPDATA%\DiscordNativeCpp\settings.json` persistence |
| `customization.hpp` / `customization_renderer.cpp` | Native Customization Studio: 12 procedural 60fps Direct2D avatar decorations, 8 animated profile card effects, hover-to-play grid, live profile + chat preview, custom creator studio + local PNG overlay support, and `custom_decorations.json` persistence |
| `discord_api.hpp` / `discord_api.cpp` | WinHTTP HTTPS REST v10 client: auth/2FA, DPAPI encrypted token storage, user/guild/channel/message/relationship/settings JSON parsers, mention resolver, and `gifv`/media embed handling |
| `discord_gateway.hpp` / `discord_gateway.cpp` | WinHTTP WebSocket Gateway client: heartbeat/RTT loop, desktop `IDENTIFY` & `RESUME`, `READY` + `READY_SUPPLEMENTAL`, `PRESENCE_UPDATE`, `MESSAGE_*`, `MESSAGE_ACK`, `TYPING_START`, and Opcode 14 `GUILD_MEMBER_LIST_UPDATE` |
| `settings_proto.hpp` | Zero-dependency Base64 + Protobuf wire decoder for Discord `PreloadedUserSettings` (guild folders, rail ordering, status, privacy, notifications, locale, appearance) |
| `remote_auth.hpp` / `remote_auth.cpp` + `qr_code.hpp` | Remote Auth v2 WebSocket handshake using Win32 CNG RSA-2048 OAEP-SHA256 + built-in ISO/IEC 18004 QR code generator (EC Level Q) |
| `image_cache.hpp` / `image_cache.cpp` | Async WIC image decoder + per-render-target `ID2D1Bitmap` cache supporting local files, CDN avatars/icons/banners/emojis/decorations, and attachment/embed URLs |
| `voice_engine.hpp` / `voice_engine.cpp` | WASAPI input/output device enumeration, real-time mic peak metering, WAV sound cues, and local `discord-ipc-0` named-pipe Rich Presence server |
| `json.hpp` | Lightweight zero-dependency UTF-8 JSON parser and serializer |
| `debug.hpp` | Compile-time `ENABLE_DEBUG` flag + runtime debug logging helpers |

---

## 2. Clean-Room SDK & Companion Binaries

- **`src/discord_game_sdk/`** (`x64` & `x86`): C ABI `DiscordCreate` + `DiscordVersion` (`2.3.0`), `StorageManager`, `VoiceManager`, `ActivityManager`, `UserManager`, `OverlayManager`, and callback pump.
- **`src/discord_overlay_sdk/`** (`x64` & `x86`): DirectX overlay hook surface (`InitDxgi`, `PointInsideClickZone`) and shared-memory IPC (`src/common/discord_overlay_ipc.hpp`).
- **`src/discord_hook/`** (`x64` & `x86`): `dummy_debug_proc` hook export + `DllMain` mutual-exclusion conflict guard when `discord_overlay_sdk` is already loaded.
- **`src/discord_aegis/`** (`x64` & `x86`): Clean-room runtime export shim (`AegisMain`).
- **`src/discord_wer/`** (`x64`): Windows Error Reporting out-of-process exception callbacks (`OutOfProcessExceptionEvent*`).
- **`src/helpers/`**: 6 minimal Win32 helper executables (`DiscordHookHelper` x64/x86, `DiscordSystemHelper`, `audio_effects_helper`, `gpu_encoder_helper`, `updater_bootstrap`, `updater_launcher`).

---

## 3. Threading & Safety Model

- **UI Thread**: Owns the Win32 HWND, Direct2D `ID2D1HwndRenderTarget`, DirectWrite layouts, and synchronous hit-testing (`hits_`, `text_blocks_`, `msg_rows_`).
- **Shared State**: Protected by `AppState::mutex`. Network callbacks, Gateway dispatches, image downloads, and audio metering acquire `state_.mutex` briefly to swap data and notify the UI thread via `PostMessageW(hwnd_, WM_APP_REDRAW, 0, 0)`.
- **Offline Fixture Isolation**: Launching with `--screen <name>` sets `persist_local_settings_ = false`, skips disk config/token reads and writes, marks fixture entities `is_live_user = false`, and guarantees zero network calls.
