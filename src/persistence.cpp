#include "persistence.h"

#include "app_state.h"

#include <algorithm>
#include <vector>

namespace hiddeer {

namespace {

bool ReadDwordValue(const wchar_t* valueName, DWORD* outValue) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    const LSTATUS status = RegGetValueW(
        HKEY_CURRENT_USER,
        kAppRegistryPath,
        valueName,
        RRF_RT_REG_DWORD,
        nullptr,
        &value,
        &size);
    if (status != ERROR_SUCCESS) {
        return false;
    }
    if (outValue) {
        *outValue = value;
    }
    return true;
}

void WriteDwordValue(const wchar_t* valueName, DWORD value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppRegistryPath, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    RegSetValueExW(key, valueName, 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
}

}  // namespace

std::wstring GetCurrentExecutablePath() {
    std::vector<wchar_t> buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buffer.data(),
                                             static_cast<DWORD>(buffer.size()));
        if (len == 0) {
            return {};
        }
        if (len < buffer.size() - 1) {
            return std::wstring(buffer.data(), len);
        }
        if (buffer.size() >= 32768) {
            return {};
        }
        buffer.resize(buffer.size() * 2, L'\0');
    }
}

UserSettings LoadSettings() {
    UserSettings settings{};
    DWORD raw = 0;
    if (ReadDwordValue(kRegIconsHidden, &raw)) {
        settings.iconsHidden = (raw != 0);
    }
    if (ReadDwordValue(kRegLongPressMs, &raw)) {
        settings.longPressMs = std::clamp<UINT>(raw, kMinLongPressMs, kMaxLongPressMs);
    } else {
        settings.longPressMs = kDefaultLongPressMs;
    }
    if (ReadDwordValue(kRegAutoStart, &raw)) {
        settings.autoStartEnabled = (raw != 0);
    }
    return settings;
}

void SaveIconsHidden(bool hidden) {
    WriteDwordValue(kRegIconsHidden, hidden ? 1U : 0U);
}

void SaveLongPressMs(UINT milliseconds) {
    const UINT clamped = std::clamp<UINT>(milliseconds, kMinLongPressMs, kMaxLongPressMs);
    WriteDwordValue(kRegLongPressMs, clamped);
}

void SaveAutoStartPreference(bool enabled) {
    WriteDwordValue(kRegAutoStart, enabled ? 1U : 0U);
}

bool IsAutoStartRegistered() {
    DWORD type = 0;
    DWORD size = 0;
    const LSTATUS status = RegGetValueW(
        HKEY_CURRENT_USER,
        kRunRegistryPath,
        kAppName,
        RRF_RT_REG_SZ,
        &type,
        nullptr,
        &size);
    return status == ERROR_SUCCESS && size > sizeof(wchar_t);
}

bool SetAutoStartRegistered(bool enabled) {
    if (!enabled) {
        HKEY key = nullptr;
        const LSTATUS openStatus = RegOpenKeyExW(
            HKEY_CURRENT_USER, kRunRegistryPath, 0, KEY_SET_VALUE, &key);
        if (openStatus != ERROR_SUCCESS) {
            return true;
        }
        const LSTATUS delStatus = RegDeleteValueW(key, kAppName);
        RegCloseKey(key);
        return delStatus == ERROR_SUCCESS || delStatus == ERROR_FILE_NOT_FOUND;
    }

    const std::wstring exePath = GetCurrentExecutablePath();
    if (exePath.empty()) {
        return false;
    }
    const std::wstring commandLine = L"\"" + exePath + L"\" --run";

    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunRegistryPath, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD byteSize = static_cast<DWORD>((commandLine.size() + 1) * sizeof(wchar_t));
    const LSTATUS status = RegSetValueExW(
        key,
        kAppName,
        0,
        REG_SZ,
        reinterpret_cast<const BYTE*>(commandLine.c_str()),
        byteSize);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

void RemoveAllStartupAndSettings() {
    SetAutoStartRegistered(false);
    RegDeleteTreeW(HKEY_CURRENT_USER, kAppRegistryPath);
}

}  // namespace hiddeer
