#include "internal/DisplayImpl.h"

#include <window/error.h>

#include <limits>
#include <memory>
#include <new>

namespace lcf::win::details {

namespace stdr = std::ranges;

namespace {

constexpr bool is_valid_ratio(float ratio) noexcept { return ratio > 0.0f and ratio <= 1.0f; }

constexpr bool is_valid_window_mode(WindowMode mode) noexcept
{
    switch (mode) {
        case WindowMode::eWindowed:
        case WindowMode::eMinimized:
        case WindowMode::eMaximized:
        case WindowMode::eFullscreen:
            return true;
    }
    return false;
}

constexpr bool has_valid_window_options(const WindowOptions & options) noexcept
{
    if (not is_valid_window_mode(options.getMode())) { return false; }
    if (const auto ratio = options.getSizeRatio()) {
        if (not is_valid_ratio(ratio->first) or not is_valid_ratio(ratio->second)) { return false; }
    } else if (options.getLogicalSize().isEmpty()) {
        return false;
    }
    const auto min_size = options.getMinSize();
    const auto max_size = options.getMaxSize();
    if ((min_size and min_size->isEmpty()) or (max_size and max_size->isEmpty())) { return false; }
    if (not min_size or not max_size) { return true; }
    return min_size->getWidth() <= max_size->getWidth() and min_size->getHeight() <= max_size->getHeight();
}

} // namespace

std::expected<utils::SharedHandle<DisplayImpl *>, std::error_code> DisplayImpl::create(const DisplayOptions & options) noexcept
{
    if (const errc code = validate_display_options(options); code != errc::ok) { return std::unexpected(make_error_code(code)); }
    auto & resource = options.getMemoryResource();
    utils::SharedHandle<DisplayImpl *> impl_sh {};
    try {
        std::pmr::polymorphic_allocator<DisplayImpl> alloc {std::addressof(resource)};
        impl_sh = utils::SharedHandle<DisplayImpl *>::adopt(alloc.new_object<DisplayImpl>(options, resource));
    } catch (const std::bad_alloc &) { return std::unexpected(make_error_code(errc::out_of_memory)); }
    catch (...) { return std::unexpected(make_error_code(errc::unexpected_exception)); }

    if (const auto ec = platform::display_init(impl_sh->m_platform_display_storage, impl_sh->host(), options.getPlatformOptions())) {
        impl_sh->setStateFlag(DisplayStateFlags::eShutdown);
        return std::unexpected(ec);
    }
    impl_sh->setStateFlag(DisplayStateFlags::ePlatformReady);
    return impl_sh;
}

void DisplayImpl::destroyActiveSlot(WindowSlot & slot) noexcept
{
    platform::window_destroy(m_platform_display_storage, slot.m_platform_window_storage, this->host());
    slot.m_state.reset();
    m_active_window_count.fetch_sub(1u, std::memory_order_relaxed);
}

std::error_code DisplayImpl::shutdownOnOwnerThread() noexcept
{
    if (this->hasStateFlag(DisplayStateFlags::eShutdown)) { return {}; }
    if (not this->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    if (this->setStateFlag(DisplayStateFlags::eShutdown)) { return {}; }
    if (not this->hasStateFlag(DisplayStateFlags::ePlatformReady)) { return {}; }
    for (auto & slot : m_slots) {
        if (is_valid(slot.m_active_id.exchange(WindowId::eInvalid, std::memory_order_acq_rel))) {
            this->destroyActiveSlot(slot);
        }
    }
    platform::display_shutdown(m_platform_display_storage, this->host());
    this->clearStateFlag(DisplayStateFlags::ePlatformReady);
    return {};
}

void DisplayImpl::pushEvent(const Event & event) noexcept
{
    if (not m_event_ring.push(event)) { return; }
    utils::AnyWakeableRef target {};
    {
        std::scoped_lock lock {m_wake_target_mutex};
        target = m_wake_target;
    }
    target.wake();
}

std::expected<CreatedWindow, std::error_code> DisplayImpl::createWindow(const WindowOptions & options) noexcept
{
    if (not has_valid_window_options(options)) { return std::unexpected(make_error_code(errc::invalid_argument)); }
    const auto free_it = stdr::find_if(m_slots, [](const auto & slot) noexcept {
        return not is_valid(slot.m_active_id.load(std::memory_order_relaxed));
    });
    if (free_it == m_slots.end()) { return std::unexpected(make_error_code(errc::window_limit_reached)); }
    const auto slot_index = static_cast<WindowSlotIndex>(stdr::distance(m_slots.begin(), free_it));
    std::uint32_t raw_id = 0u;
    do { raw_id = m_next_window_id.fetch_add(1u, std::memory_order_relaxed); } while (raw_id == 0u);
    const auto id = static_cast<WindowId>(raw_id);
    auto & slot = this->slotAt(slot_index);
    win::platform::WindowHandle native_handle {};
    WindowStateSnapshot initial_state {};
    // Publish id before platform create so synchronous OS messages during CreateWindowExW resolve this slot.
    slot.m_active_id.store(id, std::memory_order_release);
    if (const auto ec = platform::window_create(
            m_platform_display_storage, slot.m_platform_window_storage, this->host(),
            slot_index, id, options, native_handle, initial_state)) {
        slot.m_active_id.store(WindowId::eInvalid, std::memory_order_release);
        slot.m_state.reset();
        return std::unexpected(ec);
    }
    slot.m_state.store(initial_state);
    m_active_window_count.fetch_add(1u, std::memory_order_relaxed);
    return CreatedWindow {.m_slot_index = slot_index, .m_id = id, .m_native_handle = native_handle};
}

std::error_code DisplayImpl::destroySlot(WindowSlotIndex slot_index, WindowId id) noexcept
{
    if (this->hasStateFlag(DisplayStateFlags::eShutdown)) { return {}; }
    if (not this->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    auto & slot = this->slotAt(slot_index);
    WindowId expected = id;
    if (not slot.m_active_id.compare_exchange_strong(expected, WindowId::eInvalid, std::memory_order_acq_rel)) { return {}; }
    this->destroyActiveSlot(slot);
    return {};
}

std::error_code check_owner_display(utils::BorrowedHandle<const DisplayImpl *> impl_bh, bool reject_shutdown) noexcept
{
    if (not impl_bh or (reject_shutdown and impl_bh->hasStateFlag(DisplayStateFlags::eShutdown))) {
        return make_error_code(errc::display_not_active);
    }
    if (not impl_bh->isOwnerThread()) { return make_error_code(errc::wrong_thread); }
    return {};
}

} // namespace lcf::win::details

namespace lcf::win::utils {

void shared_handle_traits<win::details::DisplayImpl *>::retain(win::details::DisplayImpl * impl_p) noexcept
{
    impl_p->m_ref_count.fetch_add(1u, std::memory_order_relaxed);
}

void shared_handle_traits<win::details::DisplayImpl *>::release(win::details::DisplayImpl * impl_p) noexcept
{
    if (impl_p->m_ref_count.fetch_sub(1u, std::memory_order_acq_rel) == 1u) {
        auto * const resource_p = impl_p->m_resource_p;
        std::pmr::polymorphic_allocator<win::details::DisplayImpl> {resource_p}.delete_object(impl_p);
    }
}

} // namespace lcf::win::utils
