#include "app_state.h"
#include "desktop_controller.h"
#include "mouse_hook.h"
#include "persistence.h"
#include "state_machine.h"
#include "tray_icon.h"

#include <shellapi.h>

#include <string>

namespace hiddeer {

namespace {

struct CliOptions {
    bool run = false;
    bool noTray = false;
    bool noAutoStart = false;
    bool toggleIcons = false;
    bool toggleFull = false;
    bool restore = false;
    bool exitApp = false;
    bool uninstall = false;
    bool help = false;
};

CliOptions ParseCommandLine() {
    CliOptions opts{};
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return opts;
    }

    for (int i = 1; i < argc; ++i) {
        const wchar_t* arg = argv[i];
        if (lstrcmpiW(arg, L"--run") == 0) {
            opts.run = true;
        } else if (lstrcmpiW(arg, L"--no-tray") == 0) {
            opts.noTray = true;
        } else if (lstrcmpiW(arg, L"--no-autostart") == 0) {
            opts.noAutoStart = true;
        } else if (lstrcmpiW(arg, L"--toggle-icons") == 0) {
            opts.toggleIcons = true;
        } else if (lstrcmpiW(arg, L"--toggle-full") == 0) {
            opts.toggleFull = true;
        } else if (lstrcmpiW(arg, L"--restore") == 0) {
            opts.restore = true;
        } else if (lstrcmpiW(arg, L"--exit") == 0) {
            opts.exitApp = true;
        } else if (lstrcmpiW(arg, L"--uninstall") == 0) {
            opts.uninstall = true;
        } else if (lstrcmpiW(arg, L"--help") == 0 || lstrcmpiW(arg, L"-h") == 0 || lstrcmpiW(arg, L"/?") == 0) {
            opts.help = true;
        }
    }

    LocalFree(argv);
    return opts;
}

void EnableDpiAwareness() {
    using SetDpiContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        auto fn = reinterpret_cast<SetDpiContextFn>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn && fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
            return;
        }
    }
    SetProcessDPIAware();
}

bool WaitForRunningInstanceToExit(DWORD timeoutMs) {
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    while (GetTickCount64() < deadline) {
        HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, kMutexName);
        if (!mutex) {
            return true;
        }
        CloseHandle(mutex);
        Sleep(50);
    }
    return false;
}

bool SendIpcCommand(UINT message) {
    HWND target = FindWindowW(kMessageWindowClassName, nullptr);
    if (!target) {
        return false;
    }
    return PostMessageW(target, message, 0, 0) != FALSE;
}

void SignalRunningInstanceExit(bool uninstallMode) {
    const bool posted = SendIpcCommand(uninstallMode ? WM_APP_CMD_UNINSTALL : WM_APP_CMD_EXIT);
    if (!posted) {
        HANDLE exitEvent = OpenEventW(EVENT_MODIFY_STATE, FALSE, kExitEventName);
        if (exitEvent) {
            SetEvent(exitEvent);
            CloseHandle(exitEvent);
        }
    }
    WaitForRunningInstanceToExit(3000);
}

class Application {
public:
    Application(HINSTANCE instance, const CliOptions& opts)
        : m_instance(instance), m_options(opts) {}

    int run() {
        HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
        if (!mutex) {
            return 1;
        }
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(mutex);
            return 0;
        }

        const UserSettings settings = LoadSettings();
        m_longPressMs = settings.longPressMs;
        m_state = HideStateMachine(settings.iconsHidden);

        if (!m_options.noAutoStart) {
            if (!settings.autoStartEnabled.has_value()) {
                if (SetAutoStartRegistered(true)) {
                    SaveAutoStartPreference(true);
                }
            } else if (*settings.autoStartEnabled) {
                // Keep startup path synced if the executable was moved.
                SetAutoStartRegistered(true);
            }
        }
        m_autoStartEnabled = IsAutoStartRegistered();

        m_exitEvent = CreateEventW(nullptr, TRUE, FALSE, kExitEventName);
        if (!m_exitEvent || !createMessageWindow()) {
            cleanup(mutex);
            return 1;
        }

        m_desktop.setNotifyWindow(m_window);
        m_taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

        // Non-fatal emergency restore hotkey: Ctrl + Alt + Shift + D
        m_emergencyHotkeyRegistered =
            (RegisterHotKey(m_window, kEmergencyHotkeyId,
                            MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'D') != FALSE);

        if (!m_mouseHook.install(m_instance, m_window)) {
            cleanup(mutex);
            return 1;
        }

