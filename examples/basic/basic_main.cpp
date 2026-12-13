#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <iostream>
#include <memory_resource>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <window/Display.h>
#include <window/utils/storage.h>

namespace win = lcf::win;
namespace stdr = std::ranges;

int main(int argc, char ** argv)
{
    const std::span<char * const> args {argv + 1, static_cast<std::size_t>(argc > 1 ? argc - 1 : 0)};
    const bool smoke_mode = stdr::any_of(args, [](const char * arg) noexcept { return std::string_view {arg} == "--smoke"; });

    win::DisplayOptions options;
    options.setMaxWindows(2).setEventQueueCapacity(256);

    const auto req = win::storage_requirements_of<win::Display>(options);
    std::vector<std::byte> storage(req.getSizeBytes() + req.getAlignment());
    std::pmr::monotonic_buffer_resource pool {
        storage.data(), storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(pool);

    auto display_exp = win::make_display(options);
    if (not display_exp) {
        std::cerr << std::format("make_display failed: {}\n", display_exp.error().message());
        return 1;
    }
    auto display = std::move(*display_exp);

    win::WindowOptions win_options;
    win_options.setTitle("lcf::win basic example - Esc or Close to quit")
        .setSizeRatio(0.5f, 0.5f);
    if (smoke_mode) {
        win_options.addFlags(win::WindowFlags::eHidden);
    }

    auto window_exp = display.createWindow(win_options);
    if (not window_exp) {
        std::cerr << std::format("Display::createWindow failed: {}\n", window_exp.error().message());
        return 1;
    }
    auto window = std::move(*window_exp);

    const auto snap = window.getStateSnapshot();
    const auto [pw, ph] = snap.getPixelSize();
    const auto [lw, lh] = snap.getLogicalSize();
    std::cout << std::format(
        "Created window id={} pixel={}x{} logical={}x{} scale={} native_valid={}\n",
        std::to_underlying(window.getId()), pw, ph, lw, lh, snap.getScale().getX(),
        window.getNativeHandle().isValid());

    if (smoke_mode) {
        (void)display.dispatchOsEvents();
        std::cout << "Basic example smoke test succeeded.\n";
        return 0;
    }

    bool running = true;
    std::array<win::Event, 64> batch {};
    while (running) {
        (void)display.dispatchOsEvents();
        for (const auto & ev : display.drainEvents(batch)) {
            if (std::holds_alternative<win::CloseRequestedEvent>(ev.getPayload())) {
                running = false;
            } else if (const auto * key = std::get_if<win::KeyPressedEvent>(&ev.getPayload());
                       key and key->getKey() == win::KeyCode::eEscape) {
                running = false;
            }
        }
        if (running and display.canWait()) {
            (void)display.waitUntil(win::Display::clock_t::now() + std::chrono::milliseconds(16));
        }
    }
    return 0;
}
