#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace hiddeer {

struct UserSettings {
    bool iconsHidden = false;
    UINT longPressMs = 500;
    std::optional<bool> autoStartEnabled;
};

UserSettings LoadSettings();
void SaveIconsHidden(bool hidden);
void SaveLongPressMs(UINT milliseconds);
void SaveAutoStartPreference(bool enabled);

bool IsAutoStartRegistered();
bool SetAutoStartRegistered(bool enabled);

void RemoveAllStartupAndSettings();

std::wstring GetCurrentExecutablePath();

}  // namespace hiddeer
