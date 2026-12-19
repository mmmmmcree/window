#include "internal/DisplayHost.h"
#include "internal/DisplayImpl.h"

namespace lcf::win::details {

void DisplayHost::pushEvent(const Event & event) const noexcept
{ m_impl_bh->pushEvent(event); }

void DisplayHost::notifyLiveResize(WindowId id, const ResizeEvent & event) const noexcept
{ m_impl_bh->notifyLiveResize(id, event); }

void DisplayHost::storeWindowState(WindowSlotIndex slot_index, const WindowStateSnapshot & state) const noexcept
{ m_impl_bh->storeWindowState(slot_index, state); }

platform::PlatformWindowStorage * DisplayHost::findLiveWindowStorage(WindowSlotIndex slot_index, WindowId id) const noexcept
{
    auto * slot_p = m_impl_bh->findLiveSlot(slot_index, id);
    if (not slot_p) { return nullptr; }
    return std::addressof(slot_p->m_platform_window_storage);
}

platform::PlatformWindowStorage * DisplayHost::getActiveWindowStorage(WindowSlotIndex slot_index) const noexcept
{ return m_impl_bh->getActiveWindowStorage(slot_index); }

std::uint32_t DisplayHost::getSlotCount() const noexcept
{ return m_impl_bh->getSlotCount(); }

void DisplayHost::clearWakePending() const noexcept
{ m_impl_bh->clearWakePending(); }

bool DisplayHost::takeWakePending() const noexcept
{ return m_impl_bh->takeWakePending(); }

bool DisplayHost::hasWakePending() const noexcept
{ return m_impl_bh->hasWakePending(); }

} // namespace lcf::win::details
