#include "state_machine.h"

#include <cstdlib>
#include <iostream>

namespace {

int g_failures = 0;

void Expect(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL [line " << line << "]: " << expr << '\n';
        ++g_failures;
    }
}

#define EXPECT_TRUE(x) Expect((x), #x, __LINE__)
#define EXPECT_EQ(a, b) Expect(((a) == (b)), #a " == " #b, __LINE__)

void TestShortPressToggle() {
    hiddeer::HideStateMachine sm(false);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::Normal);

    auto t1 = sm.onShortPress(/*actualIconsHidden=*/false);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::IconsHidden);
    EXPECT_TRUE(t1.applyIcons && t1.targetIconsHidden);
    EXPECT_TRUE(t1.persistIcons && t1.persistedIconsHidden);
    EXPECT_TRUE(!t1.enterFullHide && !t1.exitFullHide);

    auto t2 = sm.onShortPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::Normal);
    EXPECT_TRUE(t2.applyIcons && !t2.targetIconsHidden);
    EXPECT_TRUE(t2.persistIcons && !t2.persistedIconsHidden);
    EXPECT_TRUE(!t2.enterFullHide && !t2.exitFullHide);
}

void TestLongPressFromNormalRestoresNormal() {
    hiddeer::HideStateMachine sm(false);

    auto enter = sm.onLongPress(/*actualIconsHidden=*/false);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::FullDesktopHidden);
    EXPECT_TRUE(enter.enterFullHide);
    EXPECT_TRUE(enter.applyIcons && enter.targetIconsHidden);
    EXPECT_TRUE(!enter.persistIcons);

    auto exitLong = sm.onLongPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::Normal);
    EXPECT_TRUE(exitLong.exitFullHide);
    EXPECT_TRUE(exitLong.applyIcons && !exitLong.targetIconsHidden);
    EXPECT_TRUE(!exitLong.persistIcons);
}

void TestLongPressFromIconsHiddenPreservesIconsHidden() {
    hiddeer::HideStateMachine sm(true);

    auto enter = sm.onLongPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::FullDesktopHidden);
    EXPECT_TRUE(enter.enterFullHide);
    EXPECT_TRUE(enter.applyIcons && enter.targetIconsHidden);

    auto exitLong = sm.onLongPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::IconsHidden);
    EXPECT_TRUE(exitLong.exitFullHide);
    EXPECT_TRUE(exitLong.applyIcons && exitLong.targetIconsHidden);
}

void TestShortPressExitsFullDesktopHidden() {
    hiddeer::HideStateMachine sm(false);
    sm.onLongPress(/*actualIconsHidden=*/false);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::FullDesktopHidden);

    auto exitShort = sm.onShortPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::Normal);
    EXPECT_TRUE(exitShort.exitFullHide);
    EXPECT_TRUE(exitShort.applyIcons && !exitShort.targetIconsHidden);

    // Also verify from IconsHidden -> FullDesktopHidden -> short press -> IconsHidden
    sm.onShortPress(/*actualIconsHidden=*/false);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::IconsHidden);
    sm.onLongPress(/*actualIconsHidden=*/true);
    auto exitShort2 = sm.onShortPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::IconsHidden);
    EXPECT_TRUE(exitShort2.exitFullHide);
    EXPECT_TRUE(exitShort2.applyIcons && exitShort2.targetIconsHidden);
}

void TestExternalExplorerToggleSync() {
    // App thinks icons are hidden, but user manually showed them in Windows right-click menu.
    hiddeer::HideStateMachine sm(true);
    auto t = sm.onShortPress(/*actualIconsHidden=*/false);
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::IconsHidden);
    EXPECT_TRUE(t.applyIcons && t.targetIconsHidden);

    // App thinks icons are visible, user manually hid them, then long-presses X2.
    hiddeer::HideStateMachine sm2(false);
    sm2.onLongPress(/*actualIconsHidden=*/true);
    auto exitT = sm2.onLongPress(/*actualIconsHidden=*/true);
    EXPECT_EQ(sm2.mode(), hiddeer::HideMode::IconsHidden);
    EXPECT_TRUE(exitT.targetIconsHidden);
}

void TestRestoreAllAndAppExit() {
    hiddeer::HideStateMachine sm(true);
    sm.onLongPress(/*actualIconsHidden=*/true);

    auto r = sm.onRestoreAll();
    EXPECT_EQ(sm.mode(), hiddeer::HideMode::Normal);
    EXPECT_TRUE(r.exitFullHide);
    EXPECT_TRUE(r.applyIcons && !r.targetIconsHidden);
    EXPECT_TRUE(r.persistIcons && !r.persistedIconsHidden);

    // App exit while in full-hide restores taskbar & pre-full-hide icon state.
    hiddeer::HideStateMachine sm2(false);
    sm2.onLongPress(/*actualIconsHidden=*/false);
    auto e1 = sm2.onAppExit();
    EXPECT_EQ(sm2.mode(), hiddeer::HideMode::Normal);
    EXPECT_TRUE(e1.exitFullHide && e1.applyIcons && !e1.targetIconsHidden);

    // App exit while only icons hidden does not touch taskbar or unhide icons.
    hiddeer::HideStateMachine sm3(true);
    auto e2 = sm3.onAppExit();
    EXPECT_TRUE(!e2.exitFullHide && !e2.applyIcons);
}

}  // namespace

int main() {
    TestShortPressToggle();
    TestLongPressFromNormalRestoresNormal();
    TestLongPressFromIconsHiddenPreservesIconsHidden();
    TestShortPressExitsFullDesktopHidden();
    TestExternalExplorerToggleSync();
    TestRestoreAllAndAppExit();

    if (g_failures == 0) {
        std::cout << "All HideStateMachine tests passed!\n";
        return EXIT_SUCCESS;
    }
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return EXIT_FAILURE;
}
