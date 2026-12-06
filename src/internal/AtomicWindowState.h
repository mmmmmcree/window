#pragma once

#include <window/declarations/structs.h>

#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <ranges>

namespace lcf::win::details {

namespace stdv = std::views;

// C++23 memory-model-sound, lock-free, torn-free single-writer / multi-reader snapshot.
// All payload words are atomic uint64_t guarded by an even/odd sequence counter so concurrent
// reads from render or async worker threads are strictly data-race-free (TSan-clean).
class AtomicWindowState
{
    static constexpr std::size_t k_word_count = 6;

    static constexpr std::uint64_t pack_u32_pair(std::uint32_t lo, std::uint32_t hi) noexcept
    {
        return static_cast<std::uint64_t>(lo) | (static_cast<std::uint64_t>(hi) << 32u);
    }

    static constexpr std::uint32_t unpack_lo_u32(std::uint64_t word) noexcept
    {
        return static_cast<std::uint32_t>(word & 0xFFFFFFFFu);
    }

    static constexpr std::uint32_t unpack_hi_u32(std::uint64_t word) noexcept
    {
        return static_cast<std::uint32_t>(word >> 32u);
    }

    static std::array<std::uint64_t, k_word_count> encode(const WindowStateSnapshot & state) noexcept
    {
        std::uint64_t flags = static_cast<std::uint64_t>(state.m_cursor_mode);
        if (state.m_visible)         { flags |= (1ull << 8u); }
        if (state.m_focused)         { flags |= (1ull << 9u); }
        if (state.m_minimized)       { flags |= (1ull << 10u); }
        if (state.m_maximized)       { flags |= (1ull << 11u); }
        if (state.m_fullscreen)      { flags |= (1ull << 12u); }
        if (state.m_close_requested) { flags |= (1ull << 13u); }

        return {
            pack_u32_pair(state.m_pixel_size.m_width, state.m_pixel_size.m_height),
            pack_u32_pair(state.m_logical_size.m_width, state.m_logical_size.m_height),
            pack_u32_pair(
                std::bit_cast<std::uint32_t>(state.m_position.m_x),
                std::bit_cast<std::uint32_t>(state.m_position.m_y)),
            pack_u32_pair(
                std::bit_cast<std::uint32_t>(state.m_scale.m_x),
                std::bit_cast<std::uint32_t>(state.m_scale.m_y)),
            state.m_resize_epoch,
            flags,
        };
    }

    static WindowStateSnapshot decode(const std::array<std::uint64_t, k_word_count> & words) noexcept
    {
        const std::uint64_t flags = words[5];
        return WindowStateSnapshot {
            .m_pixel_size = {unpack_lo_u32(words[0]), unpack_hi_u32(words[0])},
            .m_logical_size = {unpack_lo_u32(words[1]), unpack_hi_u32(words[1])},
            .m_position = {
                std::bit_cast<std::int32_t>(unpack_lo_u32(words[2])),
                std::bit_cast<std::int32_t>(unpack_hi_u32(words[2])),
            },
            .m_scale = {
                std::bit_cast<float>(unpack_lo_u32(words[3])),
                std::bit_cast<float>(unpack_hi_u32(words[3])),
            },
            .m_resize_epoch = words[4],
            .m_cursor_mode = static_cast<CursorMode>(flags & 0xFFu),
            .m_visible = (flags & (1ull << 8u)) != 0u,
            .m_focused = (flags & (1ull << 9u)) != 0u,
            .m_minimized = (flags & (1ull << 10u)) != 0u,
            .m_maximized = (flags & (1ull << 11u)) != 0u,
            .m_fullscreen = (flags & (1ull << 12u)) != 0u,
            .m_close_requested = (flags & (1ull << 13u)) != 0u,
        };
    }
public:
    AtomicWindowState() noexcept = default;
    AtomicWindowState(const AtomicWindowState &) = delete;
    AtomicWindowState & operator=(const AtomicWindowState &) = delete;

    // Must be called strictly from the owning thread (single writer).
    void store(const WindowStateSnapshot & state) noexcept
    {
        const auto words = encode(state);
        const std::uint64_t seq = m_seq.load(std::memory_order_relaxed);
        m_seq.store(seq + 1u, std::memory_order_release);
        for (auto && [dst, src] : stdv::zip(m_words, words)) {
            dst.store(src, std::memory_order_relaxed);
        }
        m_seq.store(seq + 2u, std::memory_order_release);
    }

    // Safe to call concurrently from any thread.
    WindowStateSnapshot load() const noexcept
    {
        std::array<std::uint64_t, k_word_count> words {};
        while (true) {
            const std::uint64_t seq_before = m_seq.load(std::memory_order_acquire);
            if ((seq_before & 1u) != 0u) { continue; }
            for (auto && [dst, src] : stdv::zip(words, m_words)) {
                dst = src.load(std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            const std::uint64_t seq_after = m_seq.load(std::memory_order_acquire);
            if (seq_before == seq_after) {
                return decode(words);
            }
        }
    }

    void reset() noexcept
    {
        this->store(WindowStateSnapshot {});
    }
private:
    std::atomic<std::uint64_t> m_seq {0};
    std::array<std::atomic<std::uint64_t>, k_word_count> m_words {};
};

} // namespace lcf::win::details
