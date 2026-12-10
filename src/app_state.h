#pragma once

#include <windows.h>

namespace hiddeer {

constexpr wchar_t kAppName[] = L"Hiddeer";
constexpr wchar_t kAppRegistryPath[] = L"Software\\Hiddeer";
constexpr wchar_t kRunRegistryPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

constexpr wchar_t kRegIconsHidden[] = L"IconsHidden";
constexpr wchar_t kRegAutoStart[] = L"AutoStartEnabled";
constexpr wchar_t kRegLongPressMs[] = L"LongPressMs";

constexpr wchar_t kMessageWindowClassName[] = L"Hiddeer.MessageWindow.v1";
constexpr wchar_t kMutexName[] = L"Local\\Hiddeer.Singleton.v1";
constexpr wchar_t kExitEventName[] = L"Local\\Hiddeer.Exit.v1";

constexpr UINT kDefaultLongPressMs = 500;
constexpr UINT kMinLongPressMs = 200;
constexpr UINT kMaxLongPressMs = 2000;

constexpr UINT_PTR kTimerLongPress = 1;
constexpr UINT_PTR kTimerRetryApply = 2;
constexpr UINT_PTR kTimerConfirmFullHide = 3;

constexpr UINT kRetryIntervalMs = 250;
constexpr UINT kRetryMaxAttempts = 40;
constexpr UINT kConfirmFullHideDelayMs = 120;

constexpr int kEmergencyHotkeyId = 1001;

// Custom application messages delivered to the hidden message window.
constexpr UINT WM_APP_TRAY_ICON = WM_APP + 1;
constexpr UINT WM_APP_X2_DOWN = WM_APP + 2;
constexpr UINT WM_APP_X2_UP = WM_APP + 3;
constexpr UINT WM_APP_REASSERT_FULL_HIDE = WM_APP + 4;

// IPC messages sent by secondary CLI invocations.
constexpr UINT WM_APP_CMD_TOGGLE_ICONS = WM_APP + 20;
constexpr UINT WM_APP_CMD_TOGGLE_FULL = WM_APP + 21;
constexpr UINT WM_APP_CMD_RESTORE_ALL = WM_APP + 22;
constexpr UINT WM_APP_CMD_EXIT = WM_APP + 23;
constexpr UINT WM_APP_CMD_UNINSTALL = WM_APP + 24;

}  // namespace hiddeer
