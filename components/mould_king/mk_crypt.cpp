// Port of MouldKingCrypt from J0EK3R/mkconnect-python (MIT, (c) 2024 J0EK3R).
#include "mk_crypt.h"

#include <cstring>

namespace mkcore {

namespace {

constexpr uint8_t PREAMBLE[5] = {0xC1, 0xC2, 0xC3, 0xC4, 0xC5};
constexpr size_t PREAMBLE_LEN = sizeof(PREAMBLE);

uint8_t revert_bits_byte(uint8_t v) {
  uint8_t r = 0;
  for (int i = 0; i < 8; i++)
    if (v & (1u << i))
      r |= (uint8_t) (1u << (7 - i));
  return r;
}

uint16_t revert_bits_u16(uint16_t v) {
  uint16_t r = 0;
  for (int i = 0; i < 16; i++)
    if (v & (1u << i))
      r |= (uint16_t) (1u << (15 - i));
  return r;
}

// 7-bit LFSR state used for whitening.
struct Magic {
  uint8_t a[7];
  Magic(uint8_t seed) {
    a[0] = 1;
    for (int i = 1; i < 7; i++)
      a[i] = (seed >> (6 - i)) & 1;
  }
  uint8_t shift() {
    uint8_t r1 = a[3] ^ a[6];
    a[3] = a[2];
    a[2] = a[1];
    a[1] = a[0];
    a[0] = a[6];
    a[6] = a[5];
    a[5] = a[4];
    a[4] = r1;
    return a[0];
  }
};

void whiten(uint8_t *buf, size_t len, Magic &m) {
  for (size_t i = 0; i < len; i++) {
    uint8_t cur = buf[i];
    unsigned res = 0;
    for (int bit = 0; bit < 8; bit++)
      res += (((cur >> bit) & 1u) ^ m.shift()) << bit;
    buf[i] = (uint8_t) (res & 0xFF);
  }
}

uint16_t checksum(const uint8_t *raw, size_t raw_len) {
  uint32_t r = 0xFFFF;
  for (size_t i = 0; i < PREAMBLE_LEN; i++) {
    r = (r ^ ((uint32_t) PREAMBLE[PREAMBLE_LEN - 1 - i] << 8)) & 0xFFFF;
    for (int b = 0; b < 8; b++) {
      uint32_t top = r & 0x8000;
      r <<= 1;
      if (top)
        r ^= 0x1021;
    }
  }
  for (size_t i = 0; i < raw_len; i++) {
    r = (((uint32_t) revert_bits_byte(raw[i]) << 8) ^ r) & 0xFFFF;
    for (int b = 0; b < 8; b++) {
      uint32_t top = r & 0x8000;
      r <<= 1;
      if (top)
        r ^= 0x1021;
    }
  }
  return revert_bits_u16((uint16_t) (r & 0xFFFF)) ^ 0xFFFF;
}

}  // namespace

bool mk_crypt(const uint8_t *raw, size_t raw_len, uint8_t out[MK_CRYPT_OUT_LEN]) {
  if (raw_len > MK_CRYPT_MAX_RAW_LEN)
    return false;

  const size_t target_len = PREAMBLE_LEN + raw_len + 20;  // <= 39
  uint8_t t[PREAMBLE_LEN + MK_CRYPT_MAX_RAW_LEN + 20];
  memset(t, 0, sizeof(t));

  t[15] = 0x71;
  t[16] = 0x0F;
  t[17] = 0x55;
  for (size_t i = 0; i < PREAMBLE_LEN; i++)
    t[18 + i] = PREAMBLE[PREAMBLE_LEN - 1 - i];
  for (size_t i = 0; i < raw_len; i++)
    t[18 + PREAMBLE_LEN + i] = raw[i];

  for (size_t i = 15; i < PREAMBLE_LEN + 18; i++)
    t[i] = revert_bits_byte(t[i]);

  uint16_t crc = checksum(raw, raw_len);
  t[PREAMBLE_LEN + 18 + raw_len + 0] = crc & 0xFF;
  t[PREAMBLE_LEN + 18 + raw_len + 1] = (crc >> 8) & 0xFF;

  Magic m63(63);
  whiten(t + 18, target_len - 18, m63);
  Magic m37(37);
  whiten(t, target_len, m37);

  const size_t res_len = PREAMBLE_LEN + raw_len + 5;
  memcpy(out, t + 15, res_len);
  for (size_t i = res_len; i < MK_CRYPT_OUT_LEN; i++)
    out[i] = (uint8_t) (i + 1);
  return true;
}

bool mk_build_adv(const uint8_t *raw, size_t raw_len, uint8_t out[MK_ADV_LEN]) {
  out[0] = 0x02;  // flags AD length
  out[1] = 0x01;  // AD type: flags
  out[2] = 0x02;  // LE General Discoverable
  out[3] = 0x1B;  // manufacturer AD length (1 type + 2 company + 24 data)
  out[4] = 0xFF;  // AD type: manufacturer specific
  out[5] = MK_COMPANY_ID & 0xFF;
  out[6] = MK_COMPANY_ID >> 8;
  return mk_crypt(raw, raw_len, out + 7);
}

}  // namespace mkcore
