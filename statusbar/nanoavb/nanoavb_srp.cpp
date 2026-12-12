// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

#include "statusbar/nanoavb/nanoavb_srp.hpp"

#include "statusbar/srp/srp_msrp.hpp"
#include "statusbar/srp/srp_msrp_participant.hpp"
#include "statusbar/srp/srp_mvrp.hpp"
#include "statusbar/srp/srp_mvrp_participant.hpp"

#include <algorithm>
#include <cstdint>
#include <span>

namespace statusbar::nanoavb {

//
// Construction helpers — ensure the underlying participant is started
// (BEGIN! fired on LeaveAll/Periodic FSMs, timers armed) on first use.
// We do this lazily so simple tests that only check getters without
// calling tick() still behave.
//
// ============================================================
// MvrpHandler
// ============================================================

namespace {

[[nodiscard]] auto holds(std::span<uint16_t const> const vlans, uint16_t const vlan_id) noexcept -> bool
{
    return std::ranges::find(vlans, vlan_id) != vlans.end();
}

/// @p vlan_id in @p vlans, once. A list is as long as the handler has slots,
/// so an id it has no room for is one no slot could be found for either.
template <class Ids>
void hold(Ids& vlans, uint16_t const vlan_id)
{
    if (!holds(vlans, vlan_id)) {
        (void)vlans.try_push_back(vlan_id);
    }
}

template <class Ids>
void let_go(Ids& vlans, uint16_t const vlan_id)
{
    if (auto* const held = std::ranges::find(vlans, vlan_id); held != vlans.end()) {
        vlans.erase(held);
    }
}

[[nodiscard]] auto no_room(Status const& declared) noexcept -> bool
{
    return !declared.has_value() && declared.error() == make_error_code(NanoAvbError::VlanTableFull);
}

}  // namespace

auto MvrpHandler::register_vlan(uint16_t const vlan_id, TimePoint const now) -> Status
{
    auto declared = declare(vlan_id, now);
    if (declared.has_value()) {
        hold(entity_vlans_, vlan_id);
        let_go(entity_waiting_, vlan_id);
    } else if (no_room(declared)) {
        hold(entity_waiting_, vlan_id);
    }
    return declared;
}

auto MvrpHandler::withdraw_vlan(uint16_t const vlan_id, TimePoint const now) -> Status
{
    let_go(entity_vlans_, vlan_id);
    let_go(entity_waiting_, vlan_id);
    // Milan v1.3 4.4.1: a settled sink on the VLAN keeps it declared.
    if (holds(sink_vlans_, vlan_id)) {
        return success();
    }
    return undeclare(vlan_id, now);
}

void MvrpHandler::set_sink_vlans(std::span<uint16_t const> const vlans, TimePoint const now)
{
    VlanIds next{};
    VlanIds waiting{};
    for (uint16_t const vlan_id : vlans) {
        take_sink_vlan(next, waiting, vlan_id, now);
    }
    for (uint16_t const vlan_id : sink_vlans_) {
        if (!holds(next, vlan_id) && !holds(entity_vlans_, vlan_id)) {
            (void)undeclare(vlan_id, now);
        }
    }
    sink_vlans_ = next;
    sink_waiting_ = waiting;
}

void MvrpHandler::take_sink_vlan(VlanIds& next, VlanIds& waiting, uint16_t const vlan_id, TimePoint const now)
{
    if (holds(next, vlan_id)) {
        return;
    }
    bool const declared = holds(sink_vlans_, vlan_id) || holds(entity_vlans_, vlan_id);
    if (Status const made = declared ? success() : declare(vlan_id, now); made.has_value()) {
        (void)next.try_push_back(vlan_id);
    } else if (no_room(made)) {
        hold(waiting, vlan_id);
    }
}

void MvrpHandler::declare_waiting(VlanIds& waiting, VlanIds& held, TimePoint const now)
{
    auto const taken = [&](uint16_t const vlan_id) {
        bool const declared = holds(entity_vlans_, vlan_id) || holds(sink_vlans_, vlan_id);
        return (declared || declare(vlan_id, now).has_value()) && held.try_push_back(vlan_id) != nullptr;
    };
    waiting.erase(std::remove_if(waiting.begin(), waiting.end(), taken), waiting.end());
}

auto MvrpHandler::declare(uint16_t vlan_id, TimePoint now) -> Status
{
    if (vlan_id == 0 || vlan_id > 4094) {
        return failure(make_error_code(NanoAvbError::InvalidVlanId));
    }
    // No slot of the handler's, or no record of the participant's: either
    // way the slot is left as it was and nothing is declared.
    auto* const slot = slot_for(vlan_id);
    if (slot == nullptr || !join(vlan_id, now)) {
        return failure(make_error_code(NanoAvbError::VlanTableFull));
    }
    *slot = VlanInfo{.vlan_id = vlan_id, .state = VlanState::Pending};
    return success();
}

auto MvrpHandler::join(uint16_t const vlan_id, TimePoint const now) -> bool
{
    if (!started_) {
        participant_.start(now);
        started_ = true;
    }
    // The participant's table also holds every VLAN the port has registered
    // from the network: full of those, it refuses a VLAN of ours it has no
    // record of.
    return participant_.declare_vlan(vlan_id, now).has_value();
}

auto MvrpHandler::slot_for(uint16_t const vlan_id) noexcept -> VlanInfo*
{
    // vlans_ is fixed-capacity (no heap): the VLAN's own slot, else a free
    // one, else one a withdrawn (Unregistered) VLAN left. A live VLAN never
    // loses its slot to a newcomer.
    if (auto* const own = std::ranges::find(vlans_, vlan_id, &VlanInfo::vlan_id); own != vlans_.end()) {
        return own;
    }
    if (auto* const fresh = vlans_.try_push_back(VlanInfo{.vlan_id = vlan_id, .state = VlanState::Unregistered});
        fresh != nullptr) {
        return fresh;
    }
    auto* const spare = std::ranges::find(vlans_, VlanState::Unregistered, &VlanInfo::state);
    return spare != vlans_.end() ? spare : nullptr;
}

auto MvrpHandler::undeclare(uint16_t vlan_id, TimePoint now) -> Status
{
    for (auto& vlan : vlans_) {
        if (vlan.vlan_id == vlan_id) {
            vlan.state = VlanState::Unregistered;
            (void)participant_.withdraw_vlan(vlan_id, now);
            return success();
        }
    }
    return success();
}

void MvrpHandler::withdraw_all(TimePoint now)
{
    if (!started_) {
        return;
    }
    for (auto& vlan : vlans_) {
        if (vlan.state != VlanState::Unregistered) {
            vlan.state = VlanState::Unregistered;
            (void)participant_.withdraw_vlan(vlan.vlan_id, now);
        }
    }
    participant_.transmit_pending(now);
    // The end of the run: the next use starts the participant again (BEGIN!).
    participant_.stop();
    started_ = false;
    release_holds();
}

auto MvrpHandler::get_vlan_state(uint16_t vlan_id) const noexcept -> VlanState
{
    for (auto const& vlan : vlans_) {
        if (vlan.vlan_id == vlan_id) {
            return vlan.state;
        }
    }
    return VlanState::Unregistered;
}

auto MvrpHandler::receive_packet(std::span<uint8_t const> packet, TimePoint now) -> void
{
    // Minimal skeleton validation of the MVRP PDU header.
    if (packet.size() < 3) {
        return;
    }
    if (!started_) {
        participant_.start(now);
        started_ = true;
    }
    participant_.receive_pdu(packet, now);
}

auto MvrpHandler::tick(TimePoint now) -> void
{
    if (!started_) {
        participant_.start(now);
        started_ = true;
    }
    participant_.tick(now);
    // What there was no room for, tried again: the records the network's
    // VLANs held are free once those have left.
    declare_waiting(entity_waiting_, entity_vlans_, now);
    declare_waiting(sink_waiting_, sink_vlans_, now);
}

}  // namespace statusbar::nanoavb
