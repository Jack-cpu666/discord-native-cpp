// Clean-room C++ reimplementation of discord_wer.dll (Crashpad WER runtime exception helper)
// Matches original PE architecture (x64), exports, struct layouts, exception filters, and IPC protocol.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <werapi.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace crashpad::wer {

// Exact 4 exception codes from original discord_wer.dll @ 0x18005a590
static constexpr DWORD kHandledExceptions[4] = {
    0xC0000005u, // STATUS_ACCESS_VIOLATION
    0xC000001Du, // STATUS_ILLEGAL_INSTRUCTION
    0xC0000409u, // STATUS_STACK_BUFFER_OVERRUN (__fastfail)
    0xC0000602u, // STATUS_FAIL_FAST_EXCEPTION
};

// Crashpad Registration struct read from target process (total size 0x5A0 bytes, packed)
#pragma pack(push, 1)
struct Registration {
    uint32_t version;                  // +0x000: must equal 1
    HANDLE dump_request_event;         // +0x004: duplicated with SYNCHRONIZE | EVENT_MODIFY_STATE (0x100002)
    HANDLE dump_done_event;            // +0x00C: duplicated with SYNCHRONIZE | EVENT_MODIFY_STATE (0x100002)
    uint8_t dump_in_progress;          // +0x014: if == 1, wait 1000ms on dump_done_event first
    LPVOID exception_info_address;     // +0x015: target address receiving { ExceptionPointers*, ThreadId } (12 bytes)
    LPVOID exception_record_address;   // +0x01D: target address for EXCEPTION_RECORD (0x98 bytes)
    LPVOID context_record_address;     // +0x025: target address for CONTEXT (0x4D0 bytes)
    uint8_t reserved[0x5A0 - 0x2D];    // +0x02D..0x5A0: inline storage / padding to 0x5A0 bytes
};

struct TargetExceptionInfo {
    LPVOID exception_pointers;         // pointer to (pContext + 0x1D) in target process
    DWORD thread_id;                   // GetThreadId(hThread)
};
#pragma pack(pop)

static_assert(sizeof(Registration) == 0x5A0, "Registration must be 0x5A0 bytes");
static_assert(offsetof(Registration, version) == 0x00, "offset mismatch");
static_assert(offsetof(Registration, dump_request_event) == 0x04, "offset mismatch");
static_assert(offsetof(Registration, dump_done_event) == 0x0C, "offset mismatch");
static_assert(offsetof(Registration, dump_in_progress) == 0x14, "offset mismatch");
static_assert(offsetof(Registration, exception_info_address) == 0x15, "offset mismatch");
static_assert(offsetof(Registration, exception_record_address) == 0x1D, "offset mismatch");
static_assert(offsetof(Registration, context_record_address) == 0x25, "offset mismatch");
static_assert(sizeof(TargetExceptionInfo) == 0x0C, "TargetExceptionInfo must be 0x0C bytes");
static_assert(sizeof(EXCEPTION_RECORD) == 0x98, "x64 EXCEPTION_RECORD must be 0x98 bytes");
static_assert(sizeof(CONTEXT) == 0x4D0, "x64 CONTEXT must be 0x4D0 bytes");

static inline bool IsValidHandleValue(HANDLE h) noexcept {
    // Original check: (uint64_t)h - 1ULL < 0xFFFFFFFFFFFFFFFEULL  (neither NULL nor INVALID_HANDLE_VALUE)
    return h != nullptr && h != INVALID_HANDLE_VALUE;
}

