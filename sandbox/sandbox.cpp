#include <window/Display.h>

#include <format>
#include <iostream>
#include <utility>

namespace win = lcf::win;

int main()
{
    auto display_exp = win::make_display();
    if (not display_exp) {
        std::cerr << std::format("make_display failed: {}\n", display_exp.error().message());
        return 1;
    }
    auto display = std::move(*display_exp);

    auto window_exp = display.createWindow(
        win::WindowOptions {}
            .setTitle("lcf::win sandbox")
            .setLogicalSize({640u, 360u})
            .addFlags(win::WindowFlags::eHidden));
    if (not window_exp) {
        std::cerr << std::format("Display::createWindow failed: {}\n", window_exp.error().message());
        return 1;
    }
    auto window = std::move(*window_exp);

    const auto snap = window.getStateSnapshot();
    const auto [pw, ph] = snap.getPixelSize();
    const auto [lw, lh] = snap.getLogicalSize();
    const auto [x, y] = snap.getPosition();
    std::cout << std::format(
        "Sandbox window id={} pixel={}x{} logical={}x{} pos=({}, {}) scale={} epoch={}\n",
        std::to_underlying(window.getId()), pw, ph, lw, lh, x, y,
        snap.getContentScale().getX(), snap.getResizeEpoch());

    const auto dispatched = display.dispatchOsEvents();
    if (not dispatched) {
        std::cerr << std::format("dispatchOsEvents failed: {}\n", dispatched.error().message());
        return 1;
    }
    std::cout << std::format("Dispatched {} OS events (pending={}).\n",
        *dispatched, display.getPendingEventCount());
    return 0;
}
