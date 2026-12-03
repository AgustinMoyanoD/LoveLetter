#pragma once

namespace single_instance {

// Adquiere el Mutex global de instancia única y crea el evento de reactivación.
// Si ya existe otra instancia, activa el evento para despertar el editor y devuelve nullptr.
void* acquire();

// Comprueba sin bloquear si otra instancia pidió abrir el editor.
bool consumeWakeSignal(void* handle);

// Espera hasta timeoutMs milisegundos a que otra instancia pida abrir el editor.
bool waitForWakeSignal(void* handle, unsigned int timeoutMs);

// Dispara manualmente el evento de reactivación (por ej. desde el System Tray).
void signalWake(void* handle);

// Muestra y trae al frente una ventana Win32 (HWND opaco desde GetWindowHandle()).
void bringWindowToFront(void* nativeHwnd);

// Libera y cierra los handles adquiridos.
void release(void* handle);

} // namespace single_instance
