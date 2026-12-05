#include "mk_telegram.h"

#include <algorithm>

namespace mkcore {

uint8_t mk_value_to_byte(float v) {
  // [-1..0) -> 0x80 - [0x80..0x00], (0..1] -> 0x80 + [0x00..0x7F]; truncation like Python int().
  if (v < 0)
    return (uint8_t) (int) (0x80 - std::min(-v * 0x80, (float) 0x80));
  if (v > 0)
    return (uint8_t) (int) (0x80 + std::min(v * 0x7F, (float) 0x7F));
  return 0x80;
}

uint8_t mk_value_to_nibble(float v) {
  // Sign-magnitude: bit3 = forward, bits0-2 = speed. 0x8 = stop.
  if (v < 0)
    return (uint8_t) (int) std::min(-v * 0x07, (float) 0x07);
  if (v > 0)
    return (uint8_t) (int) (0x08 + std::min(v * 0x07, (float) 0x07));
  return 0x08;
}

void mk6_motion(const MkAddress &addr, uint8_t device, const float ch[MK6_CHANNELS], uint8_t out[MK_MOTION_LEN]) {
  const uint8_t header = (uint8_t) (0x61 + (device > 2 ? 2 : device));
  out[0] = header;
  out[1] = addr.a1;
  out[2] = addr.a2;
  for (size_t i = 0; i < MK6_CHANNELS; i++)
    out[3 + i] = mk_value_to_byte(ch[i]);
  out[9] = (uint8_t) (0xFF - header);
}

void mk6_connect(const MkAddress &addr, uint8_t out[MK_CONNECT_LEN]) {
  const uint8_t t[MK_CONNECT_LEN] = {0x6D, addr.a1, addr.a2, 0x80, 0x80, 0x80, 0x80, 0x92};
  std::copy(t, t + MK_CONNECT_LEN, out);
}

void mk4_motion(const MkAddress &addr, const float ch[MK4_TOTAL_CHANNELS], uint8_t out[MK_MOTION_LEN]) {
  out[0] = 0x7D;
  out[1] = addr.a1;
  out[2] = addr.a2;
  for (size_t i = 0; i < MK4_TOTAL_CHANNELS / 2; i++) {
    const uint8_t hi = mk_value_to_nibble(ch[2 * i]);
    const uint8_t lo = mk_value_to_nibble(ch[2 * i + 1]);
    out[3 + i] = (uint8_t) ((hi << 4) | lo);
  }
  out[9] = 0x82;
}

void mk4_connect(const MkAddress &addr, uint8_t out[MK_CONNECT_LEN]) {
  const uint8_t t[MK_CONNECT_LEN] = {0xAD, addr.a1, addr.a2, 0x80, 0x80, 0x80, addr.mk4_connect_c6, 0x52};
  std::copy(t, t + MK_CONNECT_LEN, out);
}

}  // namespace mkcore
