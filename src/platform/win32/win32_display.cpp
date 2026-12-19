#include "platform/win32/win32_common.h"

#include <window/error.h>
#include <window/utils/handle/BorrowedHandle.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <ratio>
#include <span>

namespace lcf::win::details::platform {

using namespace win32_detail;

namespace {

std::atomic<std::uint64_t> s_class_sequence {1};

template <typename Fn>
Fn load_proc(utils::BorrowedHandle<HMODULE> module_bh, const char * name) noexcept
{
    if (not module_bh) { return nullptr; }
    return reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(module_bh.get(), name)));
}

void enable_process_dpi_awareness(utils::BorrowedHandle<HMODULE> shcore_dll_bh) noexcept
{
    static std::atomic<bool> s_configured {false};
    if (s_configured.exchange(true, std::memory_order_acq_rel)) { return; }
    // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4
    if (const auto set_ctx = load_proc<SetProcessDpiAwarenessContextFn>(utils::BorrowedHandle<HMODULE> {GetModuleHandleW(L"user32.dll")}, "SetProcessDpiAwarenessContext");
        set_ctx and set_ctx(reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-4)))) { return; }
    // PROCESS_PER_MONITOR_DPI_AWARE = 2
    if (const auto set_awareness = load_proc<SetProcessDpiAwarenessFn>(shcore_dll_bh, "SetProcessDpiAwareness");
        set_awareness and SUCCEEDED(set_awareness(2))) { return; }
    SetProcessDPIAware();
}

BOOL CALLBACK monitor_count_proc(HMONITOR, HDC, LPRECT, LPARAM lparam) noexcept
{
    ++(*reinterpret_cast<std::size_t *>(lparam));
    return TRUE;
}

struct MonitorEnumContext
{
    const Win32DisplayData & m_display;
    std::size_t m_target_index = 0;
    std::size_t m_count = 0;
    bool m_found = false;
    MonitorInfo m_result {};
};

BOOL CALLBACK monitor_enum_proc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) noexcept
{
    auto * ctx = reinterpret_cast<MonitorEnumContext *>(lparam);
    if (ctx->m_count == ctx->m_target_index) {
        ctx->m_result = build_monitor_info(ctx->m_display, monitor, static_cast<std::uint32_t>(ctx->m_count));
        ctx->m_found = true;
        return FALSE;
    }
    ++ctx->m_count;
    return TRUE;
}

struct MonitorListContext
{
    const Win32DisplayData & m_display;
    std::span<MonitorInfo> m_out {};
    std::size_t m_written = 0;
};

BOOL CALLBACK monitor_list_proc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) noexcept
{
    auto * ctx = reinterpret_cast<MonitorListContext *>(lparam);
    if (ctx->m_written >= ctx->m_out.size()) { return FALSE; }
    ctx->m_out[ctx->m_written] = build_monitor_info(ctx->m_display, monitor, static_cast<std::uint32_t>(ctx->m_written));
    ++ctx->m_written;
    return static_cast<BOOL>(ctx->m_written < ctx->m_out.size());
}

} // namespace

BackendKind backend_kind(const PlatformDisplayStorage &) noexcept { return BackendKind::eWin32; }

