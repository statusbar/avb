#pragma once

// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

/// format_to() overloads for AVTP MaapDu. Split from avtp_maap.hpp
/// so consumers that only need the data structures do not pay the
/// compile-time cost of <format>.

#include "statusbar/avtp/avtp_maap.hpp"
#include "statusbar/ieee/ieee_ethernet_format.hpp"
#include "statusbar/tsn/tsn_stream_id_format.hpp"

#include <format>
#include <string_view>

namespace statusbar::avtp {

namespace detail {

/// Format one MAAP address range on its own indented line
/// @param out The output iterator to write formatted text to
/// @param label The name of the range, "requested" or "conflict"
/// @param start The first address of the range
/// @param count The number of addresses in the range
template <typename OutputIt>
auto format_maap_range_to(OutputIt out, std::string_view label, Eui48 const& start, uint16_t count) -> OutputIt
{
    out = std::format_to(out, "\n        {}: start=", label);
    out = ieee::format_to(out, start);
    return std::format_to(out, " count={}", count);
}

}  // namespace detail

/// Format a MaapDu to an output iterator
/// @param out The output iterator to write formatted text to
/// @param maap The MAAP PDU to format
template <typename OutputIt>
auto format_to(OutputIt out, MaapDu const& maap) -> OutputIt
{
    out = std::format_to(out, "MAAP: {} stream_id=", maap_message_type_name(maap.message_type()));
    out = tsn::format_to(out, maap.stream_id());
    out = detail::format_maap_range_to(out, "requested", maap.requested_start_address, maap.requested_count.get());

    // Only show conflict fields for Defend messages or if they are non-zero
    uint16_t const conf_count = maap.conflict_count.get();
    if (maap.is_defend() || (conf_count != 0)) {
        out = detail::format_maap_range_to(out, "conflict", maap.conflict_start_address, conf_count);
    }

    return out;
}

}  // namespace statusbar::avtp