        if (!m_options.noTray) {
            m_tray.create(m_window, m_state.mode());
        }

        if (settings.iconsHidden) {
            if (!m_desktop.setDesktopIconsHidden(true)) {
                scheduleRetryApply();
            }
        }

        runMessageLoop();

        // Always restore taskbar before exiting so the user is never stranded.
        applyTransition(m_state.onAppExit());

        cleanup(mutex);
        return 0;
    }

private:
    bool createMessageWindow() {
        WNDCLASSW wc{};
        wc.hInstance = m_instance;
        wc.lpfnWndProc = &Application::staticWndProc;
        wc.lpszClassName = kMessageWindowClassName;

        if (RegisterClassW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }

        // Hidden top-level window (not HWND_MESSAGE) so we receive TaskbarCreated,
        // WM_DISPLAYCHANGE, WM_ENDSESSION, and IPC messages.
        m_window = CreateWindowExW(
            0,
            kMessageWindowClassName,
            kAppName,
            WS_POPUP,
            0, 0, 0, 0,
            nullptr, nullptr, m_instance, this);
        return m_window != nullptr;
    }

    void runMessageLoop() {
        MSG msg{};
        bool running = true;
        while (running) {
            const DWORD wait = MsgWaitForMultipleObjects(1, &m_exitEvent, FALSE, INFINITE, QS_ALLINPUT);
            if (wait == WAIT_OBJECT_0 || wait != WAIT_OBJECT_0 + 1) {
                break;
            }
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    running = false;
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    void cleanup(HANDLE mutex) {
        m_mouseHook.uninstall();
        if (m_emergencyHotkeyRegistered && m_window) {
            UnregisterHotKey(m_window, kEmergencyHotkeyId);
            m_emergencyHotkeyRegistered = false;
        }
        m_tray.destroy();
        if (m_window) {
            DestroyWindow(m_window);
            m_window = nullptr;
        }
        if (m_exitEvent) {
            CloseHandle(m_exitEvent);
            m_exitEvent = nullptr;
        }
        if (mutex) {
            ReleaseMutex(mutex);
            CloseHandle(mutex);
        }
    }

    bool queryActualIconsHidden() const {
        bool hidden = m_state.isIconsHidden();
        m_desktop.queryDesktopIconsHidden(&hidden);
        return hidden;
    }

    void scheduleRetryApply() {
        if (!m_window) {
            return;
        }
        m_retryAttempts = 0;
        SetTimer(m_window, kTimerRetryApply, kRetryIntervalMs, nullptr);
    }

    void applyTransition(const StateTransition& tr) {
        if (tr.exitFullHide) {
            if (m_window) {
                KillTimer(m_window, kTimerConfirmFullHide);
            }
            m_desktop.exitFullHide();
        }

        if (tr.applyIcons) {
            if (!m_desktop.setDesktopIconsHidden(tr.targetIconsHidden) && tr.targetIconsHidden) {
                scheduleRetryApply();
            }
        }

        if (tr.enterFullHide) {
            if (!m_desktop.enterFullHide()) {
                scheduleRetryApply();
            }
            if (m_window) {
                SetTimer(m_window, kTimerConfirmFullHide, kConfirmFullHideDelayMs, nullptr);
            }
        }

        if (tr.persistIcons) {
            SaveIconsHidden(tr.persistedIconsHidden);
        }

        // Skip synchronous Shell_NotifyIconW while taskbar is hidden so we never
        // wake up Shell_TrayWnd right after hiding it.
        if (!m_state.isFullDesktopHidden()) {
            m_tray.update(m_state.mode());
        }
    }

    void handleShortPress() {
        const bool liveIconsHidden = queryActualIconsHidden();
        applyTransition(m_state.onShortPress(liveIconsHidden));
    }

    void handleLongPress() {
        const bool liveIconsHidden = queryActualIconsHidden();
        applyTransition(m_state.onLongPress(liveIconsHidden));
    }

    void handleRestoreAll() {
        m_desktop.exitFullHide();
        DesktopController::forceRestoreTaskbar();
        applyTransition(m_state.onRestoreAll());
    }

    void handleToggleAutoStart() {
        const bool next = !m_autoStartEnabled;
        if (SetAutoStartRegistered(next)) {
            m_autoStartEnabled = next;
            SaveAutoStartPreference(next);
        }
    }

    void handleSetLongPressMs(UINT ms) {
        m_longPressMs = ms;
        SaveLongPressMs(ms);
    }

    void requestQuit() {
        if (m_exitEvent) {
            SetEvent(m_exitEvent);
        }
        PostQuitMessage(0);
    }

    static LRESULT CALLBACK staticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        Application* app = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            app = static_cast<Application*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            app->m_window = hwnd;
        } else {
            app = reinterpret_cast<Application*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (app) {
            return app->wndProc(hwnd, msg, wParam, lParam);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (m_taskbarCreatedMsg != 0 && msg == m_taskbarCreatedMsg) {
            if (!m_options.noTray) {
                m_tray.recreate(m_state.mode());
            }
            if (m_state.isFullDesktopHidden() || m_state.isIconsHidden()) {
                scheduleRetryApply();
            }
            return 0;
        }

        switch (msg) {
        case WM_APP_X2_DOWN: {
            const ULONGLONG now = GetTickCount64();
            // Ignore hardware bounce within 50ms, but always recover cleanly if a prior
            // WM_XBUTTONUP was lost (e.g. while an elevated window was focused).
            if (m_x2Down && !m_x2LongPressFired && (now - m_x2DownTick) < 50) {
                return 0;
            }
            m_x2Down = true;
            m_x2LongPressFired = false;
            m_x2DownTick = now;
            SetTimer(hwnd, kTimerLongPress, m_longPressMs, nullptr);
            return 0;
        }

        case WM_APP_X2_UP:
            KillTimer(hwnd, kTimerLongPress);
            if (m_x2Down) {
                m_x2Down = false;
                if (!m_x2LongPressFired) {
                    handleShortPress();
                }
            }
            m_x2LongPressFired = false;
            return 0;

        case WM_APP_REASSERT_FULL_HIDE:
            if (m_state.isFullDesktopHidden()) {
                m_desktop.reassertFullHide();
            }
            return 0;

        case WM_TIMER:
            if (wParam == kTimerLongPress) {
                KillTimer(hwnd, kTimerLongPress);
                // Note: Because WH_MOUSE_LL swallows WM_XBUTTONDOWN (returns 1),
                // Windows never updates GetAsyncKeyState(VK_XBUTTON2). Rely directly
                // on our hook-tracked m_x2Down state.
                if (m_x2Down) {
                    m_x2LongPressFired = true;
                    handleLongPress();
                }
            } else if (wParam == kTimerRetryApply) {
                ++m_retryAttempts;
                bool done = true;
                if (m_state.isIconsHidden()) {
                    done = m_desktop.setDesktopIconsHidden(true);
                }
                if (m_state.isFullDesktopHidden()) {
                    done = m_desktop.enterFullHide() && done;
                }
                if (done || m_retryAttempts >= kRetryMaxAttempts) {
                    KillTimer(hwnd, kTimerRetryApply);
                }
            } else if (wParam == kTimerConfirmFullHide) {
                KillTimer(hwnd, kTimerConfirmFullHide);
                if (m_state.isFullDesktopHidden()) {
                    m_desktop.reassertFullHide();
                }
            }
            return 0;

        case WM_DISPLAYCHANGE:
            if (m_state.isFullDesktopHidden()) {
                m_desktop.reassertFullHide();
            }
            return 0;

        case WM_HOTKEY:
            if (wParam == kEmergencyHotkeyId) {
                handleRestoreAll();
            }
            return 0;

        case WM_APP_TRAY_ICON:
            if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                m_state.syncLiveIconsHidden(queryActualIconsHidden());
                m_tray.update(m_state.mode());
                m_tray.showContextMenu(m_state.mode(), m_autoStartEnabled, m_longPressMs);
            } else if (lParam == WM_LBUTTONDBLCLK) {
                handleShortPress();
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
            case kCmdToggleIcons:
                handleShortPress();
                return 0;
            case kCmdToggleFullHide:
                handleLongPress();
                return 0;
            case kCmdRestoreAll:
                handleRestoreAll();
                return 0;
            case kCmdLongPress350:
                handleSetLongPressMs(350);
                return 0;
            case kCmdLongPress500:
                handleSetLongPressMs(500);
                return 0;
            case kCmdLongPress650:
                handleSetLongPressMs(650);
                return 0;
            case kCmdAutoStart:
                handleToggleAutoStart();
                return 0;
            case kCmdExit:
                requestQuit();
                return 0;
            default:
                break;
            }
            return 0;

        case WM_APP_CMD_TOGGLE_ICONS:
            handleShortPress();
            return 0;

        case WM_APP_CMD_TOGGLE_FULL:
            handleLongPress();
            return 0;

        case WM_APP_CMD_RESTORE_ALL:
            handleRestoreAll();
            return 0;

        case WM_APP_CMD_EXIT:
            requestQuit();
            return 0;

        case WM_APP_CMD_UNINSTALL:
            handleRestoreAll();
            RemoveAllStartupAndSettings();
            requestQuit();
            return 0;

        case WM_QUERYENDSESSION:
            return TRUE;

        case WM_ENDSESSION:
            if (wParam != FALSE) {
                m_desktop.exitFullHide();
            }
            return 0;

        case WM_CLOSE:
            requestQuit();
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }

    HINSTANCE m_instance = nullptr;
    CliOptions m_options{};
    HWND m_window = nullptr;
    HANDLE m_exitEvent = nullptr;
    UINT m_taskbarCreatedMsg = 0;

    DesktopController m_desktop;
    MouseHook m_mouseHook;
    TrayIcon m_tray;
    HideStateMachine m_state;

    UINT m_longPressMs = kDefaultLongPressMs;
    UINT m_retryAttempts = 0;
    bool m_autoStartEnabled = false;
    bool m_emergencyHotkeyRegistered = false;
    bool m_x2Down = false;
    bool m_x2LongPressFired = false;
    ULONGLONG m_x2DownTick = 0;
};

void ShowHelpMessage() {
    const wchar_t* text =
        L"Hiddeer - 桌面图标与任务栏快速隐藏工具\n\n"
        L"鼠标操作：\n"
        L"  • 短按鼠标前进侧键 X2：切换显示 / 隐藏桌面图标\n"
        L"  • 长按鼠标前进侧键 X2 (默认 0.5 秒)：完全隐藏桌面图标与底部任务栏（含输入法、时间、托盘等），保留纯净壁纸\n"
        L"  • 再次短按或长按 X2：恢复显示\n"
        L"  • 应急恢复快捷键：Ctrl + Alt + Shift + D\n\n"
        L"命令行参数：\n"
        L"  --run           后台运行\n"
        L"  --no-tray       不显示系统托盘图标\n"
        L"  --no-autostart  本次不写入开机自启动\n"
        L"  --toggle-icons  切换桌面图标\n"
        L"  --toggle-full   切换完全隐藏模式\n"
        L"  --restore       立即恢复桌面图标与任务栏\n"
        L"  --exit          恢复任务栏并退出后台程序\n"
        L"  --uninstall     恢复全部显示、退出并清除开机自启与配置";
    MessageBoxW(nullptr, text, L"Hiddeer 使用说明", MB_OK | MB_ICONINFORMATION);
}

}  // namespace

}  // namespace hiddeer

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    hiddeer::EnableDpiAwareness();
    const hiddeer::CliOptions opts = hiddeer::ParseCommandLine();

    if (opts.help) {
        hiddeer::ShowHelpMessage();
        return 0;
    }

    if (opts.uninstall) {
        hiddeer::SignalRunningInstanceExit(true);
        hiddeer::DesktopController::forceRestoreTaskbar();
        hiddeer::DesktopController dc;
        dc.setDesktopIconsHidden(false);
        hiddeer::RemoveAllStartupAndSettings();
        return 0;
    }

    if (opts.exitApp) {
        hiddeer::SignalRunningInstanceExit(false);
        return 0;
    }

    if (opts.restore) {
        if (!hiddeer::SendIpcCommand(hiddeer::WM_APP_CMD_RESTORE_ALL)) {
            hiddeer::DesktopController::forceRestoreTaskbar();
            hiddeer::DesktopController dc;
            dc.setDesktopIconsHidden(false);
            hiddeer::SaveIconsHidden(false);
        }
        return 0;
    }

    if (opts.toggleIcons) {
        if (!hiddeer::SendIpcCommand(hiddeer::WM_APP_CMD_TOGGLE_ICONS)) {
            hiddeer::DesktopController dc;
            bool hidden = false;
            if (dc.queryDesktopIconsHidden(&hidden)) {
                dc.setDesktopIconsHidden(!hidden);
                hiddeer::SaveIconsHidden(!hidden);
            }
        }
        return 0;
    }

    if (opts.toggleFull) {
        hiddeer::SendIpcCommand(hiddeer::WM_APP_CMD_TOGGLE_FULL);
        return 0;
    }

    hiddeer::Application app(instance, opts);
    return app.run();
}
