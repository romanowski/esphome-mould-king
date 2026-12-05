// Host unit test: C++ port vs. J0EK3R/mkconnect-python reference vectors
// plus three on-air captures documented by jrichter24/moldqueen.
#include <cstdio>
#include <cstring>

#include "../components/mould_king/mk_crypt.h"
#include "../components/mould_king/mk_telegram.h"
#include "build/mk_vectors.h"

using namespace mkcore;

static int g_pass = 0, g_fail = 0;

static void hex(const uint8_t *b, size_t n) {
  for (size_t i = 0; i < n; i++)
    printf("%02x", b[i]);
}

static void check_bytes(const char *what, int idx, const uint8_t *got, const uint8_t *want, size_t n) {
  if (memcmp(got, want, n) == 0) {
    g_pass++;
    return;
  }
  g_fail++;
  printf("FAIL %s[%d]\n  got  ", what, idx);
  hex(got, n);
  printf("\n  want ");
  hex(want, n);
  printf("\n");
}

static size_t unhex(const char *s, uint8_t *out) {
  size_t n = 0;
  unsigned v;
  while (s[0] && s[1] && sscanf(s, "%2x", &v) == 1) {
    out[n++] = (uint8_t) v;
    s += 2;
  }
  return n;
}

int main() {
  // 1) MK6 telegram builder + crypt.
  int i = 0;
  for (const auto &c : MK6_CASES) {
    uint8_t raw[MK_MOTION_LEN], enc[MK_CRYPT_OUT_LEN];
    mk6_motion(MK_ADDRESS_7BA7, c.dev, c.ch, raw);
    check_bytes("mk6.raw", i, raw, c.raw, sizeof raw);
    mk_crypt(raw, sizeof raw, enc);
    check_bytes("mk6.enc", i, enc, c.enc, sizeof enc);
    i++;
  }
  // 2) MK4 12-channel builder + crypt.
  i = 0;
  for (const auto &c : MK4_CASES) {
    uint8_t raw[MK_MOTION_LEN], enc[MK_CRYPT_OUT_LEN];
    mk4_motion(MK_ADDRESS_7BA7, c.ch, raw);
    check_bytes("mk4.raw", i, raw, c.raw, sizeof raw);
    mk_crypt(raw, sizeof raw, enc);
    check_bytes("mk4.enc", i, enc, c.enc, sizeof enc);
    i++;
  }
  // 3) Raw crypt cases (connect telegrams, ae18 variant).
  i = 0;
  for (const auto &c : CRYPT_CASES) {
    uint8_t enc[MK_CRYPT_OUT_LEN];
    mk_crypt(c.raw, c.len, enc);
    check_bytes("crypt", i++, enc, c.enc, sizeof enc);
  }
  // 4) Connect builders.
  {
    uint8_t t[MK_CONNECT_LEN];
    const uint8_t mk6_7b[] = {0x6D, 0x7B, 0xA7, 0x80, 0x80, 0x80, 0x80, 0x92};
    const uint8_t mk4_7b[] = {0xAD, 0x7B, 0xA7, 0x80, 0x80, 0x80, 0x4F, 0x52};
    const uint8_t mk4_ae[] = {0xAD, 0xAE, 0x18, 0x80, 0x80, 0x80, 0xF3, 0x52};
    mk6_connect(MK_ADDRESS_7BA7, t);
    check_bytes("mk6_connect", 0, t, mk6_7b, sizeof t);
    mk4_connect(MK_ADDRESS_7BA7, t);
    check_bytes("mk4_connect", 0, t, mk4_7b, sizeof t);
    mk4_connect(MK_ADDRESS_AE18, t);
    check_bytes("mk4_connect", 1, t, mk4_ae, sizeof t);
  }
  // 5) Independent on-air anchors (moldqueen esp32-core/test/mk_crypt_selftest.c).
  {
    const char *anchors[][2] = {
        {"6d7ba78080808092", "6db643cf7e8f471188665938d17aaa26495e131415161718"},
        {"617ba78080808080809e", "6db643cf7e8f471184665938d17aaa34674a55bf15161718"},
        {"617ba7b980808080809e", "6db643cf7e8f471184665901d17aaa34674a262815161718"},
    };
    for (int a = 0; a < 3; a++) {
      uint8_t raw[16], want[24], got[24];
      size_t n = unhex(anchors[a][0], raw);
      unhex(anchors[a][1], want);
      mk_crypt(raw, n, got);
      check_bytes("anchor", a, got, want, 24);
    }
  }
  // 6) Advertising payload framing.
  {
    uint8_t raw[MK_CONNECT_LEN], adv[MK_ADV_LEN];
    mk6_connect(MK_ADDRESS_7BA7, raw);
    mk_build_adv(raw, sizeof raw, adv);
    const uint8_t head[] = {0x02, 0x01, 0x02, 0x1B, 0xFF, 0xF0, 0xFF};
    check_bytes("adv.head", 0, adv, head, sizeof head);
  }

  printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
