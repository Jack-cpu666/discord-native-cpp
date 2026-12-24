<h1 align="center">
  <img src="docs/assets/hero.svg" alt="Discord Native C++: a desktop client built from scratch on the Windows API. No Electron, no Chromium, no third-party libraries." width="100%" />
</h1>

<div align="center">

[![C++20](https://img.shields.io/badge/C%2B%2B-20-12286B?style=flat-square&logo=cplusplus&logoColor=white)](https://isocpp.org/)
[![Platform](https://img.shields.io/badge/Windows-x64%20%2F%20x86-12286B?style=flat-square&logo=windows&logoColor=white)](https://learn.microsoft.com/en-us/windows/win32/)
[![Binary size](https://img.shields.io/badge/Discord.exe-1.56%20MB-12286B?style=flat-square)](#light-on-memory)
[![Live RAM](https://img.shields.io/badge/Live%20RAM-57.6%20MB-FFC14D?style=flat-square)](#light-on-memory)
[![Dependencies](https://img.shields.io/badge/Third--party%20deps-0-12286B?style=flat-square)](#under-the-hood)
[![License: MIT](https://img.shields.io/badge/License-MIT-12286B?style=flat-square)](LICENSE)

<p>
  <a href="#light-on-memory"><b>Memory</b></a>&nbsp;&nbsp;&nbsp;&nbsp;
  <a href="#a-look-around"><b>Screenshots</b></a>&nbsp;&nbsp;&nbsp;&nbsp;
  <a href="#features"><b>Features</b></a>&nbsp;&nbsp;&nbsp;&nbsp;
  <a href="#build-and-run"><b>Build and run</b></a>&nbsp;&nbsp;&nbsp;&nbsp;
  <a href="#under-the-hood"><b>Under the hood</b></a>
</p>

<sub>Unofficial project, not affiliated with Discord Inc. Third-party clients on live accounts may violate Discord's Terms of Service. <a href="#disclaimer-and-scope">Read this before connecting.</a></sub>

</div>

<br/>

**Discord Native C++** is a desktop Discord client and SDK suite for Windows, built from scratch in **16,742 lines of pure C++20**. It talks directly to the windowing, graphics, audio, crypto and networking APIs that ship with Windows: Win32, Direct2D, DirectWrite, WIC, WinHTTP and WASAPI. There is no bundled browser and no JavaScript runtime.

<p align="center">
  <img src="docs/screenshots/server_chat.png" alt="Server chat with full-width header, Member List, embeds, markdown, and full-color emoji reactions" width="100%" />
</p>

<br/>

## Light on memory

<p align="center">
  <img src="docs/assets/memory.svg" alt="Memory use drawn to scale: Discord Native C++ uses 57.6 MB in 1 process. The official Electron client uses 1,468.7 MB across 6 processes, 25.5 times as much." width="100%" />
</p>

Modern Electron apps bundle a whole Chromium browser and Node.js runtime to draw a chat window. Replacing that stack with native code means **96.1% less memory**. The client even sits below Windows Snip & Sketch (61.3 MB).

<details>
<summary><b>Full comparison table and Task Manager capture</b></summary>
<br/>

| Metric | Discord Native C++ | Official Electron client | Difference |
| :--- | :---: | :---: | :---: |
| **Live memory** (Task Manager) | **57.6 MB** | 1,468.7 MB | **25.5× less RAM (−96.1%)** |
| **OS processes** | **1** | 6+ | **6× fewer** |
| **Main client binary** | **1.56 MB** (`1,592.5 KB`, static `/MT`) | ~300–500 MB installed | **~200× smaller** |
| **Complete suite** (all 17 binaries) | **4.68 MB** (client + 9 DLLs + 7 helpers) | ~400+ MB | **~85× smaller** |
| **Rendering engine** | Direct2D + DirectWrite (GPU-accelerated) | Chromium / Blink / Skia / V8 | No browser overhead |
| **Third-party libraries** | **0** (Win32 OS APIs only) | Electron + Node + hundreds of npm packages | No supply-chain bloat |
| **Debug HUD** | Compile-time (`debug.hpp`) and live toggle | DevTools | Real-time FPS / RAM / Gateway HUD |

<p align="center">
  <img src="docs/screenshots/benchmark_taskmgr.png" alt="Windows Task Manager: Native C++ Discord.exe using 57.6 MB (1 process) vs Official Electron Discord using 1,468.7 MB (6 processes)" width="100%" />
</p>

<sub>Measured side by side in Windows Task Manager, same live account, active session.</sub>

</details>

<br/>

## A look around

The app screenshots on this page are rendered directly by `build/out/Discord.exe` in deterministic offline fixture mode (`--screen ...`), with zero external dependencies or account data.

<table>
  <tr>
    <td width="50%" valign="top">
      <img src="docs/screenshots/msg_menu_selection.png" alt="Message context menu, Boost Goal progress bar, resolved @mention pills, and DirectWrite text selection" width="100%" />
      <p align="center"><b>Message menu and text selection</b><br/><sub>DirectWrite drag-to-select, <code>@mention</code> pills, Boost Goal</sub></p>
    </td>
    <td width="50%" valign="top">
      <img src="docs/screenshots/friends_home.png" alt="Friends list with Online/All/Pending/Add Friend tabs, search, and Active Now sidebar" width="100%" />
      <p align="center"><b>Friends and DMs</b><br/><sub>Message Requests, search, Active Now and Quick Switcher</sub></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <img src="docs/screenshots/customization_studio.png" alt="Customization Studio avatar decorations grid and live profile/chat preview" width="100%" />
      <p align="center"><b>Customization Studio</b><br/><sub>12 decorations and 8 profile effects, hover to play at 60 fps</sub></p>
    </td>
    <td width="50%" valign="top">
      <img src="docs/screenshots/customization_create.png" alt="Interactive Create Custom Decoration Studio" width="100%" />
      <p align="center"><b>Custom creator</b><br/><sub>Design animated decorations or load transparent PNG overlays</sub></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <img src="docs/screenshots/settings_appearance.png" alt="Appearance Settings with Light, Ash, Dark, and Onyx themes" width="100%" />
      <p align="center"><b>Appearance</b><br/><sub>Light, Ash, Dark and Onyx themes in a 21-tab settings modal</sub></p>
    </td>
    <td width="50%" valign="top">
      <img src="docs/screenshots/settings_voice.png" alt="Voice &amp; Video Settings with native WASAPI input/output device enumeration and live mic level meter" width="100%" />
      <p align="center"><b>Voice and video settings</b><br/><sub>Native WASAPI device list and live mic level meter</sub></p>
    </td>
  </tr>
</table>

<br/>

## Features

<table>
  <tr>
    <td width="50%" valign="top">
      <p><b>💬&nbsp; Rich chat</b></p>
      <p>Full-color and custom emoji, Markdown, embeds, borderless GIFs, action buttons, <code>@mention</code> pills and boost messages.</p>
    </td>
    <td width="50%" valign="top">
      <p><b>🖱️&nbsp; Select, copy, act</b></p>
      <p>Drag or double-click to select text, <kbd>Ctrl</kbd>+<kbd>C</kbd> to copy. The hover toolbar adapts to read-only channels, with a full right-click menu.</p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <p><b>⚡&nbsp; Fast navigation</b></p>
      <p><kbd>Ctrl</kbd>+<kbd>K</kbd> Quick Switcher, server folders in your own order, unread and mention badges, and a separate draft for every channel.</p>
    </td>
    <td width="50%" valign="top">
      <p><b>🎨&nbsp; Make it yours</b></p>
      <p>Four themes, animated avatar decorations, profile effects and your own creations. Custom cosmetics show only in this client.</p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <p><b>🔌&nbsp; Real Discord protocol</b></p>
      <p>REST v10 and a live WebSocket Gateway, QR code login, and a locally stored session encrypted with Windows DPAPI.</p>
    </td>
    <td width="50%" valign="top">
      <p><b>🎙️&nbsp; Audio and IPC</b></p>
      <p>WASAPI device picker and mic meter, notification sounds, spoken messages through SAPI and a local Rich Presence pipe.</p>
    </td>
  </tr>
</table>

<details>
<summary><b>Every detail, by subsystem</b></summary>

### Core native desktop client (`src/discord_app/`)

**Direct2D + DirectWrite desktop UI (2026 Visual Refresh)**

- Custom frameless titlebar, collapsible and expandable server folders, 40×40 squircle guild rail with unread and mention badges, server banners, Boost Goal progress bar and floating bottom-left user panel.
- Full-width 48px channel header, exact Discord category/channel permission filtering (`VIEW_CHANNEL` / `SEND_MESSAGES`, read-only composer notice) and lazy-loaded live Member List (`Gateway Op 14` / `GUILD_MEMBER_LIST_UPDATE`).
- Full-color Unicode emoji (`D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT`), custom CDN emoji reactions, action buttons (`components[]`), borderless Tenor/Giphy `gifv` and image embeds, rich Markdown (`**bold**`, `` `inline code` ``, clickable links, resolved multi-word/Unicode `@DisplayName` and `@everyone` pills), boost system rows and local timezone timestamps.

**Text selection and message context menu**

- Pixel-exact mouse drag and double-click word selection with `IDC_IBEAM` cursor and `Ctrl+C` UTF-16 clipboard copy.
- Adaptive hover toolbar: `Forward` + `•••` in read-only channels; quick react + `Reply` + `Forward` + `•••` in writable channels.
- Full right-click / `•••` menu: `Copy`, `Forward`, `Copy Text`, `Bookmark`, `Create Reminder`, `Apps`, `Mark Unread`, `Copy Message Link`, native SAPI `Speak Message`, `Delete` / `Report`, `Copy Message ID`.

**Discord protocol support (zero external libraries)**

- **WinHTTP REST v10** and **WinHTTP WebSocket Gateway**: `READY`, `READY_SUPPLEMENTAL`, `PRESENCE_UPDATE`, `MESSAGE_CREATE/UPDATE/DELETE`, `MESSAGE_ACK`, `TYPING_START`, `GUILD_MEMBER_LIST_UPDATE`, `USER_SETTINGS_PROTO_UPDATE`.
- **Zero-dependency Protobuf wire decoder** (`settings_proto.hpp`) for `PreloadedUserSettings`: exact server rail order, collapsible server folders, self-status, theme/locale sync.
- **Remote Auth v2 QR code login** (`remote_auth.cpp` + `qr_code.hpp`): pure Win32 CNG RSA-OAEP-SHA256 key generation, built-in ISO/IEC 18004 QR code encoder (EC Level Q) and DPAPI (`CryptProtectData`) encrypted local session storage.

**Settings modal, 21 tabs** (`settings_renderer.cpp` + `user_settings.hpp`)

- Profiles, Account (+ Devices sub-view), Data & Privacy, Messaging Permissions, Notifications, Connections, Authorized Apps, Nitro, Server Boost, Subscriptions, Gift Inventory, Billing, Voice & Video (real WASAPI device enumeration and mic level meter), Appearance (Light / Ash / Dark / Onyx + Streamer Mode `WDA_EXCLUDEFROMCAPTURE`), Accessibility, System (live RAM/FPS telemetry and runtime Debug HUD), Keybinds, Language & Time, Activity Privacy, Registered Games and Game Overlay.
- Real sidebar search and layout-derived anchor scroll-spy.

**Customization Studio** (`customization.hpp` + `customization_renderer.cpp`)

- Dedicated DM sidebar tab with 12 procedural 60fps animated avatar decorations, 8 animated profile effects, hover-to-play card previews and a live Profile + Chat preview pane.
- **Create Custom Studio**: custom styles, colors, animation types, speeds and local transparent PNG overlays, persisted locally.
- Also parses and renders live Discord `avatar_decoration_data` for accounts that own official decorations.

**Quick Switcher (`Ctrl+K`) and New Message modal**

- Prefix filtering (`@` users, `#` text, `!` voice, `*` servers, `$` games), per-channel isolated drafts, keyboard navigation and wrap-around, recipient ID deduplication and wrapping recipient chips.

**Native audio and IPC** (`voice_engine.cpp`)

- WASAPI device enumeration, live microphone level metering, WAV notification cues and local `discord-ipc-0` Rich Presence named-pipe server.

### Clean-room native DLLs and helpers

16 additional binaries, listed under [Under the hood](#under-the-hood).

</details>

<br/>

## Build and run

**You need:**

- Windows 10 or 11 (x64).
- Visual Studio 2022 (Community, Professional, Enterprise or the free **Build Tools**) with the **Desktop development with C++** workload and Windows SDK.

No package managers: no vcpkg, Conan, npm or Python.

### 1. Build all 17 binaries

```bat
src\build_all.bat
```

The script locates Visual Studio 2022 with `vswhere.exe` and compiles 9 DLLs and 8 EXEs into `build\out\`. CMake works too:

```bat
cmake -B build -A x64
cmake --build build --config Release
```

### 2. Preview offline

No account or network needed. Preview mode uses deterministic local fixture data, makes **zero** network requests and never modifies local config.

```bat
build\out\Discord.exe --screen main
build\out\Discord.exe --screen friends
build\out\Discord.exe --screen customization
build\out\Discord.exe --screen customization-create
build\out\Discord.exe --screen settings
build\out\Discord.exe --screen main-msgmenu
build\out\Discord.exe --screen login
```

### 3. Run the tests

```bat
tests\run_all_tests.bat
```

| Test | What it checks |
| :--- | :--- |
| `settings_proto_test` | Protobuf `PreloadedUserSettings` decoding, folder ordering, channel permission filtering, Gateway Op 14 `GUILD_MEMBER_LIST_UPDATE`, Customization Studio state, and message mention / boost / `gifv` parsing |
| `new_msg_dedup_test` | Stable participant-ID deduplication for 1-on-1 and group DMs |
| `qr_verify_test` | ISO/IEC 18004 QR matrix encoding |
| `sdk_smoke_test` (x64 + x86) | Runtime load, export resolution, Game SDK Storage/Voice round-trips, Overlay SDK checks, WER callbacks and Hook conflict guard across all 9 DLLs |

<br/>

## Under the hood

| Subsystem | Native Windows API |
| :--- | :--- |
| **Windowing and tray** | Win32 (`CreateWindowExW`, `WM_NCHITTEST`, `Shell_NotifyIconW`, `SetWindowDisplayAffinity`) |
| **2D graphics and animation** | Direct2D (`ID2D1Factory`, `ID2D1HwndRenderTarget`, rounded layers, 60fps procedural vectors) |
| **Typography and text selection** | DirectWrite (`IDWriteTextLayout`, color fonts, `HitTestPoint`, `HitTestTextRange`) |
| **Image decoding** | Windows Imaging Component (`IWICImagingFactory`, async PNG/JPEG/GIF/WebP cache) |
| **REST and WebSockets** | WinHTTP (`WinHttpOpen`, `WinHttpWebSocketCompleteUpgrade`, Gateway v9/v10, Remote Auth v2) |
| **Cryptography and storage** | Windows CNG (`BCryptGenKeyPair`, RSA-OAEP-SHA256) and DPAPI (`CryptProtectData`) |
| **Audio and speech** | WASAPI (`IMMDeviceEnumerator`, `IAudioMeterInformation`, `PlaySoundW`) and SAPI (`ISpVoice`) |

### What ships: 17 binaries, 4.68 MB

| Group | Count | Binaries |
| :--- | :---: | :--- |
| **Client** | 1 | `Discord.exe` |
| **DLLs** | 9 | `discord_game_sdk` (Storage, Voice, Callbacks), `discord_overlay_sdk`, `DiscordHook` / `DiscordHook64` (with overlay conflict guard) and `discord_aegis`, each for x64 and x86, plus `discord_wer` (x64) |
| **Helper EXEs** | 7 | `DiscordHookHelper` (x64 and x86), `DiscordSystemHelper`, `audio_effects_helper`, `gpu_encoder_helper`, `updater_bootstrap`, `updater_launcher` |

<details>
<summary><b>Project layout</b></summary>

```text
├── README.md                  # You are here
├── ARCHITECTURE.md            # Deep dive into renderer, networking, protobuf & SDK internals
├── CONTRIBUTING.md            # Build, test, and contribution guidelines
├── LICENSE                    # MIT License
├── CMakeLists.txt             # Root CMake entry point
├── docs/
│   ├── assets/                # README banner and graphics
│   └── screenshots/           # Benchmark & synthetic UI showcase images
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

</details>

Want to go deeper? Read [ARCHITECTURE.md](ARCHITECTURE.md) for renderer, networking, protobuf and SDK internals, or [CONTRIBUTING.md](CONTRIBUTING.md) to get involved.

<br/>

## Disclaimer and scope

> [!WARNING]
> **Third-party client notice.** Connecting any third-party client to live Discord user accounts may violate Discord's Terms of Service. Use the offline `--screen` preview modes for safe local UI exploration, or connect only at your own risk and discretion.

- **Independent open-source project.** This repository is an independent, clean-room C++20 systems-engineering project. It is **not affiliated with, endorsed by, or sponsored by Discord Inc.** "Discord" is a trademark of Discord Inc.
- **Zero proprietary assets.** This repository contains **only original C++ source code, original vector graphics, an original icon, and synthetic test fixtures**. No proprietary Discord binaries, icons, audio files, or copyrighted Shop artwork are included.
- **Client-side customization.** Decorations and profile effects created or equipped in the **Customization** tab render locally in this native client. Official Discord enforces server-side entitlements for Shop cosmetics, so custom or unowned decorations are not transmitted to other users on official Discord.

---

<p align="center">
  <sub>Released under the <a href="LICENSE">MIT License</a>.</sub>
</p>
