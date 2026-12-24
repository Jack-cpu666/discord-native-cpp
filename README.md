<div align="center">

# Discord Native C++

**A full native C++20 desktop Discord client & SDK suite built from scratch on Win32, Direct2D, DirectWrite, WIC, WinHTTP, and WASAPI — with zero Electron, zero Chromium, and zero third-party dependencies.**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)](https://isocpp.org/)
[![Platform](https://img.shields.io/badge/Platform-Windows%20x64%20%2F%20x86-0078D6?style=flat-square&logo=windows&logoColor=white)](https://learn.microsoft.com/en-us/windows/win32/)
[![Binary Size](https://img.shields.io/badge/Discord.exe-1.56%20MB-23A55A?style=flat-square)](#-head-to-head-native-c-vs-official-electron-client)
[![Live RAM](https://img.shields.io/badge/Live%20RAM-57.6%20MB-5865F2?style=flat-square)](#-head-to-head-native-c-vs-official-electron-client)
[![Dependencies](https://img.shields.io/badge/Third--Party%20Deps-0-F0B232?style=flat-square)](#-tech-stack-zero-external-dependencies)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=flat-square)](LICENSE)

</div>

---

## ⚡ Head-to-Head: Native C++ vs. Official Electron Client

Modern Electron desktop apps bundle an entire Chromium browser + Node.js runtime just to render chat UI. **Discord Native C++** replaces the entire stack with **16,742 lines of pure C++20** talking directly to Windows GPU, audio, crypto, and networking APIs.

<p align="center">
  <img src="docs/screenshots/benchmark_taskmgr.png" alt="Windows Task Manager: Native C++ Discord.exe using 57.6 MB (1 process) vs Official Electron Discord using 1,468.7 MB (6 processes)" width="880" />
</p>

> **Measured side-by-side in Windows Task Manager (same live account, active session):**  
> Our single-process native C++ `Discord.exe` runs at **57.6 MB RAM** — **less than Windows Snip & Sketch (61.3 MB)** — while the official Electron client uses **1,468.7 MB across 6 processes** (**25.5× more memory**).

| Metric | **Discord Native C++** | **Official Electron Client** | Improvement |
| :--- | :---: | :---: | :---: |
| **Live Memory (Task Manager)** | **57.6 MB** | 1,468.7 MB | **25.5× less RAM (−96.1%)** |
| **OS Processes** | **1 process** | 6+ processes | **6× fewer processes** |
| **Main Client Binary** | **1.56 MB** (`1,592.5 KB`, static `/MT`) | ~300–500 MB installed | **~200× smaller** |
| **Complete Suite (all 17 binaries)** | **4.68 MB** (client + 9 DLLs + 7 helpers) | ~400+ MB | **~85× smaller** |
| **Rendering Engine** | Direct2D + DirectWrite (GPU-accelerated) | Chromium / Blink / Skia / V8 | Zero browser overhead |
| **Third-Party Libraries** | **0** (Win32 OS APIs only) | Electron + Node + hundreds of npm pkgs | Zero supply-chain bloat |
| **Debug HUD** | Compile-time (`debug.hpp`) & live toggle | DevTools | Real-time FPS/RAM/Gateway HUD |

---

## 📸 Screenshots

All UI screenshots below are rendered directly by `build/out/Discord.exe` in deterministic offline fixture mode (`--screen ...`) with zero external dependencies or account data.

### Server Chat, Member List, Rich Markdown & Full-Color Emoji
<p align="center">
  <img src="docs/screenshots/server_chat.png" alt="Server chat with full-width header, Member List, embeds, markdown, and full-color emoji reactions" width="900" />
</p>

### Message Context Menu, DirectWrite Drag-to-Select Text, `@Mention` Pills & Boost Goal
<p align="center">
  <img src="docs/screenshots/msg_menu_selection.png" alt="Message context menu, Boost Goal progress bar, resolved @mention pills, and DirectWrite text selection" width="900" />
</p>

### Native Customization Studio (Hover-to-Play 60fps Animations & Custom Creator)
<table>
  <tr>
    <td><img src="docs/screenshots/customization_studio.png" alt="Customization Studio avatar decorations grid and live profile/chat preview" /></td>
    <td><img src="docs/screenshots/customization_create.png" alt="Interactive Create Custom Decoration Studio" /></td>
  </tr>
  <tr>
    <td align="center"><b>12 Animated Avatar Decorations & 8 Profile Effects</b><br/>Hover any card to play its 60fps Direct2D animation with live Profile + Chat preview</td>
    <td align="center"><b>Interactive Custom Creator Studio</b><br/>Design custom animated decorations or load local transparent PNG overlays</td>
  </tr>
</table>

### Friends View & Full 21-Tab Settings Modal (4 Themes + Live WASAPI Audio)
<table>
  <tr>
    <td><img src="docs/screenshots/friends_home.png" alt="Friends list with Online/All/Pending/Add Friend tabs, search, and Active Now sidebar" /></td>
    <td><img src="docs/screenshots/settings_appearance.png" alt="Appearance Settings with Light, Ash, Dark, and Onyx themes" /></td>
  </tr>
  <tr>
    <td align="center"><b>Friends, DMs, Message Requests & Quick Switcher</b></td>
    <td align="center"><b>21-Tab Settings Modal (Light / Ash / Dark / Onyx)</b></td>
  </tr>
</table>

<p align="center">
  <img src="docs/screenshots/settings_voice.png" alt="Voice & Video Settings with native WASAPI input/output device enumeration and live mic level meter" width="760" />
</p>

---

## ✨ What's Included

### Core Native Desktop Client (`src/discord_app/`)
- **Direct2D + DirectWrite Desktop UI (`2026 Visual Refresh`)**:
  - Custom frameless titlebar, collapsible/expandable server folders, 40×40 squircle guild rail with unread & mention badges, server banners, Boost Goal progress bar, and floating bottom-left user panel.
  - Full-width 48px channel header, exact Discord category/channel permission filtering (`VIEW_CHANNEL` / `SEND_MESSAGES`, read-only composer notice), and lazy-loaded live Member List (`Gateway Op 14` / `GUILD_MEMBER_LIST_UPDATE`).
  - Full-color Unicode emoji (`D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT`), custom CDN emoji reactions, action buttons (`components[]`), borderless Tenor/Giphy `gifv` & image embeds, rich Markdown (`**bold**`, `` `inline code` ``, clickable links, resolved multi-word/Unicode `@DisplayName` & `@everyone` pills), boost system rows, and local timezone timestamps.
  - **Native DirectWrite Text Selection & Message Context Menu**: Pixel-exact mouse drag & double-click word selection with `IDC_IBEAM` cursor, `Ctrl+C` UTF-16 clipboard copy, adaptive hover toolbar (`Forward` + `•••` in read-only channels; quick react + `Reply` + `Forward` + `•••` in writable channels), and full right-click / `•••` menu (`Copy`, `Forward`, `Copy Text`, `Bookmark`, `Create Reminder`, `Apps`, `Mark Unread`, `Copy Message Link`, native SAPI `Speak Message`, `Delete`/`Report`, `Copy Message ID`).
- **Real Discord Protocol Support (Zero External Libraries)**:
  - **WinHTTP REST v10** & **WinHTTP WebSocket Gateway (`READY`, `READY_SUPPLEMENTAL`, `PRESENCE_UPDATE`, `MESSAGE_CREATE/UPDATE/DELETE`, `MESSAGE_ACK`, `TYPING_START`, `GUILD_MEMBER_LIST_UPDATE`, `USER_SETTINGS_PROTO_UPDATE`)**.
  - **Zero-dependency Protobuf Wire Decoder (`settings_proto.hpp`)** for `PreloadedUserSettings` (exact server rail order, collapsible server folders, self-status, theme/locale sync).
  - **Remote Auth v2 QR Code Login (`remote_auth.cpp` + `qr_code.hpp`)**: Pure Win32 CNG RSA-OAEP-SHA256 key generation + built-in ISO/IEC 18004 QR code encoder (EC Level Q) + DPAPI (`CryptProtectData`) encrypted local session storage.
- **Full 21-Tab Settings Modal (`settings_renderer.cpp` + `user_settings.hpp`)**:
  - Profiles, Account (+ Devices sub-view), Data & Privacy, Messaging Permissions, Notifications, Connections, Authorized Apps, Nitro, Server Boost, Subscriptions, Gift Inventory, Billing, Voice & Video (real WASAPI device enumeration & mic level meter), Appearance (Light / Ash / Dark / Onyx + Streamer Mode `WDA_EXCLUDEFROMCAPTURE`), Accessibility, System (live RAM/FPS telemetry & runtime Debug HUD), Keybinds, Language & Time, Activity Privacy, Registered Games, and Game Overlay — with real sidebar search and layout-derived anchor scroll-spy.
- **Customization Studio (`customization.hpp` + `customization_renderer.cpp`)**:
  - Dedicated DM sidebar tab with 12 procedural 60fps animated Avatar Decorations, 8 animated Profile Effects, hover-to-play card previews, live Profile + Chat preview pane, and a **Create Custom Studio** (supports custom styles, colors, animation types, speeds, and local transparent PNG overlays persisted locally).
  - Also parses and renders live Discord `avatar_decoration_data` for accounts that own official decorations.
- **Quick Switcher (`Ctrl+K`) & New Message Modal**:
  - Prefix filtering (`@` users, `#` text, `!` voice, `*` servers, `$` games), per-channel isolated drafts, keyboard navigation & wrap-around, recipient ID deduplication, and wrapping recipient chips.
- **Native Audio & IPC (`voice_engine.cpp`)**:
  - WASAPI device enumeration, live microphone level metering, WAV notification cues, and local `discord-ipc-0` Rich Presence named-pipe server.
- **Clean-Room Native DLLs & Helper Suite (16 additional binaries)**:
  - **x64 & x86 DLLs (9 binaries)**: `discord_game_sdk` (Storage, Voice, Callbacks), `discord_overlay_sdk`, `DiscordHook` / `DiscordHook64` (with overlay conflict guard), `discord_aegis`, and `discord_wer`.
  - **Helper EXEs (7 binaries)**: `DiscordHookHelper` (x64/x86), `DiscordSystemHelper`, `audio_effects_helper`, `gpu_encoder_helper`, `updater_bootstrap`, `updater_launcher`.

---

## 🛠️ Quick Start (Build from Source)

### Prerequisites
- **Windows 10 / 11 (x64)**
- **Visual Studio 2022** (Community, Professional, Enterprise, or free **Build Tools for Visual Studio 2022**) with the **"Desktop development with C++"** workload and Windows SDK.
- **Zero package managers needed** — no vcpkg, no Conan, no npm, no Python required to build.

### 1. Build All 17 Binaries (One Command)
```bat
src\build_all.bat
```
`build_all.bat` automatically locates Visual Studio 2022 via `vswhere.exe` and compiles all **17 binaries** (9 DLLs + 8 EXEs) into `build\out\`.

Or build with **CMake**:
```bat
cmake -B build -A x64
cmake --build build --config Release
```

### 2. Run Offline Preview Mode (No Account / No Network Needed)
Inspect any screen immediately with deterministic local fixture data (makes **zero** network requests and never modifies local config):
```bat
build\out\Discord.exe --screen main
build\out\Discord.exe --screen friends
build\out\Discord.exe --screen customization
build\out\Discord.exe --screen customization-create
build\out\Discord.exe --screen settings
build\out\Discord.exe --screen main-msgmenu
build\out\Discord.exe --screen login
```

### 3. Run the Standalone Test Suite
```bat
tests\run_all_tests.bat
```
Runs:
1. `settings_proto_test` — Protobuf `PreloadedUserSettings` decoding, folder ordering, channel permission filtering, Gateway Op 14 `GUILD_MEMBER_LIST_UPDATE`, Customization Studio state, and message mention/boost/`gifv` parsing.
2. `new_msg_dedup_test` — Stable participant-ID deduplication for 1-on-1 & group DMs.
3. `qr_verify_test` — ISO/IEC 18004 QR matrix encoding verification.
4. `sdk_smoke_test` (x64 + x86) — Runtime load, export resolution, Game SDK Storage/Voice round-trips, Overlay SDK checks, WER callbacks, and Hook conflict-guard verification across all 9 DLLs.

---

## 📁 Project Layout

```text
├── README.md                  # You are here
├── ARCHITECTURE.md            # Deep dive into renderer, networking, protobuf & SDK internals
├── CONTRIBUTING.md            # Build, test, and contribution guidelines
├── LICENSE                    # MIT License
├── CMakeLists.txt             # Root CMake entry point
├── docs/screenshots/          # Benchmark & synthetic UI showcase images
├── src/
│   ├── build_all.bat          # Zero-dependency MSVC 2022 build script for all 17 binaries
│   ├── common/                # Shared overlay IPC protocol headers
│   ├── discord_app/           # Main native C++20 client (Direct2D, WinHTTP, WASAPI, Protobuf)
│   ├── discord_game_sdk/      # Native x64/x86 Game SDK DLL
│   ├── discord_overlay_sdk/   # Native x64/x86 Overlay SDK DLL
│   ├── discord_hook/          # Native x64/x86 Hook DLL
│   ├── discord_aegis/         # Native x64/x86 Aegis DLL
│   ├── discord_wer/           # Native x64 Windows Error Reporting DLL
│   └── helpers/               # 6 native Win32 helper executables (x64 + x86)
└── tests/
    ├── run_all_tests.bat      # One-click standalone test runner
    ├── settings_proto_test.cpp
    ├── new_msg_dedup_test.cpp
    ├── qr_verify_test.cpp
    └── sdk_smoke_test.cpp
```

---

## 🔧 Tech Stack (Zero External Dependencies)

| Subsystem | Native Windows API Used |
| :--- | :--- |
| **Windowing & Tray** | Win32 (`CreateWindowExW`, `WM_NCHITTEST`, `Shell_NotifyIconW`, `SetWindowDisplayAffinity`) |
| **2D Graphics & Animation** | Direct2D (`ID2D1Factory`, `ID2D1HwndRenderTarget`, rounded layers, 60fps procedural vectors) |
| **Typography & Text Selection** | DirectWrite (`IDWriteTextLayout`, color fonts, `HitTestPoint`, `HitTestTextRange`) |
| **Image Decoding** | Windows Imaging Component (`IWICImagingFactory`, async PNG/JPEG/GIF/WebP cache) |
| **REST & WebSockets** | WinHTTP (`WinHttpOpen`, `WinHttpWebSocketCompleteUpgrade`, Gateway v9/v10, Remote Auth v2) |
| **Cryptography & Storage** | Windows CNG (`BCryptGenKeyPair`, RSA-OAEP-SHA256) & DPAPI (`CryptProtectData`) |
| **Audio & Speech** | WASAPI (`IMMDeviceEnumerator`, `IAudioMeterInformation`, `PlaySoundW`) & SAPI (`ISpVoice`) |

---

## ⚠️ Disclaimer & Scope Notes

- **Independent Open-Source Project**: This repository is an independent, clean-room C++20 systems-engineering project. It is **not affiliated with, endorsed by, or sponsored by Discord Inc.** "Discord" is a trademark of Discord Inc.
- **Zero Proprietary Assets**: This repository contains **only original C++ source code, original vector graphics, an original icon, and synthetic test fixtures**. No proprietary Discord binaries, icons, audio files, or copyrighted Shop artwork are included.
- **Client-Side Customization**: Decorations and profile effects created or equipped in the **Customization** tab render locally in this native client. Official Discord enforces server-side entitlements for Shop cosmetics, so custom/unowned decorations are not transmitted to other users on official Discord.
- **Third-Party Client Notice**: Connecting any third-party client to live Discord user accounts may violate Discord's Terms of Service. Use offline `--screen` preview modes for safe local UI exploration, or connect only at your own risk and discretion.
