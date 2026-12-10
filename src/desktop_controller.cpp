#include "desktop_controller.h"

#include "app_state.h"

#include <shlobj.h>

#include <algorithm>
#include <cwchar>

namespace hiddeer {

namespace {

constexpr WPARAM kExplorerToggleDesktopIconsCmd = 0x7402;
constexpr wchar_t kFloatingLangBarTitle[] = L"TF_FloatingLangBar_WndTitle";

bool EqualsClassName(HWND hwnd, const wchar_t* expected) {
    wchar_t cls[64]{};
    const int len = GetClassNameW(hwnd, cls, ARRAYSIZE(cls));
    return len > 0 && lstrcmpiW(cls, expected) == 0;
}

bool EqualsWindowTitle(HWND hwnd, const wchar_t* expected) {
    wchar_t title[128]{};
    const int len = GetWindowTextW(hwnd, title, ARRAYSIZE(title));
    return len > 0 && lstrcmpW(title, expected) == 0;
}

void PushUniqueHwnd(std::vector<HWND>& list, HWND hwnd) {
    if (!hwnd) {
        return;
    }
    if (std::find(list.begin(), list.end(), hwnd) == list.end()) {
        list.push_back(hwnd);
    }
}

}  // namespace

DesktopController* DesktopController::s_activeInstance = nullptr;

DesktopController::~DesktopController() {
    exitFullHide();
}

HWND DesktopController::findDesktopFolderView() {
    if (HWND progman = FindWindowW(L"Progman", nullptr)) {
        if (HWND defView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr)) {
            return defView;
        }
    }

