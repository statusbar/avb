// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

// clang-format off
// Include order differs between clang-19 and clang-22 here — wrap-off
// pins it so both versions produce the same layout.
#include "statusbar/owlm/owlm_packet.hpp"
#include "statusbar/buffer/span_utils.hpp"
#include "statusbar/status/statusbar_assert.hpp"

#include <cstring>
// clang-format on

namespace statusbar::owlm {

namespace {

using ieee::doublet_t;
using ieee::octlet_t;
using ieee::quadlet_t;

/// The 32-byte OWLM header as it appears on the wire — every multi-byte
/// field is an ieee network-ordered type, so encode/decode are a single
/// struct copy with no per-field byte marshalling.
struct OwlmWireHeader
{
    quadlet_t magic{0};
    doublet_t version{0};
    doublet_t flags{0};
    ieee::Eui64 sender_eui64{};
    quadlet_t sequence{0};
    octlet_t tx_gptp_ns{0};  ///< int64 carried in two's-complement bits
    quadlet_t tx_interval_us{0};
};

static_assert(sizeof(OwlmWireHeader) == OwlmPacket::HEADER_SIZE, "OwlmWireHeader must match the wire header size");
static_assert(alignof(OwlmWireHeader) == 1);

/// What is wrong with a wire header's fixed fields: its magic, its version
/// or a reserved flag. No error when all three are as this version sends them.
auto header_fault(OwlmWireHeader const& hdr) -> std::error_code
{
    if (hdr.magic != OwlmPacket::MAGIC) {
        return make_error_code(OwlmError::InvalidMagic);
    }
    if (hdr.version != OwlmPacket::VERSION) {
        return make_error_code(OwlmError::UnsupportedVersion);
    }
    if (hdr.flags != 0) {
        return make_error_code(OwlmError::ReservedFlagsSet);
    }
    return {};
}

/// Copy a wire header's sender, sequence, transmit time and interval into
/// @p out in host order.
void store_fields(OwlmWireHeader const& hdr, OwlmPacket& out)
{
    out.sender_eui64 = hdr.sender_eui64;
    out.sequence = hdr.sequence.get();
    out.tx_gptp_ns = static_cast<int64_t>(hdr.tx_gptp_ns.get());
    out.tx_interval_us = hdr.tx_interval_us.get();
}

/// What is wrong with a decoded packet's timing fields: an interval outside
/// the allowed range, or a transmit time that says the sender is not synced.
auto timing_fault(OwlmPacket const& packet) -> std::error_code
{
    if ((packet.tx_interval_us == 0) || (packet.tx_interval_us > OwlmPacket::max_interval_us)) {
        return make_error_code(OwlmError::InvalidInterval);
    }
    if (packet.tx_gptp_ns <= 0) {
        return make_error_code(OwlmError::SenderNotSynced);
    }
    return {};
}

}  // namespace

auto encode_owlm_packet(OwlmPacket const& p, std::span<uint8_t> buf) -> size_t
{
    auto const buf_size = buf.size();
    STATUSBAR_ASSERT(buf_size >= OwlmPacket::HEADER_SIZE);

    OwlmWireHeader hdr{};
    hdr.magic = OwlmPacket::MAGIC;
    hdr.version = OwlmPacket::VERSION;
    hdr.flags = 0;
    hdr.sender_eui64 = p.sender_eui64;
    hdr.sequence = p.sequence;
    hdr.tx_gptp_ns = static_cast<uint64_t>(p.tx_gptp_ns);
    hdr.tx_interval_us = p.tx_interval_us;

    statusbar::span_copy(buf.first(OwlmPacket::HEADER_SIZE), statusbar::make_const_span(hdr));
    return OwlmPacket::HEADER_SIZE;
}

auto decode_owlm_packet(std::span<uint8_t const> buf, OwlmPacket& out) -> std::error_code
{
    if (buf.size() < OwlmPacket::HEADER_SIZE) {
        return make_error_code(OwlmError::DatagramTooShort);
    }

    OwlmWireHeader hdr{};
    statusbar::span_load(hdr, buf.first(OwlmPacket::HEADER_SIZE));

    if (auto const fault = header_fault(hdr)) {
        return fault;
    }

    store_fields(hdr, out);
    return timing_fault(out);
}

}  // namespace statusbar::owlm
