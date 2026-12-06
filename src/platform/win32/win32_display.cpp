#include "platform/win32/win32_common.h"

#include <window/core/error.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <span>

namespace lcf::win::details::platform {

using namespace win32_detail;

namespace {

std::atomic<std::uint64_t> s_class_sequence {1};

void enable_process_dpi_awareness(HMODULE shcore_dll) noexcept
{
    static std::atomic<bool> s_configured {false};
    if (s_configured.exchange(true, std::memory_order_acq_rel)) { return; }
    if (const HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        const auto set_ctx = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
            reinterpret_cast<void *>(GetProcAddress(user32, "SetProcessDpiAwarenessContext")));
        // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4
        if (set_ctx and set_ctx(reinterpret_cast<HANDLE>(static_cast<std::intptr_t>(-4)))) { return; }
    }
    if (shcore_dll) {
        const auto set_awareness = reinterpret_cast<SetProcessDpiAwarenessFn>(
            reinterpret_cast<void *>(GetProcAddress(shcore_dll, "SetProcessDpiAwareness")));
        // PROCESS_PER_MONITOR_DPI_AWARE = 2
        if (set_awareness and SUCCEEDED(set_awareness(2))) { return; }
    }
    SetProcessDPIAware();
}

struct MonitorEnumContext
{
    const Win32DisplayData * m_display_p = nullptr;
    std::size_t m_target_index = 0;
    std::size_t m_count = 0;
    bool m_found = false;
    DisplayInfo m_result {};
};

BOOL CALLBACK monitor_enum_proc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) noexcept
{
    auto * ctx = reinterpret_cast<MonitorEnumContext *>(lparam);
    if (ctx->m_display_p and ctx->m_count == ctx->m_target_index and not ctx->m_found) {
        ctx->m_result = build_display_info(*ctx->m_display_p, monitor, static_cast<std::uint32_t>(ctx->m_count));
        ctx->m_found = true;
    }
    ++ctx->m_count;
    return TRUE;
}

struct MonitorListContext
{
    const Win32DisplayData * m_display_p = nullptr;
    std::span<DisplayInfo> m_out {};
    std::size_t m_written = 0;
};

BOOL CALLBACK monitor_list_proc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) noexcept
{
    auto * ctx = reinterpret_cast<MonitorListContext *>(lparam);
    if (ctx->m_written >= ctx->m_out.size()) { return FALSE; }
    ctx->m_out[ctx->m_written] = build_display_info(*ctx->m_display_p, monitor, static_cast<std::uint32_t>(ctx->m_written));
    ++ctx->m_written;
    return ctx->m_written < ctx->m_out.size() ? TRUE : FALSE;
}

} // namespace

BackendKind backend_kind(const PlatformDisplayStorage &) noexcept { return BackendKind::eWin32; }

