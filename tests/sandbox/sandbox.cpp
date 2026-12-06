#include "library_under_test.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <format>
#include <iostream>
#include <memory_resource>
#include <ranges>
#include <semaphore>
#include <span>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace lwin = lcf::win;
namespace stdr = std::ranges;

namespace {

class ConsumerWakeSignal
{
public:
    void wake() noexcept { if (not m_pending.exchange(true, std::memory_order_acq_rel)) { m_sem.release(); } }
    void wait() noexcept { m_sem.acquire(); m_pending.store(false, std::memory_order_release); }
private:
    std::atomic<bool> m_pending {false};
    std::binary_semaphore m_sem {0};
};

struct LiveResizeMonitor
{
    std::atomic<std::uint64_t> m_live_events {0};
    void onLiveResize(lwin::WindowId, const lwin::ResizeEvent &) noexcept { m_live_events.fetch_add(1, std::memory_order_relaxed); }
};

constexpr std::string_view cursor_mode_name(lwin::CursorMode mode) noexcept
{
    constexpr std::array<std::string_view, 4> k_names {"Normal", "Hidden", "Confined", "Locked(RawInput)"};
    const auto idx = static_cast<std::size_t>(std::to_underlying(mode));
    return idx < k_names.size() ? k_names[idx] : "Unknown";
}

} // namespace

int main(int argc, char ** argv)
{
    const std::span<char * const> args {argv + 1, static_cast<std::size_t>(argc > 1 ? argc - 1 : 0)};
    const bool smoke_mode = stdr::any_of(args, [](const char * arg) noexcept { return std::string_view {arg} == "--smoke"; });

    ConsumerWakeSignal consumer_wake {};
    LiveResizeMonitor resize_monitor {};
    lwin::DisplayOptions options;
    options.setMaxWindows(4).setEventQueueCapacity(512).setCoalesceMouseMoves(true).setWakeTarget(consumer_wake).setLiveResizeObserver(resize_monitor);

    const auto req = options.getStorageRequirements();
    std::vector<std::byte> backing_storage(req.m_size_in_bytes + req.m_alignment);
    std::pmr::monotonic_buffer_resource pool {backing_storage.data(), backing_storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(pool);

    auto display_exp = lwin::Display::create(std::move(options));
    if (not display_exp) { std::cerr << std::format("Display::create failed: {}\n", display_exp.error().message()); return 1; }
    auto display = std::move(*display_exp);

    auto win_info = lwin::WindowCreateInfo {"lcf::win sandbox - F11全屏 / L锁定 / H隐藏 / C限制 / N正常 / Esc退出"};
    win_info.setSizeRatio(0.5f, 0.5f);
    if (smoke_mode) { win_info.addFlags(lwin::WindowFlags::eHidden); }
    auto window_exp = display.createWindow(win_info);
    if (not window_exp) { std::cerr << std::format("Display::createWindow failed: {}\n", window_exp.error().message()); return 1; }
    auto window = std::move(*window_exp);

    const auto snap = window.getStateSnapshot();
    std::cout << std::format("Created window id={} pixel={}x{} logical={}x{} scale={}\n",
        window.getId().m_value, snap.m_pixel_size.m_width, snap.m_pixel_size.m_height,
        snap.m_logical_size.m_width, snap.m_logical_size.m_height, snap.m_scale.m_x);
    if (smoke_mode) { (void)display.pumpEvents(); std::cout << "Smoke test succeeded.\n"; return 0; }

    std::atomic<bool> running {true};
    std::atomic<bool> toggle_fullscreen_req {false};
    std::atomic<int> requested_cursor_mode {-1};

    const auto process_event = [&](const lwin::Event & ev) {
        ev.visit([&](const auto & payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, lwin::CloseRequestedEvent>) {
                std::cout << "[CloseRequested]\n";
                running.store(false, std::memory_order_release);
                display.wake();
            } else if constexpr (std::is_same_v<T, lwin::ResizeEvent>) {
                std::cout << std::format("[Resize] pixel={}x{} epoch={}\n", payload.m_pixel_size.m_width, payload.m_pixel_size.m_height, payload.m_epoch);
            } else if constexpr (std::is_same_v<T, lwin::DpiChangedEvent>) {
                std::cout << std::format("[DpiChanged] scale={}\n", payload.m_scale.m_x);
            } else if constexpr (std::is_same_v<T, lwin::FocusEvent>) {
                std::cout << std::format("[Focus] focused={}\n", payload.m_focused);
            } else if constexpr (std::is_same_v<T, lwin::KeyEvent>) {
                if (not payload.m_pressed or payload.m_repeat) { return; }
                std::cout << std::format("[KeyDown] key={} scancode={:#x}\n", std::to_underlying(payload.m_key), payload.m_native_scancode);
                switch (payload.m_key) {
                    case lwin::KeyCode::eEscape: { running.store(false, std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eF11: { toggle_fullscreen_req.store(true, std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eL: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eLocked), std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eH: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eHidden), std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eC: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eConfined), std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eN: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eNormal), std::memory_order_release); display.wake(); } break;
                    default: break;
                }
            } else if constexpr (std::is_same_v<T, lwin::MouseMoveEvent>) {
                if (payload.m_is_relative) { std::cout << std::format("[RawMouse] dx={} dy={}\n", payload.m_delta_x, payload.m_delta_y); }
            } else if constexpr (std::is_same_v<T, lwin::MouseButtonEvent>) {
                std::cout << std::format("[MouseButton] btn={} {} ({}, {})\n", std::to_underlying(payload.m_button), payload.m_pressed ? "DOWN" : "UP", payload.m_x, payload.m_y);
            } else if constexpr (std::is_same_v<T, lwin::MouseScrollEvent>) {
                std::cout << std::format("[Scroll] dx={} dy={}\n", payload.m_delta_x, payload.m_delta_y);
            } else if constexpr (std::is_same_v<T, lwin::CursorModeChangedEvent>) {
                std::cout << std::format("[CursorMode] {}\n", cursor_mode_name(payload.m_mode));
            }
        });
    };

    std::thread consumer_thread([&] {
        std::array<lwin::Event, 128> batch {};
        while (running.load(std::memory_order_acquire)) {
            const auto events = display.drainEvents(batch);
            if (events.empty()) { consumer_wake.wait(); continue; }
            stdr::for_each(events, process_event);
        }
    });

    while (running.load(std::memory_order_acquire)) {
        (void)display.pumpEvents();
        if (toggle_fullscreen_req.exchange(false, std::memory_order_acq_rel)) {
            (void)window.setWindowMode(window.isFullscreen() ? lwin::WindowMode::eWindowed : lwin::WindowMode::eBorderlessFullscreen);
        }
        if (const int next_cursor = requested_cursor_mode.exchange(-1, std::memory_order_acq_rel); next_cursor >= 0) {
            (void)window.setCursorMode(static_cast<lwin::CursorMode>(next_cursor));
        }
        if (running.load(std::memory_order_acquire) and display.canWait()) { (void)display.waitUntil(); }
    }

    consumer_wake.wake();
    consumer_thread.join();
    std::cout << std::format("Live resize callbacks observed: {}\n", resize_monitor.m_live_events.load());
    return 0;
}