static bool ExceptionEvent(
    const DWORD* handled_exceptions,
    size_t num_handled_exceptions,
    LPCVOID pContext,
    const WER_RUNTIME_EXCEPTION_INFORMATION* pExceptionInformation) noexcept {

    if (pContext == nullptr ||
        pExceptionInformation == nullptr ||
        pExceptionInformation->dwSize < 0x589u ||
        !pExceptionInformation->bIsFatal) {
        return false;
    }

    const DWORD exception_code = pExceptionInformation->exceptionRecord.ExceptionCode;
    if (num_handled_exceptions != 0) {
        bool matched = false;
        for (size_t i = 0; i < num_handled_exceptions; ++i) {
            if (handled_exceptions[i] == exception_code) {
                matched = true;
                break;
            }
        }
        if (!matched) {
            return false;
        }
    }

    Registration registration{};
    if (!ReadProcessMemory(
            pExceptionInformation->hProcess,
            pContext,
            &registration,
            sizeof(registration),
            nullptr) ||
        registration.version != 1u) {
        return false;
    }

    constexpr DWORD kEventAccess = SYNCHRONIZE | EVENT_MODIFY_STATE; // 0x00100002

    HANDLE raw_request = nullptr;
    BOOL ok_req = DuplicateHandle(
        pExceptionInformation->hProcess,
        registration.dump_request_event,
        GetCurrentProcess(),
        &raw_request,
        kEventAccess,
        FALSE,
        0);
    HANDLE hRequestEvent = ok_req ? raw_request : INVALID_HANDLE_VALUE;

    HANDLE raw_done = nullptr;
    BOOL ok_done = DuplicateHandle(
        pExceptionInformation->hProcess,
        registration.dump_done_event,
        GetCurrentProcess(),
        &raw_done,
        kEventAccess,
        FALSE,
        0);
    HANDLE hDoneEvent = ok_done ? raw_done : INVALID_HANDLE_VALUE;

    bool handled = false;
    if (IsValidHandleValue(hRequestEvent) && IsValidHandleValue(hDoneEvent)) {
        if (registration.dump_in_progress != 1 ||
            WaitForSingleObject(hDoneEvent, 1000) == WAIT_OBJECT_0) {

            TargetExceptionInfo exc_info{};
            exc_info.exception_pointers =
                reinterpret_cast<LPVOID>(reinterpret_cast<uintptr_t>(pContext) + 0x1D);
            exc_info.thread_id = GetThreadId(pExceptionInformation->hThread);

            if (WriteProcessMemory(
                    pExceptionInformation->hProcess,
                    registration.exception_info_address,
                    &exc_info,
                    sizeof(exc_info),
                    nullptr) &&
                WriteProcessMemory(
                    pExceptionInformation->hProcess,
                    registration.exception_record_address,
                    &pExceptionInformation->exceptionRecord,
                    sizeof(EXCEPTION_RECORD),
                    nullptr) &&
                WriteProcessMemory(
                    pExceptionInformation->hProcess,
                    registration.context_record_address,
                    &pExceptionInformation->context,
                    sizeof(CONTEXT),
                    nullptr) &&
                SetEvent(hRequestEvent) &&
                WaitForSingleObject(hDoneEvent, 10000) == WAIT_OBJECT_0) {

                TerminateProcess(pExceptionInformation->hProcess, exception_code);
                handled = true;
            }
        }
    }

    if (IsValidHandleValue(hDoneEvent)) {
        CloseHandle(hDoneEvent);
    }
    if (IsValidHandleValue(hRequestEvent)) {
        CloseHandle(hRequestEvent);
    }
    return handled;
}

} // namespace crashpad::wer

extern "C" {

BOOL WINAPI DllMain(HINSTANCE /*hinstDLL*/, DWORD /*fdwReason*/, LPVOID /*lpvReserved*/) {
    return TRUE;
}

HRESULT WINAPI OutOfProcessExceptionEventCallback(
    PVOID pContext,
    const PWER_RUNTIME_EXCEPTION_INFORMATION pExceptionInformation,
    BOOL* pbOwnershipClaimed,
    PWSTR /*pwszEventName*/,
    PDWORD /*pchSize*/,
    PDWORD /*pdwSignatureCount*/) {
    *pbOwnershipClaimed = FALSE;
    if (crashpad::wer::ExceptionEvent(
            crashpad::wer::kHandledExceptions,
            sizeof(crashpad::wer::kHandledExceptions) / sizeof(crashpad::wer::kHandledExceptions[0]),
            pContext,
            pExceptionInformation)) {
        *pbOwnershipClaimed = TRUE;
        return E_FAIL;
    }
    return S_OK;
}

HRESULT WINAPI OutOfProcessExceptionEventSignatureCallback(
    PVOID /*pContext*/,
    const PWER_RUNTIME_EXCEPTION_INFORMATION /*pExceptionInformation*/,
    DWORD /*dwIndex*/,
    PWSTR /*pwszName*/,
    PDWORD /*pchName*/,
    PWSTR /*pwszValue*/,
    PDWORD /*pchValue*/) {
    return E_FAIL;
}

HRESULT WINAPI OutOfProcessExceptionEventDebuggerLaunchCallback(
    PVOID /*pContext*/,
    const PWER_RUNTIME_EXCEPTION_INFORMATION /*pExceptionInformation*/,
    PBOOL /*pbIsCustomDebugger*/,
    PWSTR /*pwszDebuggerLaunch*/,
    PDWORD /*pchDebuggerLaunch*/,
    PBOOL /*pbIsDebuggerAutolaunch*/) {
    return E_FAIL;
}

} // extern "C"
