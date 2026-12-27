#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <memory_resource>
#include <ranges>
#include <set>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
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

#include "library_under_test.h"

#if !LCF_TEST_USE_MODULES
    #include <window/error.h>
    #include <window/utils/handle.h>
    #include <window/utils/storage.h>
#endif

namespace lwin = lcf::win;
namespace lwu = lcf::win::utils;
namespace stdr = std::ranges;
namespace stdv = std::views;

namespace {

template <typename Target, typename... Args>
concept can_query_storage = requires(Args... args) { lwu::storage_requirements_of<Target>(args...); };

static_assert(not can_query_storage<lwin::Display>);
static_assert(not can_query_storage<lwin::Display, std::size_t>);
static_assert(not can_query_storage<char, lwin::DisplayOptions>);
static_assert(can_query_storage<lwin::Display, lwin::DisplayOptions>);
static_assert(can_query_storage<const lwin::Display, lwin::DisplayOptions>);
static_assert(lwu::storage_requirements_of<char>(1024u).getSizeBytes() == 1024u);
static_assert(lwu::storage_requirements_of<lwin::Event>().getSizeBytes() == sizeof(lwin::Event));
static_assert(lwu::storage_requirements_of<std::uint64_t>(std::numeric_limits<std::size_t>::max()).getSizeBytes() == std::numeric_limits<std::size_t>::max());
static_assert((lwin::StorageRequirements {std::numeric_limits<std::size_t>::max() - 2u, 8u} + lwin::StorageRequirements {16u, 8u}).getSizeBytes() == std::numeric_limits<std::size_t>::max());

class CountingMemoryResource final : public std::pmr::memory_resource
{
public:
    explicit CountingMemoryResource(std::pmr::memory_resource & upstream) noexcept : m_upstream_p(&upstream) {}
    void resetCounters() noexcept { m_alloc_count.store(0, std::memory_order_relaxed); m_alloc_bytes.store(0, std::memory_order_relaxed); }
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
    void do_deallocate(void * ptr, std::size_t bytes, std::size_t alignment) override { m_upstream_p->deallocate(ptr, bytes, alignment); }
    bool do_is_equal(const std::pmr::memory_resource & other) const noexcept override { return this == &other; }
private:
    std::pmr::memory_resource * m_upstream_p = nullptr;
    std::atomic<std::size_t> m_alloc_count {0};
    std::atomic<std::size_t> m_alloc_bytes {0};
};

struct CountingWakeable
{
    void wake() noexcept { m_wakes.fetch_add(1, std::memory_order_relaxed); }

    std::atomic<int> m_wakes {0};
};

struct CountingLiveResizeHandler
{
    void operator()(lwin::WindowId id, const lwin::ResizeEvent & ev) noexcept
    {
        m_last_window_id.store(id, std::memory_order_relaxed);
        m_last_width.store(ev.getPixelSize().getWidth(), std::memory_order_relaxed);
        m_last_height.store(ev.getPixelSize().getHeight(), std::memory_order_relaxed);
        m_count.fetch_add(1, std::memory_order_relaxed);
    }

    std::atomic<int> m_count {0};
    std::atomic<lwin::WindowId> m_last_window_id {lwin::WindowId::Invalid};
    std::atomic<std::uint32_t> m_last_width {0};
    std::atomic<std::uint32_t> m_last_height {0};
};

struct IntrusiveNode
{
    void retain() noexcept { m_ref_count.fetch_add(1u, std::memory_order_relaxed); ++m_retain_calls; }
    void release() noexcept
    {
        ++m_release_calls;
        if (m_ref_count.fetch_sub(1u, std::memory_order_acq_rel) == 1u) {
            if (m_destroyed_p) { *m_destroyed_p = true; }
        }
    }

    std::atomic<std::uint32_t> m_ref_count {1u};
    int m_value = 0;
    int m_retain_calls = 0;
    int m_release_calls = 0;
    bool * m_destroyed_p = nullptr;
};

struct PolyBase
{
    virtual ~PolyBase() noexcept = default;
    void retain() noexcept { m_refs.fetch_add(1u, std::memory_order_relaxed); }
    void release() noexcept
    {
        if (m_refs.fetch_sub(1u, std::memory_order_acq_rel) == 1u) {
            if (m_destroyed_p) { *m_destroyed_p = true; }
        }
    }
    std::atomic<std::uint32_t> m_refs {1u};
    bool * m_destroyed_p = nullptr;
};

struct PolyDerived : PolyBase
{
    int m_tag = 77;
};

struct DualOwnerNode
{
    void retain() noexcept { m_refs.fetch_add(1u, std::memory_order_relaxed); }
    void release() noexcept
    {
        if (m_refs.fetch_sub(1u, std::memory_order_acq_rel) == 1u) {
            if (m_destroyed_p) { *m_destroyed_p = true; }
        }
    }
    std::atomic<std::uint32_t> m_refs {1u};
    bool * m_destroyed_p = nullptr;
};

struct DualOwnerTraits
{
    static void destroy(DualOwnerNode * ptr) noexcept { ptr->release(); }
    static void retain(DualOwnerNode * ptr) noexcept { ptr->retain(); }
    static void release(DualOwnerNode * ptr) noexcept { ptr->release(); }
};

template <typename T>
struct PolyDualTraits
{
    constexpr PolyDualTraits() noexcept = default;
    template <typename U>
    requires (not std::same_as<U, T>) and std::derived_from<U, T>
    constexpr PolyDualTraits(const PolyDualTraits<U> &) noexcept {}
    static void destroy(T * ptr) noexcept { ptr->release(); }
    static void retain(T * ptr) noexcept { ptr->retain(); }
    static void release(T * ptr) noexcept { ptr->release(); }
};

struct ParentChildNode
{
    void retain() noexcept { ++m_refs; }
    void release() noexcept
    {
        --m_refs;
        if (m_refs == 0) {
            if (m_order_p) { m_order_p->push_back(m_name); }
            m_child.reset();
        }
    }
    int m_refs = 1;
    int m_name = 0;
    std::vector<int> * m_order_p = nullptr;
    lwu::SharedHandle<ParentChildNode *> m_child {};
};

struct ReentrantNode;

struct ReentrantTraits
{
    static void destroy(ReentrantNode * node) noexcept;
};

struct ReentrantNode
{
    bool * m_seen_null_p = nullptr;
    lwu::UniqueHandle<ReentrantNode *, ReentrantTraits> * m_owner_p = nullptr;
};

void ReentrantTraits::destroy(ReentrantNode * node) noexcept
{
    if (node->m_seen_null_p and node->m_owner_p) {
        *node->m_seen_null_p = not static_cast<bool>(*node->m_owner_p);
    }
}

struct IncompleteNode;

struct IncompleteNodeCounters
{
    int m_retains = 0;
    int m_releases = 0;
};

IncompleteNodeCounters g_incomplete_counters {};

struct FakeFdHandleTraits
{
    using handle_type = int;
    using handle_traits_type = FakeFdHandleTraits;
    static constexpr bool is_nullable = false;
    static constexpr int invalid() noexcept { return -1; }
    static constexpr bool is_valid(int fd) noexcept { return fd >= 0; }
};

struct FakeFdUniqueTraits
{
    using handle_traits_type = FakeFdHandleTraits;
    static void destroy(int fd) noexcept { s_last_closed = fd; ++s_close_count; }

    static inline int s_last_closed = -1;
    static inline int s_close_count = 0;
};

struct FakePtrTraits
{
    static void destroy(int * ptr) noexcept { s_last_closed = ptr; ++s_close_count; }

    static inline int * s_last_closed = nullptr;
    static inline int s_close_count = 0;
};

// Simulated non-constexpr Win32 INVALID_HANDLE_VALUE sentinel.
struct FakeFileHandleTag {};
using FakeFileHandle = FakeFileHandleTag *;

struct FakeFileHandleTraits
{
    using handle_type = FakeFileHandle;
    using handle_traits_type = FakeFileHandleTraits;
    static constexpr bool is_dereferenceable = false;
    static FakeFileHandle invalid() noexcept { return reinterpret_cast<FakeFileHandle>(static_cast<std::uintptr_t>(-1)); }
    static bool is_valid(FakeFileHandle handle) noexcept { return handle != nullptr and handle != invalid(); }
};

struct FakeFileUniqueTraits
{
    using handle_traits_type = FakeFileHandleTraits;
    static void destroy(FakeFileHandle handle) noexcept { s_last_closed = handle; ++s_close_count; }

    static inline FakeFileHandle s_last_closed = nullptr;
    static inline int s_close_count = 0;
};

// Simulated 64-bit Vulkan non-dispatchable handle (uint64_t even on 32-bit).
enum class FakeVkBuffer : std::uint64_t { Null = 0u };
struct FakeVkDeviceTag {};
using FakeVkDevice = FakeVkDeviceTag *;
struct FakeVmaAllocatorTag {};
using FakeVmaAllocator = FakeVmaAllocatorTag *;

struct FakeVkDestroyLog
{
    FakeVkDevice m_last_device = nullptr;
    FakeVmaAllocator m_last_vma = nullptr;
    FakeVkBuffer m_last_buffer = FakeVkBuffer::Null;
    int m_vk_destroys = 0;
    int m_vma_destroys = 0;
};

FakeVkDestroyLog g_vk_log {};

struct FakeVkBufferTraits
{
    FakeVkDevice m_device = nullptr;
    const void * m_allocator = nullptr;
    void destroy(FakeVkBuffer buffer) noexcept
    {
        g_vk_log.m_last_device = m_device;
        g_vk_log.m_last_buffer = buffer;
        ++g_vk_log.m_vk_destroys;
    }
};

struct FakeVmaBufferTraits
{
    FakeVmaAllocator m_allocator = nullptr;
    void destroy(FakeVkBuffer buffer) noexcept
    {
        g_vk_log.m_last_vma = m_allocator;
        g_vk_log.m_last_buffer = buffer;
        ++g_vk_log.m_vma_destroys;
    }
};

// Non-pointer intrusive pool slot handle with stateful traits.
struct SlotHandle
{
    std::uint32_t m_index = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t m_generation = 0u;
    constexpr bool operator==(const SlotHandle &) const noexcept = default;
    constexpr auto operator<=>(const SlotHandle &) const noexcept = default;
};

struct SlotPool
{
    std::array<std::uint32_t, 4> m_refs {};
    std::array<std::uint32_t, 4> m_generations {};
    std::array<bool, 4> m_alive {};
};

struct SlotHandleTraits
{
    using handle_type = SlotHandle;
    using handle_traits_type = SlotHandleTraits;
    static constexpr bool is_nullable = false;
    static constexpr SlotHandle invalid() noexcept { return {}; }
    static constexpr bool is_valid(const SlotHandle & handle) noexcept
    { return handle.m_index != std::numeric_limits<std::uint32_t>::max(); }
};

struct PoolSharedTraits
{
    using handle_traits_type = SlotHandleTraits;
    SlotPool * m_pool_p = nullptr;
    constexpr bool operator==(const PoolSharedTraits &) const noexcept = default;
    void retain(SlotHandle handle) const noexcept
    {
        if (m_pool_p and handle.m_index < m_pool_p->m_refs.size() and m_pool_p->m_generations[handle.m_index] == handle.m_generation) {
            ++m_pool_p->m_refs[handle.m_index];
        }
    }
    void release(SlotHandle handle) const noexcept
    {
        if (m_pool_p and handle.m_index < m_pool_p->m_refs.size() and m_pool_p->m_generations[handle.m_index] == handle.m_generation) {
            if (--m_pool_p->m_refs[handle.m_index] == 0u) {
                m_pool_p->m_alive[handle.m_index] = false;
            }
        }
    }
};

// Negative-check fixtures for strict concepts.
struct NonNoexceptIsValidTraits
{
    static constexpr int invalid() noexcept { return -1; }
    static bool is_valid(int fd) { return fd >= 0; }
};

struct FunctorOnlyUniqueTraits
{
    void operator()(int *) const noexcept {}
};

struct MissingReleaseSharedTraits
{
    static void retain(int *) noexcept {}
};

struct MissingDestroyUniqueTraits {};

struct DerefNonPointerTraits
{
    static constexpr bool is_dereferenceable = true;
    static constexpr int invalid() noexcept { return -1; }
};

struct ConflictingIdentityOverrideTraits
{
    using handle_traits_type = FakeFdHandleTraits;
    static constexpr int invalid() noexcept { return -1; }
    static void destroy(int) noexcept {}
};

void plain_live_resize_fn(lwin::WindowId, const lwin::ResizeEvent &) noexcept {}

} // namespace

