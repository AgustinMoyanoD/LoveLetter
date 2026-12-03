#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

// Administra el ícono en la bandeja del sistema (System Tray) usando Win32 Shell_NotifyIconW.
// Corre en un hilo propio para no bloquear el bucle principal ni Raylib.
class TrayIcon {
public:
    using ActionCallback = std::function<void()>;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    ActionCallback on_open_editor;
    ActionCallback on_exit;

    std::atomic<bool> running{false};
    std::thread uiThread;
    mutable std::mutex statusMutex;
    std::string statusText = "Listo";

    void threadMain();

public:
    TrayIcon();
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    void start(ActionCallback onOpenEditor, ActionCallback onExit);
    void stop();
    void setStatusText(const std::string& utf8Status);
};
