# A7C MiShare Sender

Sony ILCE-7C (α7C, **FW 2.00**) 的 SMOD v2 mod：通过小米互传的
**“所有人可见” (Lyra / Everyone)** 模式，把相机里**正在回看的那张照片**发送到小米手机。

已实机验证 A7C → Xiaomi 15 Ultra：回看照片 → 长按中央 OK → 浮窗 →
按 OK 确认 → 手机收到原图。

## Features

- 回看单张全览时，**长按中央确定键 OK 约 2 秒**，屏幕中央浮出：

  > 发送这张照片？  
  > 确定：发送　　MENU：取消

- 按 OK 确认发送**当前正在回看的这张照片**；按 MENU 取消。
- 当前照片路径通过拦截 `Fsys_Open` 获得（`B:/DCIM/.../DSCxxxxx.JPG` 或 `.ARW`），
  不是固定文件名。
- 标准 Mods **ON/OFF 开关**：OFF 会撤销 hooks、停止 ticker 并中止进行中的任务；
  再 ON 恢复浮窗与长按监听。
- 完整的 Everyone 发送端协议：mDNS 浏览 → KCP → P-256 ECDH/HKDF →
  AES-256-GCM ServiceRequest → open_express → 8 条 TCP lane →
  AES-128-GCM 分块发送 → 完成确认。

## Install

1. 把 `A7C MiShare.mod` 放到 SD 卡的 `mods/` 目录（根目录）。
2. SD 插回相机并开机。相机需与手机在同一 Wi-Fi 网络。
3. MENU → Mods → **A7C MiShare**，将 OFF 切成 **ON**。

## Usage

1. 手机解锁，打开 小米互传 → **所有人可见**，保持屏幕亮着。
2. 相机 Wi-Fi 要先连上（空闲后可能自动掉线，重连即可）。
3. 相机构图/回看：在**单张全览**回看界面长按 OK 约 2 秒。
4. 浮窗出现后按 OK 确认发送；手机若弹接收确认，按接受。
5. 文件保存到手机 `/sdcard/Download/MiShare/`。

文件：`A7C MiShare.mod` — 35060 bytes  
SHA-256：`e8bc424123fb3529959addf281087d59809e8d1f61f38e60e9ac305bc32e14a5`

## Verified

- 动态选择不同的照片时，发送的就是当前回看的那张
  （例如 `DSC00854.JPG` 15,224,230 B 和 `DSC00849.JPG` 10,130,306 B）。
- 完整日志：`STAGE2A SERVICE OK` → `fsys open rc=0` → `PHOTO FSYS OK` →
  `STREAM complete ACK` → `RECEIPT accepted serial=2` →
  `STAGE2B SEND SUCCESS`。
- v1.0.0 的 ON、OFF 开关已验证。
- v1.0.1 修复 ON→OFF→ON 重启：OFF 时销毁 label / panel / ticker / layer，
  再 ON 时从 core 清空后的 BSS 重新创建全部 UI；ON→OFF→ON 再次实测通过。

## Notes and limitations

- Only tested on **ILCE-7C FW 2.00**. It needs the SMOD v2 core and the
  mod environment used by the A7C tests. Do not use on another model.
- The build is a research PoC. It sends one file (the currently viewed
  photo) per invocation; there is no multi-select or video support.
- It expects a Xiaomi phone with MiShare “Everyone” visible on the same
  LAN. Phone model and OS behaviour may vary.
- While ON, the binary sends diagnostic logs over UDP to a private LAN
  address hard-coded in `log_write()` (`src/a7c_mishare.c`). Change that
  constant if you want your own debug receiver.
- The build has hooks chained behind LookPicker and PBFocus200. It is
  intended to coexist with them; do not enable two mods patching the same
  FP.
- No affiliation with Sony or Xiaomi.

## Build

Requirements:

- Zig (`zig cc`, tested with the Thumb Linux target)
- Python 3 + `pyelftools`
- `tools/pack_smod.py`, `tools/mod_v2.ld`, `tools/reference_layout_a7c200.txt`

```
set ZIG=C:\path\to\zig.exe
python build.py
```

The output is `out/A7C MiShare.mod`; its SHA-256 should match the package.
The current source uses the SMOD v2 loader, RLC1 relocations and two
chained hooks; see `src/a7c_mishare.c` and `src/a7c_hooks.S`.

## License / credits

**GPL-2.0-only** — see `LICENSE` and `NOTICE.md`.

The public-mode protocol state machine is ported from
[NekoDrop](https://github.com/zheznanohana/nekodrop) (GPL-2.0-only), which
credits anDrop 1.4.0. UI/API techniques and `zvc_sd.h` are from
[A7C Look Picker](https://github.com/harrisonzhenghanyu-web/a7c-look-picker) (MIT);
see `third_party/LookPicker-NOTICE.txt`. KCP (ikcp) is by skywind3000 (MIT).
FW 2.00 playback-state and Fsys_Open hook offsets were informed by
chanhf's PBFocus200 work (no license was declared in that repository at
packaging time; only documented offsets/ABI facts were used).