namespace lcf::win::utils {

template <>
struct shared_handle_traits<IncompleteNode *>
{
    static void retain(IncompleteNode *) noexcept { ++g_incomplete_counters.m_retains; }
    static void release(IncompleteNode *) noexcept { ++g_incomplete_counters.m_releases; }
};

template <>
struct handle_traits<FakeVkBuffer>
{
    using handle_type = FakeVkBuffer;
    using handle_traits_type = handle_traits;
    static constexpr bool is_dereferenceable = false;
    static constexpr bool is_nullable = true;
    static constexpr FakeVkBuffer invalid() noexcept { return FakeVkBuffer::Null; }
    static constexpr bool is_valid(FakeVkBuffer handle) noexcept { return handle != FakeVkBuffer::Null; }
};

} // namespace lcf::win::utils

namespace {

static_assert(not lwu::handle_traits_c<int, NonNoexceptIsValidTraits>);
static_assert(not lwu::handle_traits_c<int, DerefNonPointerTraits>);
static_assert(not lwu::unique_handle_traits_c<int *, FunctorOnlyUniqueTraits>);
static_assert(not lwu::unique_handle_traits_c<int *, MissingDestroyUniqueTraits>);
static_assert(not lwu::shared_handle_traits_c<int *, MissingReleaseSharedTraits>);
static_assert(not lwu::unique_handle_traits_c<int, ConflictingIdentityOverrideTraits>);
static_assert(not std::is_default_constructible_v<std::hash<lwu::BorrowedHandle<SlotHandle, SlotHandleTraits>>>);

static_assert(std::is_trivially_copyable_v<lwu::BorrowedHandle<int *>>);
static_assert(std::is_trivially_copyable_v<lwu::BorrowedHandle<int, FakeFdHandleTraits>>);
static_assert(std::is_trivially_copyable_v<lwu::BorrowedHandle<FakeVkBuffer>>);
static_assert(sizeof(lwu::BorrowedHandle<int *>) == sizeof(int *));
static_assert(sizeof(lwu::BorrowedHandle<FakeVkBuffer>) == sizeof(FakeVkBuffer));
static_assert(sizeof(lwu::SharedHandle<IntrusiveNode *>) == sizeof(void *));
static_assert(sizeof(lwu::SharedHandle<IncompleteNode *>) == sizeof(void *));
static_assert(sizeof(lwu::UniqueHandle<int, FakeFdUniqueTraits>) == sizeof(int));
static_assert(sizeof(lwu::UniqueHandle<int *, FakePtrTraits>) == sizeof(int *));
static_assert(sizeof(lwu::UniqueHandle<FakeVkBuffer, FakeVkBufferTraits>) == sizeof(FakeVkBuffer) + sizeof(FakeVkDevice) + sizeof(const void *));
static_assert(sizeof(lwu::UniqueHandle<FakeVkBuffer, FakeVmaBufferTraits>) == sizeof(FakeVkBuffer) + sizeof(FakeVmaAllocator));
static_assert(sizeof(lwu::SharedHandle<SlotHandle, PoolSharedTraits>) == sizeof(SlotHandle) + sizeof(SlotPool *));

static_assert(not std::is_convertible_v<int *, lwu::BorrowedHandle<int *>>);
static_assert(not std::is_convertible_v<int, lwu::BorrowedHandle<int, FakeFdHandleTraits>>);
static_assert(std::is_convertible_v<lwu::UniqueHandle<int *, FakePtrTraits> &, lwu::BorrowedHandle<int *>>);
static_assert(std::is_convertible_v<lwu::UniqueHandle<int *, FakePtrTraits> &, lwu::BorrowedHandle<const int *>>);
static_assert(not std::is_convertible_v<lwu::UniqueHandle<int *, FakePtrTraits> &&, lwu::BorrowedHandle<int *>>);
static_assert(not std::is_convertible_v<lwu::SharedHandle<IntrusiveNode *> &&, lwu::BorrowedHandle<IntrusiveNode *>>);
template <typename T> concept can_borrow_rvalue_c = requires(T handle) { std::move(handle).borrow(); };
template <typename T, typename Raw> concept can_reset_bare_c = requires(T handle, Raw raw) { handle.reset(raw); };
template <typename T> concept can_dereference_c = requires(T handle) { *handle; };
template <typename T> concept can_get_traits_c = requires(T handle) { handle.getTraits(); };

static_assert(not can_borrow_rvalue_c<lwu::UniqueHandle<int *, FakePtrTraits>>);
static_assert(not can_borrow_rvalue_c<lwu::SharedHandle<IntrusiveNode *>>);

static_assert(not std::is_convertible_v<lwu::BorrowedHandle<int *>, lwu::BorrowedHandle<void *>>);
static_assert(not std::is_convertible_v<lwu::BorrowedHandle<int, FakeFdHandleTraits>, lwu::BorrowedHandle<int>>);
static_assert(not std::equality_comparable_with<lwu::UniqueHandle<int, FakeFdUniqueTraits>, lwu::BorrowedHandle<int>>);

static_assert(not std::is_constructible_v<lwu::SharedHandle<IntrusiveNode *>, IntrusiveNode *>);
static_assert(not can_reset_bare_c<lwu::SharedHandle<IntrusiveNode *>, IntrusiveNode *>);

static_assert(std::same_as<lwu::UniqueHandle<FakeVkBuffer, FakeVkBufferTraits>::borrowed_t, lwu::BorrowedHandle<FakeVkBuffer>>);
static_assert(std::same_as<lwu::UniqueHandle<FakeVkBuffer, FakeVmaBufferTraits>::borrowed_t, lwu::BorrowedHandle<FakeVkBuffer>>);

static_assert(not std::is_constructible_v<lwu::UniqueHandle<int, FakeFdUniqueTraits>, std::nullptr_t>);
static_assert(not can_dereference_c<lwu::BorrowedHandle<FakeVkBuffer>>);
static_assert(not can_dereference_c<lwu::UniqueHandle<FakeVkBuffer, FakeVkBufferTraits>>);
static_assert(not can_dereference_c<lwu::UniqueHandle<FakeFileHandle, FakeFileUniqueTraits>>);
static_assert(not can_dereference_c<lwu::BorrowedHandle<void *>>);
static_assert(std::same_as<decltype(*std::declval<const lwu::BorrowedHandle<int *> &>()), int &>);
static_assert(std::same_as<decltype(*std::declval<const lwu::BorrowedHandle<const int *> &>()), const int &>);
static_assert(std::is_convertible_v<lwu::BorrowedHandle<PolyDerived *> &&, lwu::BorrowedHandle<PolyBase *>>);
static_assert(not can_get_traits_c<lwu::UniqueHandle<int *, FakePtrTraits>>);
static_assert(not can_get_traits_c<lwu::SharedHandle<IntrusiveNode *>>);

static_assert(std::is_constructible_v<lwu::BorrowedHandle<FakeVkBuffer>, std::nullptr_t>);
static_assert(std::is_constructible_v<lwu::UniqueHandle<FakeVkBuffer, FakeVkBufferTraits>, std::nullptr_t, FakeVkBufferTraits>);

static_assert(std::is_convertible_v<lwu::SharedHandle<IncompleteNode *> &, lwu::BorrowedHandle<const IncompleteNode *>>);

} // namespace

