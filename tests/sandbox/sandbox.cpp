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
    void onLiveResize(lwin::WindowId, const lwin::ResizeEvent &) noexcept { m_live_events.fetch_add(1, std::memory_order_relaxed); }

    std::atomic<std::uint64_t> m_live_events {0};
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
    std::vector<std::byte> backing_storage(req.getSizeInBytes() + req.getAlignment());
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
    const auto [pw, ph] = snap.getPixelSize();
    const auto [lw, lh] = snap.getLogicalSize();
    std::cout << std::format("Created window id={} pixel={}x{} logical={}x{} scale={}\n",
        std::to_underlying(window.getId()), pw, ph, lw, lh, snap.getScale().getX());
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
                const auto [w, h] = payload.getPixelSize();
                std::cout << std::format("[Resize] pixel={}x{} epoch={}\n", w, h, payload.getEpoch());
            } else if constexpr (std::is_same_v<T, lwin::DpiChangedEvent>) {
                std::cout << std::format("[DpiChanged] scale={}\n", payload.getScale().getX());
            } else if constexpr (std::is_same_v<T, lwin::FocusGainedEvent>) {
                std::cout << "[FocusGained]\n";
            } else if constexpr (std::is_same_v<T, lwin::FocusLostEvent>) {
                std::cout << "[FocusLost]\n";
            } else if constexpr (std::is_same_v<T, lwin::KeyPressedEvent>) {
                std::cout << std::format("[KeyPressed] key={} scancode={:#x}\n", std::to_underlying(payload.getKey()), payload.getNativeScancode());
                switch (payload.getKey()) {
                    case lwin::KeyCode::eEscape: { running.store(false, std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eF11: { toggle_fullscreen_req.store(true, std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eL: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eLocked), std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eH: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eHidden), std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eC: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eConfined), std::memory_order_release); display.wake(); } break;
                    case lwin::KeyCode::eN: { requested_cursor_mode.store(std::to_underlying(lwin::CursorMode::eNormal), std::memory_order_release); display.wake(); } break;
                    default: break;
                }
            } else if constexpr (std::is_same_v<T, lwin::RawMouseDeltaEvent>) {
                std::cout << std::format("[RawMouse] dx={} dy={}\n", payload.getDeltaX(), payload.getDeltaY());
            } else if constexpr (std::is_same_v<T, lwin::MouseButtonPressedEvent>) {
                std::cout << std::format("[MouseDown] btn={} ({}, {})\n", std::to_underlying(payload.getButton()), payload.getX(), payload.getY());
            } else if constexpr (std::is_same_v<T, lwin::MouseButtonReleasedEvent>) {
                std::cout << std::format("[MouseUp] btn={} ({}, {})\n", std::to_underlying(payload.getButton()), payload.getX(), payload.getY());
            } else if constexpr (std::is_same_v<T, lwin::MouseScrollEvent>) {
                std::cout << std::format("[Scroll] dx={} dy={}\n", payload.getDeltaX(), payload.getDeltaY());
            } else if constexpr (std::is_same_v<T, lwin::CursorModeChangedEvent>) {
                std::cout << std::format("[CursorMode] {}\n", cursor_mode_name(payload.getMode()));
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
