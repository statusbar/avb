#pragma once

// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

#include "statusbar/buffer/buffer.hpp"
#include "statusbar/ieee/ieee.hpp"
#include "statusbar/status/status.hpp"
#include "statusbar/tsn/tsn.hpp"

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <span>
#include <string_view>

namespace statusbar::gptp {

using ieee::doublet_t;
using ieee::octet_t;
using ieee::octlet_t;
using ieee::quadlet_t;
using ieee::sextlet_t;
using statusbar::BufferError;
using statusbar::failure;
using statusbar::StatusValue;
using statusbar::success;

//
// gPTP Constants (IEEE 802.1AS)
//
constexpr uint16_t GPTP_ETHERTYPE = 0x88F7;

/// gPTP Multicast MAC address - canonical definition in ieee::protocols::GPTP_MULTICAST_MAC
inline constexpr auto const& GPTP_MULTICAST_MAC = ieee::protocols::GPTP_MULTICAST_MAC;

// Message types
constexpr uint8_t MESSAGE_TYPE_SYNC = tsn::PTP_MESSAGE_SYNC;
constexpr uint8_t MESSAGE_TYPE_DELAY_REQ = tsn::PTP_MESSAGE_DELAY_REQ;
constexpr uint8_t MESSAGE_TYPE_PDELAY_REQ = tsn::PTP_MESSAGE_PDELAY_REQ;
constexpr uint8_t MESSAGE_TYPE_PDELAY_RESP = tsn::PTP_MESSAGE_PDELAY_RESP;
constexpr uint8_t MESSAGE_TYPE_FOLLOW_UP = tsn::PTP_MESSAGE_FOLLOW_UP;
constexpr uint8_t MESSAGE_TYPE_DELAY_RESP = tsn::PTP_MESSAGE_DELAY_RESP;
constexpr uint8_t MESSAGE_TYPE_PDELAY_RESP_FOLLOW_UP = tsn::PTP_MESSAGE_PDELAY_RESP_FOLLOW_UP;
constexpr uint8_t MESSAGE_TYPE_ANNOUNCE = tsn::PTP_MESSAGE_ANNOUNCE;
constexpr uint8_t MESSAGE_TYPE_SIGNALING = tsn::PTP_MESSAGE_SIGNALING;
constexpr uint8_t MESSAGE_TYPE_MANAGEMENT = tsn::PTP_MESSAGE_MANAGEMENT;

// Version constants
constexpr uint8_t VERSION_PTP = tsn::PTP_VERSION;
constexpr uint8_t SDO_ID = 1;

// Message sizes
constexpr size_t HEADER_LENGTH = 34;
constexpr size_t SYNC_MESSAGE_LENGTH = 44;
constexpr size_t FOLLOW_UP_MESSAGE_LENGTH = 44;
constexpr size_t PDELAY_REQ_MESSAGE_LENGTH = 54;
constexpr size_t PDELAY_RESP_MESSAGE_LENGTH = 54;

//
// What messages are made of - the types that every PTP profile shares, from statusbar.tsn
//
using ClockIdentity = tsn::ClockIdentity;
using SourcePortIdentity = tsn::PtpPortIdentity;
using Timestamp = tsn::PtpTimestamp;
using ClockQuality = tsn::PtpClockQuality;

/// Get human-readable name for gPTP message type
[[nodiscard]] inline auto message_type_name(uint8_t const msg_type) noexcept -> std::string_view
{
    return tsn::ptp_message_type_name(msg_type);
}

}  // namespace statusbar::gptp

// Export using declarations for ADL to find the template functions
namespace statusbar::gptp {
using protocol::load_unchecked;
using protocol::store_unchecked;
}  // namespace statusbar::gptp
