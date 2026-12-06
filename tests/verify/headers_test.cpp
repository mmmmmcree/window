#include "library_under_test.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <ranges>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace lwin = lcf::win;
namespace stdr = std::ranges;
namespace stdv = std::views;

namespace {

class CountingMemoryResource final : public std::pmr::memory_resource
{
public:
    explicit CountingMemoryResource(std::pmr::memory_resource & upstream) noexcept :
        m_upstream_p(&upstream) {}

    void resetCounters() noexcept
    {
        m_alloc_count.store(0, std::memory_order_relaxed);
        m_alloc_bytes.store(0, std::memory_order_relaxed);
    }

    std::size_t getAllocCount() const noexcept { return m_alloc_count.load(std::memory_order_relaxed); }
    std::size_t getAllocBytes() const noexcept { return m_alloc_bytes.load(std::memory_order_relaxed); }
private:
    void * do_allocate(std::size_t bytes, std::size_t alignment) override
    {
        void * ptr = m_upstream_p->allocate(bytes, alignment);
        m_alloc_count.fetch_add(1, std::memory_order_relaxed);
        m_alloc_bytes.fetch_add(bytes, std::memory_order_relaxed);
        return ptr;
    }

    void do_deallocate(void * ptr, std::size_t bytes, std::size_t alignment) override
    {
        m_upstream_p->deallocate(ptr, bytes, alignment);
    }

    bool do_is_equal(const std::pmr::memory_resource & other) const noexcept override
    {
        return this == &other;
    }
private:
    std::pmr::memory_resource * m_upstream_p = nullptr;
    std::atomic<std::size_t> m_alloc_count {0};
    std::atomic<std::size_t> m_alloc_bytes {0};
};

struct CountingWakeable
{
    std::atomic<int> m_wakes {0};
    void wake() noexcept { m_wakes.fetch_add(1, std::memory_order_relaxed); }
};

struct CountingLiveResizeObserver
{
    std::atomic<int> m_count {0};
    std::atomic<std::uint32_t> m_last_window_id {0};
    std::atomic<std::uint32_t> m_last_width {0};
    std::atomic<std::uint32_t> m_last_height {0};

    void onLiveResize(lwin::WindowId id, const lwin::ResizeEvent & ev) noexcept
    {
        m_last_window_id.store(id.m_value, std::memory_order_relaxed);
        m_last_width.store(ev.m_pixel_size.m_width, std::memory_order_relaxed);
        m_last_height.store(ev.m_pixel_size.m_height, std::memory_order_relaxed);
        m_count.fetch_add(1, std::memory_order_relaxed);
    }
};

} // namespace

TEST(PublicApi, VersionConceptsAndTrivialEvent)
{
    EXPECT_EQ(lwin::version(), 1);
    static_assert(lwin::wakeable_c<lwin::Display>);
    static_assert(lwin::wakeable_c<CountingWakeable>);
    static_assert(lwin::live_resize_observer_c<CountingLiveResizeObserver>);
    static_assert(std::is_trivially_copyable_v<lwin::Event>);
    static_assert(std::is_trivially_copyable_v<lwin::WindowStateSnapshot>);
    static_assert(stdr::input_range<lwin::EventDrainView>);
    static_assert(stdr::view<lwin::EventDrainView>);
    static_assert(stdr::contiguous_range<decltype(std::declval<lwin::Display &>().drainEvents(std::declval<std::span<lwin::Event>>()))>);
    static_assert(stdr::contiguous_range<decltype(std::declval<const lwin::Display &>().queryDisplays(std::declval<std::span<lwin::DisplayInfo>>()))>);

    constexpr auto flags = lwin::WindowFlags::eResizable | lwin::WindowFlags::eHidden;
    static_assert(lwin::has_flags(flags, lwin::WindowFlags::eResizable));
    static_assert(lwin::has_flags(flags, lwin::WindowFlags::eHidden));
    static_assert(not lwin::has_flags(flags, lwin::WindowFlags::eBorderless));
}

TEST(Error, CustomErrorCategoryAndCodes)
{
    const auto ec = lwin::make_error_code(lwin::errc::wrong_thread);
    EXPECT_TRUE(static_cast<bool>(ec));
    EXPECT_EQ(ec, lwin::errc::wrong_thread);
    EXPECT_STREQ(ec.category().name(), "lcf.window");
    EXPECT_FALSE(ec.message().empty());

    const auto limit_ec = lwin::make_error_code(lwin::errc::window_limit_reached);
    EXPECT_EQ(limit_ec, lwin::errc::window_limit_reached);
    EXPECT_NE(ec, limit_ec);
}

