// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

#include "statusbar/avtp/avtp_stream_common.hpp"

#include <cstdint>

namespace statusbar::avtp {

namespace {
/// The 32-bit timestamp field counts nanoseconds and wraps after this many.
constexpr int64_t FIELD_WRAP_NS = int64_t{1} << 32;

/// How far @p time_ns is from @p now_ns, either way, by the signed
/// difference of the two 64-bit values.
[[nodiscard]] auto distance_ns(uint64_t time_ns, uint64_t now_ns) noexcept -> int64_t
{
    int64_t const dist = static_cast<int64_t>(time_ns) - static_cast<int64_t>(now_ns);
    return dist < 0 ? -dist : dist;
}

/// Whichever of @p kept and @p other is nearer @p now_ns; @p kept when
/// they are as near.
[[nodiscard]] auto nearer_to(uint64_t now_ns, uint64_t kept, uint64_t other) noexcept -> uint64_t
{
    return distance_ns(other, now_ns) < distance_ns(kept, now_ns) ? other : kept;
}
}  // namespace

auto reconstruct_avtp_timestamp(uint32_t avtp_timestamp, uint64_t gptp_now_ns) noexcept -> uint64_t
{
    // The AVTP timestamp carries the lower 32 bits of the gPTP time in nanoseconds.
    // We reconstruct the full 64-bit value by taking the upper 32 bits from the
    // approximate receive time and the lower 32 bits from the AVTP field.
    //
    // The presentation time is typically slightly ahead of "now" (within a few ms),
    // so we pick the reconstruction closest to gptp_now_ns.
    uint64_t const candidate = (gptp_now_ns & 0xFFFF'FFFF'0000'0000ULL) | avtp_timestamp;

    // Check if wrapping the upper bits by +1 or -1 gives a closer result.
    constexpr uint64_t wrap = 0x1'0000'0000ULL;  // 2^32
    uint64_t best = candidate;

    // Try candidate + 2^32 (avtp_timestamp is in the next upper-32-bit epoch)
    if ((candidate + wrap) > candidate) {  // overflow guard
        best = nearer_to(gptp_now_ns, best, candidate + wrap);
    }

    // Try candidate - 2^32 (avtp_timestamp is in the previous upper-32-bit epoch)
    if (candidate >= wrap) {
        best = nearer_to(gptp_now_ns, best, candidate - wrap);
    }

    return best;
}

auto reconstruct_avtp_timestamp(uint32_t const avtp_timestamp, Nanoseconds const now) noexcept -> Nanoseconds
{
    // The field is the low 32 bits of the time, so the time nearest to now
    // that carries it is now plus the signed 32-bit step from now's own low
    // bits to the field. Exactly half a wrap away two times are as near; the
    // one that shares now's upper bits is kept, as the unsigned form keeps it.
    auto const now_bits = static_cast<uint64_t>(now.count());
    auto const now_low = static_cast<uint32_t>(now_bits);
    int64_t step = static_cast<int32_t>(avtp_timestamp - now_low);
    if ((step == INT32_MIN) && (avtp_timestamp > now_low)) {
        step = -step;
    }
    // A stream time is never below zero. In the first half wrap of a timeline
    // the nearest value can be, for a field too far ahead to be a true one;
    // the answer is then the field as it stands, the same value a wrap later.
    auto const nearest = static_cast<int64_t>(now_bits + static_cast<uint64_t>(step));
    return Nanoseconds{nearest < 0 ? nearest + FIELD_WRAP_NS : nearest};
}

}  // namespace statusbar::avtp
