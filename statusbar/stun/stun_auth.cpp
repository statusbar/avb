// Copyright 2026 Jeff Koftinoff <jeff.koftinoff@statusbar.com>
// SPDX-License-Identifier: MIT

#include "statusbar/stun/stun_auth.hpp"

#include "statusbar/buffer/span_utils.hpp"
#include "statusbar/ieee/ieee.hpp"
#include "statusbar/stun/stun_message.hpp"

#include <cstring>

namespace statusbar::stun {

namespace {

// Byte marshalling via the ieee network-ordered types, adapted to the
// raw-pointer cursor style used here.
void write_u16_be(uint8_t* p, uint16_t v) noexcept
{
    ieee::doublet_t const d{v};
    statusbar::span_copy(std::span<uint8_t, 2>{p, 2}, d.span());
}

[[nodiscard]] auto read_u16_be(uint8_t const* p) noexcept -> uint16_t
{
    ieee::doublet_t d{};
    statusbar::span_copy(d.span(), std::span<uint8_t const, 2>{p, 2});
    return d.get();
}

/// Compute the deterministic AES-128-SIV tag over `aad` with empty
/// plaintext. The library encrypts in place; an empty span is a no-op.
[[nodiscard]] auto compute_siv_tag(statusbar::crypto::Aes128SivKey const& key, std::span<uint8_t const> aad) -> MicTag
{
    std::span<uint8_t> const empty_plaintext{};
    auto const tag = statusbar::crypto::aes128_siv_encrypt(key, empty_plaintext, aad);
    MicTag out{};
    statusbar::span_copy(statusbar::make_span(out), statusbar::make_const_span(tag));
    return out;
}

[[nodiscard]] auto verify_siv_tag(
    statusbar::crypto::Aes128SivKey const& key, std::span<uint8_t const> aad, std::span<uint8_t const, MIC_SIZE> tag) -> bool
{
    std::span<uint8_t> const empty{};
    return statusbar::crypto::aes128_siv_decrypt(key, empty, tag, aad);
}

/// Octets the MIC attribute occupies on the wire: its TLV header and the tag.
constexpr size_t MIC_TLV_SIZE = ATTRIBUTE_HEADER_SIZE + MIC_SIZE;

/// Whether a message that ends at `cursor` cannot take a MIC attribute in a
/// buffer of `buf_size` octets: the header is not complete, or the
/// attribute would run past the buffer.
[[nodiscard]] auto lacks_room_for_mic(size_t cursor, size_t buf_size) noexcept -> bool
{
    return (cursor < HEADER_SIZE) || ((cursor + MIC_TLV_SIZE) > buf_size);
}

/// Write the MIC attribute at `p`: its type, its length and the tag.
void write_mic_tlv(uint8_t* p, MicTag const& tag)
{
    write_u16_be(p + 0, static_cast<uint16_t>(AttributeType::Mic));
    write_u16_be(p + 2, static_cast<uint16_t>(MIC_SIZE));
    statusbar::span_copy(std::span<uint8_t>{p + ATTRIBUTE_HEADER_SIZE, MIC_SIZE}, statusbar::make_const_span(tag));
}

/// The error in the type or length of the MIC attribute header at `tail`,
/// or no error when it names a MIC of the right size.
[[nodiscard]] auto mic_tlv_header_error(uint8_t const* tail) -> std::error_code
{
    if (read_u16_be(tail + 0) != static_cast<uint16_t>(AttributeType::Mic)) {
        return make_error_code(StunError::AuthenticationMissing);
    }
    if (read_u16_be(tail + 2) != MIC_SIZE) {
        return make_error_code(StunError::InvalidAttributeLength);
    }
    return {};
}

/// Whether the tag of the MIC attribute at `mic_offset` authenticates the
/// octets of `datagram` before it.
[[nodiscard]] auto mic_tag_matches(std::span<uint8_t const> datagram, size_t mic_offset, statusbar::crypto::Aes128SivKey const& key)
    -> bool
{
    std::span<uint8_t const, MIC_SIZE> const tag{datagram.data() + mic_offset + ATTRIBUTE_HEADER_SIZE, MIC_SIZE};
    return verify_siv_tag(key, std::span<uint8_t const>{datagram.data(), mic_offset}, tag);
}

}  // namespace

auto append_mic(std::span<uint8_t> buf, size_t& cursor, statusbar::crypto::Aes128SivKey const& key) -> std::error_code
{
    if (lacks_room_for_mic(cursor, buf.size())) {
        return make_error_code(StunError::BufferTooSmall);
    }

    // The body length covers the MIC, and the MIC covers the body length.
    write_u16_be(buf.data() + 2, static_cast<uint16_t>((cursor + MIC_TLV_SIZE) - HEADER_SIZE));

    auto const tag = compute_siv_tag(key, std::span<uint8_t const>{buf.data(), cursor});
    write_mic_tlv(buf.data() + cursor, tag);
    cursor += MIC_TLV_SIZE;
    return {};
}

auto verify_mic(std::span<uint8_t const> datagram, statusbar::crypto::Aes128SivKey const& key, size_t& inner_end_out)
    -> std::error_code
{
    if (datagram.size() < (HEADER_SIZE + MIC_TLV_SIZE)) {
        return make_error_code(StunError::AuthenticationMissing);
    }

    size_t const mic_offset = datagram.size() - MIC_TLV_SIZE;
    if (auto ec = mic_tlv_header_error(datagram.data() + mic_offset); ec) {
        return ec;
    }
    if (!mic_tag_matches(datagram, mic_offset, key)) {
        return make_error_code(StunError::AuthFailed);
    }

    inner_end_out = mic_offset;
    return {};
}

}  // namespace statusbar::stun