TEST(Options, RejectsInvalidLimitsAndArguments)
{
    {
        auto res = lwin::Display::create(lwin::DisplayOptions {}.setMaxWindows(0));
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error(), lwin::errc::invalid_window_limit);
    }
    {
        auto res = lwin::Display::create(lwin::DisplayOptions {}.setEventQueueCapacity(0));
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error(), lwin::errc::invalid_queue_capacity);
    }

#if defined(_WIN32)
    auto disp_exp = lwin::Display::create();
    ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
    auto & disp = *disp_exp;

    {
        auto win_exp = disp.createWindow(lwin::WindowCreateInfo {}.setLogicalSize({0u, 100u}));
        ASSERT_FALSE(win_exp.has_value());
        EXPECT_EQ(win_exp.error(), lwin::errc::invalid_argument);
    }
    {
        auto win_exp = disp.createWindow(lwin::WindowCreateInfo {}.setSizeRatio(0.0f, 0.5f));
        ASSERT_FALSE(win_exp.has_value());
        EXPECT_EQ(win_exp.error(), lwin::errc::invalid_argument);
    }
    {
        auto win_exp = disp.createWindow(lwin::WindowCreateInfo {}.setSizeRatio(1.2f, 0.5f));
        ASSERT_FALSE(win_exp.has_value());
        EXPECT_EQ(win_exp.error(), lwin::errc::invalid_argument);
    }
#endif
}

#if defined(_WIN32)

TEST(Memory, FixedPmrResourceZeroSteadyStateAllocationsAndOom)
{
    // Undersized buffer fails cleanly with errc::out_of_memory.
    {
        std::array<std::byte, 64> tiny {};
        std::pmr::monotonic_buffer_resource tiny_pool {
            tiny.data(), tiny.size(), std::pmr::null_memory_resource()};
        lwin::DisplayOptions tiny_opts;
        tiny_opts.setMaxWindows(4).setEventQueueCapacity(32).setMemoryResource(tiny_pool);
        auto res = lwin::Display::create(std::move(tiny_opts));
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error(), lwin::errc::out_of_memory);
    }

    // Exact buffer computed by DisplayOptions::getStorageRequirements().
    lwin::DisplayOptions options;
    options.setMaxWindows(4).setEventQueueCapacity(64);
    const auto req = options.getStorageRequirements();
    ASSERT_GT(req.m_size_in_bytes, 0u);

    std::vector<std::byte> storage(req.m_size_in_bytes + req.m_alignment);
    std::pmr::monotonic_buffer_resource pool {
        storage.data(), storage.size(), std::pmr::null_memory_resource()};
    CountingMemoryResource counting {pool};
    options.setMemoryResource(counting);

    {
        auto disp_exp = lwin::Display::create(std::move(options));
        ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
        auto disp = std::move(*disp_exp);
        EXPECT_GT(counting.getAllocCount(), 0u);

        // Steady-state window creation, mutation, event pumping, draining, and destruction
        // must perform ZERO allocations from the PMR resource.
        counting.resetCounters();

        lwin::WindowCreateInfo info {"PMR 固定内存测试窗口"};
        info.setLogicalSize({320u, 240u})
            .addFlags(lwin::WindowFlags::eHidden);
        auto win_exp = disp.createWindow(info);
        ASSERT_TRUE(win_exp.has_value()) << win_exp.error().message();
        auto win = std::move(*win_exp);

        EXPECT_FALSE(static_cast<bool>(win.setTitle("更新后的 UTF-8 标题")));
        EXPECT_FALSE(static_cast<bool>(win.setLogicalSize({400u, 300u})));
        EXPECT_FALSE(static_cast<bool>(win.setPosition({50, 60})));
        EXPECT_FALSE(static_cast<bool>(win.setResizable(false)));
        EXPECT_FALSE(static_cast<bool>(win.setBorderless(true)));
        EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::CursorMode::eHidden)));
        EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::CursorMode::eNormal)));

        (void)disp.pumpEvents();
        std::array<lwin::Event, 16> batch {};
        (void)disp.drainEvents(batch);
        EXPECT_FALSE(static_cast<bool>(win.destroy()));

        EXPECT_EQ(counting.getAllocCount(), 0u);
        EXPECT_EQ(counting.getAllocBytes(), 0u);
    }
}

