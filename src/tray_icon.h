#pragma once

#include <windows.h>

#include "state_machine.h"

namespace hiddeer {

enum TrayCommand : UINT {
    kCmdToggleIcons = 2001,
    kCmdToggleFullHide = 2002,
    kCmdRestoreAll = 2003,
    kCmdAutoStart = 2004,
    kCmdLongPress350 = 2010,
    kCmdLongPress500 = 2011,
    kCmdLongPress650 = 2012,
    kCmdExit = 2099,
};

// Optional high-DPI programmatic system tray icon and Chinese context menu.
class TrayIcon {
public:
    TrayIcon() = default;
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool create(HWND ownerWindow, HideMode initialMode);
    void destroy();
    void recreate(HideMode currentMode);
    void update(HideMode currentMode);

    void showContextMenu(HideMode currentMode, bool autoStartEnabled, UINT longPressMs) const;

    bool isCreated() const noexcept { return m_added; }

private:
    static HICON createMonitorIcon(HideMode mode);
    static const wchar_t* tooltipForMode(HideMode mode);

    HWND m_ownerWindow = nullptr;
    HICON m_iconNormal = nullptr;
    HICON m_iconIconsHidden = nullptr;
    HICON m_iconFullHidden = nullptr;
    bool m_added = false;
};

}  // namespace hiddeer
