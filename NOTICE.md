# NOTICE

This repository is released under **GPL-2.0-only**. See `LICENSE`.

## NekoDrop (GPL-2.0-only)

The public "Everyone" Lyra protocol flow in `src/a7c_mishare.c` is a C port
of the state machine in `zheznanohana/nekodrop` (`public.rs`), which is
SPDX-License-Identifier: GPL-2.0-only. Its header says it was implemented
from anDrop 1.4.0's Lyra public-mode protocol flow.

Source: https://github.com/zheznanohana/nekodrop

## LookPicker / zvc_sd.h (MIT)

`src/zvc_sd.h` was copied from A7C LookPicker v5.2, MIT licensed. Its
license and third-party notice are reproduced in
`third_party/LookPicker-NOTICE.txt`. The UI labels/panels/ticker API usage
and FW 2.00 widget offsets in `src/a7c_mishare.c` were also derived from
LookPicker's MIT implementation.

## KCP (MIT)

`src/ikcp.c` and `src/ikcp.h` are the vendored KCP implementation by
skywind3000. MIT license text: `third_party/KCP-MIT.txt`.
These files were copied from HyperClix's vendored copy.

## PBFocus200 (no license declared at packaging time)

FW 2.00 offsets and the playback-state / Fsys_Open hook approach were
informed by `chanhf/sony-a7c-playback-focus-2.03` and its FW 2.00 port.
No source files from that work are vendored in this repository; only
documented address offsets, ABI facts and independently written
trampolines are used.

## Sony / Xiaomi

This is an independent community research project. It is not affiliated
with, endorsed by, or supported by Sony or Xiaomi.

## NFC WSC implementation (v1.1.0)

`src/nfc_part.h` and the integration changes are independent code written for this
project, released under the same **GPL-2.0-only** license. Only protocol facts
(WFA WSC attribute IDs / NDEF MIME type, Android Open Source Project's
`NfcWifiProtectedSetup` TLV semantics) and ABI / binary layout offsets observed in
Sony FW 2.00 `libInfraNfc.so` and HyperOS system `Nfc_st` analysis are used. No Sony
or Xiaomi proprietary binaries, decompiled code, or extracted APKs are included.
