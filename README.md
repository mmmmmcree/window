# window

[English](README.md) | [简体中文](README.zh-CN.md)

Standalone C++23 dependency-free cross-platform windowing library (namespace `lcf::win`, CMake target `LCFWindow::window`, named module `lcf.window`).

## Design Highlights

* **Zero third-party dependencies**: Built directly on OS native APIs under `src/platform/{win32,linux,macos}/` — Win32 (`user32`/`gdi32` + Raw Input), Linux (runtime `dlopen` Wayland + XCB with zero compile-time `-dev` headers), and macOS (Objective-C++ Cocoa + `CAMetalLayer`). No SDL, GLFW, or graphics context coupling.
* **Graphics-API agnostic native handles**: Exposes compile-time isolated `platform::WindowHandle` (Win32 `HWND`/`HINSTANCE`, macOS `CAMetalLayer`/`NSWindow`/`NSView`, Linux `Xcb`/`Wayland`) for Vulkan, Direct3D 12, Metal, and WebGPU without leaking OS headers into `include/window/`.
* **Zero internal threads (cooperative external driving)**: `Display` never spawns threads. The owner thread calls `dispatchOsEvents()` and sleeps with 0% CPU in `wait()` or `waitUntil(deadline)`. Any thread can call `wake()` (`wakeable_c<Display>`), pop/drain events from the bounded ring buffer, or read torn-free `WindowStateSnapshot`s.
* **Fixed `std::pmr::memory_resource` (zero steady-state heap allocations)**: `lcf::win::storage_requirements_of<lcf::win::Display>(options)` computes the exact byte/alignment budget for `Display`, its fixed window slot pool, and its event ring buffer.
* **Battle-tested v1 input & window features**:
  * Multi-window lifecycle, UTF-8 titles, borderless fullscreen with placement restoration, Per-Monitor V2 High-DPI awareness, `WM_DPICHANGED` handling, and flicker-free live resize.
  * Physical scancode keyboard events (left/right modifier separation, AltGr fake-Ctrl filtering), mouse buttons/capture, fractional wheel/horizontal scroll, consecutive mouse-move/resize coalescing, and `CursorMode` (`eNormal`, `eHidden`, `eConfined`, `eLocked` via Win32 Raw Input `WM_INPUT`).
* **Dual Header + C++23 Module & Static/Shared builds**: Supports `BUILD_SHARED_LIBS=ON/OFF` and `-DLCF_WINDOW_USE_MODULES=ON`.

## Build & Verify

```powershell
cmake --preset clang
cmake --build --preset clang-debug
ctest --preset clang-debug
```

Examples (`examples/`) and local scratchpad (`sandbox/`):

```powershell
# Interactive multi-threaded window & input demo (supports --smoke)
cmake --build --preset clang-debug --target window_example_interactive
.\build\clang\examples\interactive\Debug\window_example_interactive.exe

# Minimal basic example (supports --smoke) and sandbox scratchpad
cmake --build --preset clang-debug --target window_example_basic window_sandbox
.\build\clang\examples\basic\Debug\window_example_basic.exe --smoke
.\build\clang\sandbox\Debug\window_sandbox.exe
```

## Quick Example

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
        lcf::win::WindowOptions {}.setTitle("lcf::win demo").setSizeRatio(0.5f, 0.5f));
    if (not window_exp) { return 1; }
    auto window = std::move(*window_exp);

    // Export native handle for Vulkan / D3D12 / Metal / WebGPU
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
