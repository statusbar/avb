// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

/// ACMP Talker State Machine action implementations

#include "statusbar/atdecc/atdecc_acmp_talker_sm.hpp"

#include "statusbar/atdecc/atdecc_acmp.hpp"
#include "statusbar/ieee/ieee_ethernet.hpp"
#include "statusbar/sm/sm_core.hpp"

#include <cstdint>
#include <functional>

namespace statusbar::atdecc::talker_actions {

static void fill_stream_info_and_send(AcmpCommandResponse& resp, TalkerStreamInfoDynamic<> const& stream, TalkerContext<>& ctx)
{
    resp.stream_id = stream.stream_id;
    resp.stream_dest_mac = stream.stream_dest_mac;
    resp.stream_vlan_id = stream.stream_vlan_id;
    resp.connection_count = static_cast<uint16_t>(stream.connection_count());

    if (static_cast<bool>(ctx.tx_response)) {
        ctx.tx_response(resp);
    }
}

/// Start the response to the command just received: a copy of the command with the response's message type.
static void start_response(TalkerContext<>& ctx, uint8_t response_type)
{
    ctx.response = ctx.rcvd_cmd_resp;
    ctx.response.set_message_type(response_type);
}

/// Send the response with a status that refuses the command.
static void send_refusal(TalkerContext<>& ctx, uint8_t status)
{
    ctx.response.set_status(status);
    if (static_cast<bool>(ctx.tx_response)) {
        ctx.tx_response(ctx.response);
    }
}

/// The stream the command names, when it exists and the command's controller may change it.
/// Otherwise the refusal has been sent and the result is null.
static auto stream_to_change(TalkerContext<>& ctx) -> TalkerStreamInfoDynamic<>*
{
    auto const& cmd = ctx.rcvd_cmd_resp;

    // Validate stream exists
    auto* stream = ctx.get_stream(cmd.talker_unique_id.get());
    if (stream == nullptr) {
        send_refusal(ctx, ACMP_STATUS_TALKER_UNKNOWN_ID);
        return nullptr;
    }

    // Authorization check
    if (ctx.is_authorized && (!ctx.is_authorized(cmd.controller_entity_id))) {
        send_refusal(ctx, ACMP_STATUS_CONTROLLER_NOT_AUTHORIZED);
        return nullptr;
    }
    return stream;
}

/// Add the command's listener to the stream's connected listeners and give the status to answer with.
/// A listener that is already connected is a success: the command is idempotent.
static auto connect_listener(TalkerStreamInfoDynamic<>& stream, AcmpCommandResponse const& cmd) -> uint8_t
{
    if (stream.add_listener({.listener_entity_id = cmd.listener_entity_id, .listener_unique_id = cmd.listener_unique_id.get()})) {
        return ACMP_STATUS_SUCCESS;
    }
    // Already at max connections or already connected
    if (stream.contains_listener(
            {.listener_entity_id = cmd.listener_entity_id, .listener_unique_id = cmd.listener_unique_id.get()})) {
        return ACMP_STATUS_SUCCESS;
    }
    return ACMP_STATUS_TALKER_NO_STREAM_INDEX;
}

void handle_connect_tx(TalkerContext<>& ctx, sm::TimePoint /*event_time*/)
{
    start_response(ctx, ACMP_MESSAGE_TYPE_CONNECT_TX_RESPONSE);
    auto* stream = stream_to_change(ctx);
    if (stream == nullptr) {
        return;
    }
    ctx.response.set_status(connect_listener(*stream, ctx.rcvd_cmd_resp));
    fill_stream_info_and_send(ctx.response, *stream, ctx);
}

void handle_disconnect_tx(TalkerContext<>& ctx, sm::TimePoint /*event_time*/)
{
    start_response(ctx, ACMP_MESSAGE_TYPE_DISCONNECT_TX_RESPONSE);
    auto* stream = stream_to_change(ctx);
    if (stream == nullptr) {
        return;
    }

    // Remove listener from stream's connected listeners
    stream->remove_listener(
        {.listener_entity_id = ctx.rcvd_cmd_resp.listener_entity_id,
         .listener_unique_id = ctx.rcvd_cmd_resp.listener_unique_id.get()});
    ctx.response.set_status(ACMP_STATUS_SUCCESS);
    fill_stream_info_and_send(ctx.response, *stream, ctx);
}

void handle_get_tx_state(TalkerContext<>& ctx, sm::TimePoint /*event_time*/)
{
    auto& cmd = ctx.rcvd_cmd_resp;
    auto& resp = ctx.response;

    // Initialize response from command
    resp = cmd;
    resp.set_message_type(ACMP_MESSAGE_TYPE_GET_TX_STATE_RESPONSE);

    // Validate stream exists
    auto const* stream = ctx.get_stream(cmd.talker_unique_id.get());
    if (stream == nullptr) {
        resp.set_status(ACMP_STATUS_TALKER_UNKNOWN_ID);
        if (static_cast<bool>(ctx.tx_response)) {
            ctx.tx_response(resp);
        }
        return;
    }

    resp.set_status(ACMP_STATUS_SUCCESS);

    fill_stream_info_and_send(resp, *stream, ctx);
}

void handle_get_tx_connection(TalkerContext<>& ctx, sm::TimePoint /*event_time*/)
{
    auto& cmd = ctx.rcvd_cmd_resp;
    auto& resp = ctx.response;

    // Initialize response from command
    resp = cmd;
    resp.set_message_type(ACMP_MESSAGE_TYPE_GET_TX_CONNECTION_RESPONSE);

    // Validate stream exists
    auto const* stream = ctx.get_stream(cmd.talker_unique_id.get());
    if (stream == nullptr) {
        resp.set_status(ACMP_STATUS_TALKER_UNKNOWN_ID);
        if (static_cast<bool>(ctx.tx_response)) {
            ctx.tx_response(resp);
        }
        return;
    }

    // connection_count in the command is used as index
    uint16_t const index = cmd.connection_count.get();
    if (index >= stream->connection_count()) {
        resp.set_status(ACMP_STATUS_NO_SUCH_CONNECTION);
        resp.connection_count = static_cast<uint16_t>(stream->connection_count());
        if (static_cast<bool>(ctx.tx_response)) {
            ctx.tx_response(resp);
        }
        return;
    }

    resp.set_status(ACMP_STATUS_SUCCESS);

    // Return the listener at the given index
    auto const* listener = stream->get_listener(index);
    if (listener != nullptr) {
        resp.listener_entity_id = listener->listener_entity_id;
        resp.listener_unique_id = listener->listener_unique_id;
    }

    // Echo back the requested index per IEEE 1722.1 Clause 8.2.4.6 (instead of actual count)
    resp.stream_id = stream->stream_id;
    resp.stream_dest_mac = stream->stream_dest_mac;
    resp.stream_vlan_id = stream->stream_vlan_id;
    resp.connection_count = cmd.connection_count;

    if (static_cast<bool>(ctx.tx_response)) {
        ctx.tx_response(resp);
    }
}

}  // namespace statusbar::atdecc::talker_actions