TEST(PublicApi, ConceptsStorageEventsAndOptions)
{
    static_assert(lwin::wakeable_c<lwin::Display>);
    static_assert(lwin::wakeable_c<lwu::AnyWakeableRef>);
    static_assert(lwin::event_source_c<lwin::Display>);
    static_assert(lwin::wakeable_c<CountingWakeable>);
    static_assert(lwin::live_resize_handler_c<CountingLiveResizeHandler>);
    static_assert(std::is_trivially_copyable_v<lwin::Event>);
    static_assert(std::is_trivially_copyable_v<lwin::WindowStateSnapshot>);
    static_assert(std::is_aggregate_v<lwin::PixelSize>);
    static_assert(std::is_aggregate_v<lwin::LogicalSize>);
    static_assert(std::is_aggregate_v<lwin::MonitorInfo>);
    static_assert(std::is_aggregate_v<lwin::WindowStateSnapshot>);
    static_assert(std::is_aggregate_v<lwin::ResizeEvent>);
    static_assert(std::is_aggregate_v<lwin::KeyPressedEvent>);
    static_assert(std::is_aggregate_v<lwin::TextInputEvent>);
    static_assert(std::is_trivially_copyable_v<lwin::TextInputEvent>);
    static_assert(std::is_aggregate_v<lwin::CursorMoveEvent>);
    static_assert(std::is_aggregate_v<lwin::CursorEnterEvent>);
    static_assert(std::is_aggregate_v<lwin::CursorLeaveEvent>);
    static_assert(std::is_aggregate_v<lwin::WindowModeChangedEvent>);
    static_assert(lwin::WindowModeChangedEvent {.m_mode = lwin::EWindowMode::Fullscreen}.getMode() == lwin::EWindowMode::Fullscreen);
    static_assert(std::is_aggregate_v<lwin::RawMouseDeltaEvent>);
    static_assert(std::is_aggregate_v<lwin::MouseButtonPressedEvent>);
    static_assert(std::is_aggregate_v<lwin::Event>);
    static_assert(sizeof(lwin::KeyPressedEvent) == 8u);
    static_assert(sizeof(lwin::TextInputEvent) == 24u);
    static_assert(sizeof(lwin::RawMouseDeltaEvent) == 12u);
    static_assert(sizeof(lwin::MouseButtonPressedEvent) == 12u);
    static_assert(sizeof(lwin::Event) == 40u);
    static_assert(sizeof(lwin::Display) == sizeof(void *));
    static_assert(std::is_enum_v<lwin::WindowId>);
    static_assert(not lwin::is_valid(lwin::WindowId::Invalid));
    static_assert(stdr::input_range<lwu::EventDrainView>);
    static_assert(stdr::view<lwu::EventDrainView>);
    static_assert(stdr::borrowed_range<lwu::EventDrainView>);
    static_assert(stdr::contiguous_range<decltype(std::declval<lwin::Display &>().drainEvents(std::declval<std::span<lwin::Event>>()))>);
    static_assert(stdr::contiguous_range<decltype(std::declval<const lwin::Display &>().queryMonitors(std::declval<std::span<lwin::MonitorInfo>>()))>);

    constexpr auto flags = lwin::EWindowFlags::Resizable | lwin::EWindowFlags::Hidden;
    static_assert(lwu::has_flags(flags, lwin::EWindowFlags::Resizable));
    static_assert(lwu::has_flags(flags, lwin::EWindowFlags::Hidden));
    static_assert(not lwu::has_flags(flags, lwin::EWindowFlags::Borderless));
    static_assert(lwu::has_any_flags(flags, lwin::EWindowFlags::Hidden | lwin::EWindowFlags::Borderless));
    static_assert(lwin::to_mouse_button_flag(lwin::EMouseButton::Right) == lwin::EMouseButtonFlags::Right);
    static_assert(lwin::DisplayOptions {}.getMaxWindows() == lwin::config::k_default_max_windows);
    static_assert(lwin::DisplayOptions {}.getFlags() == lwin::EDisplayFlags::None);
    static_assert(lwin::config::k_default_window_logical_size == lwin::LogicalSize {1280u, 720u});
    static_assert(lwin::WindowOptions {}.setTitle("demo").getTitle() == "demo");
    static_assert(lwin::WindowOptions {}.getMode() == lwin::config::k_default_window_mode);
    static_assert(lwin::WindowOptions {}.setMode(lwin::EWindowMode::Maximized).getMode() == lwin::EWindowMode::Maximized);
    static_assert(lwin::WindowStateSnapshot {}.getMode() == lwin::EWindowMode::Windowed);
    static_assert(not lwin::WindowStateSnapshot {}.isMinimized() and not lwin::WindowStateSnapshot {}.isMaximized() and not lwin::WindowStateSnapshot {}.isFullscreen());
    static_assert(lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Minimized}.isMinimized()
        and not lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Minimized}.isMaximized()
        and not lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Minimized}.isFullscreen());
    static_assert(lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Maximized}.isMaximized()
        and not lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Maximized}.isMinimized()
        and not lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Maximized}.isFullscreen());
    static_assert(lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Fullscreen}.isFullscreen()
        and not lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Fullscreen}.isMinimized()
        and not lwin::WindowStateSnapshot {.m_window_mode = lwin::EWindowMode::Fullscreen}.isMaximized());
    static_assert(not lwin::WindowOptions {}.setMinSize({100u, 100u}).clearMinSize().getMinSize().has_value());
    static_assert(not lwin::WindowOptions {}.setMaxSize({800u, 600u}).clearMaxSize().getMaxSize().has_value());

    constexpr lwin::TextInputEvent text_a {.m_utf8 = {'o', 'k', 'X'}, .m_length = 2u};
    constexpr lwin::TextInputEvent text_b {.m_utf8 = {'o', 'k', 'Y'}, .m_length = 2u};
    static_assert(text_a == text_b);
    static_assert(lwin::Event {.m_window_id = static_cast<lwin::WindowId>(1u), .m_payload = text_a}
        == lwin::Event {.m_window_id = static_cast<lwin::WindowId>(1u), .m_payload = text_b});

    EXPECT_TRUE(lwin::WindowOptions {}.getTitle().empty());
    EXPECT_EQ(lwin::WindowOptions {}.setTitle("demo").getTitle(), "demo");
    const lwin::DisplayOptions opts {};
    EXPECT_EQ(std::addressof(opts.getMemoryResource()), std::pmr::get_default_resource());
    EXPECT_EQ(opts.getFlags(), lwin::EDisplayFlags::None);
    EXPECT_GT(lwu::storage_requirements_of<lwin::Display>(opts).getSizeBytes(), 0u);
    EXPECT_EQ(lwu::storage_requirements_of<const lwin::Display>(opts), lwu::storage_requirements_of<lwin::Display>(opts));
    EXPECT_TRUE(lwu::storage_requirements_of<lwin::Display>(lwin::DisplayOptions {}.setMaxWindows(0u)).isEmpty());
    EXPECT_TRUE(lwu::storage_requirements_of<lwin::Display>(lwin::DisplayOptions {}.setEventQueueCapacity(0u)).isEmpty());
    static_assert((lwin::StorageRequirements {16u, 8u} + lwin::StorageRequirements {4u, 0u}).getSizeBytes() == 20u);
    static_assert(lwin::StorageRequirements {}.isEmpty());

    CountingWakeable wake_probe {};
    lwu::AnyWakeableRef wake_ref = wake_probe;
    EXPECT_TRUE(static_cast<bool>(wake_ref));
    EXPECT_EQ(wake_ref, lwu::AnyWakeableRef {wake_probe});
    EXPECT_FALSE(static_cast<bool>(lwu::AnyWakeableRef {nullptr}));
    wake_ref.reset();
    EXPECT_FALSE(static_cast<bool>(wake_ref));

    static_assert(std::is_trivially_copyable_v<lwin::platform::WindowHandle>);
    static_assert(not lwin::platform::is_valid(lwin::platform::WindowHandle {}));
#if defined(_WIN32)
    static_assert(std::is_aggregate_v<lwin::platform::WindowHandle>);
    static_assert(sizeof(lwin::platform::WindowHandle) == 16u);
    static_assert(sizeof(lwin::Window) == 32u);
    static_assert(lwin::platform::DisplayOptions {}.getDpiAwareness() == lwin::platform::DisplayOptions::EDpiAwareness::PerMonitorV2);
    static_assert(lwin::platform::DisplayOptions {}.isUsingHighResolutionTimer());
    static_assert(not lwin::DisplayOptions {}.setPlatformOptions(
        lwin::platform::DisplayOptions {}.setHighResolutionTimer(false).setDpiAwareness(lwin::platform::DisplayOptions::EDpiAwareness::RespectExisting))
        .getPlatformOptions().isUsingHighResolutionTimer());
#elif defined(__linux__)
    static_assert(std::is_aggregate_v<lwin::platform::XcbWindowHandle>);
    static_assert(std::is_aggregate_v<lwin::platform::WaylandWindowHandle>);
    static_assert(sizeof(lwin::platform::WindowHandle) == 24u);
    static_assert(sizeof(lwin::Window) == 40u);
    static_assert(lwin::platform::DisplayOptions {}.getBackendPreference() == lwin::platform::DisplayOptions::EBackendPreference::Auto);
    static_assert(lwin::DisplayOptions {}.setPlatformOptions(
        lwin::platform::DisplayOptions {}.setBackendPreference(lwin::platform::DisplayOptions::EBackendPreference::XcbOnly))
        .getPlatformOptions().getBackendPreference() == lwin::platform::DisplayOptions::EBackendPreference::XcbOnly);
#elif defined(__APPLE__)
    static_assert(std::is_aggregate_v<lwin::platform::WindowHandle>);
    static_assert(sizeof(lwin::platform::WindowHandle) == 24u);
    static_assert(sizeof(lwin::Window) == 40u);
    static_assert(lwin::platform::DisplayOptions {}.getActivationPolicy() == lwin::platform::DisplayOptions::EActivationPolicy::Regular);
    static_assert(lwin::platform::WindowOptions {}.getFullscreenStyle() == lwin::platform::WindowOptions::EFullscreenStyle::Borderless);
#endif
}

TEST(SmartHandles, SharedHandleValueSemanticsAndSafetyInvariants)
{
    bool destroyed = false;
    IntrusiveNode node {.m_value = 42, .m_destroyed_p = &destroyed};
    {
        auto h1 = lwu::SharedHandle<IntrusiveNode *>::adopt(&node);
        EXPECT_TRUE(static_cast<bool>(h1));
        EXPECT_NE(h1, nullptr);
        EXPECT_EQ(h1.get(), &node);
        EXPECT_EQ((*h1).m_value, 42);
        EXPECT_EQ(h1->m_value, 42);
        EXPECT_EQ(node.m_retain_calls, 0);
        EXPECT_EQ(node.m_release_calls, 0);

        auto h2 = h1;
        EXPECT_EQ(h1, h2);
        EXPECT_EQ(node.m_ref_count.load(), 2u);
        EXPECT_EQ(node.m_retain_calls, 1);

        auto h3 = std::move(h2);
        EXPECT_FALSE(static_cast<bool>(h2));
        EXPECT_EQ(h2, nullptr);
        EXPECT_EQ(h3, h1);
        EXPECT_EQ(node.m_retain_calls, 1);
        EXPECT_EQ(node.m_release_calls, 0);

        // Copy-assigning same target skips redundant retain/release.
        h1 = h3;
        EXPECT_EQ(node.m_retain_calls, 1);
        EXPECT_EQ(node.m_release_calls, 0);

        // Move-assigning same target must release one reference (2 -> 1).
        h1 = std::move(h3);
        EXPECT_FALSE(static_cast<bool>(h3));
        EXPECT_EQ(node.m_ref_count.load(), 1u);
        EXPECT_EQ(node.m_release_calls, 1);

        // Borrowed -> Shared via explicit retain.
        lwu::BorrowedHandle<IntrusiveNode *> borrowed = h1;
        EXPECT_EQ(borrowed, h1);
        auto h4 = lwu::SharedHandle<IntrusiveNode *>::retain(borrowed);
        EXPECT_EQ(node.m_ref_count.load(), 2u);
        EXPECT_EQ(node.m_retain_calls, 2);

        // Detach relinquishes without releasing; adopt re-claims cleanly.
        IntrusiveNode * raw = h4.detach();
        EXPECT_EQ(raw, &node);
        EXPECT_FALSE(static_cast<bool>(h4));
        EXPECT_EQ(node.m_release_calls, 1);
        h4.reset(lwu::adopt_handle, raw);
        h4 = nullptr;
        EXPECT_EQ(node.m_ref_count.load(), 1u);
        EXPECT_FALSE(destroyed);

        // Const borrowing works cleanly.
        lwu::BorrowedHandle<const IntrusiveNode *> const_borrowed = h1;
        EXPECT_EQ(const_borrowed.get(), &node);
        EXPECT_EQ(const_borrowed, h1);
    }
    EXPECT_TRUE(destroyed);
    EXPECT_EQ(node.m_ref_count.load(), 0u);

    // Parent -> child copy assignment must retain child before releasing parent.
    std::vector<int> destroy_order {};
    ParentChildNode child {.m_refs = 1, .m_name = 2, .m_order_p = &destroy_order};
    ParentChildNode parent {.m_refs = 1, .m_name = 1, .m_order_p = &destroy_order};
    parent.m_child = lwu::SharedHandle<ParentChildNode *>::adopt(&child);
    {
        auto root = lwu::SharedHandle<ParentChildNode *>::adopt(&parent);
        root = root->m_child;
        EXPECT_EQ(root.get(), &child);
        EXPECT_EQ(child.m_refs, 1);
        EXPECT_EQ(destroy_order.size(), 1u);
        EXPECT_EQ(destroy_order[0], 1);
    }
    ASSERT_EQ(destroy_order.size(), 2u);
    EXPECT_EQ(destroy_order[1], 2);

    // Polymorphic upcast Derived* -> Base* (virtual destructor required).
    bool poly_destroyed = false;
    PolyDerived derived {};
    derived.m_destroyed_p = &poly_destroyed;
    {
        auto d = lwu::SharedHandle<PolyDerived *>::adopt(&derived);
        lwu::SharedHandle<PolyBase *> b = d;
        EXPECT_EQ(b, d);
        EXPECT_EQ(derived.m_refs.load(), 2u);
    }
    EXPECT_TRUE(poly_destroyed);

    // Zero-refcount Unique -> Shared promotion when traits satisfy both contracts.
    bool dual_destroyed = false;
    DualOwnerNode dual {.m_refs = 1u, .m_destroyed_p = &dual_destroyed};
    {
        lwu::UniqueHandle<DualOwnerNode *, DualOwnerTraits> unique {&dual};
        auto shared = lwu::SharedHandle<DualOwnerNode *, DualOwnerTraits>::adopt(std::move(unique));
        EXPECT_FALSE(static_cast<bool>(unique));
        EXPECT_TRUE(static_cast<bool>(shared));
        EXPECT_EQ(dual.m_refs.load(), 1u);
    }
    EXPECT_TRUE(dual_destroyed);

    bool poly_promoted_destroyed = false;
    PolyDerived poly_promoted_target {};
    poly_promoted_target.m_destroyed_p = &poly_promoted_destroyed;
    {
        lwu::UniqueHandle<PolyDerived *, PolyDualTraits<PolyDerived>> derived_unique {&poly_promoted_target};
        auto base_shared = lwu::SharedHandle<PolyBase *, PolyDualTraits<PolyBase>>::adopt(std::move(derived_unique));
        EXPECT_FALSE(static_cast<bool>(derived_unique));
        EXPECT_TRUE(static_cast<bool>(base_shared));
        EXPECT_EQ(poly_promoted_target.m_refs.load(), 1u);
    }
    EXPECT_TRUE(poly_promoted_destroyed);

    // Incomplete type specialization works without full definition.
    g_incomplete_counters = {};
    auto * fake_ptr = reinterpret_cast<IncompleteNode *>(static_cast<std::uintptr_t>(0x1000u));
    {
        auto inc1 = lwu::SharedHandle<IncompleteNode *>::adopt(fake_ptr);
        auto inc2 = inc1;
        auto inc3 = std::move(inc2);
        EXPECT_EQ(g_incomplete_counters.m_retains, 1);
        EXPECT_EQ(g_incomplete_counters.m_releases, 0);
        EXPECT_EQ(inc3.get(), fake_ptr);
    }
    EXPECT_EQ(g_incomplete_counters.m_releases, 2);
}