TEST(Win32, DisplayQueriesAndMultiWindowSlotRecycling)
{
    lwin::DisplayOptions options;
    options.setMaxWindows(2).setEventQueueCapacity(32);
    auto disp_exp = lwin::Display::create(std::move(options));
    ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
    auto disp = std::move(*disp_exp);

    EXPECT_EQ(disp.getBackendKind(), lwin::BackendKind::eWin32);
    EXPECT_TRUE(disp.isOwnerThread());
    EXPECT_EQ(disp.getMaxWindowCount(), 2u);
    EXPECT_EQ(disp.getActiveWindowCount(), 0u);

    const auto primary = disp.getPrimaryDisplay();
    ASSERT_TRUE(primary.has_value()) << primary.error().message();
    EXPECT_TRUE(primary->m_is_primary);
    EXPECT_GT(primary->m_pixel_size.m_width, 0u);
    EXPECT_GT(primary->m_pixel_size.m_height, 0u);
    EXPECT_GT(primary->m_scale.m_x, 0.0f);

    const std::size_t count = disp.getDisplayCount();
    EXPECT_GE(count, 1u);
    EXPECT_TRUE(disp.getDisplay(0).has_value());
    EXPECT_FALSE(disp.getDisplay(count + 5).has_value());

    std::array<lwin::DisplayInfo, 16> monitors_buf {};
    const auto monitors = disp.queryDisplays(monitors_buf);
    EXPECT_EQ(monitors.size(), std::min(count, monitors_buf.size()));
    EXPECT_TRUE(stdr::any_of(monitors, &lwin::DisplayInfo::m_is_primary));

    const auto hidden_info = lwin::WindowCreateInfo {"win"}
        .setLogicalSize({240u, 180u})
        .addFlags(lwin::WindowFlags::eHidden);

    auto w1_exp = disp.createWindow(hidden_info);
    ASSERT_TRUE(w1_exp.has_value());
    auto w1 = std::move(*w1_exp);
    EXPECT_TRUE(static_cast<bool>(w1));
    EXPECT_FALSE(w1.isVisible());
    EXPECT_GT(w1.getPixelSize().m_width, 0u);
    EXPECT_GT(w1.getPixelSize().m_height, 0u);

    const auto h1 = w1.getNativeHandle();
    ASSERT_TRUE(h1.has_value());
    ASSERT_TRUE(std::holds_alternative<lwin::win32::WindowHandle>(*h1));
    const auto & win32_h1 = std::get<lwin::win32::WindowHandle>(*h1);
    EXPECT_NE(win32_h1.m_hinstance, nullptr);
    EXPECT_NE(win32_h1.m_hwnd, nullptr);

    auto w2_exp = disp.createWindow(hidden_info);
    ASSERT_TRUE(w2_exp.has_value());
    auto w2 = std::move(*w2_exp);
    EXPECT_NE(w1.getId(), w2.getId());
    EXPECT_EQ(disp.getActiveWindowCount(), 2u);

    // Exceeding max_windows returns window_limit_reached.
    auto w3_fail = disp.createWindow(hidden_info);
    ASSERT_FALSE(w3_fail.has_value());
    EXPECT_EQ(w3_fail.error(), lwin::errc::window_limit_reached);

    // Destroying w1 recycles its slot cleanly.
    const lwin::WindowId old_id = w1.getId();
    EXPECT_FALSE(static_cast<bool>(w1.destroy()));
    EXPECT_FALSE(static_cast<bool>(w1));
    EXPECT_EQ(disp.getActiveWindowCount(), 1u);

    auto w3_ok = disp.createWindow(hidden_info);
    ASSERT_TRUE(w3_ok.has_value());
    EXPECT_NE(w3_ok->getId(), old_id);
    EXPECT_EQ(disp.getActiveWindowCount(), 2u);
}

