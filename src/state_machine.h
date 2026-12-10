#pragma once

#include <cstdint>

namespace hiddeer {

enum class HideMode : std::uint8_t {
    Normal = 0,
    IconsHidden = 1,
    FullDesktopHidden = 2,
};

struct StateTransition {
    bool applyIcons = false;
    bool targetIconsHidden = false;
    bool enterFullHide = false;
    bool exitFullHide = false;
    bool persistIcons = false;
    bool persistedIconsHidden = false;
};

// Pure state machine governing desktop icon hiding and full desktop/taskbar hiding.
class HideStateMachine {
public:
    explicit HideStateMachine(bool initialIconsHidden = false) noexcept
        : m_mode(initialIconsHidden ? HideMode::IconsHidden : HideMode::Normal),
          m_iconsHiddenBeforeFullHide(initialIconsHidden) {}

    HideMode mode() const noexcept { return m_mode; }
    bool isFullDesktopHidden() const noexcept { return m_mode == HideMode::FullDesktopHidden; }
    bool isIconsHidden() const noexcept { return m_mode != HideMode::Normal; }
    bool iconsHiddenBeforeFullHide() const noexcept { return m_iconsHiddenBeforeFullHide; }

    // Synchronizes non-full-hide state with actual desktop ListView visibility
    // (handles external toggles such as Windows right-click -> Show desktop icons).
    void syncLiveIconsHidden(bool actualIconsHidden) noexcept {
        if (m_mode == HideMode::FullDesktopHidden) {
            return;
        }
        m_mode = actualIconsHidden ? HideMode::IconsHidden : HideMode::Normal;
    }

    // Short press on X2:
    // - In Normal / IconsHidden: toggles desktop icons and persists preference.
    // - In FullDesktopHidden: exits full hide and restores pre-full-hide icon state.
    StateTransition onShortPress(bool actualIconsHidden) noexcept {
        StateTransition out{};
        if (m_mode == HideMode::FullDesktopHidden) {
            return exitFullHideInternal();
        }

        syncLiveIconsHidden(actualIconsHidden);
        const bool nextHidden = !actualIconsHidden;
        m_mode = nextHidden ? HideMode::IconsHidden : HideMode::Normal;
        out.applyIcons = true;
        out.targetIconsHidden = nextHidden;
        out.persistIcons = true;
        out.persistedIconsHidden = nextHidden;
        return out;
    }

    // Long press on X2:
    // - In Normal / IconsHidden: enters FullDesktopHidden (hides icons + taskbar + IME + clock).
    // - In FullDesktopHidden: exits FullDesktopHidden and restores pre-full-hide icon state.
    StateTransition onLongPress(bool actualIconsHidden) noexcept {
        if (m_mode == HideMode::FullDesktopHidden) {
            return exitFullHideInternal();
        }

        syncLiveIconsHidden(actualIconsHidden);
        m_iconsHiddenBeforeFullHide = actualIconsHidden;
        m_mode = HideMode::FullDesktopHidden;

        StateTransition out{};
        out.enterFullHide = true;
        out.applyIcons = true;
        out.targetIconsHidden = true;
        return out;
    }

    // Explicit restore all (emergency hotkey, tray menu "Restore All", --restore, --uninstall).
    StateTransition onRestoreAll() noexcept {
        StateTransition out{};
        if (m_mode == HideMode::FullDesktopHidden) {
            out.exitFullHide = true;
        }
        m_mode = HideMode::Normal;
        m_iconsHiddenBeforeFullHide = false;
        out.applyIcons = true;
        out.targetIconsHidden = false;
        out.persistIcons = true;
        out.persistedIconsHidden = false;
        return out;
    }

    // Clean shutdown: restores taskbar if hidden, and restores desktop icons to the
    // user's persistent pre-full-hide preference without leaving the taskbar invisible.
    StateTransition onAppExit() noexcept {
        if (m_mode == HideMode::FullDesktopHidden) {
            return exitFullHideInternal();
        }
        return {};
    }

private:
    StateTransition exitFullHideInternal() noexcept {
        const bool restoreIconsHidden = m_iconsHiddenBeforeFullHide;
        m_mode = restoreIconsHidden ? HideMode::IconsHidden : HideMode::Normal;

        StateTransition out{};
        out.exitFullHide = true;
        out.applyIcons = true;
        out.targetIconsHidden = restoreIconsHidden;
        return out;
    }

    HideMode m_mode = HideMode::Normal;
    bool m_iconsHiddenBeforeFullHide = false;
};

}  // namespace hiddeer