    // When Wallpaper Engine or desktop slideshow is active, SHELLDLL_DefView
    // is hosted inside a WorkerW top-level window rather than Progman.
    HWND found = nullptr;
    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            if (HWND defView = FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr)) {
                *reinterpret_cast<HWND*>(lp) = defView;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

HWND DesktopController::findDesktopIconListView(HWND folderView) {
    if (!folderView) {
        folderView = findDesktopFolderView();
    }
    if (!folderView) {
        return nullptr;
    }
    if (HWND listView = FindWindowExW(folderView, nullptr, L"SysListView32", L"FolderView")) {
        return listView;
    }
    return FindWindowExW(folderView, nullptr, L"SysListView32", nullptr);
}

bool DesktopController::queryDesktopIconsHidden(bool* outHidden) const {
    if (!m_cachedListView || !IsWindow(m_cachedListView)) {
        m_cachedFolderView = findDesktopFolderView();
        m_cachedListView = findDesktopIconListView(m_cachedFolderView);
    }
    if (!m_cachedListView) {
        return false;
    }
    if (outHidden) {
        *outHidden = (IsWindowVisible(m_cachedListView) == FALSE);
    }
    return true;
}

bool DesktopController::setDesktopIconsHidden(bool wantHidden) const {
    if (!m_cachedFolderView || !IsWindow(m_cachedFolderView) ||
        !m_cachedListView || !IsWindow(m_cachedListView)) {
        m_cachedFolderView = findDesktopFolderView();
        m_cachedListView = findDesktopIconListView(m_cachedFolderView);
    }
    if (!m_cachedFolderView || !m_cachedListView) {
        return false;
    }

    if (!wantHidden) {
        // If icons were previously hidden via Explorer's own "Show desktop icons"
        // toggle (SHELLSTATE.fHideIcons == 1), flip it back once so Explorer
        // does not keep them suppressed.
        SHELLSTATE ss{};
        SHGetSetSettings(&ss, SSF_HIDEICONS, FALSE);
        if (ss.fHideIcons) {
            DWORD_PTR result = 0;
            SendMessageTimeoutW(
                m_cachedFolderView,
                WM_COMMAND,
                kExplorerToggleDesktopIconsCmd,
                0,
                SMTO_ABORTIFHUNG | SMTO_NORMAL,
                500,
                &result);
        }
    }

    // Instant, zero-reload toggle: SysListView32 keeps icons/layout cached in memory
    // so ShowWindowAsync flips visibility in a single frame without Explorer disk reload.
    ShowWindowAsync(m_cachedListView, wantHidden ? SW_HIDE : SW_SHOWNOACTIVATE);
    return true;
}

bool DesktopController::hideTaskbarWindows() {
    bool foundAnyTaskbar = false;

    if (HWND primaryTray = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        foundAnyTaskbar = true;
        GetWindowThreadProcessId(primaryTray, &m_explorerPid);
        ShowWindowAsync(primaryTray, SW_HIDE);
    }

    HWND secondaryTray = nullptr;
    while ((secondaryTray = FindWindowExW(nullptr, secondaryTray, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        foundAnyTaskbar = true;
        ShowWindowAsync(secondaryTray, SW_HIDE);
    }

    // Also hide transient system tray overflow popups if currently open.
    if (HWND overflow = FindWindowW(L"NotifyIconOverflowWindow", nullptr)) {
        if (IsWindowVisible(overflow)) {
            ShowWindowAsync(overflow, SW_HIDE);
        }
    }

    struct EnumContext {
        DWORD explorerPid;
        std::vector<HWND>* extraWindows;
    };
    EnumContext ctx{m_explorerPid, &m_hiddenExtraWindows};

    EnumWindows(
        [](HWND hwnd, LPARAM lp) -> BOOL {
            if (!IsWindowVisible(hwnd)) {
                return TRUE;
            }
            auto* context = reinterpret_cast<EnumContext*>(lp);

            // Floating Windows Desktop Language Bar (if user undocked IME bar from taskbar).
            if (EqualsClassName(hwnd, L"CiceroUIWndFrame") &&
                EqualsWindowTitle(hwnd, kFloatingLangBarTitle)) {
                PushUniqueHwnd(*context->extraWindows, hwnd);
                ShowWindowAsync(hwnd, SW_HIDE);
                return TRUE;
            }

            // Legacy standalone Start button owned by explorer.exe.
            if (context->explorerPid != 0 && EqualsClassName(hwnd, L"Button")) {
                DWORD pid = 0;
                GetWindowThreadProcessId(hwnd, &pid);
                if (pid == context->explorerPid) {
                    PushUniqueHwnd(*context->extraWindows, hwnd);
                    ShowWindowAsync(hwnd, SW_HIDE);
                }
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));

    return foundAnyTaskbar;
}

bool DesktopController::enterFullHide() {
    m_fullHideActive = true;
    m_reassertPending = false;
    const bool foundTaskbar = hideTaskbarWindows();
    installWinEventGuard();
    return foundTaskbar;
}

void DesktopController::exitFullHide() {
    const bool wasActive = m_fullHideActive;
    m_fullHideActive = false;
    m_reassertPending = false;
    uninstallWinEventGuard();

    if (!wasActive && m_hiddenExtraWindows.empty()) {
        return;
    }

    forceRestoreTaskbar();

    for (HWND hwnd : m_hiddenExtraWindows) {
        if (IsWindow(hwnd)) {
            ShowWindowAsync(hwnd, SW_SHOWNA);
        }
    }
    m_hiddenExtraWindows.clear();
}

void DesktopController::forceRestoreTaskbar() {
    if (HWND primaryTray = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        ShowWindowAsync(primaryTray, SW_SHOWNA);
    }

    HWND secondaryTray = nullptr;
    while ((secondaryTray = FindWindowExW(nullptr, secondaryTray, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr) {
        ShowWindowAsync(secondaryTray, SW_SHOWNA);
    }
}

void DesktopController::reassertFullHide() {
    m_reassertPending = false;
    if (!m_fullHideActive) {
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (now - m_lastReassertTick < 25) {
        if (m_notifyWindow) {
            SetTimer(m_notifyWindow, kTimerConfirmFullHide, 30, nullptr);
        }
        return;
    }
    m_lastReassertTick = now;

    hideTaskbarWindows();

    bool iconsHidden = false;
    if (queryDesktopIconsHidden(&iconsHidden) && !iconsHidden) {
        setDesktopIconsHidden(true);
    }
}

bool DesktopController::isGuardedShellWindow(HWND hwnd) const {
    if (!hwnd) {
        return false;
    }
    if (EqualsClassName(hwnd, L"Shell_TrayWnd") ||
        EqualsClassName(hwnd, L"Shell_SecondaryTrayWnd")) {
        return true;
    }
    if (EqualsClassName(hwnd, L"CiceroUIWndFrame") &&
        EqualsWindowTitle(hwnd, kFloatingLangBarTitle)) {
        return true;
    }
    if (m_explorerPid != 0 && EqualsClassName(hwnd, L"Button")) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == m_explorerPid) {
            return true;
        }
    }
    if (EqualsClassName(hwnd, L"SysListView32")) {
        HWND parent = GetParent(hwnd);
        if (parent && EqualsClassName(parent, L"SHELLDLL_DefView")) {
            return true;
        }
    }
    return false;
}

void DesktopController::installWinEventGuard() {
    if (m_winEventHook) {
        return;
    }
    s_activeInstance = this;
    m_winEventHook = SetWinEventHook(
        EVENT_OBJECT_SHOW,
        EVENT_OBJECT_SHOW,
        nullptr,
        &DesktopController::winEventProc,
        0,
        0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

void DesktopController::uninstallWinEventGuard() {
    if (m_winEventHook) {
        UnhookWinEvent(m_winEventHook);
        m_winEventHook = nullptr;
    }
    if (s_activeInstance == this) {
        s_activeInstance = nullptr;
    }
}

void CALLBACK DesktopController::winEventProc(
    HWINEVENTHOOK,
    DWORD event,
    HWND hwnd,
    LONG idObject,
    LONG idChild,
    DWORD,
    DWORD) {
    if (event != EVENT_OBJECT_SHOW || idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !hwnd) {
        return;
    }
    DesktopController* self = s_activeInstance;
    if (!self || !self->m_fullHideActive || !self->m_notifyWindow) {
        return;
    }
    if (!self->isGuardedShellWindow(hwnd)) {
        return;
    }
    if (!self->m_reassertPending) {
        self->m_reassertPending = true;
        PostMessageW(self->m_notifyWindow, WM_APP_REASSERT_FULL_HIDE, 0, 0);
    }
}

}  // namespace hiddeer
