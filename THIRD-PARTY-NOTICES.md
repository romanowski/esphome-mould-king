# Third-party notices

## J0EK3R/mkconnect-python — MIT License

`components/mould_king/mk_crypt.cpp` is a port of `MouldKingCrypt`, and the telegram
layouts in `mk_telegram.cpp` follow `MouldKing_Hub_6` / `MouldKing_Hubs_4_12Ch`, from
https://github.com/J0EK3R/mkconnect-python

    Copyright (c) 2024 J0EK3R

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

## jrichter24/moldqueen

The `ae 18` address variant, the MK6 trailer rule and three on-air test vectors
(`tests/test_mk_crypt.cpp`) come from the protocol notes in
https://github.com/jrichter24/moldqueen (`linux-core/reference/`, `esp32-core/test/`).

## Downloaded at build time (not vendored)

- **Bluepad32** (https://github.com/ricardoquesada/bluepad32), Apache License 2.0.
  Pinned to `5.0.0-beta1`; at build time `arch/uni_log_esp32.c` is replaced to route
  logs into ESPHome, and the `cmd_nvs`/`cmd_system` console helpers are stubbed.
- **BTstack** (https://github.com/bluekitchen/btstack), BlueKitchen license: free for
  non-commercial use; commercial use requires a license from BlueKitchen GmbH.
  Pinned to the commit used by Bluepad32 `5.0.0-beta1`; the ESP32 port component's
  `include(BTstack_project)` line is removed at build time.
