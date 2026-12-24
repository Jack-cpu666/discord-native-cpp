# Contributing to Discord Native C++

Contributions, bug reports, performance benchmarks, and UI polish PRs are welcome!

## Development Setup

1. Install **Visual Studio 2022** (or **Build Tools for Visual Studio 2022**) with the **Desktop development with C++** workload and Windows 10/11 SDK.
2. Build everything from a Command Prompt or PowerShell:
   ```bat
   src\build_all.bat
   ```
3. Run the full standalone test suite before submitting changes:
   ```bat
   tests\run_all_tests.bat
   ```

## Guidelines

- **Zero third-party dependencies**: Prefer standard C++20 and built-in Windows SDK APIs (Win32, Direct2D, DirectWrite, WIC, WinHTTP, WASAPI, CNG, SAPI).
- **No proprietary assets or account data**: Never commit extracted Discord binaries, icons, sound effects, tokens, credentials, or screenshots containing real account information.
- **Keep offline fixtures deterministic**: Any new UI feature should work cleanly in offline `--screen` fixture mode without network requests or modifying `%LOCALAPPDATA%`.
- **Add regression tests**: Add unit checks to `tests/settings_proto_test.cpp`, `tests/new_msg_dedup_test.cpp`, or `tests/sdk_smoke_test.cpp` when changing protocol parsers, state logic, or DLL exports.
