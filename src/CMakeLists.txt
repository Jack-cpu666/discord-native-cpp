cmake_minimum_required(VERSION 3.20)
project(DiscordNativeCpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_library(discord_wer SHARED discord_wer/discord_wer.cpp discord_wer/discord_wer.def)
    add_library(discord_aegis_x64 SHARED discord_aegis/discord_aegis.cpp discord_aegis/discord_aegis_x64.def)
    add_library(discord_overlay_sdk_x64 SHARED discord_overlay_sdk/discord_overlay_sdk.cpp discord_overlay_sdk/discord_overlay_sdk_x64.def)
    add_library(DiscordHook64 SHARED discord_hook/discord_hook.cpp discord_hook/DiscordHook64.def)
    add_library(discord_game_sdk_x64 SHARED discord_game_sdk/discord_game_sdk.cpp discord_game_sdk/discord_game_sdk_x64.def)

    add_executable(Discord WIN32
        discord_app/main.cpp
        discord_app/discord_api.cpp
        discord_app/discord_gateway.cpp
        discord_app/voice_engine.cpp
        discord_app/image_cache.cpp
        discord_app/remote_auth.cpp
        discord_app/ui_renderer.cpp
        discord_app/settings_renderer.cpp
        discord_app/customization_renderer.cpp
        discord_app/res/discord.rc
    )
    add_executable(DiscordHookHelper64 WIN32 helpers/discord_hook_helper/discord_hook_helper.cpp)
    add_executable(DiscordSystemHelper WIN32 helpers/discord_system_helper/discord_system_helper.cpp)
    add_executable(audio_effects_helper helpers/audio_effects_helper/audio_effects_helper.cpp)
    add_executable(gpu_encoder_helper helpers/gpu_encoder_helper/gpu_encoder_helper.cpp)
    add_executable(updater_bootstrap WIN32 helpers/updater_bootstrap/updater_bootstrap.cpp)
    add_executable(updater_launcher WIN32 helpers/updater_launcher/updater_launcher.cpp)
else()
    add_library(discord_aegis_x86 SHARED discord_aegis/discord_aegis.cpp discord_aegis/discord_aegis_x86.def)
    add_library(discord_overlay_sdk_x86 SHARED discord_overlay_sdk/discord_overlay_sdk.cpp discord_overlay_sdk/discord_overlay_sdk_x86.def)
    add_library(DiscordHook SHARED discord_hook/discord_hook.cpp discord_hook/DiscordHook.def)
    add_library(discord_game_sdk_x86 SHARED discord_game_sdk/discord_game_sdk.cpp discord_game_sdk/discord_game_sdk_x86.def)
    add_executable(DiscordHookHelper WIN32 helpers/discord_hook_helper/discord_hook_helper.cpp)
endif()
