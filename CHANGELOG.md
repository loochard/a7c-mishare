# Changelog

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
