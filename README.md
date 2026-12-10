# Hiddeer — 桌面图标 & 纯净桌面快速隐藏工具

一个原生 Win32 C++17 编写、单文件零依赖（静态链接 CRT，约 142 KB）、空闲 0% CPU 的 Windows 10/11 轻量工具。完全兼容 **Wallpaper Engine** 动态壁纸与 **TranslucentTB** 透明任务栏。

## 功能亮点

- **短按鼠标前进侧键 `X2`（瞬时响应）**：
  - 通过缓存桌面 `FolderView` 句柄并直接调用 `ShowWindowAsync`，单帧瞬时切换显示 / 隐藏桌面图标，无资源管理器重载延迟；同时自动兼容 Wallpaper Engine 的 `WorkerW` 结构并记住显示偏好。
  - 自动拦截 `X2` 侧键，避免浏览器或资源管理器误触发“前进”。
- **长按鼠标前进侧键 `X2`**（默认 `0.5 秒`，托盘菜单支持 `0.35s / 0.50s / 0.65s`）：
  - **真·纯净桌面隐藏**：同时隐藏桌面图标、主任务栏（含开始按钮、搜索、应用栏、托盘图标、**输入法指示器**、**时间/日期**、通知中心）、多显示器副屏任务栏，以及独立悬浮语言栏。
  - **不使用黑屏遮罩**：完整保留底层壁纸（Wallpaper Engine 动态壁纸全屏无遮挡呈现）。
  - **防弹出守护**：完全隐藏期间通过 `SetWinEventHook(EVENT_OBJECT_SHOW)` 防止系统通知或焦点切换把任务栏弹回。
- **恢复与防失联保护**：
  - 在完全隐藏状态下，**再次短按或长按 `X2`** 即可瞬间恢复任务栏及之前的桌面图标状态。
  - 应急全局恢复快捷键：**`Ctrl + Alt + Shift + D`**（鼠标断电/断连时也可一键恢复全部显示）。
  - 退出、注销或关机时自动恢复任务栏，绝不会留下隐藏的任务栏。
  - 提供高 DPI 系统托盘图标（默认收纳于右下角 `^` 折叠区内，右键可切换状态、调整长按时长、开关开机自启或退出）。

> 注：由于 Windows UIPI 安全机制，当前台焦点位于管理员权限（UAC 提权）窗口时，非提权鼠标钩子不会拦截侧键；切回桌面或普通窗口即可正常响应。

## 快速使用

1. 前往 [Releases](../../releases) 下载最新的 `Hiddeer.exe`（单文件绿色版，无需安装，无需 .NET / VC++ 运行库）。
2. 双击运行即可。首次运行会自动写入当前用户登录自启动（`HKCU\Software\Microsoft\Windows\CurrentVersion\Run`），无需管理员权限。
3. 右键点击系统托盘图标可随时调整长按触发时长、开关开机自启或退出。

## 命令行维护

```powershell
# 立即恢复桌面图标与任务栏
.\Hiddeer.exe --restore

# 切换桌面图标显示/隐藏
.\Hiddeer.exe --toggle-icons

# 切换完全隐藏模式（桌面图标 + 任务栏/输入法/时间）
.\Hiddeer.exe --toggle-full

# 恢复任务栏并停止后台程序（保留自启配置）
.\Hiddeer.exe --exit

# 恢复全部显示、停止程序并彻底移除自启动项与配置
.\Hiddeer.exe --uninstall

# 无托盘图标模式启动
.\Hiddeer.exe --no-tray
```

## 从源码构建

环境要求：Windows 10/11 x64 + Visual Studio 2022 C++ Build Tools（含 CMake 与 Windows SDK）。

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

编译产物输出至 `build\Hiddeer.exe` 与 `dist\Hiddeer.exe`，并自动运行 `tests\state_machine_test.cpp` 状态机单元测试。

## License

[MIT](LICENSE)
