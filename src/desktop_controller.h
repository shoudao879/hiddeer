#pragma once

#include <windows.h>

#include <vector>

namespace hiddeer {

// Controls desktop icons (Wallpaper Engine compatible) and true full-desktop
// taskbar/IME/clock hiding on Windows 10/11 without using an opaque overlay.
class DesktopController {
public:
    DesktopController() = default;
    ~DesktopController();

    DesktopController(const DesktopController&) = delete;
    DesktopController& operator=(const DesktopController&) = delete;

    void setNotifyWindow(HWND notifyWindow) noexcept { m_notifyWindow = notifyWindow; }

    // Queries whether desktop icons (SysListView32 FolderView) are currently hidden.
    // Returns false if the desktop shell window cannot be located yet.
    bool queryDesktopIconsHidden(bool* outHidden) const;

    // Sets desktop icon visibility instantaneously via ShowWindowAsync using a
    // cached FolderView handle, while automatically healing Explorer's fHideIcons
    // state if icons were hidden externally via Windows' context menu.
    bool setDesktopIconsHidden(bool wantHidden) const;

    // Enters true full-desktop hide: hides primary taskbar (Start, Search, Tray,
    // IME indicator, Clock), secondary monitor taskbars, and floating language bar,
    // and installs an EVENT_OBJECT_SHOW guard so they stay hidden.
    bool enterFullHide();

    // Exits full-desktop hide: removes EVENT_OBJECT_SHOW guard and restores all
    // taskbar and floating chrome windows without stealing foreground focus.
    void exitFullHide();

    // Re-hides taskbar/desktop elements if Explorer or a notification tried to pop
    // them back into view while full-hide is active.
    void reassertFullHide();

    // Unconditionally ensures taskbar windows are visible (used by --restore / --uninstall).
    static void forceRestoreTaskbar();

    bool isFullHideActive() const noexcept { return m_fullHideActive; }

private:
    static HWND findDesktopFolderView();
    static HWND findDesktopIconListView(HWND folderView = nullptr);
    static void CALLBACK winEventProc(
        HWINEVENTHOOK hook,
        DWORD event,
        HWND hwnd,
        LONG idObject,
        LONG idChild,
        DWORD eventThread,
        DWORD eventTime);

    bool hideTaskbarWindows();
    bool isGuardedShellWindow(HWND hwnd) const;
    void installWinEventGuard();
    void uninstallWinEventGuard();

    static DesktopController* s_activeInstance;

    mutable HWND m_cachedFolderView = nullptr;
    mutable HWND m_cachedListView = nullptr;
    HWND m_notifyWindow = nullptr;
    HWINEVENTHOOK m_winEventHook = nullptr;
    DWORD m_explorerPid = 0;
    bool m_fullHideActive = false;
    bool m_reassertPending = false;
    ULONGLONG m_lastReassertTick = 0;
    std::vector<HWND> m_hiddenExtraWindows;
};

}  // namespace hiddeer