TEST(SmartHandles, StatefulVulkanNonPointerPoolAndSentinels)
{
    g_vk_log = {};
    FakeVkDevice device_a = reinterpret_cast<FakeVkDevice>(static_cast<std::uintptr_t>(0x10u));
    FakeVmaAllocator vma_a = reinterpret_cast<FakeVmaAllocator>(static_cast<std::uintptr_t>(0x20u));
    const auto buf1 = static_cast<FakeVkBuffer>(100u);
    const auto buf2 = static_cast<FakeVkBuffer>(200u);
    {
        lwu::UniqueHandle<FakeVkBuffer, FakeVkBufferTraits> vk_buf {buf1, FakeVkBufferTraits {.m_device = device_a}};
        lwu::UniqueHandle<FakeVkBuffer, FakeVmaBufferTraits> vma_buf {buf2, FakeVmaBufferTraits {.m_allocator = vma_a}};
        lwu::BorrowedHandle<FakeVkBuffer> b1 = vk_buf.borrow();
        lwu::BorrowedHandle<FakeVkBuffer> b2 = vma_buf;
        EXPECT_TRUE(static_cast<bool>(b1));
        EXPECT_NE(b1, nullptr);
        EXPECT_EQ(b1, vk_buf);
        EXPECT_EQ(b2, vma_buf);
        EXPECT_LT(b1, b2);
        EXPECT_NE(vk_buf, vma_buf);

        const auto create_fake_buffer = [](FakeVkBuffer * out, bool succeed, FakeVkBuffer value) {
            if (succeed) { *out = value; }
        };
        create_fake_buffer(vk_buf.put(), true, static_cast<FakeVkBuffer>(300u));
        EXPECT_EQ(g_vk_log.m_vk_destroys, 1);
        EXPECT_EQ(g_vk_log.m_last_device, device_a);
        EXPECT_EQ(g_vk_log.m_last_buffer, buf1);
        EXPECT_EQ(vk_buf.get(), static_cast<FakeVkBuffer>(300u));

        create_fake_buffer(lwu::adopt_out(vma_buf), false, static_cast<FakeVkBuffer>(400u));
        EXPECT_EQ(g_vk_log.m_vma_destroys, 1);
        EXPECT_FALSE(static_cast<bool>(vma_buf));
        EXPECT_EQ(vma_buf, nullptr);
        EXPECT_TRUE(lwu::BorrowedHandle<FakeVkBuffer> {} == nullptr);
        create_fake_buffer(lwu::adopt_out(vma_buf), true, static_cast<FakeVkBuffer>(400u));
        EXPECT_EQ(vma_buf.get(), static_cast<FakeVkBuffer>(400u));
    }
    EXPECT_EQ(g_vk_log.m_vk_destroys, 2);
    EXPECT_EQ(g_vk_log.m_vma_destroys, 2);
    EXPECT_EQ(g_vk_log.m_last_device, device_a);
    EXPECT_EQ(g_vk_log.m_last_vma, vma_a);

    SlotPool pool {};
    pool.m_refs[1] = 1u;
    pool.m_generations[1] = 3u;
    pool.m_alive[1] = true;
    const SlotHandle slot {.m_index = 1u, .m_generation = 3u};
    {
        auto s1 = lwu::SharedHandle<SlotHandle, PoolSharedTraits>::adopt(slot, PoolSharedTraits {&pool});
        auto s2 = s1;
        EXPECT_EQ(pool.m_refs[1], 2u);
        auto b = s1.borrow();
        EXPECT_EQ(b, s2);
        s1 = std::move(s2);
        EXPECT_EQ(pool.m_refs[1], 1u);
        EXPECT_TRUE(pool.m_alive[1]);

        SlotHandle * raw_out = s1.put();
        EXPECT_FALSE(pool.m_alive[1]);
        EXPECT_FALSE(static_cast<bool>(s1));
        pool.m_refs[2] = 1u;
        pool.m_generations[2] = 7u;
        pool.m_alive[2] = true;
        *raw_out = SlotHandle {.m_index = 2u, .m_generation = 7u};
        EXPECT_TRUE(static_cast<bool>(s1));
    }
    EXPECT_FALSE(pool.m_alive[2]);

    FakeFdUniqueTraits::s_last_closed = -1;
    FakeFdUniqueTraits::s_close_count = 0;
    {
        lwu::UniqueHandle<int, FakeFdUniqueTraits> empty {};
        EXPECT_FALSE(static_cast<bool>(empty));
        EXPECT_EQ(empty.get(), -1);
        lwu::UniqueHandle<int, FakeFdUniqueTraits> stdin_fd {0};
        EXPECT_TRUE(static_cast<bool>(stdin_fd));
        stdin_fd.reset(stdin_fd.get());
        EXPECT_EQ(FakeFdUniqueTraits::s_close_count, 0);
        const int detached = stdin_fd.detach();
        EXPECT_EQ(detached, 0);
        EXPECT_FALSE(static_cast<bool>(stdin_fd));
        stdin_fd.reset(11);
    }
    EXPECT_EQ(FakeFdUniqueTraits::s_close_count, 1);
    EXPECT_EQ(FakeFdUniqueTraits::s_last_closed, 11);

    FakeFileUniqueTraits::s_last_closed = nullptr;
    FakeFileUniqueTraits::s_close_count = 0;
    {
        lwu::UniqueHandle<FakeFileHandle, FakeFileUniqueTraits> invalid_def {};
        lwu::UniqueHandle<FakeFileHandle, FakeFileUniqueTraits> null_h {nullptr};
        EXPECT_FALSE(static_cast<bool>(invalid_def));
        EXPECT_FALSE(static_cast<bool>(null_h));
        EXPECT_EQ(invalid_def, nullptr);
        EXPECT_EQ(null_h, nullptr);
        EXPECT_TRUE(invalid_def == nullptr);
        auto * real_h = reinterpret_cast<FakeFileHandle>(static_cast<std::uintptr_t>(0x1234u));
        lwu::UniqueHandle<FakeFileHandle, FakeFileUniqueTraits> valid_h {real_h};
        EXPECT_TRUE(static_cast<bool>(valid_h));
        EXPECT_NE(valid_h, nullptr);
    }
    EXPECT_EQ(FakeFileUniqueTraits::s_close_count, 1);

    bool saw_empty_during_destroy = false;
    lwu::UniqueHandle<ReentrantNode *, ReentrantTraits> reentrant_owner {};
    ReentrantNode reentrant_node {.m_seen_null_p = &saw_empty_during_destroy, .m_owner_p = &reentrant_owner};
    reentrant_owner.reset(&reentrant_node);
    reentrant_owner.reset();
    EXPECT_TRUE(saw_empty_during_destroy);

    int a = 1;
    int b = 2;
    lwu::UniqueHandle<int *, FakePtrTraits> ua {&a};
    lwu::BorrowedHandle<int *> ba = ua;
    lwu::BorrowedHandle<int *> bb {&b};
    std::unordered_set<lwu::BorrowedHandle<int *>> hashed {};
    hashed.insert(ba);
    hashed.insert(bb);
    EXPECT_TRUE(hashed.contains(ba));
    EXPECT_EQ(hashed.size(), 2u);
    std::set<lwu::BorrowedHandle<int *>> ordered {bb, ba};
    EXPECT_EQ(ordered.size(), 2u);
    const auto unique_hash = std::hash<lwu::UniqueHandle<int *, FakePtrTraits>> {}(ua);
    const auto borrowed_hash = std::hash<lwu::BorrowedHandle<int *>> {}(ba);
    EXPECT_EQ(unique_hash, borrowed_hash);
}

TEST(Error, CustomErrorCategoryAndCodes)
{
    const auto ok_ec = lwin::make_error_code(lwin::errc::ok);
    EXPECT_FALSE(static_cast<bool>(ok_ec));
    EXPECT_EQ(ok_ec.message(), "success");

    const auto ec = lwin::make_error_code(lwin::errc::wrong_thread);
    EXPECT_TRUE(static_cast<bool>(ec));
    EXPECT_EQ(ec, lwin::errc::wrong_thread);
    EXPECT_STREQ(ec.category().name(), "lcf.window");
    EXPECT_FALSE(ec.message().empty());
    EXPECT_NE(ec, lwin::make_error_code(lwin::errc::window_limit_reached));
}

TEST(Options, RejectsInvalidLimitsAndArguments)
{
    EXPECT_EQ(lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(0u)).error(), lwin::errc::invalid_window_limit);
    EXPECT_EQ(lwin::make_display(lwin::DisplayOptions {}.setEventQueueCapacity(0u)).error(), lwin::errc::invalid_queue_capacity);
    if constexpr (sizeof(std::size_t) > sizeof(std::uint32_t)) {
        const auto too_large = static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) + 1u;
        EXPECT_EQ(lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(too_large)).error(), lwin::errc::invalid_window_limit);
        EXPECT_EQ(lwin::make_display(lwin::DisplayOptions {}.setEventQueueCapacity(too_large)).error(), lwin::errc::invalid_queue_capacity);
    }

#if defined(_WIN32)
    auto disp_exp = lwin::make_display();
    ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
    auto & disp = *disp_exp;
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setLogicalSize({0u, 100u})).error(), lwin::errc::invalid_argument);
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setSizeRatio(0.0f, 0.5f)).error(), lwin::errc::invalid_argument);
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setSizeRatio(1.2f, 0.5f)).error(), lwin::errc::invalid_argument);
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setMinSize({0u, 100u})).error(), lwin::errc::invalid_argument);
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setMaxSize({100u, 0u})).error(), lwin::errc::invalid_argument);
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setMinSize({400u, 300u}).setMaxSize({200u, 300u})).error(), lwin::errc::invalid_argument);
    EXPECT_EQ(disp.createWindow(lwin::WindowOptions {}.setMode(static_cast<lwin::EWindowMode>(99))).error(), lwin::errc::invalid_argument);
#endif
}

#if defined(_WIN32)

