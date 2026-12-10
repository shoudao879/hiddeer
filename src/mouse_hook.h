#pragma once

#include <windows.h>

namespace hiddeer {

// Lightweight WH_MOUSE_LL hook that intercepts Mouse Forward Side Button (X2)
// and posts minimal asynchronous notifications to the main message window so
// the low-level hook callback completes in microseconds and never times out.
class MouseHook {
public:
    MouseHook() = default;
    ~MouseHook();

    MouseHook(const MouseHook&) = delete;
    MouseHook& operator=(const MouseHook&) = delete;

    bool install(HINSTANCE instance, HWND notifyWindow);
    void uninstall();

    bool isInstalled() const noexcept { return m_hook != nullptr; }

private:
    static LRESULT CALLBACK lowLevelMouseProc(int code, WPARAM wParam, LPARAM lParam);

    static HHOOK s_hook;
    static HWND s_notifyWindow;

    HHOOK m_hook = nullptr;
};

}  // namespace hiddeer
