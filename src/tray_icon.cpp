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
#include <shellapi.h>

#include "encoding.hpp"
#include "tray_icon.hpp"

namespace {

constexpr wchar_t kTrayClassName[] = L"LoveLetter_TrayWindowClass";
constexpr UINT WM_TRAYICON = WM_APP + 10;
constexpr UINT WM_UPDATE_TIP = WM_APP + 11;
constexpr UINT kTrayIconId = 1;

constexpr UINT kIdmWrite = 1001;
constexpr UINT kIdmStatus = 1002;
constexpr UINT kIdmExit = 1003;

} // namespace

struct TrayIcon::Impl {
    HWND hwnd = nullptr;
    NOTIFYICONDATAW nid{};
    bool iconAdded = false;

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
};

TrayIcon::TrayIcon()
    : impl(std::make_unique<Impl>()) {}

TrayIcon::~TrayIcon() {
    stop();
}

void TrayIcon::start(ActionCallback onOpenEditor, ActionCallback onExit) {
    if (running.load()) {
        return;
    }
    on_open_editor = std::move(onOpenEditor);
    on_exit = std::move(onExit);
    running.store(true);
    uiThread = std::thread(&TrayIcon::threadMain, this);
}

void TrayIcon::stop() {
    if (!running.exchange(false)) {
        return;
    }
    if (impl->hwnd) {
        PostMessageW(impl->hwnd, WM_CLOSE, 0, 0);
    }
    if (uiThread.joinable()) {
        uiThread.join();
    }
}

void TrayIcon::setStatusText(const std::string& utf8Status) {
    {
        std::lock_guard<std::mutex> lock(statusMutex);
        statusText = utf8Status;
    }
    if (impl->hwnd) {
        PostMessageW(impl->hwnd, WM_UPDATE_TIP, 0, 0);
    }
}

void TrayIcon::threadMain() {
    HINSTANCE hInst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = &TrayIcon::Impl::WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kTrayClassName;
    RegisterClassExW(&wc);

    impl->hwnd = CreateWindowExW(
        0,
        kTrayClassName,
        L"LoveLetterTray",
        WS_OVERLAPPED,
        0, 0, 0, 0,
        nullptr,
        nullptr,
        hInst,
        this
    );

    if (!impl->hwnd) {
        running.store(false);
        return;
    }

    HICON hIcon = LoadIconW(hInst, L"IDI_APP_ICON");
    if (!hIcon) {
        hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }

    impl->nid = {};
    impl->nid.cbSize = sizeof(NOTIFYICONDATAW);
    impl->nid.hWnd = impl->hwnd;
    impl->nid.uID = kTrayIconId;
    impl->nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    impl->nid.uCallbackMessage = WM_TRAYICON;
    impl->nid.hIcon = hIcon;
    std::string initialStatus;
    {
        std::lock_guard<std::mutex> lock(statusMutex);
        initialStatus = statusText;
    }
    const std::wstring initialTip = L"LoveLetter - " + encoding::utf8ToWide(initialStatus);
    lstrcpynW(impl->nid.szTip, initialTip.c_str(), 128);

    impl->iconAdded = (Shell_NotifyIconW(NIM_ADD, &impl->nid) == TRUE);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (impl->iconAdded) {
        Shell_NotifyIconW(NIM_DELETE, &impl->nid);
        impl->iconAdded = false;
    }
    impl->hwnd = nullptr;
}

LRESULT CALLBACK TrayIcon::Impl::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<TrayIcon*>(cs->lpCreateParams);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }

    if (!self) {
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }

    switch (msg) {
        case WM_UPDATE_TIP: {
            if (self->impl->iconAdded) {
                std::string st;
                {
                    std::lock_guard<std::mutex> lock(self->statusMutex);
                    st = self->statusText;
                }
                const std::wstring tip = L"LoveLetter - " + encoding::utf8ToWide(st);
                lstrcpynW(self->impl->nid.szTip, tip.c_str(), 128);
                Shell_NotifyIconW(NIM_MODIFY, &self->impl->nid);
            }
            return 0;
        }
        case WM_TRAYICON: {
            if (lParam == WM_LBUTTONDBLCLK) {
                if (self->on_open_editor) {
                    self->on_open_editor();
                }
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                POINT pt{};
                GetCursorPos(&pt);

                std::string st;
                {
                    std::lock_guard<std::mutex> lock(self->statusMutex);
                    st = self->statusText;
                }
                const std::wstring statusLabel = L"Estado: " + encoding::utf8ToWide(st);

                HMENU menu = CreatePopupMenu();
                if (menu) {
                    AppendMenuW(menu, MF_STRING, kIdmWrite, L"Escribir carta");
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING | MF_GRAYED, kIdmStatus, statusLabel.c_str());
                    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(menu, MF_STRING, kIdmExit, L"Salir");

                    SetForegroundWindow(hWnd);
                    TrackPopupMenu(
                        menu,
                        TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_RIGHTALIGN,
                        pt.x,
                        pt.y,
                        0,
                        hWnd,
                        nullptr
                    );
                    PostMessageW(hWnd, WM_NULL, 0, 0);
                    DestroyMenu(menu);
                }
            }
            return 0;
        }
        case WM_COMMAND: {
            const UINT cmd = LOWORD(wParam);
            if (cmd == kIdmWrite && self->on_open_editor) {
                self->on_open_editor();
            } else if (cmd == kIdmExit && self->on_exit) {
                self->on_exit();
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hWnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
}
