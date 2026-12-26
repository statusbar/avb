// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

#include "statusbar/avtp/avtp_crf_stream_output.hpp"

#include <cmath>

namespace statusbar::avtp {

CrfStreamOutputContext::CrfStreamOutputContext(
    StreamId sid, CrfType t, uint32_t base_freq, CrfPull p, uint16_t ts_interval, uint16_t ts_per_pkt)
    : type{t}
    , base_frequency{base_freq}
    , pull{p}
    , timestamp_interval{ts_interval}
    , timestamps_per_packet{ts_per_pkt}
    , stream_id{sid}
{}

void CrfStreamOutputContext::reset() noexcept
{
    sequence_num = 0;
    next_timestamp_ns = 0;
    started = false;
    packets_sent = 0;
    total_timestamps_sent = 0;
}

auto CrfStreamOutputContext::nominal_period_ns() const noexcept -> double
{
    double const freq = crf_calculate_frequency(base_frequency, pull);
    if (freq <= 0.0) {
        return 0.0;
    }
    return 1'000'000'000.0 / freq;
}

auto CrfStreamOutputContext::timestamp_spacing_ns() const noexcept -> double
{
    return nominal_period_ns() * timestamp_interval;
}

namespace {

/// Initialize @p pdu's header for the context's CRF type and give it the
/// context's sequence number. A type this output does not know is sent as
/// an audio sample stream.
void init_header(CrfStreamOutputContext const& ctx, CrfPdu& pdu) noexcept
{
    switch (ctx.type) {
        case CrfType::audio_sample:
            pdu.init_audio_sample(ctx.stream_id, ctx.base_frequency, ctx.pull, ctx.timestamp_interval, ctx.timestamps_per_packet);
            break;
        case CrfType::video_frame:
            pdu.init_video_frame(ctx.stream_id, ctx.base_frequency, ctx.pull, ctx.timestamp_interval, ctx.timestamps_per_packet);
            break;
        case CrfType::video_line:
            pdu.init_video_line(ctx.stream_id, ctx.base_frequency, ctx.pull, ctx.timestamp_interval, ctx.timestamps_per_packet);
            break;
        case CrfType::machine_cycle:
            pdu.init_machine_cycle(ctx.stream_id, ctx.base_frequency, ctx.pull, ctx.timestamp_interval, ctx.timestamps_per_packet);
            break;
        default:
            pdu.init_audio_sample(ctx.stream_id, ctx.base_frequency, ctx.pull, ctx.timestamp_interval, ctx.timestamps_per_packet);
            break;
    }
    pdu.set_sequence_num(ctx.sequence_num);
}

/// Write one packet's timestamps into @p timestamp_data, each one the
/// timestamp spacing after the last. The first call anchors the sequence
/// on @p gptp_now_ns.
void write_timestamps(CrfStreamOutputContext& ctx, std::span<uint8_t> timestamp_data, uint64_t gptp_now_ns) noexcept
{
    // Anchor timestamp sequence on first call
    if (!ctx.started) {
        ctx.next_timestamp_ns = gptp_now_ns;
        ctx.started = true;
    }

    // Compute spacing between consecutive timestamps
    double const spacing = ctx.timestamp_spacing_ns();
    uint64_t const spacing_int = static_cast<uint64_t>(std::round(spacing));

    // Write timestamps
    for (uint16_t i = 0; i < ctx.timestamps_per_packet; ++i) {
        (void)crf_set_timestamp(timestamp_data, i, ctx.next_timestamp_ns);
        ctx.next_timestamp_ns += spacing_int;
    }
}

/// Count one packet as sent: the next sequence number, its timestamps and
/// the packet itself.
void count_packet(CrfStreamOutputContext& ctx) noexcept
{
    ctx.sequence_num = static_cast<uint8_t>((ctx.sequence_num + 1U) & 0xFFU);
    ctx.total_timestamps_sent += ctx.timestamps_per_packet;
    ++ctx.packets_sent;
}

}  // namespace

auto CrfStreamOutputContext::build_packet(CrfPdu& pdu, std::span<uint8_t> timestamp_data, uint64_t gptp_now_ns) noexcept -> size_t
{
    size_t const required = static_cast<size_t>(timestamps_per_packet) * CrfPdu::TIMESTAMP_SIZE;
    if ((timestamp_data.size() < required) || (timestamps_per_packet == 0)) {
        return 0;
    }

    init_header(*this, pdu);
    write_timestamps(*this, timestamp_data, gptp_now_ns);
    count_packet(*this);
    return required;
}

}  // namespace statusbar::avtp
