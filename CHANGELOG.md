# Changelog

## v1.1.0 — 2026-12-31

### Added

- **Integrated NFC → Wi-Fi Direct hotspot join into the single `A7C MiShare` module** (new `src/nfc_part.h`):
  hooks `libInfraNfc.so`'s `create_ndef_data()` GOT slot (`0xE340`) at runtime and rewrites the NDEF payload to a
  standard WFA WSC record (`application/vnd.wfa.wsc`) carrying the camera's live SSID and freshly decrypted passphrase.
- HyperOS / MIUI `NfcDispatcher` parses WSC tokens before AAR dispatch, so tapping NFC connects the phone straight
  to the camera's `DIRECT-` hotspot via the system Wi-Fi dialog — no Sony Imaging Edge app, no phone APK / LSPosed
  module, and no shared upstream Wi-Fi network.
- `get_local_ip()` now prefers wireless / hotspot interfaces (`p2p*`, `192.168.49.*`, `wlan*`) and logs all interface
  IPs, so MiShare mDNS/Lyra binds correctly when the phone is on the camera's `DIRECT-` hotspot subnet.

### Changed

- `a7c_mishare_on(1)` installs the NFC WSC hook before MiShare UI init; `a7c_mishare_off(1)` restores the original
  GOT entry first and then performs the full v1.0.1 UI/resource teardown. All original `struct State` fields keep
  their offsets (NFC state fields appended at the end).
- Replaced the root prebuilt `A7C MiShare.mod` with the combined build (SMOD name is still `A7C MiShare`).

### Verification & safety notes

- Verified on ILCE-7C FW 2.00 + Xiaomi 15 Ultra (HyperOS) with the standalone NFC + MiShare pair: NFC tap skipped the
  Sony app and connected to the camera hotspot, and photo transfer through MiShare succeeded.
- `build.py` (unchanged from v1.0.1) reproduces this binary byte-for-byte from the committed sources.
- Host-side unit test for WSC NDEF + Type 3 attribute block checksum passed; ELF has no unexpected relocations and
  no absolute hook/string literals in `.text`.
- **Do NOT put the legacy standalone `A7C NFC WiFi Direct.mod` in `mods/` together with this module.**
- Usage prerequisite: enable **Control with Smartphone（使用智能手机控制）** and turn **Always Connected（始终连接）** ON on the camera so its Wi-Fi hotspot stays up.
- Artifact: `A7C MiShare.mod`, 37700 bytes, SHA-256
  `6c7f6f7301db9fd61943f9e34ca5c9d4f4460225eefea4643fb569657b7d1464`.


## v1.0.1 — 2026-12-29

### Fixed

- **ON → OFF → ON no longer reboots.** The SMOD v2 core calls `load_code()` when
  a mod is enabled again; for V2 mods it zeroes the entire `--bss` area. The
  old v1.0.0 `off()` only hid the layer and stopped the ticker, leaving
  wgtsys references to UI objects living inside that BSS. Re-enable then
  rebuilt the UI over stale layer objects and could reboot.
- `off()` now tears down the full UI before returning: deactivate layers,
  stop the ticker, call the label/panel/widget destructors, restore the
  ticker vtable, and destroy both layers. Re-enable therefore starts from a
  clean zeroed BSS and recreates everything normally.

### Notes

- No behaviour or protocol changes otherwise.
- Re-verified on ILCE-7C FW 2.00: ON → OFF → ON → playback long-press OK works.
- Artifact: `A7C MiShare.mod`, 35060 bytes, SHA-256
  `e8bc424123fb3529959addf281087d59809e8d1f61f38e60e9ac305bc32e14a5`.

## v1.0.0 — 2026-12-29

- Playback long-press OK overlay to send the currently reviewed photo.
- Current photo path from Fsys_Open; standard Mods ON/OFF.
- Verified with dynamically chosen DSC00854.JPG and DSC00849.JPG, plus ON/OFF.