TEST(Win32, DedicatedWorkerThreadOwnsDisplayAndCrossThreadWakeWorks)
{
    // Proves Win32 Display does NOT need to live on main() thread: an external worker thread can own it.
    std::atomic<bool> ready {false};
    std::atomic<bool> stop_requested {false};
    std::atomic<bool> woke_up {false};
    lwin::Display * shared_display_p = nullptr;
    lwin::Window * shared_window_p = nullptr;

    std::thread owner_thread([&] {
        auto disp_exp = lwin::Display::create(lwin::DisplayOptions {}.setMaxWindows(2).setEventQueueCapacity(32));
        ASSERT_TRUE(disp_exp.has_value());
        auto disp = std::move(*disp_exp);
        ASSERT_TRUE(disp.isOwnerThread());

        auto win_exp = disp.createWindow(
            lwin::WindowCreateInfo {"worker-owned"}.setLogicalSize({320u, 200u}).addFlags(lwin::WindowFlags::eHidden));
        ASSERT_TRUE(win_exp.has_value());
        auto win = std::move(*win_exp);

        shared_display_p = &disp;
        shared_window_p = &win;
        ready.store(true, std::memory_order_release);

        // Sleep in native MsgWaitForMultipleObjectsEx for up to 5 seconds; main thread will wake() us promptly.
        const auto start = lwin::Display::clock_t::now();
        while (not stop_requested.load(std::memory_order_acquire)) {
            (void)disp.pumpEvents();
            if (disp.canWait()) {
                (void)disp.waitUntil(start + std::chrono::seconds(5));
            }
            if (stop_requested.load(std::memory_order_acquire)) {
                break;
            }
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            lwin::Display::clock_t::now() - start);
        woke_up.store(elapsed < std::chrono::milliseconds(1500), std::memory_order_release);

        shared_window_p = nullptr;
        shared_display_p = nullptr;
    });

    while (not ready.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Main thread is NOT the owner thread.
    EXPECT_FALSE(shared_display_p->isOwnerThread());
    EXPECT_EQ(shared_window_p->show(), lwin::errc::wrong_thread);
    EXPECT_EQ(shared_window_p->setTitle("nope"), lwin::errc::wrong_thread);
    EXPECT_EQ(shared_display_p->pumpEvents().getErrorCode(), lwin::errc::wrong_thread);

    // Thread-safe lock-free state snapshot & handle reads succeed from another thread.
    const auto snap = shared_window_p->getStateSnapshot();
    EXPECT_GT(snap.m_pixel_size.m_width, 0u);
    EXPECT_GE(snap.m_resize_epoch, 1u);
    EXPECT_TRUE(shared_window_p->getNativeHandle().has_value());

    // Give the owner thread a moment to enter waitUntil(), then wake it across threads.
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop_requested.store(true, std::memory_order_release);
    shared_display_p->wake();

    owner_thread.join();
    EXPECT_TRUE(woke_up.load(std::memory_order_acquire));
}

TEST(Win32, SyntheticInputCoalescingResizeObserverAndCloseEvent)
{
    CountingWakeable wakeable {};
    CountingLiveResizeObserver live_resize {};

    lwin::DisplayOptions options;
    options.setMaxWindows(2)
        .setEventQueueCapacity(64)
        .setCoalesceMouseMoves(true)
        .setCoalesceResizes(true)
        .setWakeTarget(wakeable)
        .setLiveResizeObserver(live_resize);

    auto disp_exp = lwin::Display::create(std::move(options));
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);

    auto win_exp = disp.createWindow(
        lwin::WindowCreateInfo {"input-test"}.setLogicalSize({300u, 200u}).addFlags(lwin::WindowFlags::eHidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);

    const auto handle = win.getNativeHandle();
    ASSERT_TRUE(handle.has_value());
    HWND hwnd = static_cast<HWND>(std::get<lwin::win32::WindowHandle>(*handle).m_hwnd);
    ASSERT_NE(hwnd, nullptr);

    // 1. Trigger resize and verify live observer + epoch + ResizeEvent.
    const std::uint64_t epoch_before = win.getResizeEpoch();
    ASSERT_FALSE(static_cast<bool>(win.setLogicalSize({420u, 260u})));
    (void)disp.pumpEvents();
    EXPECT_GT(win.getResizeEpoch(), epoch_before);
    EXPECT_GE(live_resize.m_count.load(), 1);
    EXPECT_EQ(live_resize.m_last_window_id.load(), win.getId().m_value);
    EXPECT_GT(wakeable.m_wakes.load(), 0);

    // Drain resize/move events first.
    std::array<lwin::Event, 64> drain_buf {};
    (void)disp.drainEvents(drain_buf);
    const int wakes_after_drain = wakeable.m_wakes.load();

    // 2. Post keyboard (W press/release + RightShift press/release), 4 consecutive mouse moves
    //    (which must coalesce into 1 MouseMoveEvent with accumulated delta), mouse click, wheel, and close.
    const auto make_key_lparam = [](std::uint16_t scancode, bool extended, bool repeat) -> LPARAM {
        std::uint64_t v = 1u;
        v |= (static_cast<std::uint64_t>(scancode) << 16u);
        if (extended) { v |= (1ull << 24u); }
        if (repeat)   { v |= (1ull << 30u); }
        return static_cast<LPARAM>(v);
    };

    PostMessageW(hwnd, WM_KEYDOWN, 'W', make_key_lparam(0x11, false, false));
    PostMessageW(hwnd, WM_KEYUP,   'W', make_key_lparam(0x11, false, false));
    PostMessageW(hwnd, WM_KEYDOWN, VK_SHIFT, make_key_lparam(0x36, false, false));
    PostMessageW(hwnd, WM_KEYDOWN, VK_CONTROL, make_key_lparam(0x1D, true, false));

    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(10, 20));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(15, 25));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(25, 40));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(40, 50));

    PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 50));
    PostMessageW(hwnd, WM_LBUTTONUP,   0,          MAKELPARAM(40, 50));
    PostMessageW(hwnd, WM_MOUSEWHEEL,  MAKEWPARAM(0, WHEEL_DELTA), 0);
    PostMessageW(hwnd, 0x020E /* WM_MOUSEHWHEEL */, MAKEWPARAM(0, static_cast<WORD>(static_cast<SHORT>(-WHEEL_DELTA / 2))), 0);
    PostMessageW(hwnd, WM_CLOSE, 0, 0);

    const auto report = disp.pumpEvents();
    EXPECT_TRUE(report.isSucceeded());
    EXPECT_GE(report.getCount(), 10u);

    // Edge-triggered wakeable fires ONCE for the entire burst (empty -> non-empty transition).
    EXPECT_EQ(wakeable.m_wakes.load(), wakes_after_drain + 1);
    EXPECT_TRUE(win.isCloseRequested());

    // Drain from a separate consumer thread to prove cross-thread consumption works cleanly.
    std::vector<lwin::Event> consumed;
    std::thread consumer([&] {
        std::array<lwin::Event, 64> local_buf {};
        stdr::copy(disp.drainEvents(local_buf), std::back_inserter(consumed));
    });
    consumer.join();

    bool saw_w_down = false;
    bool saw_w_up = false;
    bool saw_rshift = false;
    bool saw_rctrl = false;
    int mouse_move_count = 0;
    float move_last_x = 0.0f;
    float move_last_y = 0.0f;
    float move_accum_dx = 0.0f;
    float move_accum_dy = 0.0f;
    bool saw_lmb_down = false;
    bool saw_lmb_up = false;
    bool saw_vwheel = false;
    bool saw_hwheel = false;
    bool saw_close = false;

    for (const auto & ev : consumed) {
        EXPECT_EQ(ev.m_window_id, win.getId());
        EXPECT_NE(ev.m_timestamp, lwin::Event::clock_t::time_point {});
        if (const auto * k = ev.getIf<lwin::KeyEvent>()) {
            if (k->m_key == lwin::KeyCode::eW and k->m_pressed) { saw_w_down = true; }
            if (k->m_key == lwin::KeyCode::eW and not k->m_pressed) { saw_w_up = true; }
            if (k->m_key == lwin::KeyCode::eRightShift and k->m_pressed) { saw_rshift = true; }
            if (k->m_key == lwin::KeyCode::eRightControl and k->m_pressed) { saw_rctrl = true; }
        } else if (const auto * m = ev.getIf<lwin::MouseMoveEvent>()) {
            ++mouse_move_count;
            move_last_x = m->m_x;
            move_last_y = m->m_y;
            move_accum_dx = m->m_delta_x;
            move_accum_dy = m->m_delta_y;
        } else if (const auto * b = ev.getIf<lwin::MouseButtonEvent>()) {
            if (b->m_button == lwin::MouseButton::eLeft and b->m_pressed) { saw_lmb_down = true; }
            if (b->m_button == lwin::MouseButton::eLeft and not b->m_pressed) { saw_lmb_up = true; }
        } else if (const auto * s = ev.getIf<lwin::MouseScrollEvent>()) {
            if (s->m_delta_y > 0.9f) { saw_vwheel = true; }
            if (s->m_delta_x < -0.4f) { saw_hwheel = true; }
        } else if (ev.is<lwin::CloseRequestedEvent>()) {
            saw_close = true;
        }
    }

    EXPECT_TRUE(saw_w_down);
    EXPECT_TRUE(saw_w_up);
    EXPECT_TRUE(saw_rshift);
    EXPECT_TRUE(saw_rctrl);
    EXPECT_EQ(mouse_move_count, 1); // 4 consecutive moves coalesced into 1!
    EXPECT_FLOAT_EQ(move_last_x, 40.0f);
    EXPECT_FLOAT_EQ(move_last_y, 50.0f);
    EXPECT_FLOAT_EQ(move_accum_dx, 30.0f); // (15-10) + (25-15) + (40-25) = 30
    EXPECT_FLOAT_EQ(move_accum_dy, 30.0f); // (25-20) + (40-25) + (50-40) = 30
    EXPECT_TRUE(saw_lmb_down);
    EXPECT_TRUE(saw_lmb_up);
    EXPECT_TRUE(saw_vwheel);
    EXPECT_TRUE(saw_hwheel);
    EXPECT_TRUE(saw_close);
}

