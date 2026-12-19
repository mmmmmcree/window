#pragma once

#include <window/Window.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/events.h>
#include <window/utils/handle/BorrowedHandle.h>

#include <cstdint>
#include <memory>
#include <ranges>

namespace lcf::win::details {

namespace platform {

struct PlatformWindowStorage;

} // namespace platform

// Non-virtual, non-null host facade composed by backends (no inheritance or vtable dispatch).
class DisplayHost
{
public:
    explicit DisplayHost(DisplayImpl & impl) noexcept : m_impl_bh(std::addressof(impl)) {}
public:
    void pushEvent(const Event & event) const noexcept;
    void notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept;
    void storeWindowState(WindowSlotIndex slot_index, const WindowStateSnapshot & state) const noexcept;
    platform::PlatformWindowStorage * findLiveWindowStorage(WindowSlotIndex slot_index, WindowId id) const noexcept;
    platform::PlatformWindowStorage * getActiveWindowStorage(WindowSlotIndex slot_index) const noexcept;
    std::uint32_t getSlotCount() const noexcept;
    auto slotIndices() const noexcept
    {
        return std::views::iota(std::uint32_t {0u}, this->getSlotCount())
            | std::views::transform([](std::uint32_t index) noexcept { return static_cast<WindowSlotIndex>(index); });
    }
    void clearWakePending() const noexcept;
    bool takeWakePending() const noexcept;
    bool hasWakePending() const noexcept;
private:
    utils::BorrowedHandle<DisplayImpl *> m_impl_bh;
};

} // namespace lcf::win::details