TEST(Memory, FixedPmrResourceZeroSteadyStateAllocationsAndOom)
{
    {
        std::array<std::byte, 64> tiny {};
        std::pmr::monotonic_buffer_resource tiny_pool {tiny.data(), tiny.size(), std::pmr::null_memory_resource()};
        lwin::DisplayOptions tiny_opts;
        tiny_opts.setMaxWindows(4).setEventQueueCapacity(32).setMemoryResource(tiny_pool);
        auto res = lwin::make_display(tiny_opts);
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error(), lwin::errc::out_of_memory);
    }

    lwin::DisplayOptions options;
    options.setMaxWindows(4).setEventQueueCapacity(64);
    const auto req = lwu::storage_requirements_of<lwin::Display>(options);
    ASSERT_GT(req.getSizeBytes(), 0u);

    std::vector<std::byte> storage(req.getSizeBytes() + req.getAlignment());
    std::pmr::monotonic_buffer_resource pool {storage.data(), storage.size(), std::pmr::null_memory_resource()};
    CountingMemoryResource counting {pool};
    options.setMemoryResource(counting);

    {
        auto disp_exp = lwin::make_display(options);
        ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
        auto disp = std::move(*disp_exp);
        EXPECT_GT(counting.getAllocCount(), 0u);
        counting.resetCounters();

        auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("PMR 固定内存测试窗口").setLogicalSize({320u, 240u}).addFlags(lwin::EWindowFlags::Hidden));
        ASSERT_TRUE(win_exp.has_value()) << win_exp.error().message();
        auto win = std::move(*win_exp);

        EXPECT_FALSE(static_cast<bool>(win.setTitle({})));
        EXPECT_FALSE(static_cast<bool>(win.setTitle("更新后的 UTF-8 标题")));
        EXPECT_FALSE(static_cast<bool>(win.setLogicalSize({400u, 300u})));
        EXPECT_FALSE(static_cast<bool>(win.setPosition({50, 60})));
        EXPECT_FALSE(static_cast<bool>(win.setResizable(false)));
        EXPECT_FALSE(static_cast<bool>(win.setBorderless(true)));
        EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::ECursorMode::Hidden)));
        EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::ECursorMode::Normal)));

        (void)disp.dispatchOsEvents();
        std::array<lwin::Event, 16> batch {};
        disp.drainEvents(batch);
        EXPECT_FALSE(static_cast<bool>(win.destroy()));
        EXPECT_EQ(counting.getAllocCount(), 0u);
        EXPECT_EQ(counting.getAllocBytes(), 0u);
    }

    // Exact aligned byte budget with zero slack (odd capacity tests inter-allocation alignment padding).
    const auto verify_exact_budget = [](std::size_t max_win, std::size_t cap) {
        lwin::DisplayOptions opts;
        opts.setMaxWindows(max_win).setEventQueueCapacity(cap);
        const auto exact_req = lwu::storage_requirements_of<lwin::Display>(opts);
        ASSERT_GT(exact_req.getSizeBytes(), 0u);
        ASSERT_GT(exact_req.getAlignment(), 0u);

        std::vector<std::byte> raw(exact_req.getSizeBytes() + exact_req.getAlignment());
        void * aligned_p = raw.data();
        std::size_t space = raw.size();
        ASSERT_NE(std::align(exact_req.getAlignment(), exact_req.getSizeBytes(), aligned_p, space), nullptr);

        {
            std::pmr::monotonic_buffer_resource exact_pool {aligned_p, exact_req.getSizeBytes(), std::pmr::null_memory_resource()};
            auto ok_opts = opts;
            ok_opts.setMemoryResource(exact_pool);
            auto ok_disp = lwin::make_display(ok_opts);
            ASSERT_TRUE(ok_disp.has_value()) << ok_disp.error().message();
        }
        {
            std::pmr::monotonic_buffer_resource short_pool {aligned_p, exact_req.getSizeBytes() - 1u, std::pmr::null_memory_resource()};
            auto oom_opts = opts;
            oom_opts.setMemoryResource(short_pool);
            auto oom_disp = lwin::make_display(oom_opts);
            ASSERT_FALSE(oom_disp.has_value());
            EXPECT_EQ(oom_disp.error(), lwin::errc::out_of_memory);
        }
    };
    verify_exact_budget(1u, 1u);
    verify_exact_budget(3u, 7u);
}

TEST(Win32, DisplayQueriesAndMultiWindowSlotRecycling)
{
    auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(2).setEventQueueCapacity(32));
    ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
    auto disp = std::move(*disp_exp);

    EXPECT_EQ(disp.getBackendKind(), lwin::EBackendKind::Win32);
    EXPECT_TRUE(disp.isOwnerThread());
    EXPECT_EQ(disp.getMaxWindowCount(), 2u);
    EXPECT_EQ(disp.getActiveWindowCount(), 0u);

    const auto primary = disp.getPrimaryMonitor();
    ASSERT_TRUE(primary.has_value()) << primary.error().message();
    EXPECT_TRUE(primary->isPrimary());
    const auto [prim_w, prim_h] = primary->getPixelSize();
    EXPECT_GT(prim_w, 0u);
    EXPECT_GT(prim_h, 0u);
    EXPECT_GT(primary->getContentScale().getX(), 0.0f);

    const std::size_t count = disp.getMonitorCount();
    EXPECT_GE(count, 1u);
    EXPECT_TRUE(disp.getMonitor(0).has_value());
    const auto oob_display = disp.getMonitor(count + 5);
    ASSERT_FALSE(oob_display.has_value());
    EXPECT_EQ(oob_display.error(), lwin::errc::invalid_argument);

    std::array<lwin::MonitorInfo, 16> monitors_buf {};
    const auto monitors = disp.queryMonitors(monitors_buf);
    EXPECT_EQ(monitors.size(), std::min(count, monitors_buf.size()));
    EXPECT_TRUE(stdr::any_of(monitors, &lwin::MonitorInfo::isPrimary));

    const auto hidden_options = lwin::WindowOptions {}.setLogicalSize({240u, 180u}).addFlags(lwin::EWindowFlags::Hidden);
    auto w1_exp = disp.createWindow(hidden_options);
    ASSERT_TRUE(w1_exp.has_value());
    auto w1 = std::move(*w1_exp);
    EXPECT_TRUE(static_cast<bool>(w1));
    EXPECT_TRUE(lwin::is_valid(w1.getId()));
    const auto w1_snap = w1.getStateSnapshot();
    EXPECT_FALSE(w1_snap.isVisible());
    EXPECT_GT(w1_snap.getPixelSize().getWidth(), 0u);

    const auto h1 = w1.getNativeHandle();
    ASSERT_TRUE(lwin::platform::is_valid(h1));
    const auto [hinstance, hwnd1] = h1;
    EXPECT_NE(hinstance, nullptr);
    EXPECT_NE(hwnd1, nullptr);
    EXPECT_EQ(h1.getHInstance(), hinstance);
    EXPECT_EQ(h1.getHwnd(), hwnd1);

    auto w2_exp = disp.createWindow(hidden_options);
    ASSERT_TRUE(w2_exp.has_value());
    auto w2 = std::move(*w2_exp);
    EXPECT_NE(w1.getId(), w2.getId());
    EXPECT_EQ(disp.getActiveWindowCount(), 2u);
    EXPECT_EQ(disp.createWindow(hidden_options).error(), lwin::errc::window_limit_reached);

    const lwin::WindowId old_id = w1.getId();
    EXPECT_FALSE(static_cast<bool>(w1.destroy()));
    EXPECT_FALSE(static_cast<bool>(w1));
    EXPECT_FALSE(w1.getNativeHandle().isValid());
    EXPECT_EQ(disp.getActiveWindowCount(), 1u);

    auto w3_ok = disp.createWindow(hidden_options);
    ASSERT_TRUE(w3_ok.has_value());
    EXPECT_NE(w3_ok->getId(), old_id);
    EXPECT_EQ(disp.getActiveWindowCount(), 2u);
}

TEST(Win32, DedicatedWorkerThreadOwnsDisplayAndCrossThreadWakeWorks)
{
    std::atomic<bool> ready {false};
    std::atomic<bool> stop_requested {false};
    std::atomic<bool> woke_up {false};
    lwin::Display * shared_display_p = nullptr;
    lwin::Window * shared_window_p = nullptr;

    std::thread owner_thread([&] {
        auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(2).setEventQueueCapacity(32));
        ASSERT_TRUE(disp_exp.has_value());
        auto disp = std::move(*disp_exp);
        ASSERT_TRUE(disp.isOwnerThread());

        auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("worker-owned").setLogicalSize({320u, 200u}).addFlags(lwin::EWindowFlags::Hidden));
        ASSERT_TRUE(win_exp.has_value());
        auto win = std::move(*win_exp);

        shared_display_p = &disp;
        shared_window_p = &win;
        ready.store(true, std::memory_order_release);

        const auto start = lwin::Display::clock_t::now();
        while (not stop_requested.load(std::memory_order_acquire)) {
            (void)disp.dispatchOsEvents();
            if (disp.canWait()) { disp.wait(); }
        }
        woke_up.store(lwin::Display::clock_t::now() - start < std::chrono::milliseconds(1500), std::memory_order_release);
        shared_window_p = nullptr;
        shared_display_p = nullptr;
    });

    while (not ready.load(std::memory_order_acquire)) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }

    EXPECT_FALSE(shared_display_p->isOwnerThread());
    EXPECT_FALSE(shared_display_p->canWait());
    EXPECT_EQ(shared_window_p->show(), lwin::errc::wrong_thread);
    EXPECT_EQ(shared_window_p->setTitle("nope"), lwin::errc::wrong_thread);
    EXPECT_EQ(shared_display_p->dispatchOsEvents().error(), lwin::errc::wrong_thread);
    EXPECT_EQ(shared_display_p->shutdown(), lwin::errc::wrong_thread);
    EXPECT_TRUE(static_cast<bool>(*shared_display_p));

    const auto snap = shared_window_p->getStateSnapshot();
    EXPECT_GT(snap.getPixelSize().getWidth(), 0u);
    EXPECT_GE(snap.getResizeEpoch(), 1u);
    EXPECT_TRUE(shared_window_p->getNativeHandle().isValid());

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop_requested.store(true, std::memory_order_release);
    shared_display_p->wake();
    owner_thread.join();
    EXPECT_TRUE(woke_up.load(std::memory_order_acquire));
}

