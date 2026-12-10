#include "tray_icon.h"

#include "app_state.h"

#include <shellapi.h>
#include <strsafe.h>

#include <cmath>
#include <cstdint>
#include <vector>

namespace hiddeer {

namespace {

constexpr UINT kTrayIconId = 1;

void SetPixelPremul(std::uint32_t* pixels, int size, int x, int y,
                    std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    if (x < 0 || y < 0 || x >= size || y >= size) {
        return;
    }
    const std::uint32_t pr = (static_cast<std::uint32_t>(r) * a) / 255U;
    const std::uint32_t pg = (static_cast<std::uint32_t>(g) * a) / 255U;
    const std::uint32_t pb = (static_cast<std::uint32_t>(b) * a) / 255U;
    pixels[y * size + x] = (static_cast<std::uint32_t>(a) << 24) | (pr << 16) | (pg << 8) | pb;
}

void FillRectPx(std::uint32_t* pixels, int size, int x0, int y0, int x1, int y1,
                std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            SetPixelPremul(pixels, size, x, y, r, g, b, a);
        }
    }
}

void DrawBorderRect(std::uint32_t* pixels, int size, int x0, int y0, int x1, int y1, int thickness,
                    std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    FillRectPx(pixels, size, x0, y0, x1, y0 + thickness, r, g, b, a);
    FillRectPx(pixels, size, x0, y1 - thickness, x1, y1, r, g, b, a);
    FillRectPx(pixels, size, x0, y0, x0 + thickness, y1, r, g, b, a);
    FillRectPx(pixels, size, x1 - thickness, y0, x1, y1, r, g, b, a);
}

void DrawSlash(std::uint32_t* pixels, int size, int x0, int y0, int x1, int y1,
               std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0)) * 2;
    if (steps <= 0) {
        return;
    }
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const int x = static_cast<int>(std::lround(x0 + (x1 - x0) * t));
        const int y = static_cast<int>(std::lround(y0 + (y1 - y0) * t));
        FillRectPx(pixels, size, x - 1, y - 1, x + 2, y + 2, r, g, b, a);
    }
}

}  // namespace

TrayIcon::~TrayIcon() {
    destroy();
}

HICON TrayIcon::createMonitorIcon(HideMode mode) {
    constexpr int kSize = 32;

    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = kSize;
    bi.bV5Height = -kSize;  // Top-down DIB
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HBITMAP colorBmp = CreateDIBSection(screenDc, reinterpret_cast<BITMAPINFO*>(&bi),
                                        DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);
    if (!colorBmp || !bits) {
        if (colorBmp) {
            DeleteObject(colorBmp);
        }
        return nullptr;
    }

    auto* pixels = static_cast<std::uint32_t*>(bits);
    std::fill_n(pixels, kSize * kSize, 0U);

    // Subtle dark backing + crisp light monitor frame so the icon is readable
    // on both light and dark Windows taskbars.
    FillRectPx(pixels, kSize, 2, 4, 30, 23, 24, 30, 40, 210);
    DrawBorderRect(pixels, kSize, 2, 4, 30, 23, 2, 235, 244, 255, 255);
    // Monitor stand
    FillRectPx(pixels, kSize, 13, 23, 19, 27, 220, 232, 248, 255);
    FillRectPx(pixels, kSize, 9, 27, 23, 29, 235, 244, 255, 255);

    if (mode == HideMode::Normal) {
        // Two clean desktop icon tiles + taskbar bar
        FillRectPx(pixels, kSize, 6, 8, 10, 12, 96, 196, 255, 255);
        FillRectPx(pixels, kSize, 6, 14, 10, 18, 96, 196, 255, 255);
        FillRectPx(pixels, kSize, 12, 8, 16, 12, 160, 224, 255, 255);
        FillRectPx(pixels, kSize, 4, 20, 28, 21, 120, 200, 255, 220);
    } else if (mode == HideMode::IconsHidden) {
        // Clean empty desktop + subtle amber taskbar indicator
        FillRectPx(pixels, kSize, 4, 20, 28, 21, 255, 200, 90, 240);
        FillRectPx(pixels, kSize, 14, 12, 18, 15, 255, 200, 90, 220);
    } else {
        // Full desktop hidden: clean diagonal slash across screen
        DrawSlash(pixels, kSize, 6, 7, 26, 20, 255, 110, 110, 255);
    }

    // Monochrome mask bitmap (all zeros so alpha channel controls transparency).
    std::vector<std::uint8_t> maskBytes((kSize / 8) * kSize, 0U);
    HBITMAP maskBmp = CreateBitmap(kSize, kSize, 1, 1, maskBytes.data());
    if (!maskBmp) {
        DeleteObject(colorBmp);
        return nullptr;
    }

    ICONINFO iconInfo{};
    iconInfo.fIcon = TRUE;
    iconInfo.hbmMask = maskBmp;
    iconInfo.hbmColor = colorBmp;
    HICON icon = CreateIconIndirect(&iconInfo);

    DeleteObject(maskBmp);
    DeleteObject(colorBmp);
    return icon;
}