std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept
{
    auto * display_p = std::construct_at(reinterpret_cast<Win32DisplayData *>(storage.m_bytes), host);
    display_p->m_hinstance = GetModuleHandleW(nullptr);
    display_p->m_owner_tid = GetCurrentThreadId();
    display_p->m_shcore_dll_uh.reset(LoadLibraryW(L"shcore.dll"));
    const utils::BorrowedHandle<HMODULE> shcore_bh {display_p->m_shcore_dll_uh.get()};
    if (options.getDpiAwareness() == win::platform::DisplayOptions::DpiAwareness::ePerMonitorV2) {
        enable_process_dpi_awareness(shcore_bh);
    }

    const utils::BorrowedHandle<HMODULE> user32_bh {GetModuleHandleW(L"user32.dll")};
    display_p->m_get_dpi_for_window = load_proc<GetDpiForWindowFn>(user32_bh, "GetDpiForWindow");
    display_p->m_adjust_window_rect_for_dpi = load_proc<AdjustWindowRectExForDpiFn>(user32_bh, "AdjustWindowRectExForDpi");
    display_p->m_get_dpi_for_monitor = load_proc<GetDpiForMonitorFn>(shcore_bh, "GetDpiForMonitor");
    if (options.isUsingHighResolutionTimer()) {
        if (const auto create_timer = load_proc<CreateWaitableTimerExWFn>(utils::BorrowedHandle<HMODULE> {GetModuleHandleW(L"kernel32.dll")}, "CreateWaitableTimerExW")) {
            display_p->m_waitable_timer_uh.reset(create_timer(nullptr, nullptr, k_create_waitable_timer_high_resolution, TIMER_ALL_ACCESS));
        }
    }

    const auto fail = [&](errc code) noexcept {
        display_shutdown(storage, host);
        return make_error_code(code);
    };

    const std::uint64_t sequence = s_class_sequence.fetch_add(1u, std::memory_order_relaxed);
    try {
        const auto result = std::format_to_n(
            display_p->m_class_name.data(), std::ssize(display_p->m_class_name) - 1,
            L"LCFWin_{}_{}", GetCurrentProcessId(), sequence);
        if (result.size >= std::ssize(display_p->m_class_name)) { return fail(errc::platform_init_failed); }
    } catch (const std::bad_alloc &) { return fail(errc::out_of_memory); }
    catch (...) { return fail(errc::platform_init_failed); }

    WNDCLASSEXW window_class {};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    window_class.lpfnWndProc = &win32_wnd_proc;
    window_class.hInstance = display_p->m_hinstance;
    window_class.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    window_class.hbrBackground = nullptr;
    window_class.lpszClassName = display_p->m_class_name.data();
    display_p->m_class_atom = RegisterClassExW(&window_class);
    if (display_p->m_class_atom == 0) { return fail(errc::platform_init_failed); }

    // HWND_MESSAGE wake window survives Win32 modal loops where PostThreadMessageW is dropped.
    HWND wake_hwnd = CreateWindowExW(0, display_p->m_class_name.data(), L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, display_p->m_hinstance, nullptr);
    if (not wake_hwnd) { return fail(errc::platform_init_failed); }
    display_p->m_wake_hwnd.store(wake_hwnd, std::memory_order_release);
    display_p->m_initialized = true;
    return {};
}

void display_shutdown(PlatformDisplayStorage & storage, DisplayHost) noexcept
{
    auto & display = display_of(storage);
    if (HWND wake_hwnd = display.m_wake_hwnd.exchange(nullptr, std::memory_order_acq_rel)) { DestroyWindow(wake_hwnd); }
    if (display.m_class_atom != 0) { UnregisterClassW(display.m_class_name.data(), display.m_hinstance); display.m_class_atom = 0; }
    display.m_initialized = false;
    std::destroy_at(&display);
}