TEST(Win32, SyntheticInputCoalescingLiveResizeAndCloseEvent)
{
    CountingWakeable wakeable {};
    CountingLiveResizeHandler live_resize {};
    lwin::DisplayOptions options;
    options.setMaxWindows(2).setEventQueueCapacity(64)
        .setWakeTarget(wakeable);
    const auto disp_req = lwu::storage_requirements_of<lwin::Display>(options);
    std::vector<std::byte> disp_storage(disp_req.getSizeBytes() + disp_req.getAlignment());
    std::pmr::monotonic_buffer_resource disp_pool {disp_storage.data(), disp_storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(disp_pool);

    auto disp_exp = lwin::make_display(options);
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);

    auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("input-test").setLogicalSize({300u, 200u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);
    HWND hwnd = static_cast<HWND>(win.getNativeHandle().getHwnd());
    ASSERT_NE(hwnd, nullptr);

    const std::uint64_t epoch_before = win.getStateSnapshot().getResizeEpoch();
    ASSERT_FALSE(static_cast<bool>(win.setLogicalSize({420u, 260u})));
    (void)disp.dispatchOsEvents(plain_live_resize_fn);
    (void)disp.dispatchOsEvents(live_resize);
    EXPECT_GT(win.getStateSnapshot().getResizeEpoch(), epoch_before);
    EXPECT_EQ(live_resize.m_count.load(), 0);
    EXPECT_GT(wakeable.m_wakes.load(), 0);

    SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
    PostMessageW(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(440, 280));
    (void)disp.dispatchOsEvents([&](lwin::WindowId id, const lwin::ResizeEvent & ev) noexcept {
        live_resize(id, ev);
    });
    SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);
    EXPECT_GE(live_resize.m_count.load(), 1);
    EXPECT_EQ(live_resize.m_last_window_id.load(), win.getId());

    std::array<lwin::Event, 64> drain_buf {};
    disp.drainEvents(drain_buf);
    const int wakes_after_drain = wakeable.m_wakes.load();

    const auto make_key_lparam = [](std::uint16_t scancode, bool extended, bool repeat) -> LPARAM {
        std::uint64_t v = 1u | (static_cast<std::uint64_t>(scancode) << 16u);
        if (extended) { v |= (1ull << 24u); }
        if (repeat) { v |= (1ull << 30u); }
        return static_cast<LPARAM>(v);
    };

    PostMessageW(hwnd, WM_KEYDOWN, 0, make_key_lparam(0x11, false, false));
    PostMessageW(hwnd, WM_KEYDOWN, 0, make_key_lparam(0x11, false, true));
    PostMessageW(hwnd, WM_KEYUP, 0, static_cast<LPARAM>(static_cast<std::uint64_t>(make_key_lparam(0x11, false, true)) | (1ull << 31u)));
    PostMessageW(hwnd, WM_CHAR, 'A', 0);
    PostMessageW(hwnd, WM_CHAR, '\r', 0);
    PostMessageW(hwnd, WM_CHAR, 0x4E2Du, 0);
    PostMessageW(hwnd, WM_CHAR, 0xD83Du, 0);
    PostMessageW(hwnd, WM_CHAR, 0xDE00u, 0);
    PostMessageW(hwnd, WM_KEYDOWN, VK_SHIFT, make_key_lparam(0x36, false, false));
    PostMessageW(hwnd, WM_KEYDOWN, VK_CONTROL, make_key_lparam(0x1D, true, false));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(10, 20));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(15, 25));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(25, 40));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(40, 50));
    PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 50));
    PostMessageW(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(40, 50));
    PostMessageW(hwnd, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
    PostMessageW(hwnd, 0x020E, MAKEWPARAM(0, static_cast<WORD>(static_cast<SHORT>(-WHEEL_DELTA / 2))), 0);
    PostMessageW(hwnd, WM_CLOSE, 0, 0);

    const auto dispatched = disp.dispatchOsEvents();
    ASSERT_TRUE(dispatched.has_value());
    EXPECT_GE(*dispatched, 10u);
    EXPECT_EQ(wakeable.m_wakes.load(), wakes_after_drain + 1);
    EXPECT_TRUE(win.getStateSnapshot().isCloseRequested());

    std::vector<lwin::Event> consumed;
    std::thread consumer([&] {
        std::array<lwin::Event, 64> local_buf {};
        stdr::copy(disp.drainEvents(local_buf), std::back_inserter(consumed));
    });
    consumer.join();

    bool saw_w_down = false, saw_w_repeat = false, saw_w_up = false, saw_rshift = false, saw_rctrl = false;
    bool saw_lmb_down = false, saw_lmb_up = false, saw_vwheel = false, saw_hwheel = false, saw_close = false;
    std::string typed_text;
    int mouse_move_count = 0;
    float move_last_x = 0.0f, move_last_y = 0.0f, move_accum_dx = 0.0f, move_accum_dy = 0.0f;

    stdr::for_each(consumed, [&](const lwin::Event & ev) {
        const auto & [win_id, payload] = ev;
        EXPECT_EQ(win_id, win.getId());
        if (const auto * k = std::get_if<lwin::KeyPressedEvent>(&payload)) {
            if (k->getKey() == lwin::EKeyCode::W) { saw_w_down = true; }
            if (k->getKey() == lwin::EKeyCode::RightShift) { saw_rshift = true; }
            if (k->getKey() == lwin::EKeyCode::RightControl) { saw_rctrl = true; }
        } else if (const auto * kr = std::get_if<lwin::KeyRepeatEvent>(&payload)) {
            if (kr->getKey() == lwin::EKeyCode::W) { saw_w_repeat = true; }
        } else if (const auto * ku = std::get_if<lwin::KeyReleasedEvent>(&payload)) {
            if (ku->getKey() == lwin::EKeyCode::W) { saw_w_up = true; }
        } else if (const auto * ti = std::get_if<lwin::TextInputEvent>(&payload)) {
            typed_text.append(ti->getText());
        } else if (const auto * m = std::get_if<lwin::CursorMoveEvent>(&payload)) {
            ++mouse_move_count;
            move_last_x = m->getX(); move_last_y = m->getY();
            move_accum_dx = m->getDeltaX(); move_accum_dy = m->getDeltaY();
        } else if (const auto * bd = std::get_if<lwin::MouseButtonPressedEvent>(&payload)) {
            if (bd->getButton() == lwin::EMouseButton::Left) { saw_lmb_down = true; }
        } else if (const auto * bu = std::get_if<lwin::MouseButtonReleasedEvent>(&payload)) {
            if (bu->getButton() == lwin::EMouseButton::Left) { saw_lmb_up = true; }
        } else if (const auto * s = std::get_if<lwin::MouseScrollEvent>(&payload)) {
            if (s->getDeltaY() > 0.9f) { saw_vwheel = true; }
            if (s->getDeltaX() < -0.4f) { saw_hwheel = true; }
        } else if (std::holds_alternative<lwin::CloseRequestedEvent>(payload)) {
            saw_close = true;
        }
    });

    EXPECT_TRUE(saw_w_down);
    EXPECT_TRUE(saw_w_repeat);
    EXPECT_TRUE(saw_w_up);
    EXPECT_EQ(typed_text, "A\xE4\xB8\xAD\xF0\x9F\x98\x80");
    EXPECT_TRUE(saw_rshift);
    EXPECT_TRUE(saw_rctrl);
    EXPECT_EQ(mouse_move_count, 1);
    EXPECT_FLOAT_EQ(move_last_x, 40.0f);
    EXPECT_FLOAT_EQ(move_last_y, 50.0f);
    EXPECT_FLOAT_EQ(move_accum_dx, 30.0f);
    EXPECT_FLOAT_EQ(move_accum_dy, 30.0f);
    EXPECT_TRUE(saw_lmb_down);
    EXPECT_TRUE(saw_lmb_up);
    EXPECT_TRUE(saw_vwheel);
    EXPECT_TRUE(saw_hwheel);
    EXPECT_TRUE(saw_close);
}

TEST(Win32, OverflowPoliciesDropOldestAndDropNewest)
{
    const auto run_policy = [](lwin::EOverflowPolicy policy) {
        auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(1).setEventQueueCapacity(2).setOverflowPolicy(policy));
        EXPECT_TRUE(disp_exp.has_value());
        auto disp = std::move(*disp_exp);
        auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("overflow").setLogicalSize({200u, 150u}).addFlags(lwin::EWindowFlags::Hidden));
        EXPECT_TRUE(win_exp.has_value());
        auto win = std::move(*win_exp);
        HWND hwnd = static_cast<HWND>(win.getNativeHandle().getHwnd());

        for (const std::uint16_t sc : std::array<std::uint16_t, 4> {0x1E, 0x30, 0x2E, 0x20}) {
            PostMessageW(hwnd, WM_KEYDOWN, 0, static_cast<LPARAM>(1u | (static_cast<std::uint64_t>(sc) << 16u)));
        }
        (void)disp.dispatchOsEvents();
        EXPECT_EQ(disp.getPendingEventCount(), 2u);
        EXPECT_EQ(disp.getDroppedEventCount(), 2u);

        std::vector<lwin::EKeyCode> keys;
        for (const auto & ev : disp.drainEvents() | stdv::filter([](const lwin::Event & e) { return std::holds_alternative<lwin::KeyPressedEvent>(e.getPayload()); })) {
            const auto & [win_id, payload] = ev;
            EXPECT_EQ(win_id, win.getId());
            keys.push_back(std::get<lwin::KeyPressedEvent>(payload).getKey());
        }
        return keys;
    };

    const auto oldest_kept = run_policy(lwin::EOverflowPolicy::DropOldest);
    ASSERT_EQ(oldest_kept.size(), 2u);
    EXPECT_EQ(oldest_kept[0], lwin::EKeyCode::C);
    EXPECT_EQ(oldest_kept[1], lwin::EKeyCode::D);

    const auto newest_kept = run_policy(lwin::EOverflowPolicy::DropNewest);
    ASSERT_EQ(newest_kept.size(), 2u);
    EXPECT_EQ(newest_kept[0], lwin::EKeyCode::A);
    EXPECT_EQ(newest_kept[1], lwin::EKeyCode::B);
}

TEST(Win32, CursorModeFullscreenAndWaitUntilTimeout)
{
    auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(1).setEventQueueCapacity(32));
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);
    auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("modes").setLogicalSize({320u, 240u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);

    EXPECT_EQ(win.getStateSnapshot().getCursorMode(), lwin::ECursorMode::Normal);
    for (const auto mode : std::array {lwin::ECursorMode::Hidden, lwin::ECursorMode::Confined, lwin::ECursorMode::Locked, lwin::ECursorMode::Normal}) {
        EXPECT_FALSE(static_cast<bool>(win.setCursorMode(mode)));
        EXPECT_EQ(win.getStateSnapshot().getCursorMode(), mode);
    }

    EXPECT_EQ(win.setMode(static_cast<lwin::EWindowMode>(99)), lwin::errc::invalid_argument);
    EXPECT_EQ(win.getStateSnapshot().getMode(), lwin::EWindowMode::Windowed);
    EXPECT_FALSE(win.getStateSnapshot().isFullscreen());
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Maximized)));
    {
        const auto snap = win.getStateSnapshot();
        EXPECT_EQ(snap.getMode(), lwin::EWindowMode::Maximized);
        EXPECT_TRUE(snap.isMaximized());
        EXPECT_FALSE(snap.isMinimized());
        EXPECT_FALSE(snap.isFullscreen());
        EXPECT_FALSE(snap.isVisible());
    }
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Minimized)));
    {
        const auto snap = win.getStateSnapshot();
        EXPECT_EQ(snap.getMode(), lwin::EWindowMode::Minimized);
        EXPECT_TRUE(snap.isMinimized());
        EXPECT_FALSE(snap.isMaximized());
        EXPECT_FALSE(snap.isFullscreen());
        EXPECT_FALSE(snap.isVisible());
    }
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Fullscreen)));
    {
        const auto snap = win.getStateSnapshot();
        EXPECT_EQ(snap.getMode(), lwin::EWindowMode::Fullscreen);
        EXPECT_TRUE(snap.isFullscreen());
        EXPECT_FALSE(snap.isMaximized());
        EXPECT_FALSE(snap.isMinimized());
        EXPECT_FALSE(snap.isVisible());
    }
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Windowed)));
    {
        const auto snap = win.getStateSnapshot();
        EXPECT_EQ(snap.getMode(), lwin::EWindowMode::Windowed);
        EXPECT_FALSE(snap.isFullscreen());
        EXPECT_FALSE(snap.isMaximized());
        EXPECT_FALSE(snap.isMinimized());
        EXPECT_FALSE(snap.isVisible());
    }

    (void)disp.dispatchOsEvents();
    {
        std::vector<lwin::EWindowMode> observed_modes;
        for (const auto & ev : disp.drainEvents()) {
            if (const auto * changed = std::get_if<lwin::WindowModeChangedEvent>(&ev.getPayload())) {
                observed_modes.push_back(changed->getMode());
            }
        }
        const std::vector<lwin::EWindowMode> expected_modes {
            lwin::EWindowMode::Maximized,
            lwin::EWindowMode::Minimized,
            lwin::EWindowMode::Fullscreen,
            lwin::EWindowMode::Windowed,
        };
        EXPECT_EQ(observed_modes, expected_modes);
    }
    const auto t0 = lwin::Display::clock_t::now();
    EXPECT_FALSE(static_cast<bool>(disp.waitUntil(t0 + std::chrono::milliseconds(25))));
    EXPECT_LT(lwin::Display::clock_t::now() - t0, std::chrono::milliseconds(500));
}

