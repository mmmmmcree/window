#pragma once

#include <window/config/macros.h>

#include <cstddef>
#include <utility>

LCF_WINDOW_EXPORT
namespace lcf::win {

// Customization point for intrusive reference counting (supports incomplete Pimpl types across DLL boundaries).
template <typename T>
struct SharedHandleTraits
{
    static void addRef(T * ptr) noexcept { ptr->addRef(); }
    static void release(T * ptr) noexcept { ptr->release(); }
};

template <typename T, typename Traits = SharedHandleTraits<T>>
class SharedHandle
{
public:
    using element_t = T;
    using traits_t = Traits;
public:
    [[nodiscard]] static constexpr SharedHandle adopt(T * ptr) noexcept { return SharedHandle {ptr}; }
    [[nodiscard]] static SharedHandle retain(T * ptr) noexcept
    {
        if (ptr) { Traits::addRef(ptr); }
        return SharedHandle {ptr};
    }
public:
    constexpr ~SharedHandle() noexcept { if (m_ptr) { Traits::release(m_ptr); } }
    constexpr SharedHandle() noexcept = default;
    constexpr SharedHandle(std::nullptr_t) noexcept {}
    constexpr explicit SharedHandle(T * ptr) noexcept : m_ptr(ptr) {}
    SharedHandle(const SharedHandle & other) noexcept : m_ptr(other.m_ptr)
    {
        if (m_ptr) { Traits::addRef(m_ptr); }
    }
    constexpr SharedHandle(SharedHandle && other) noexcept : m_ptr(std::exchange(other.m_ptr, nullptr)) {}
    SharedHandle & operator=(const SharedHandle & other) noexcept
    {
        if (m_ptr == other.m_ptr) { return *this; }
        if (other.m_ptr) { Traits::addRef(other.m_ptr); }
        this->reset(other.m_ptr);
        return *this;
    }
    constexpr SharedHandle & operator=(SharedHandle && other) noexcept
    {
        if (this != &other) { this->reset(std::exchange(other.m_ptr, nullptr)); }
        return *this;
    }
    constexpr SharedHandle & operator=(std::nullptr_t) noexcept { this->reset(); return *this; }
    constexpr explicit operator bool() const noexcept { return m_ptr != nullptr; }
    constexpr bool operator==(const SharedHandle &) const noexcept = default;
    constexpr bool operator==(std::nullptr_t) const noexcept { return m_ptr == nullptr; }
public:
    constexpr void reset(T * ptr = nullptr) noexcept
    {
        T * const old = std::exchange(m_ptr, ptr);
        if (old) { Traits::release(old); }
    }
    constexpr T * detach() noexcept { return std::exchange(m_ptr, nullptr); }
    constexpr void swap(SharedHandle & other) noexcept { std::swap(m_ptr, other.m_ptr); }
    constexpr T * get() const noexcept { return m_ptr; }
    constexpr T & operator*() const noexcept { return *m_ptr; }
    constexpr T * operator->() const noexcept { return m_ptr; }
public:
    friend constexpr void swap(SharedHandle & lhs, SharedHandle & rhs) noexcept { lhs.swap(rhs); }
private:
    T * m_ptr = nullptr;
};

} // namespace lcf::win