TEST(Win32, OverflowPoliciesDropOldestAndDropNewest)
{
    const auto run_policy = [](lwin::OverflowPolicy policy) {
        auto disp_exp = lwin::Display::create(
            lwin::DisplayOptions {}.setMaxWindows(1).setEventQueueCapacity(2).setOverflowPolicy(policy));
        EXPECT_TRUE(disp_exp.has_value());
        auto disp = std::move(*disp_exp);
        auto win_exp = disp.createWindow(
            lwin::WindowCreateInfo {"overflow"}.setLogicalSize({200u, 150u}).addFlags(lwin::WindowFlags::eHidden));
        EXPECT_TRUE(win_exp.has_value());
        auto win = std::move(*win_exp);
        HWND hwnd = static_cast<HWND>(std::get<lwin::win32::WindowHandle>(*win.getNativeHandle()).m_hwnd);

        const std::array<std::uint16_t, 4> scancodes {0x1E, 0x30, 0x2E, 0x20}; // A, B, C, D
        for (const std::uint16_t sc : scancodes) {
            PostMessageW(hwnd, WM_KEYDOWN, 0, static_cast<LPARAM>(1u | (static_cast<std::uint64_t>(sc) << 16u)));
        }
        (void)disp.pumpEvents();
        EXPECT_EQ(disp.getPendingEventCount(), 2u);
        EXPECT_EQ(disp.getDroppedEventCount(), 2u);

        std::vector<lwin::KeyCode> keys;
        for (const auto & ev : disp.drainEvents() | stdv::filter([](const lwin::Event & e) { return e.is<lwin::KeyEvent>(); })) {
            keys.push_back(ev.getIf<lwin::KeyEvent>()->m_key);
        }
        EXPECT_EQ(keys.size(), 2u);
        return keys;
    };

    const auto oldest_kept = run_policy(lwin::OverflowPolicy::eDropOldest);
    ASSERT_EQ(oldest_kept.size(), 2u);
    EXPECT_EQ(oldest_kept[0], lwin::KeyCode::eC);
    EXPECT_EQ(oldest_kept[1], lwin::KeyCode::eD);

    const auto newest_kept = run_policy(lwin::OverflowPolicy::eDropNewest);
    ASSERT_EQ(newest_kept.size(), 2u);
    EXPECT_EQ(newest_kept[0], lwin::KeyCode::eA);
    EXPECT_EQ(newest_kept[1], lwin::KeyCode::eB);
}

