#pragma once

// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

#include "statusbar/buffer/buffer.hpp"
#include "statusbar/gptp/gptp_base.hpp"
#include "statusbar/ieee/ieee.hpp"
#include "statusbar/status/status.hpp"

#include <bit>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace statusbar::gptp {

using ieee::doublet_t;
using ieee::octet_t;
using ieee::octlet_t;
using ieee::quadlet_t;
using statusbar::BufferError;
using statusbar::failure;
using statusbar::StatusValue;
using statusbar::success;

//
// MessageHeader (34 bytes)
// IEEE 802.1AS-2020 Clause 10.6.2.1 Table 10-7 - PTP message header
// The layout and accessors are every PTP profile's (tsn::PtpMessageHeader); what is
// added here is what 802.1AS requires of the fields.
//
struct MessageHeader : tsn::PtpMessageHeader
{
    /// Initialize header for a typical gPTP message: as PtpMessageHeader::init(),
    /// with gPTP's majorSdoId and the ptpTimescale flag, which 802.1AS
    /// requires.
    constexpr void init(uint8_t msg_type, uint16_t msg_len, uint16_t seq_id = 0) noexcept
    {
        PtpMessageHeader::init(msg_type, msg_len, seq_id);
        set_major_sdo_id(SDO_ID);
        flags = tsn::PTP_FLAG_TIMESCALE;
    }

    /// Check if this is a valid gPTP message header
    [[nodiscard]] constexpr auto is_valid() const noexcept -> bool
    {
        if (major_sdo_id() != SDO_ID) {
            return false;
        }
        if (version_ptp() != VERSION_PTP) {
            return false;
        }
        if (!is_valid_message_type(message_type())) {
            return false;
        }
        return message_length >= LENGTH;
    }

    auto operator<=>(MessageHeader const& rhs) const noexcept -> std::strong_ordering = default;
};

static_assert(sizeof(MessageHeader) == MessageHeader::LENGTH, "MessageHeader must be exactly 34 bytes");

}  // namespace statusbar::gptp

// Serialization traits - MessageHeader is a packed wire format struct
template <>
struct statusbar::traits::is_serializable_wire_fixed_struct<statusbar::gptp::MessageHeader> : std::true_type
{};

// Export using declarations for ADL to find the template functions
namespace statusbar::gptp {
using protocol::load_unchecked;
using protocol::store_unchecked;
}  // namespace statusbar::gptp
