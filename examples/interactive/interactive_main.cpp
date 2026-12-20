#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <memory_resource>
#include <ranges>
#include <semaphore>
#include <span>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include <window/Display.h>
#include <window/utils/storage.h>

namespace win = lcf::win;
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
    void onLiveResize(win::WindowId, const win::ResizeEvent &) noexcept { m_live_events.fetch_add(1, std::memory_order_relaxed); }

    std::atomic<std::uint64_t> m_live_events {0};
};

constexpr std::string_view cursor_mode_name(win::ECursorMode mode) noexcept
{
    constexpr std::array<std::string_view, 4> k_names {"Normal", "Hidden", "Confined", "Locked(RawInput)"};
    const auto idx = static_cast<std::size_t>(std::to_underlying(mode));
    return idx < k_names.size() ? k_names[idx] : "Unknown";
}

constexpr std::string_view window_mode_name(win::EWindowMode mode) noexcept
{
    switch (mode) {
        case win::EWindowMode::Windowed: return "Windowed";
        case win::EWindowMode::Minimized: return "Minimized";
        case win::EWindowMode::Maximized: return "Maximized";
        case win::EWindowMode::Fullscreen: return "Fullscreen";
    }
    return "Unknown";
}

} // namespace

int main(int argc, char ** argv)
{
    const std::span<char * const> args {argv + 1, static_cast<std::size_t>(std::max(argc - 1, 0))};
    const bool smoke_mode = stdr::any_of(args, [](const char * arg) noexcept { return std::string_view {arg} == "--smoke"; });

    ConsumerWakeSignal consumer_wake {};
    LiveResizeMonitor resize_monitor {};
    win::DisplayOptions options;
    options.setMaxWindows(4).setEventQueueCapacity(512).setWakeTarget(consumer_wake);

    const auto storage_requirements = win::utils::storage_requirements_of<win::Display>(options);
    std::vector<std::byte> backing_storage(storage_requirements.getSizeBytes() + storage_requirements.getAlignment());
    std::pmr::monotonic_buffer_resource pool {backing_storage.data(), backing_storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(pool);

    auto expected_display = win::make_display(options);
    if (not expected_display) { std::cerr << std::format("make_display failed: {}\n", expected_display.error().message()); return 1; }
    auto display = std::move(*expected_display);

    win::WindowOptions win_options;
    win_options.setTitle("lcf::win interactive example - F11 Fullscreen / L Lock / H Hide / C Confine / N Normal / Esc Quit")
        .setSizeRatio(0.5f, 0.5f);
    if (smoke_mode) { win_options.addFlags(win::EWindowFlags::Hidden); }
    auto expected_window = display.createWindow(win_options);
    if (not expected_window) { std::cerr << std::format("Display::createWindow failed: {}\n", expected_window.error().message()); return 1; }
    auto window = std::move(*expected_window);

    const auto snap = window.getStateSnapshot();
    const auto [pw, ph] = snap.getPixelSize();
    const auto [lw, lh] = snap.getLogicalSize();
    std::cout << std::format("Created window id={} pixel={}x{} logical={}x{} scale={}\n",
        std::to_underlying(window.getId()), pw, ph, lw, lh, snap.getContentScale().getX());
    if (smoke_mode) { (void)display.dispatchOsEvents(); std::cout << "Smoke test succeeded.\n"; return 0; }

    std::atomic<bool> running {true};
    std::atomic<bool> toggle_fullscreen_req {false};
    std::atomic<int> requested_cursor_mode {-1};

    const auto process_event = [&](const win::Event & event) {
        std::visit([&](const auto & payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, win::CloseRequestedEvent>) {
                std::cout << "[CloseRequested]\n";
                running.store(false, std::memory_order_release);
                display.wake();
            } else if constexpr (std::is_same_v<T, win::ResizeEvent>) {
                const auto [w, h] = payload.getPixelSize();
                std::cout << std::format("[Resize] pixel={}x{} epoch={}\n", w, h, payload.getResizeEpoch());
            } else if constexpr (std::is_same_v<T, win::DpiChangedEvent>) {
                std::cout << std::format("[DpiChanged] scale={}\n", payload.getContentScale().getX());
            } else if constexpr (std::is_same_v<T, win::FocusGainedEvent>) {
                std::cout << "[FocusGained]\n";
            } else if constexpr (std::is_same_v<T, win::FocusLostEvent>) {
                std::cout << "[FocusLost]\n";
            } else if constexpr (std::is_same_v<T, win::KeyPressedEvent>) {
                std::cout << std::format("[KeyPressed] key={} scancode={:#x}\n", std::to_underlying(payload.getKey()), payload.getNativeScancode());
                switch (payload.getKey()) {
                    case win::EKeyCode::Escape: { running.store(false, std::memory_order_release); display.wake(); } break;
                    case win::EKeyCode::F11: { toggle_fullscreen_req.store(true, std::memory_order_release); display.wake(); } break;
                    case win::EKeyCode::L: { requested_cursor_mode.store(std::to_underlying(win::ECursorMode::Locked), std::memory_order_release); display.wake(); } break;
                    case win::EKeyCode::H: { requested_cursor_mode.store(std::to_underlying(win::ECursorMode::Hidden), std::memory_order_release); display.wake(); } break;
                    case win::EKeyCode::C: { requested_cursor_mode.store(std::to_underlying(win::ECursorMode::Confined), std::memory_order_release); display.wake(); } break;
                    case win::EKeyCode::N: { requested_cursor_mode.store(std::to_underlying(win::ECursorMode::Normal), std::memory_order_release); display.wake(); } break;
                    default: break;
                }
            } else if constexpr (std::is_same_v<T, win::RawMouseDeltaEvent>) {
                std::cout << std::format("[RawMouse] dx={} dy={}\n", payload.getDeltaX(), payload.getDeltaY());
            } else if constexpr (std::is_same_v<T, win::MouseButtonPressedEvent>) {
                std::cout << std::format("[MouseDown] btn={} ({}, {})\n", std::to_underlying(payload.getButton()), payload.getX(), payload.getY());
            } else if constexpr (std::is_same_v<T, win::MouseButtonReleasedEvent>) {
                std::cout << std::format("[MouseUp] btn={} ({}, {})\n", std::to_underlying(payload.getButton()), payload.getX(), payload.getY());
            } else if constexpr (std::is_same_v<T, win::MouseScrollEvent>) {
                std::cout << std::format("[Scroll] dx={} dy={}\n", payload.getDeltaX(), payload.getDeltaY());
            } else if constexpr (std::is_same_v<T, win::WindowModeChangedEvent>) {
                std::cout << std::format("[WindowMode] {}\n", window_mode_name(payload.getMode()));
            } else if constexpr (std::is_same_v<T, win::CursorModeChangedEvent>) {
                std::cout << std::format("[CursorMode] {}\n", cursor_mode_name(payload.getMode()));
            }
        }, event.getPayload());
    };

    std::thread consumer_thread([&] {
        std::array<win::Event, 128> batch {};
        while (running.load(std::memory_order_acquire)) {
            const auto events = display.drainEvents(batch);
            if (events.empty()) { consumer_wake.wait(); continue; }
            stdr::for_each(events, process_event);
        }
    });

    while (running.load(std::memory_order_acquire)) {
        (void)display.dispatchOsEvents([&](win::WindowId id, const win::ResizeEvent & event) noexcept {
            resize_monitor.onLiveResize(id, event);
        });
        if (toggle_fullscreen_req.exchange(false, std::memory_order_acq_rel)) {
            window.setMode(window.getStateSnapshot().isFullscreen() ? win::EWindowMode::Windowed : win::EWindowMode::Fullscreen);
        }
        if (const int next_cursor = requested_cursor_mode.exchange(-1, std::memory_order_acq_rel); next_cursor >= 0) {
            window.setCursorMode(static_cast<win::ECursorMode>(next_cursor));
        }
        if (running.load(std::memory_order_acquire) and display.canWait()) { display.wait(); }
    }

    consumer_wake.wake();
    consumer_thread.join();
    std::cout << std::format("Live resize callbacks observed: {}\n", resize_monitor.m_live_events.load());
    return 0;
}
