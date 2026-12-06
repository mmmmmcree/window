#include "library_under_test.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <memory_resource>
#include <ranges>
#include <semaphore>
#include <span>
#include <string_view>
#include <thread>
#include <vector>

namespace lwin = lcf::win;
namespace stdr = std::ranges;

namespace {

// Minimal app-owned consumer wakeup signal satisfying lcf::win::wakeable_c.
class ConsumerWakeSignal
{
public:
    void wake() noexcept
    {
        if (not m_pending.exchange(true, std::memory_order_acq_rel)) {
            m_sem.release();
        }
    }

    void wait() noexcept
    {
        m_sem.acquire();
        m_pending.store(false, std::memory_order_release);
    }
private:
    std::atomic<bool> m_pending {false};
    std::binary_semaphore m_sem {0};
};

struct LiveResizeMonitor
{
    std::atomic<std::uint64_t> m_live_events {0};

    void onLiveResize(lwin::WindowId, const lwin::ResizeEvent &) noexcept
    {
        m_live_events.fetch_add(1, std::memory_order_relaxed);
    }
};

const char * cursor_mode_name(lwin::CursorMode mode) noexcept
{
    switch (mode) {
        case lwin::CursorMode::eNormal:   return "Normal";
        case lwin::CursorMode::eHidden:   return "Hidden";
        case lwin::CursorMode::eConfined: return "Confined";
        case lwin::CursorMode::eLocked:   return "Locked(RawInput)";
    }
    return "Unknown";
}

} // namespace

