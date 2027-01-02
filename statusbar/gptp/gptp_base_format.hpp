#pragma once

// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

/// format_to() overloads for the core gPTP base types. Split out from
/// gptp_base.hpp so consumers that only need the data structures do not
/// pay the compile-time cost of <format>.

#include "statusbar/gptp/gptp_base.hpp"
#include "statusbar/tsn/tsn_ptp_header_format.hpp"

namespace statusbar::gptp {

/// Re-export the tsn::format_to function so gPTP format_to overloads can
/// find ClockIdentity formatting via unqualified lookup.
using tsn::format_to;

/// Format a SourcePortIdentity to an output iterator
}  // namespace statusbar::gptp
