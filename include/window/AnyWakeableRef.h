#pragma once

#include <window/config/macros.h>
#include <window/declarations/concepts.h>

#include <concepts>
#include <memory>
#include <type_traits>

LCF_WINDOW_EXPORT
namespace lcf::win {

// Non-owning type-erased wake target notified when window events become available.
// Borrowed target must outlive the Display or be cleared before destruction.
class AnyWakeableRef
{
public:
    ~AnyWakeableRef() noexcept = default;
    AnyWakeableRef() noexcept = default;
    template <wakeable_c Wakeable>
    requires (not std::same_as<std::remove_cv_t<Wakeable>, AnyWakeableRef>) and (not std::is_const_v<Wakeable>)
    explicit AnyWakeableRef(Wakeable & wakeable) noexcept :
        m_wakeable_p(std::addressof(wakeable)),
        m_wake_f([](void * wakeable_p) noexcept { static_cast<Wakeable *>(wakeable_p)->wake(); }) {}
    AnyWakeableRef(const AnyWakeableRef &) noexcept = default;
    AnyWakeableRef(AnyWakeableRef &&) noexcept = default;
    AnyWakeableRef & operator=(const AnyWakeableRef &) noexcept = default;
    AnyWakeableRef & operator=(AnyWakeableRef &&) noexcept = default;
public:
    explicit operator bool() const noexcept { return m_wake_f != nullptr; }
    void wake() const noexcept { if (m_wake_f) { m_wake_f(m_wakeable_p); } }
private:
    void * m_wakeable_p = nullptr;
    void (*m_wake_f)(void *) noexcept = nullptr;
};

} // namespace lcf::win