int main(int argc, char ** argv)
{
    const std::span<char * const> args {argv + 1, static_cast<std::size_t>(argc > 1 ? argc - 1 : 0)};
    const bool smoke_mode = stdr::any_of(args, [](const char * arg) noexcept {
        return std::string_view {arg} == "--smoke";
    });

    ConsumerWakeSignal consumer_wake {};
    LiveResizeMonitor resize_monitor {};

    lwin::DisplayOptions options;
    options.setMaxWindows(4)
        .setEventQueueCapacity(512)
        .setCoalesceMouseMoves(true)
        .setWakeTarget(consumer_wake)
        .setLiveResizeObserver(resize_monitor);

    const auto req = options.getStorageRequirements();
    std::vector<std::byte> backing_storage(req.m_size_in_bytes + req.m_alignment);
    std::pmr::monotonic_buffer_resource pool {
        backing_storage.data(), backing_storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(pool);

    auto display_exp = lwin::Display::create(std::move(options));
    if (not display_exp) {
        std::cerr << "Display::create failed: " << display_exp.error().message() << '\n';
        return 1;
    }
    auto display = std::move(*display_exp);

    auto win_info = lwin::WindowCreateInfo {"lcf::win sandbox - F11全屏 / L锁定 / H隐藏 / C限制 / N正常 / Esc退出"};
    win_info.setSizeRatio(0.5f, 0.5f);
    if (smoke_mode) { win_info.addFlags(lwin::WindowFlags::eHidden); }

    auto window_exp = display.createWindow(win_info);
    if (not window_exp) {
        std::cerr << "Display::createWindow failed: " << window_exp.error().message() << '\n';
        return 1;
    }
    auto window = std::move(*window_exp);

    const auto snap = window.getStateSnapshot();
    std::cout << "Created window id=" << window.getId().m_value
              << " pixel=" << snap.m_pixel_size.m_width << "x" << snap.m_pixel_size.m_height
              << " logical=" << snap.m_logical_size.m_width << "x" << snap.m_logical_size.m_height
              << " scale=" << snap.m_scale.m_x << '\n';

    if (smoke_mode) {
        (void)display.pumpEvents();
        std::cout << "Smoke test succeeded.\n";
        return 0;
    }

    std::atomic<bool> running {true};
    std::atomic<bool> toggle_fullscreen_req {false};
    std::atomic<int> requested_cursor_mode {-1};

    // Offload all event handling to a separate worker thread (just like lcf::async would).
    std::thread consumer_thread([&] {
        std::array<lwin::Event, 128> batch {};
        while (running.load(std::memory_order_acquire)) {
            const auto events = display.drainEvents(batch);
            if (events.empty()) {
                consumer_wake.wait();
                continue;
            }
            for (const auto & ev : events) {
                ev.visit([&](const auto & payload) {
                    using T = std::decay_t<decltype(payload)>;
                    if constexpr (std::is_same_v<T, lwin::CloseRequestedEvent>) {
                        std::cout << "[CloseRequested]\n";
                        running.store(false, std::memory_order_release);
                        display.wake();
                    } else if constexpr (std::is_same_v<T, lwin::ResizeEvent>) {
                        std::cout << "[Resize] pixel=" << payload.m_pixel_size.m_width << "x" << payload.m_pixel_size.m_height
                                  << " epoch=" << payload.m_epoch << '\n';
                    } else if constexpr (std::is_same_v<T, lwin::DpiChangedEvent>) {
                        std::cout << "[DpiChanged] scale=" << payload.m_scale.m_x << '\n';
                    } else if constexpr (std::is_same_v<T, lwin::FocusEvent>) {
                        std::cout << "[Focus] focused=" << (payload.m_focused ? "true" : "false") << '\n';
                    } else if constexpr (std::is_same_v<T, lwin::KeyEvent>) {
                        if (payload.m_pressed and not payload.m_repeat) {
                            std::cout << "[KeyDown] key=" << static_cast<int>(payload.m_key)
                                      << " scancode=0x" << std::hex << payload.m_native_scancode << std::dec << '\n';
                            if (payload.m_key == lwin::KeyCode::eEscape) {
                                running.store(false, std::memory_order_release);
                                display.wake();
                            } else if (payload.m_key == lwin::KeyCode::eF11) {
                                toggle_fullscreen_req.store(true, std::memory_order_release);
                                display.wake();
                            } else if (payload.m_key == lwin::KeyCode::eL) {
                                requested_cursor_mode.store(static_cast<int>(lwin::CursorMode::eLocked), std::memory_order_release);
                                display.wake();
                            } else if (payload.m_key == lwin::KeyCode::eH) {
                                requested_cursor_mode.store(static_cast<int>(lwin::CursorMode::eHidden), std::memory_order_release);
                                display.wake();
                            } else if (payload.m_key == lwin::KeyCode::eC) {
                                requested_cursor_mode.store(static_cast<int>(lwin::CursorMode::eConfined), std::memory_order_release);
                                display.wake();
                            } else if (payload.m_key == lwin::KeyCode::eN) {
                                requested_cursor_mode.store(static_cast<int>(lwin::CursorMode::eNormal), std::memory_order_release);
                                display.wake();
                            }
                        }
                    } else if constexpr (std::is_same_v<T, lwin::MouseMoveEvent>) {
                        if (payload.m_is_relative) {
                            std::cout << "[RawMouse] dx=" << payload.m_delta_x << " dy=" << payload.m_delta_y << '\n';
                        }
                    } else if constexpr (std::is_same_v<T, lwin::MouseButtonEvent>) {
                        std::cout << "[MouseButton] btn=" << static_cast<int>(payload.m_button)
                                  << (payload.m_pressed ? " DOWN" : " UP")
                                  << " (" << payload.m_x << ", " << payload.m_y << ")\n";
                    } else if constexpr (std::is_same_v<T, lwin::MouseScrollEvent>) {
                        std::cout << "[Scroll] dx=" << payload.m_delta_x << " dy=" << payload.m_delta_y << '\n';
                    } else if constexpr (std::is_same_v<T, lwin::CursorModeChangedEvent>) {
                        std::cout << "[CursorMode] " << cursor_mode_name(payload.m_mode) << '\n';
                    }
                });
            }
        }
    });

    // Main thread acts strictly as the ultra-thin 0%-CPU OS event pump & window mutation host.
    while (running.load(std::memory_order_acquire)) {
        (void)display.pumpEvents();

        if (toggle_fullscreen_req.exchange(false, std::memory_order_acq_rel)) {
            const auto next_mode = window.isFullscreen()
                ? lwin::WindowMode::eWindowed
                : lwin::WindowMode::eBorderlessFullscreen;
            (void)window.setWindowMode(next_mode);
        }

        const int next_cursor = requested_cursor_mode.exchange(-1, std::memory_order_acq_rel);
        if (next_cursor >= 0) {
            (void)window.setCursorMode(static_cast<lwin::CursorMode>(next_cursor));
        }

        if (running.load(std::memory_order_acquire) and display.canWait()) {
            (void)display.waitUntil();
        }
    }

    consumer_wake.wake();
    consumer_thread.join();
    std::cout << "Live resize callbacks observed: " << resize_monitor.m_live_events.load() << '\n';
    return 0;
}
