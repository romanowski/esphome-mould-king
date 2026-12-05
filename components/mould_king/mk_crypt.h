// MouldKing BLE telegram encryption.
//
// Port of MouldKingCrypt from J0EK3R/mkconnect-python
// (https://github.com/J0EK3R/mkconnect-python), MIT License, (c) 2024 J0EK3R.
// See THIRD-PARTY-NOTICES.md.
//
// Pure C++ with no ESP/ESPHome dependencies so it can be unit-tested on a host.
#pragma once

#include <cstddef>
#include <cstdint>

namespace mkcore {

// Encrypted telegrams are always 24 bytes long.
static constexpr size_t MK_CRYPT_OUT_LEN = 24;
// Largest raw telegram that still fits into the 24-byte output (24 - 5 preamble - 2 crc - 3 header).
static constexpr size_t MK_CRYPT_MAX_RAW_LEN = 14;

// Encrypts `raw` (raw_len <= MK_CRYPT_MAX_RAW_LEN) into `out` (MK_CRYPT_OUT_LEN bytes).
// Returns false if raw_len is too long.
bool mk_crypt(const uint8_t *raw, size_t raw_len, uint8_t out[MK_CRYPT_OUT_LEN]);

// Builds the full 31-byte legacy advertising payload:
//   02 01 02 | 1B FF F0 FF | 24 encrypted bytes
static constexpr size_t MK_ADV_LEN = 31;
static constexpr uint16_t MK_COMPANY_ID = 0xFFF0;
bool mk_build_adv(const uint8_t *raw, size_t raw_len, uint8_t out[MK_ADV_LEN]);

}  // namespace mkcore
