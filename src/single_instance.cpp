#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include "single_instance.hpp"

namespace single_instance {

namespace {

constexpr wchar_t kMutexName[] = L"Local\\LoveLetter_SingleInstance_Mutex";
constexpr wchar_t kWakeEventName[] = L"Local\\LoveLetter_WakeEditor_Event";

struct InstanceState {
    HANDLE hMutex = nullptr;
    HANDLE hWakeEvent = nullptr;
};

} // namespace

void* acquire() {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (!hMutex) {
        return nullptr;
    }

    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HANDLE hWakeEvent = OpenEventW(EVENT_MODIFY_STATE, FALSE, kWakeEventName);
        if (hWakeEvent) {
            SetEvent(hWakeEvent);
            CloseHandle(hWakeEvent);
        }
        CloseHandle(hMutex);
        return nullptr;
    }

    HANDLE hWakeEvent = CreateEventW(nullptr, FALSE, FALSE, kWakeEventName);
    if (!hWakeEvent) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
        return nullptr;
    }

    auto* state = new InstanceState{hMutex, hWakeEvent};
    return static_cast<void*>(state);
}

bool consumeWakeSignal(void* handle) {
    if (!handle) {
        return false;
    }
    auto* state = static_cast<InstanceState*>(handle);
    if (!state->hWakeEvent) {
        return false;
    }
    return WaitForSingleObject(state->hWakeEvent, 0) == WAIT_OBJECT_0;
}

bool waitForWakeSignal(void* handle, unsigned int timeoutMs) {
    if (!handle) {
        return false;
    }
    auto* state = static_cast<InstanceState*>(handle);
    if (!state->hWakeEvent) {
        return false;
    }
    return WaitForSingleObject(state->hWakeEvent, static_cast<DWORD>(timeoutMs)) == WAIT_OBJECT_0;
}

void signalWake(void* handle) {
    if (!handle) {
        return;
    }
    auto* state = static_cast<InstanceState*>(handle);
    if (state->hWakeEvent) {
        SetEvent(state->hWakeEvent);
    }
}

void bringWindowToFront(void* nativeHwnd) {
    if (!nativeHwnd) {
        return;
    }
    HWND hwnd = static_cast<HWND>(nativeHwnd);
    ShowWindow(hwnd, SW_SHOW);
    SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
}

void release(void* handle) {
    if (!handle) {
        return;
    }
    auto* state = static_cast<InstanceState*>(handle);
    if (state->hWakeEvent) {
        CloseHandle(state->hWakeEvent);
    }
    if (state->hMutex) {
        ReleaseMutex(state->hMutex);
        CloseHandle(state->hMutex);
    }
    delete state;
}

} // namespace single_instance
