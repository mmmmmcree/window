# window

[English](README.md) | [简体中文](README.zh-CN.md)

独立的 C++23 无第三方依赖跨平台窗口库（命名空间 `lcf::win`，CMake 目标 `LCFWindow::window`，模块 `lcf.window`）。

## 核心特性

* **无第三方依赖**：直接调用操作系统原生接口，后端按平台拆分为 `src/platform/{win32,linux,macos}/`——Win32（`user32`/`gdi32` + Raw Input）、Linux（零编译期 `-dev` 依赖，运行时 `dlopen` 自动调度 Wayland 与 XCB）、macOS（Objective-C++ Cocoa + `CAMetalLayer`），不耦合 SDL、GLFW 或任何图形上下文。
* **图形 API 无关的原生句柄**：通过编译期隔离的 `platform::WindowHandle`（Win32 `HWND`/`HINSTANCE`、macOS `CAMetalLayer`/`NSWindow`/`NSView`、Linux `Xcb`/`Wayland`）导出原生窗口句柄，可直接用于 Vulkan、Direct3D 12、Metal、WebGPU，`include/window/` 绝不泄漏任何 OS 头文件。
* **零内置线程（外部协同驱动）**：库内不创建任何 `std::thread`。Owner 线程调用 `dispatchOsEvents()` 分发原生消息，空闲时在 `wait()` 或 `waitUntil(deadline)` 中以 OS 原生原语 0% CPU 休眠；任意线程均可调用 `wake()`（满足 `wakeable_c<Display>`）、从有界环形缓冲区消费事件或无锁读取完整一致的 `WindowStateSnapshot`。
* **固定 `std::pmr::memory_resource`（稳态零堆分配）**：`lcf::win::storage_requirements_of<lcf::win::Display>(options)` 精确计算 `Display`、窗口槽位池与事件环形队列所需的字节数与对齐。
* **v1 窗口与输入能力**：
  * 多窗口管理、全链路 UTF-8 标题、可恢复位置的无边框全屏、Per-Monitor V2 High-DPI、`WM_DPICHANGED` 正确处理、无闪烁缩放与模态 Live-Resize 观察者。
  * 物理扫描码键盘事件（严格区分左右修饰键、过滤 AltGr 伪 Ctrl）、鼠标按键与捕获、高精度纵横滚轮、高频鼠标移动与缩放事件自动合并，以及 `CursorMode`（`eNormal` / `eHidden` / `eConfined` / 基于 Win32 Raw Input `WM_INPUT` 的 `eLocked` 相对锁定模式）。
* **双模式与动静构建**：同时支持传统头文件与 C++23 Named Module（`-DLCF_WINDOW_USE_MODULES=ON`），支持 `BUILD_SHARED_LIBS=ON/OFF`。

## 构建与验证

```powershell
cmake --preset clang
cmake --build --preset clang-debug
ctest --preset clang-debug
```

示例程序（`examples/`）与本地实验沙盒（`sandbox/`）：

```powershell
# 多线程交互式窗口与输入示例（支持 --smoke）
cmake --build --preset clang-debug --target window_example_interactive
.\build\clang\examples\interactive\Debug\window_example_interactive.exe

# 最小基础示例（支持 --smoke）与本地沙盒
cmake --build --preset clang-debug --target window_example_basic window_sandbox
.\build\clang\examples\basic\Debug\window_example_basic.exe --smoke
.\build\clang\sandbox\Debug\window_sandbox.exe
```

## 快速示例

```cpp
#include <window/Display.h>
#include <window/utils/storage.h>

#include <array>
#include <chrono>
#include <memory_resource>
#include <variant>
#include <vector>

int main()
{
    lcf::win::DisplayOptions options;
    options.setMaxWindows(4).setEventQueueCapacity(512);

    const auto req = lcf::win::storage_requirements_of<lcf::win::Display>(options);
    std::vector<std::byte> storage(req.getSizeBytes() + req.getAlignment());
    std::pmr::monotonic_buffer_resource pool {
        storage.data(), storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(pool);

    auto display_exp = lcf::win::make_display(options);
    if (not display_exp) { return 1; }
    auto display = std::move(*display_exp);

    auto window_exp = display.createWindow(
        lcf::win::WindowOptions {}.setTitle("lcf::win 示例").setSizeRatio(0.5f, 0.5f));
    if (not window_exp) { return 1; }
    auto window = std::move(*window_exp);

    // 导出原生 WSI 句柄给 Vulkan / D3D12 / Metal / WebGPU
    auto native_handle = window.getNativeHandle();

    bool running = true;
    std::array<lcf::win::Event, 64> batch {};
    while (running) {
        (void)display.dispatchOsEvents();
        for (const auto & ev : display.drainEvents(batch)) {
            if (std::holds_alternative<lcf::win::CloseRequestedEvent>(ev.getPayload())) { running = false; }
        }
        if (running and display.canWait()) {
            (void)display.waitUntil(lcf::win::Display::clock_t::now() + std::chrono::milliseconds(16));
        }
    }
}
```