TEST(Win32, CursorModeFullscreenAndWaitUntilTimeout)
{
    auto disp_exp = lwin::Display::create(lwin::DisplayOptions {}.setMaxWindows(1).setEventQueueCapacity(32));
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);

    auto win_exp = disp.createWindow(
        lwin::WindowCreateInfo {"modes"}.setLogicalSize({320u, 240u}).addFlags(lwin::WindowFlags::eHidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);

    EXPECT_EQ(win.getCursorMode(), lwin::CursorMode::eNormal);
    EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::CursorMode::eHidden)));
    EXPECT_EQ(win.getCursorMode(), lwin::CursorMode::eHidden);
    EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::CursorMode::eConfined)));
    EXPECT_EQ(win.getCursorMode(), lwin::CursorMode::eConfined);
    EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::CursorMode::eLocked)));
    EXPECT_EQ(win.getCursorMode(), lwin::CursorMode::eLocked);
    EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::CursorMode::eNormal)));
    EXPECT_EQ(win.getCursorMode(), lwin::CursorMode::eNormal);

    EXPECT_FALSE(win.isFullscreen());
    EXPECT_FALSE(static_cast<bool>(win.setWindowMode(lwin::WindowMode::eBorderlessFullscreen)));
    EXPECT_TRUE(win.isFullscreen());
    EXPECT_FALSE(static_cast<bool>(win.setWindowMode(lwin::WindowMode::eWindowed)));
    EXPECT_FALSE(win.isFullscreen());

    // Drain any queued messages then test timed waitUntil().
    (void)disp.pumpEvents();
    const auto t0 = lwin::Display::clock_t::now();
    EXPECT_FALSE(static_cast<bool>(disp.waitUntil(t0 + std::chrono::milliseconds(25))));
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        lwin::Display::clock_t::now() - t0);
    EXPECT_LT(elapsed, std::chrono::milliseconds(500));
}