const wchar_t* TrayIcon::tooltipForMode(HideMode mode) {
    switch (mode) {
    case HideMode::IconsHidden:
        return L"Hiddeer - 图标已隐藏 (短按X2恢复 / 长按X2完全隐藏)";
    case HideMode::FullDesktopHidden:
        return L"Hiddeer - 桌面与任务栏已完全隐藏 (按X2恢复)";
    case HideMode::Normal:
    default:
        return L"Hiddeer - 桌面已显示 (短按X2隐藏图标 / 长按X2完全隐藏)";
    }
}

bool TrayIcon::create(HWND ownerWindow, HideMode initialMode) {
    destroy();
    m_ownerWindow = ownerWindow;
    m_iconNormal = createMonitorIcon(HideMode::Normal);
    m_iconIconsHidden = createMonitorIcon(HideMode::IconsHidden);
    m_iconFullHidden = createMonitorIcon(HideMode::FullDesktopHidden);

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = m_ownerWindow;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_APP_TRAY_ICON;
    nid.hIcon = (initialMode == HideMode::IconsHidden)
                    ? m_iconIconsHidden
                    : (initialMode == HideMode::FullDesktopHidden ? m_iconFullHidden : m_iconNormal);
    StringCchCopyW(nid.szTip, ARRAYSIZE(nid.szTip), tooltipForMode(initialMode));

    m_added = (Shell_NotifyIconW(NIM_ADD, &nid) != FALSE);
    return m_added;
}

void TrayIcon::recreate(HideMode currentMode) {
    if (!m_ownerWindow) {
        return;
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = m_ownerWindow;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_APP_TRAY_ICON;
    nid.hIcon = (currentMode == HideMode::IconsHidden)
                    ? m_iconIconsHidden
                    : (currentMode == HideMode::FullDesktopHidden ? m_iconFullHidden : m_iconNormal);
    StringCchCopyW(nid.szTip, ARRAYSIZE(nid.szTip), tooltipForMode(currentMode));

    m_added = (Shell_NotifyIconW(NIM_ADD, &nid) != FALSE);
}

void TrayIcon::update(HideMode currentMode) {
    if (!m_added || !m_ownerWindow) {
        return;
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = m_ownerWindow;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_ICON | NIF_TIP;
    nid.hIcon = (currentMode == HideMode::IconsHidden)
                    ? m_iconIconsHidden
                    : (currentMode == HideMode::FullDesktopHidden ? m_iconFullHidden : m_iconNormal);
    StringCchCopyW(nid.szTip, ARRAYSIZE(nid.szTip), tooltipForMode(currentMode));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayIcon::destroy() {
    if (m_added && m_ownerWindow) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_ownerWindow;
        nid.uID = kTrayIconId;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        m_added = false;
    }
    if (m_iconNormal) {
        DestroyIcon(m_iconNormal);
        m_iconNormal = nullptr;
    }
    if (m_iconIconsHidden) {
        DestroyIcon(m_iconIconsHidden);
        m_iconIconsHidden = nullptr;
    }
    if (m_iconFullHidden) {
        DestroyIcon(m_iconFullHidden);
        m_iconFullHidden = nullptr;
    }
    m_ownerWindow = nullptr;
}

void TrayIcon::showContextMenu(HideMode currentMode, bool autoStartEnabled, UINT longPressMs) const {
    if (!m_ownerWindow) {
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }

    const wchar_t* toggleIconsLabel =
        (currentMode == HideMode::IconsHidden)
            ? L"显示桌面图标 (短按 X2)"
            : L"隐藏桌面图标 (短按 X2)";
    const wchar_t* toggleFullLabel =
        (currentMode == HideMode::FullDesktopHidden)
            ? L"退出完全隐藏 (长按 X2)"
            : L"完全隐藏桌面与任务栏 (长按 X2)";

    AppendMenuW(menu, MF_STRING, kCmdToggleIcons, toggleIconsLabel);
    AppendMenuW(menu, MF_STRING, kCmdToggleFullHide, toggleFullLabel);
    AppendMenuW(menu, MF_STRING, kCmdRestoreAll, L"恢复全部显示 (Ctrl+Alt+Shift+D)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU speedMenu = CreatePopupMenu();
    if (speedMenu) {
        AppendMenuW(speedMenu, MF_STRING | (longPressMs == 350 ? MF_CHECKED : 0),
                    kCmdLongPress350, L"0.35 秒 (更快)");
        AppendMenuW(speedMenu, MF_STRING | (longPressMs == 500 ? MF_CHECKED : 0),
                    kCmdLongPress500, L"0.50 秒 (推荐)");
        AppendMenuW(speedMenu, MF_STRING | (longPressMs == 650 ? MF_CHECKED : 0),
                    kCmdLongPress650, L"0.65 秒 (更稳)");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(speedMenu), L"长按触发时长");
    }

    AppendMenuW(menu, MF_STRING | (autoStartEnabled ? MF_CHECKED : 0),
                kCmdAutoStart, L"开机自启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, L"退出 Hiddeer");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(m_ownerWindow);
    TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN,
                     pt.x, pt.y, m_ownerWindow, nullptr);
    PostMessageW(m_ownerWindow, WM_NULL, 0, 0);

    DestroyMenu(menu);
}

}  // namespace hiddeer
