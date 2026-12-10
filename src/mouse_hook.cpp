#include "mouse_hook.h"

#include "app_state.h"

namespace hiddeer {

HHOOK MouseHook::s_hook = nullptr;
HWND MouseHook::s_notifyWindow = nullptr;

MouseHook::~MouseHook() {
    uninstall();
}

bool MouseHook::install(HINSTANCE instance, HWND notifyWindow) {
    uninstall();
    s_notifyWindow = notifyWindow;
    m_hook = SetWindowsHookExW(WH_MOUSE_LL, &MouseHook::lowLevelMouseProc, instance, 0);
    s_hook = m_hook;
    return m_hook != nullptr;
}

void MouseHook::uninstall() {
    if (m_hook) {
        UnhookWindowsHookEx(m_hook);
        m_hook = nullptr;
    }
    s_hook = nullptr;
    s_notifyWindow = nullptr;
}

LRESULT CALLBACK MouseHook::lowLevelMouseProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code != HC_ACTION) {
        return CallNextHookEx(s_hook, code, wParam, lParam);
    }

    const auto* mouse = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
    if (!mouse || (mouse->flags & LLMHF_INJECTED) != 0 || HIWORD(mouse->mouseData) != XBUTTON2) {
        return CallNextHookEx(s_hook, code, wParam, lParam);
    }

    switch (wParam) {
    case WM_XBUTTONDOWN:
        if (s_notifyWindow) {
            PostMessageW(s_notifyWindow, WM_APP_X2_DOWN, 0, 0);
        }
        return 1;  // Swallow X2 so browsers/Explorer do not navigate Forward.
    case WM_XBUTTONUP:
        if (s_notifyWindow) {
            PostMessageW(s_notifyWindow, WM_APP_X2_UP, 0, 0);
        }
        return 1;
    case WM_XBUTTONDBLCLK:
        return 1;
    default:
        return CallNextHookEx(s_hook, code, wParam, lParam);
    }
}

}  // namespace hiddeer