std::expected<MonitorInfo, std::error_code> get_primary_monitor(const PlatformDisplayStorage & storage) noexcept
{
    HMONITOR primary = MonitorFromPoint(POINT {0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (not primary) { return std::unexpected(make_error_code(errc::monitor_query_failed)); }
    return build_monitor_info(display_of(storage), primary, 0u);
}

std::size_t get_monitor_count(const PlatformDisplayStorage &) noexcept
{
    std::size_t count = 0u;
    EnumDisplayMonitors(nullptr, nullptr, &monitor_count_proc, reinterpret_cast<LPARAM>(&count));
    return count;
}

std::expected<MonitorInfo, std::error_code> get_monitor(const PlatformDisplayStorage & storage, std::size_t index) noexcept
{
    MonitorEnumContext ctx {.m_display = display_of(storage), .m_target_index = index};
    EnumDisplayMonitors(nullptr, nullptr, &monitor_enum_proc, reinterpret_cast<LPARAM>(&ctx));
    if (not ctx.m_found) { return std::unexpected(make_error_code(errc::invalid_argument)); }
    return ctx.m_result;
}

std::span<MonitorInfo> query_monitors(const PlatformDisplayStorage & storage, std::span<MonitorInfo> out) noexcept
{
    if (out.empty()) { return {}; }
    MonitorListContext ctx {.m_display = display_of(storage), .m_out = out};
    EnumDisplayMonitors(nullptr, nullptr, &monitor_list_proc, reinterpret_cast<LPARAM>(&ctx));
    return out.first(ctx.m_written);
}

std::expected<std::size_t, std::error_code> dispatch_os_events(PlatformDisplayStorage & storage, DisplayHost host) noexcept
{
    const HWND wake_hwnd = display_of(storage).m_wake_hwnd.load(std::memory_order_relaxed);
    std::size_t processed = 0;
    MSG msg {};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.hwnd == wake_hwnd and msg.message == k_wm_app_wake) { host.clearWakePending(); continue; }
        if (msg.message == WM_QUIT) { break; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        ++processed;
    }
    if (processed == 0u) { host.clearWakePending(); }
    return processed;
}

bool has_pending_os_events(const PlatformDisplayStorage &) noexcept
{
    MSG msg {};
    return PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE) != FALSE;
}

std::error_code wait_until(PlatformDisplayStorage & storage, DisplayHost host, std::optional<clock_t::time_point> deadline) noexcept
{
    auto & display = display_of(storage);
    if (host.takeWakePending() or has_pending_os_events(storage)) { return {}; }
    // MWMO_INPUTAVAILABLE prevents hanging when a message arrived after the last PeekMessageW.
    if (not deadline) {
        MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        host.clearWakePending();
        return {};
    }
    const auto now = clock_t::now();
    if (*deadline <= now) { return {}; }
    constexpr auto k_max_wait = std::chrono::duration_cast<clock_t::duration>(std::chrono::hours {24 * 365 * 100});
    auto clamped_remaining = k_max_wait;
    if (now > clock_t::time_point::max() - k_max_wait) { clamped_remaining = *deadline - now; }
    else if (*deadline < now + k_max_wait) { clamped_remaining = *deadline - now; }
    bool waited = false;
    if (const HANDLE timer = display.m_waitable_timer_uh.get()) {
        using hundred_ns_t = std::chrono::duration<LONGLONG, std::ratio<1, 10'000'000>>;
        LARGE_INTEGER due {};
        due.QuadPart = -std::max<LONGLONG>(1, std::chrono::ceil<hundred_ns_t>(clamped_remaining).count());
        if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE) != FALSE) {
            const std::array<HANDLE, 1> handles {timer};
            MsgWaitForMultipleObjectsEx(static_cast<DWORD>(handles.size()), handles.data(), INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            CancelWaitableTimer(timer);
            waited = true;
        }
    }
    if (not waited) {
        const auto remaining_ms = std::chrono::duration_cast<std::chrono::milliseconds>(clamped_remaining).count();
        const DWORD timeout_ms = static_cast<DWORD>(std::clamp<std::int64_t>(remaining_ms, 1, static_cast<std::int64_t>(INFINITE - 1u)));
        MsgWaitForMultipleObjectsEx(0, nullptr, timeout_ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    host.clearWakePending();
    return {};
}

void wake(PlatformDisplayStorage & storage) noexcept
{
    if (HWND wake_hwnd = display_of(storage).m_wake_hwnd.load(std::memory_order_acquire)) {
        PostMessageW(wake_hwnd, k_wm_app_wake, 0, 0);
    }
}

} // namespace lcf::win::details::platform