TEST(Win32, EventDrainViewAndWrapAroundBatchDrain)
{
    auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(1).setEventQueueCapacity(4));
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);
    auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("ranges").setLogicalSize({200u, 150u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);
    HWND hwnd = static_cast<HWND>(win.getNativeHandle().getHwnd());

    const auto post_key = [hwnd](std::uint16_t sc) {
        PostMessageW(hwnd, WM_KEYDOWN, 0, static_cast<LPARAM>(1u | (static_cast<std::uint64_t>(sc) << 16u)));
    };

    post_key(0x1E);
    post_key(0x30);
    (void)disp.dispatchOsEvents();
    std::array<lwin::Event, 2> first_two {};
    ASSERT_EQ(disp.drainEvents(first_two).size(), 2u);

    for (const std::uint16_t sc : std::array<std::uint16_t, 4> {0x2E, 0x20, 0x12, 0x21}) { post_key(sc); }
    (void)disp.dispatchOsEvents();
    ASSERT_EQ(disp.getPendingEventCount(), 4u);

    std::vector<lwin::EKeyCode> partial;
    for (const auto & ev : disp.drainEvents(1)) {
        const auto * k = std::get_if<lwin::KeyPressedEvent>(&ev.getPayload());
        ASSERT_NE(k, nullptr);
        partial.push_back(k->getKey());
    }
    ASSERT_EQ(partial.size(), 1u);
    EXPECT_EQ(partial[0], lwin::EKeyCode::C);
    EXPECT_EQ(disp.getPendingEventCount(), 3u);

    std::array<lwin::Event, 8> wrap_buf {};
    const auto remaining = disp.drainEvents(wrap_buf);
    ASSERT_EQ(remaining.size(), 3u);
    EXPECT_EQ(std::get<lwin::KeyPressedEvent>(remaining[0].getPayload()).getKey(), lwin::EKeyCode::D);
    EXPECT_EQ(std::get<lwin::KeyPressedEvent>(remaining[1].getPayload()).getKey(), lwin::EKeyCode::E);
    EXPECT_EQ(std::get<lwin::KeyPressedEvent>(remaining[2].getPayload()).getKey(), lwin::EKeyCode::F);
    EXPECT_TRUE(disp.drainEvents(wrap_buf).empty());
    EXPECT_TRUE(stdr::empty(disp.drainEvents()));
}

TEST(Win32, PlatformOptionsRespectExistingDpiAndCoarseTimer)
{
    lwin::DisplayOptions options;
    options.setMaxWindows(1).setEventQueueCapacity(16);
    options.getPlatformOptions()
        .setDpiAwareness(lwin::platform::DisplayOptions::EDpiAwareness::RespectExisting)
        .setHighResolutionTimer(false);
    auto disp_exp = lwin::make_display(options);
    ASSERT_TRUE(disp_exp.has_value()) << disp_exp.error().message();
    const auto t0 = lwin::Display::clock_t::now();
    EXPECT_FALSE(static_cast<bool>(disp_exp->waitUntil(t0 + std::chrono::milliseconds(15))));
    EXPECT_LT(lwin::Display::clock_t::now() - t0, std::chrono::milliseconds(500));
}

TEST(Win32, DisableCoalescingLongUtf8TitleAndWindowOutlivingDisplay)
{
    auto disp_exp = lwin::make_display(
        lwin::DisplayOptions {}.setMaxWindows(2).setEventQueueCapacity(32).addFlags(lwin::EDisplayFlags::NoCoalesceCursorMoves));
    ASSERT_TRUE(disp_exp.has_value());
    auto disp = std::move(*disp_exp);

    auto win_exp = disp.createWindow(lwin::WindowOptions {}.setLogicalSize({240u, 180u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);
    HWND hwnd = static_cast<HWND>(win.getNativeHandle().getHwnd());
    ASSERT_NE(hwnd, nullptr);

    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(10, 10));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(20, 20));
    PostMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(30, 30));
    (void)disp.dispatchOsEvents();

    std::size_t move_count = 0u;
    for (const auto & ev : disp.drainEvents()) {
        if (std::holds_alternative<lwin::CursorMoveEvent>(ev.getPayload())) { ++move_count; }
    }
    EXPECT_EQ(move_count, 3u);

    std::string long_cjk_title;
    long_cjk_title.reserve(600u * 3u);
    stdr::for_each(stdv::iota(0, 600), [&](int) { long_cjk_title.append("\xE4\xB8\xAD"); });
    EXPECT_FALSE(static_cast<bool>(win.setTitle(long_cjk_title)));
    std::array<wchar_t, 520> actual_title {};
    const int title_len = GetWindowTextW(hwnd, actual_title.data(), static_cast<int>(actual_title.size()));
    EXPECT_EQ(title_len, 511);
    EXPECT_EQ(actual_title[0], L'\u4E2D');
    EXPECT_EQ(actual_title[510], L'\u4E2D');

    // Drain prior events before verifying visible WindowModeChangedEvent sequence.
    (void)disp.dispatchOsEvents();
    for ([[maybe_unused]] const auto & ev : disp.drainEvents()) {}

    // Window created fullscreen must transition cleanly across all EWindowMode states while visible.
    auto fs_exp = disp.createWindow(
        lwin::WindowOptions {}.setLogicalSize({320u, 200u}).setMode(lwin::EWindowMode::Fullscreen));
    ASSERT_TRUE(fs_exp.has_value());
    HWND fs_hwnd = static_cast<HWND>(fs_exp->getNativeHandle().getHwnd());
    const auto fs_snap = fs_exp->getStateSnapshot();
    EXPECT_EQ(fs_snap.getMode(), lwin::EWindowMode::Fullscreen);
    EXPECT_TRUE(fs_snap.isFullscreen());
    EXPECT_TRUE(fs_snap.isVisible());
    EXPECT_FALSE(static_cast<bool>(fs_exp->setMode(lwin::EWindowMode::Windowed)));
    {
        const auto windowed_snap = fs_exp->getStateSnapshot();
        EXPECT_EQ(windowed_snap.getMode(), lwin::EWindowMode::Windowed);
        EXPECT_FALSE(windowed_snap.isFullscreen());
        EXPECT_TRUE(windowed_snap.isVisible());
        EXPECT_EQ(IsZoomed(fs_hwnd), FALSE);
        EXPECT_EQ(IsIconic(fs_hwnd), FALSE);
        EXPECT_NE(IsWindowVisible(fs_hwnd), FALSE);
    }
    EXPECT_FALSE(static_cast<bool>(fs_exp->setMode(lwin::EWindowMode::Maximized)));
    {
        const auto max_snap = fs_exp->getStateSnapshot();
        EXPECT_EQ(max_snap.getMode(), lwin::EWindowMode::Maximized);
        EXPECT_TRUE(max_snap.isMaximized());
        EXPECT_NE(IsZoomed(fs_hwnd), FALSE);
    }
    EXPECT_FALSE(static_cast<bool>(fs_exp->setMode(lwin::EWindowMode::Fullscreen)));
    {
        const auto refull_snap = fs_exp->getStateSnapshot();
        EXPECT_EQ(refull_snap.getMode(), lwin::EWindowMode::Fullscreen);
        EXPECT_TRUE(refull_snap.isFullscreen());
        EXPECT_EQ(IsZoomed(fs_hwnd), FALSE);
    }
    EXPECT_FALSE(static_cast<bool>(fs_exp->setMode(lwin::EWindowMode::Minimized)));
    {
        const auto min_snap = fs_exp->getStateSnapshot();
        EXPECT_EQ(min_snap.getMode(), lwin::EWindowMode::Minimized);
        EXPECT_TRUE(min_snap.isMinimized());
        EXPECT_NE(IsIconic(fs_hwnd), FALSE);
    }
    EXPECT_FALSE(static_cast<bool>(fs_exp->setMode(lwin::EWindowMode::Windowed)));
    {
        const auto restored_snap = fs_exp->getStateSnapshot();
        EXPECT_EQ(restored_snap.getMode(), lwin::EWindowMode::Windowed);
        EXPECT_FALSE(restored_snap.isMinimized());
        EXPECT_FALSE(restored_snap.isMaximized());
        EXPECT_FALSE(restored_snap.isFullscreen());
        EXPECT_EQ(IsIconic(fs_hwnd), FALSE);
        EXPECT_EQ(IsZoomed(fs_hwnd), FALSE);
        EXPECT_NE(IsWindowVisible(fs_hwnd), FALSE);
    }
    (void)disp.dispatchOsEvents();
    {
        std::vector<lwin::EWindowMode> observed_modes;
        for (const auto & ev : disp.drainEvents()) {
            if (ev.getWindowId() != fs_exp->getId()) { continue; }
            if (const auto * changed = std::get_if<lwin::WindowModeChangedEvent>(&ev.getPayload())) {
                observed_modes.push_back(changed->getMode());
            }
        }
        const std::vector<lwin::EWindowMode> expected_modes {
            lwin::EWindowMode::Windowed,
            lwin::EWindowMode::Maximized,
            lwin::EWindowMode::Fullscreen,
            lwin::EWindowMode::Minimized,
            lwin::EWindowMode::Windowed,
        };
        EXPECT_EQ(observed_modes, expected_modes);
    }
    EXPECT_FALSE(static_cast<bool>(fs_exp->destroy()));

    // Destroy Display while multiple Window handles are still alive: Windows must safely invalidate and keep DisplayImpl alive until last release.
    auto win2_exp = disp.createWindow(lwin::WindowOptions {}.setLogicalSize({200u, 120u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win2_exp.has_value());
    auto win2 = std::move(*win2_exp);
    EXPECT_FALSE(static_cast<bool>(disp.shutdown()));
    EXPECT_FALSE(static_cast<bool>(disp));
    EXPECT_FALSE(static_cast<bool>(disp.shutdown()));
    EXPECT_FALSE(static_cast<bool>(win));
    EXPECT_FALSE(static_cast<bool>(win2));
    EXPECT_FALSE(win.getNativeHandle().isValid());
    EXPECT_FALSE(win2.getNativeHandle().isValid());
    EXPECT_FALSE(static_cast<bool>(win.destroy()));
    EXPECT_FALSE(static_cast<bool>(win2.destroy()));
}

#elif defined(__linux__)

TEST(Linux, FixedPmrResourceZeroSteadyStateAllocationsAndOom)
{
    {
        std::array<std::byte, 64> tiny {};
        std::pmr::monotonic_buffer_resource tiny_pool {tiny.data(), tiny.size(), std::pmr::null_memory_resource()};
        lwin::DisplayOptions tiny_opts;
        tiny_opts.setMaxWindows(4).setEventQueueCapacity(32).setMemoryResource(tiny_pool);
        auto res = lwin::make_display(tiny_opts);
        ASSERT_FALSE(res.has_value());
        EXPECT_EQ(res.error(), lwin::errc::out_of_memory);
    }

    lwin::DisplayOptions options;
    options.setMaxWindows(4).setEventQueueCapacity(64);
    const auto req = lwu::storage_requirements_of<lwin::Display>(options);
    std::vector<std::byte> storage(req.getSizeBytes() + req.getAlignment());
    std::pmr::monotonic_buffer_resource pool {storage.data(), storage.size(), std::pmr::null_memory_resource()};
    CountingMemoryResource counting {pool};
    options.setMemoryResource(counting);

    auto disp_exp = lwin::make_display(options);
    if (not disp_exp) { GTEST_SKIP() << "No active Wayland/X11 display server: " << disp_exp.error().message(); }
    auto disp = std::move(*disp_exp);
    EXPECT_GT(counting.getAllocCount(), 0u);
    counting.resetCounters();

    auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("PMR 固定内存 Linux 测试").setLogicalSize({320u, 240u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win_exp.has_value()) << win_exp.error().message();
    auto win = std::move(*win_exp);

    EXPECT_FALSE(static_cast<bool>(win.setTitle({})));
    EXPECT_FALSE(static_cast<bool>(win.setTitle("更新后的 UTF-8 标题")));
    EXPECT_FALSE(static_cast<bool>(win.setLogicalSize({400u, 300u})));
    EXPECT_FALSE(static_cast<bool>(win.setPosition({50, 60})));
    EXPECT_FALSE(static_cast<bool>(win.setResizable(false)));
    EXPECT_FALSE(static_cast<bool>(win.setBorderless(true)));
    EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::ECursorMode::Hidden)));
    EXPECT_FALSE(static_cast<bool>(win.setCursorMode(lwin::ECursorMode::Normal)));

    (void)disp.dispatchOsEvents();
    std::array<lwin::Event, 16> batch {};
    disp.drainEvents(batch);
    EXPECT_FALSE(static_cast<bool>(win.destroy()));
    EXPECT_EQ(counting.getAllocCount(), 0u);
    EXPECT_EQ(counting.getAllocBytes(), 0u);
}

