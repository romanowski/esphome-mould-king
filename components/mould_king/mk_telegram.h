// Raw (pre-encryption) Mould King telegrams for MK4.0 and MK6.0 hubs.
//
// Layouts follow J0EK3R/mkconnect-python (MIT) and the captures documented in
// jrichter24/moldqueen (linux-core/reference/*.md):
//
//   MK6 motion : [0x61+dev] A1 A2 c0 c1 c2 c3 c4 c5 [0xFF-(0x61+dev)]    byte/channel, 0x80 = stop
//   MK6 connect: 0x6D       A1 A2 80 80 80 80 0x92
//   MK4 motion : 0x7D       A1 A2 n0n1 n2n3 ... n10n11 0x82              nibble/channel, 0x8 = stop
//   MK4 connect: 0xAD       A1 A2 80 80 80 C6 0x52
//
// A1 A2 is a constant "address" that differs between hub/app generations:
//   7B A7 (mkconnect-python, MK4 connect C6 = 4F) or AE 18 (MK+tech app captures, C6 = F3).
//
// One MK4 telegram drives all three MK4 slots (channels 0-3 = slot 0, 4-7 = slot 1, 8-11 = slot 2).
// One MK6 telegram drives a single MK6 device (0..2).
#pragma once

#include <cstddef>
#include <cstdint>

namespace mkcore {

struct MkAddress {
  uint8_t a1;
  uint8_t a2;
  uint8_t mk4_connect_c6;
};

static constexpr MkAddress MK_ADDRESS_7BA7{0x7B, 0xA7, 0x4F};
static constexpr MkAddress MK_ADDRESS_AE18{0xAE, 0x18, 0xF3};

static constexpr size_t MK6_CHANNELS = 6;
static constexpr size_t MK4_SLOT_CHANNELS = 4;
static constexpr size_t MK4_TOTAL_CHANNELS = 12;
static constexpr size_t MK_MOTION_LEN = 10;
static constexpr size_t MK_CONNECT_LEN = 8;

// Channel values are in [-1.0, 1.0]. Conversions are bit-identical with mkconnect-python.
uint8_t mk_value_to_byte(float v);
uint8_t mk_value_to_nibble(float v);

void mk6_motion(const MkAddress &addr, uint8_t device, const float ch[MK6_CHANNELS], uint8_t out[MK_MOTION_LEN]);
void mk6_connect(const MkAddress &addr, uint8_t out[MK_CONNECT_LEN]);
void mk4_motion(const MkAddress &addr, const float ch[MK4_TOTAL_CHANNELS], uint8_t out[MK_MOTION_LEN]);
void mk4_connect(const MkAddress &addr, uint8_t out[MK_CONNECT_LEN]);

}  // namespace mkcore