TEST(Win32, EventDrainViewAndWrapAroundBatchDrain)
{
    auto disp_exp = lwin::Display::create(lwin::DisplayOptions {}.setMaxWindows(1).setEventQueueCapacity(4));
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);

    auto win_exp = disp.createWindow(
        lwin::WindowCreateInfo {"ranges"}.setLogicalSize({200u, 150u}).addFlags(lwin::WindowFlags::eHidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);
    HWND hwnd = static_cast<HWND>(std::get<lwin::win32::WindowHandle>(*win.getNativeHandle()).m_hwnd);

    const auto post_key = [hwnd](std::uint16_t sc) {
        PostMessageW(hwnd, WM_KEYDOWN, 0, static_cast<LPARAM>(1u | (static_cast<std::uint64_t>(sc) << 16u)));
    };

    // Advance head to index 2 so the next 4 events wrap around capacity=4 (indices 2, 3, 0, 1).
    post_key(0x1E); // A
    post_key(0x30); // B
    (void)disp.pumpEvents();
    std::array<lwin::Event, 2> first_two {};
    const auto taken_init = disp.drainEvents(first_two);
    ASSERT_EQ(taken_init.size(), 2u);

    post_key(0x2E); // C
    post_key(0x20); // D
    post_key(0x12); // E
    post_key(0x21); // F
    (void)disp.pumpEvents();
    ASSERT_EQ(disp.getPendingEventCount(), 4u);

    // Bounded lazy range drainEvents(1) pops exactly 1 event with zero over-popping.
    std::vector<lwin::KeyCode> partial;
    for (const auto & ev : disp.drainEvents(1)) {
        ASSERT_TRUE(ev.is<lwin::KeyEvent>());
        partial.push_back(ev.getIf<lwin::KeyEvent>()->m_key);
    }
    ASSERT_EQ(partial.size(), 1u);
    EXPECT_EQ(partial[0], lwin::KeyCode::eC);
    EXPECT_EQ(disp.getPendingEventCount(), 3u);

    // Contiguous batch drain across wrap-around boundary retrieves D, E, F in order.
    std::array<lwin::Event, 8> wrap_buf {};
    const auto remaining = disp.drainEvents(wrap_buf);
    ASSERT_EQ(remaining.size(), 3u);
    EXPECT_EQ(remaining[0].getIf<lwin::KeyEvent>()->m_key, lwin::KeyCode::eD);
    EXPECT_EQ(remaining[1].getIf<lwin::KeyEvent>()->m_key, lwin::KeyCode::eE);
    EXPECT_EQ(remaining[2].getIf<lwin::KeyEvent>()->m_key, lwin::KeyCode::eF);
    EXPECT_TRUE(disp.drainEvents(wrap_buf).empty());
    EXPECT_TRUE(stdr::empty(disp.drainEvents()));
}

#endif // defined(_WIN32)