TEST(Linux, DisplayQueriesMultiWindowRecyclingAndNativeHandle)
{
    auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(2).setEventQueueCapacity(32));
    if (not disp_exp) { GTEST_SKIP() << "No active Wayland/X11 display server: " << disp_exp.error().message(); }
    auto disp = std::move(*disp_exp);

    const auto kind = disp.getBackendKind();
    EXPECT_TRUE(kind == lwin::EBackendKind::Wayland or kind == lwin::EBackendKind::Xcb);
    EXPECT_TRUE(disp.isOwnerThread());
    EXPECT_EQ(disp.getMaxWindowCount(), 2u);
    EXPECT_GE(disp.getMonitorCount(), 1u);

    auto primary_exp = disp.getPrimaryMonitor();
    ASSERT_TRUE(primary_exp.has_value());
    EXPECT_FALSE(primary_exp->getPixelSize().isEmpty());

    std::array<lwin::MonitorInfo, 8> monitors {};
    const auto queried = disp.queryMonitors(monitors);
    EXPECT_GE(queried.size(), 1u);

    auto w1_exp = disp.createWindow(lwin::WindowOptions {}.setLogicalSize({240u, 180u}).addFlags(lwin::EWindowFlags::Hidden));
    auto w2_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("w2").setSizeRatio(0.25f, 0.25f).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(w1_exp.has_value());
    ASSERT_TRUE(w2_exp.has_value());
    EXPECT_EQ(disp.getActiveWindowCount(), 2u);

    auto w3_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("w3").addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_FALSE(w3_exp.has_value());
    EXPECT_EQ(w3_exp.error(), lwin::errc::window_limit_reached);

    const auto handle = w1_exp->getNativeHandle();
    ASSERT_TRUE(lwin::platform::is_valid(handle));
    if (kind == lwin::EBackendKind::Wayland) {
        const auto * h = std::get_if<lwin::platform::WaylandWindowHandle>(&handle);
        ASSERT_NE(h, nullptr);
        EXPECT_NE(h->getDisplay(), nullptr);
        EXPECT_NE(h->getSurface(), nullptr);
    } else {
        const auto * h = std::get_if<lwin::platform::XcbWindowHandle>(&handle);
        ASSERT_NE(h, nullptr);
        EXPECT_NE(h->getConnection(), nullptr);
        EXPECT_NE(h->getWindow(), 0u);
    }

    EXPECT_FALSE(static_cast<bool>(w1_exp->destroy()));
    EXPECT_FALSE(lwin::platform::is_valid(w1_exp->getNativeHandle()));
    EXPECT_EQ(disp.getActiveWindowCount(), 1u);
    auto w4_exp = disp.createWindow(lwin::WindowOptions {}.addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(w4_exp.has_value());
    EXPECT_EQ(disp.getActiveWindowCount(), 2u);
}

TEST(Linux, DedicatedWorkerThreadOwnsDisplayAndCrossThreadWakeWorks)
{
    std::atomic<bool> ready {false};
    std::atomic<bool> woke_up {false};
    std::atomic<bool> skipped {false};
    std::atomic<lwin::Display *> disp_ptr {nullptr};

    std::thread ui_thread([&] {
        auto disp_exp = lwin::make_display(lwin::DisplayOptions {}.setMaxWindows(2).setEventQueueCapacity(32));
        if (not disp_exp) {
            skipped.store(true, std::memory_order_release);
            ready.store(true, std::memory_order_release);
            return;
        }
        auto disp = std::move(*disp_exp);
        disp_ptr.store(&disp, std::memory_order_release);
        ready.store(true, std::memory_order_release);
        (void)disp.dispatchOsEvents();
        const auto start = lwin::Display::clock_t::now();
        const auto ec = disp.waitUntil(start + std::chrono::seconds(2));
        EXPECT_FALSE(static_cast<bool>(ec));
        woke_up.store(lwin::Display::clock_t::now() - start < std::chrono::milliseconds(1500), std::memory_order_release);
        disp_ptr.store(nullptr, std::memory_order_release);
    });

    while (not ready.load(std::memory_order_acquire)) { std::this_thread::yield(); }
    if (skipped.load(std::memory_order_acquire)) {
        ui_thread.join();
        GTEST_SKIP() << "No active Wayland/X11 display server.";
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    if (auto * d = disp_ptr.load(std::memory_order_acquire)) {
        EXPECT_FALSE(d->isOwnerThread());
        EXPECT_FALSE(d->canWait());
        EXPECT_EQ(d->dispatchOsEvents().error(), lwin::errc::wrong_thread);
        d->wake();
    }
    ui_thread.join();
    EXPECT_TRUE(woke_up.load(std::memory_order_acquire));
}

TEST(Linux, CursorModeFullscreenResizeAndEvents)
{
    CountingWakeable wakeable {};
    CountingLiveResizeHandler live_resize {};
    lwin::DisplayOptions options;
    options.setMaxWindows(2).setEventQueueCapacity(64).setWakeTarget(wakeable);
    const auto req = lwu::storage_requirements_of<lwin::Display>(options);
    std::vector<std::byte> storage(req.getSizeBytes() + req.getAlignment());
    std::pmr::monotonic_buffer_resource pool {storage.data(), storage.size(), std::pmr::null_memory_resource()};
    options.setMemoryResource(pool);

    auto disp_exp = lwin::make_display(options);
    if (not disp_exp) { GTEST_SKIP() << "No active Wayland/X11 display server: " << disp_exp.error().message(); }
    auto disp = std::move(*disp_exp);

    auto win_exp = disp.createWindow(lwin::WindowOptions {}.setTitle("linux-timed").setLogicalSize({320u, 240u}).addFlags(lwin::EWindowFlags::Hidden));
    ASSERT_TRUE(win_exp.has_value());
    auto win = std::move(*win_exp);

    const std::uint64_t epoch_before = win.getStateSnapshot().getResizeEpoch();
    EXPECT_FALSE(static_cast<bool>(win.setLogicalSize({480u, 320u})));
    EXPECT_GT(win.getStateSnapshot().getResizeEpoch(), epoch_before);
    (void)disp.dispatchOsEvents(plain_live_resize_fn);
    (void)disp.dispatchOsEvents(live_resize);
    EXPECT_GT(wakeable.m_wakes.load(), 0);

    for (const auto mode : std::array {lwin::ECursorMode::Hidden, lwin::ECursorMode::Confined, lwin::ECursorMode::Locked, lwin::ECursorMode::Normal}) {
        EXPECT_FALSE(static_cast<bool>(win.setCursorMode(mode)));
        EXPECT_EQ(win.getStateSnapshot().getCursorMode(), mode);
    }

    EXPECT_FALSE(win.getStateSnapshot().isFullscreen());
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Maximized)));
    EXPECT_EQ(win.getStateSnapshot().getMode(), lwin::EWindowMode::Maximized);
    EXPECT_TRUE(win.getStateSnapshot().isMaximized());
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Minimized)));
    EXPECT_EQ(win.getStateSnapshot().getMode(), lwin::EWindowMode::Minimized);
    EXPECT_TRUE(win.getStateSnapshot().isMinimized());
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Fullscreen)));
    EXPECT_EQ(win.getStateSnapshot().getMode(), lwin::EWindowMode::Fullscreen);
    EXPECT_TRUE(win.getStateSnapshot().isFullscreen());
    EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Windowed)));
    EXPECT_EQ(win.getStateSnapshot().getMode(), lwin::EWindowMode::Windowed);
    EXPECT_FALSE(win.getStateSnapshot().isFullscreen());

    (void)disp.dispatchOsEvents();
    bool saw_resize = false;
    bool saw_cursor_mode = false;
    std::vector<lwin::EWindowMode> observed_modes;
    for (const auto & ev : disp.drainEvents()) {
        const auto & [win_id, payload] = ev;
        EXPECT_EQ(win_id, win.getId());
        if (std::holds_alternative<lwin::ResizeEvent>(payload)) { saw_resize = true; }
        if (std::holds_alternative<lwin::CursorModeChangedEvent>(payload)) { saw_cursor_mode = true; }
        if (const auto * changed = std::get_if<lwin::WindowModeChangedEvent>(&payload)) {
            observed_modes.push_back(changed->getMode());
        }
    }
    EXPECT_TRUE(saw_resize);
    EXPECT_TRUE(saw_cursor_mode);
    const std::vector<lwin::EWindowMode> expected_modes {
        lwin::EWindowMode::Maximized,
        lwin::EWindowMode::Minimized,
        lwin::EWindowMode::Fullscreen,
        lwin::EWindowMode::Windowed,
    };
    EXPECT_EQ(observed_modes, expected_modes);

    const auto t0 = lwin::Display::clock_t::now();
    EXPECT_FALSE(static_cast<bool>(disp.waitUntil(t0 + std::chrono::milliseconds(25))));
    EXPECT_LT(lwin::Display::clock_t::now() - t0, std::chrono::milliseconds(500));
}

TEST(Linux, PlatformOptionsBackendPreferenceAndAppId)
{
    // Only validate programmatic preference when env override is unset.
    const char * env_override = std::getenv("LCF_WINDOW_BACKEND");
    if (env_override and env_override[0] != '\0') { GTEST_SKIP() << "LCF_WINDOW_BACKEND env override active."; }

    using Pref = lwin::platform::DisplayOptions::EBackendPreference;
    {
        lwin::DisplayOptions xcb_opts;
        xcb_opts.setMaxWindows(1).setEventQueueCapacity(16).getPlatformOptions().setBackendPreference(Pref::XcbOnly);
        if (auto disp_exp = lwin::make_display(xcb_opts)) {
            EXPECT_EQ(disp_exp->getBackendKind(), lwin::EBackendKind::Xcb);
            lwin::WindowOptions win_options;
            win_options.setTitle("xcb-app-id").setLogicalSize({200u, 150u}).addFlags(lwin::EWindowFlags::Hidden).getPlatformOptions().setAppId("lcf.win.verify");
            EXPECT_TRUE(disp_exp->createWindow(win_options).has_value());
        }
    }
    {
        lwin::DisplayOptions wl_opts;
        wl_opts.setMaxWindows(1).setEventQueueCapacity(16).getPlatformOptions().setBackendPreference(Pref::WaylandOnly);
        if (auto disp_exp = lwin::make_display(wl_opts)) {
            EXPECT_EQ(disp_exp->getBackendKind(), lwin::EBackendKind::Wayland);
            lwin::WindowOptions win_options;
            win_options.setTitle("wl-app-id").setLogicalSize({320u, 240u}).getPlatformOptions().setAppId("lcf.win.verify");
            auto win_exp = disp_exp->createWindow(win_options);
            ASSERT_TRUE(win_exp.has_value());
            auto win = std::move(*win_exp);
            EXPECT_FALSE(static_cast<bool>(win.setTitle("wl-decorated-标题")));
            EXPECT_FALSE(static_cast<bool>(win.setBorderless(true)));
            EXPECT_FALSE(static_cast<bool>(win.setBorderless(false)));
            EXPECT_FALSE(static_cast<bool>(win.setResizable(false)));
            EXPECT_FALSE(static_cast<bool>(win.setResizable(true)));
            EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Fullscreen)));
            EXPECT_FALSE(static_cast<bool>(win.setMode(lwin::EWindowMode::Windowed)));
            (void)disp_exp->dispatchOsEvents();
            EXPECT_TRUE(static_cast<bool>(win));
            EXPECT_FALSE(static_cast<bool>(win.destroy()));
        }
    }
}

#endif // defined(_WIN32) / defined(__linux__)