std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept
{
    auto * disp = std::construct_at(reinterpret_cast<Win32DisplayData *>(storage.m_bytes));
    disp->m_host = host;
    disp->m_hinstance = GetModuleHandleW(nullptr);
    disp->m_owner_tid = GetCurrentThreadId();
    disp->m_shcore_dll = LoadLibraryW(L"shcore.dll");
    if (options.getDpiAwareness() == win::platform::DisplayOptions::DpiAwareness::ePerMonitorV2) {
        enable_process_dpi_awareness(disp->m_shcore_dll);
    }

    if (const HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        disp->m_get_dpi_for_window = reinterpret_cast<GetDpiForWindowFn>(reinterpret_cast<void *>(GetProcAddress(user32, "GetDpiForWindow")));
        disp->m_adjust_window_rect_for_dpi = reinterpret_cast<AdjustWindowRectExForDpiFn>(reinterpret_cast<void *>(GetProcAddress(user32, "AdjustWindowRectExForDpi")));
    }
    if (disp->m_shcore_dll) {
        disp->m_get_dpi_for_monitor = reinterpret_cast<GetDpiForMonitorFn>(reinterpret_cast<void *>(GetProcAddress(disp->m_shcore_dll, "GetDpiForMonitor")));
    }
    if (options.usesHighResolutionTimer()) {
        if (const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll")) {
            if (const auto create_timer = reinterpret_cast<CreateWaitableTimerExWFn>(reinterpret_cast<void *>(GetProcAddress(kernel32, "CreateWaitableTimerExW")))) {
                disp->m_waitable_timer = create_timer(nullptr, nullptr, k_create_waitable_timer_high_resolution, TIMER_ALL_ACCESS);
            }
        }
    }

    const std::uint64_t seq = s_class_sequence.fetch_add(1u, std::memory_order_relaxed);
    std::swprintf(disp->m_class_name, std::size(disp->m_class_name), L"LCFWin_%lu_%llu",
        static_cast<unsigned long>(GetCurrentProcessId()), static_cast<unsigned long long>(seq));

    WNDCLASSEXW wc {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = &win32_wnd_proc;
    wc.hInstance = disp->m_hinstance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = nullptr;
    wc.lpszClassName = disp->m_class_name;
    disp->m_class_atom = RegisterClassExW(&wc);
    if (disp->m_class_atom == 0) { display_shutdown(storage, host); return make_error_code(errc::platform_init_failed); }

    // HWND_MESSAGE wake window survives Win32 modal loops where PostThreadMessageW is dropped.
    HWND wake_hwnd = CreateWindowExW(0, disp->m_class_name, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, disp->m_hinstance, nullptr);
    if (not wake_hwnd) { display_shutdown(storage, host); return make_error_code(errc::platform_init_failed); }
    disp->m_wake_hwnd.store(wake_hwnd, std::memory_order_release);
    disp->m_initialized = true;
    return {};
}

void display_shutdown(PlatformDisplayStorage & storage, DisplayHost) noexcept
{
    auto & disp = display_of(storage);
    if (HWND wake_hwnd = disp.m_wake_hwnd.exchange(nullptr, std::memory_order_acq_rel)) { DestroyWindow(wake_hwnd); }
    if (disp.m_class_atom != 0) { UnregisterClassW(disp.m_class_name, disp.m_hinstance); disp.m_class_atom = 0; }
    if (disp.m_waitable_timer) { CloseHandle(disp.m_waitable_timer); disp.m_waitable_timer = nullptr; }
    if (disp.m_shcore_dll) { FreeLibrary(disp.m_shcore_dll); disp.m_shcore_dll = nullptr; }
    disp.m_initialized = false;
    std::destroy_at(&disp);
}

std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage & storage) noexcept
{
    HMONITOR primary = MonitorFromPoint(POINT {0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (not primary) { return std::unexpected(make_error_code(errc::display_query_failed)); }
    return build_display_info(display_of(storage), primary, 0u);
}

std::size_t get_display_count(const PlatformDisplayStorage &) noexcept
{
    MonitorEnumContext ctx {};
    EnumDisplayMonitors(nullptr, nullptr, &monitor_enum_proc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.m_count;
}

std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage & storage, std::size_t index) noexcept
{
    MonitorEnumContext ctx {.m_display_p = &display_of(storage), .m_target_index = index};
    EnumDisplayMonitors(nullptr, nullptr, &monitor_enum_proc, reinterpret_cast<LPARAM>(&ctx));
    if (not ctx.m_found) { return std::unexpected(make_error_code(errc::display_query_failed)); }
    return ctx.m_result;
}

std::span<DisplayInfo> query_displays(const PlatformDisplayStorage & storage, std::span<DisplayInfo> out) noexcept
{
    if (out.empty()) { return {}; }
    MonitorListContext ctx {.m_display_p = &display_of(storage), .m_out = out};
    EnumDisplayMonitors(nullptr, nullptr, &monitor_list_proc, reinterpret_cast<LPARAM>(&ctx));
    return out.first(ctx.m_written);
}

StepReport drive_one(PlatformDisplayStorage & storage, DisplayHost host) noexcept
{
    auto & disp = display_of(storage);
    MSG msg {};
    if (not PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { (void)host.consumeWakeFlag(); return StepReport::make_from_idle(); }
    if (msg.hwnd == disp.m_wake_hwnd.load(std::memory_order_relaxed) and msg.message == k_wm_app_wake) { (void)host.consumeWakeFlag(); return StepReport::make_from_succeeded(0u); }
    if (msg.message == WM_QUIT) { return StepReport::make_from_stopped(); }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
    return StepReport::make_from_succeeded(1u);
}

StepReport pump_events(PlatformDisplayStorage & storage, DisplayHost host, std::size_t max_count) noexcept
{
    const HWND wake_hwnd = display_of(storage).m_wake_hwnd.load(std::memory_order_relaxed);
    std::uint64_t processed = 0;
    MSG msg {};
    while (max_count == 0 or processed < max_count) {
        if (not PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { break; }
        if (msg.hwnd == wake_hwnd and msg.message == k_wm_app_wake) { (void)host.consumeWakeFlag(); continue; }
        if (msg.message == WM_QUIT) { return StepReport::make_from_stopped(processed); }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        ++processed;
    }
    if (processed == 0u) { (void)host.consumeWakeFlag(); return StepReport::make_from_idle(); }
    return StepReport::make_from_succeeded(processed);
}

bool has_pending_os_events(const PlatformDisplayStorage &) noexcept
{
    MSG msg {};
    return PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE) != FALSE;
}

std::error_code wait_until(PlatformDisplayStorage & storage, DisplayHost host, clock_t::time_point deadline) noexcept
{
    auto & disp = display_of(storage);
    if (host.consumeWakeFlag() or has_pending_os_events(storage)) { return {}; }
    // MWMO_INPUTAVAILABLE prevents hanging when a message arrived after the last PeekMessageW.
    if (deadline == clock_t::time_point::max()) {
        MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        (void)host.consumeWakeFlag();
        return {};
    }
    const auto now = clock_t::now();
    if (deadline <= now) { return {}; }
    if (disp.m_waitable_timer) {
        const auto remaining_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(deadline - now).count();
        LARGE_INTEGER due {};
        due.QuadPart = -std::max<LONGLONG>(1, (remaining_ns + 99) / 100);
        if (SetWaitableTimer(disp.m_waitable_timer, &due, 0, nullptr, nullptr, FALSE) != FALSE) {
            HANDLE handles[1] {disp.m_waitable_timer};
            MsgWaitForMultipleObjectsEx(1, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            CancelWaitableTimer(disp.m_waitable_timer);
            (void)host.consumeWakeFlag();
            return {};
        }
    }
    const auto remaining_ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
    const DWORD timeout_ms = remaining_ms >= static_cast<long long>(INFINITE - 1u)
        ? (INFINITE - 1u) : static_cast<DWORD>(std::max<long long>(1, remaining_ms));
    MsgWaitForMultipleObjectsEx(0, nullptr, timeout_ms, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    (void)host.consumeWakeFlag();
    return {};
}

void wake(PlatformDisplayStorage & storage) noexcept
{
    if (HWND wake_hwnd = display_of(storage).m_wake_hwnd.load(std::memory_order_acquire)) {
        PostMessageW(wake_hwnd, k_wm_app_wake, 0, 0);
    }
}

} // namespace lcf::win::details::platform
