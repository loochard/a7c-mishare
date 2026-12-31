# A7C MiShare Sender

索尼 A7C（ILCE-7C，固件 **2.00**）自定义 SMOD v2 模块：**一个开关、一个 `.mod`**，同时提供两条照片直传通道：

1. **NFC 直连相机热点 + 小米互传（v1.1.0 新增，无需连同一个 Wi-Fi、无需索尼 App、无需小米账号）**：
   模块钩住 `libInfraNfc.so` 的 `create_ndef_data()`，把相机原本发出的索尼私有 NFC NDEF 改写成标准的
   Wi-Fi Protected Setup（WSC，`application/vnd.wfa.wsc`）配置记录，里面就是相机当前的热点 SSID 与解密后的密码。
   小米手机（HyperOS / MIUI 的 `com.android.nfc`）在分发 AAR 之前就会优先解析 WSC Token，直接调起系统 Wi-Fi
   加入相机 `DIRECT-` 热点——**索尼 Imaging Edge 不会被拉起，手机上不需要装任何第三方 App 或模块**。
   连上热点后走相机原有的 `mDNS → KCP → P-256 ECDH / HKDF → AES-GCM → Express / TCP` 小米互传协议。
2. **同一 Wi-Fi 下的 mDNS 小米互传（v1.0.x 原有能力）**：相机与手机处于同一局域网时，照常通过 mDNS 发现手机、直连发送。
   发送器会自动优先绑定 `p2p*` / `192.168.49.*` / `wlan*` 等无线网卡 IP（适配手机连上相机热点后的子网）。

在相机**回放页选中照片后长按 OK**，弹出菜单点「发送到手机」即可把当前这张**原图 JPEG** 传到小米手机
（保存在手机 `内部存储/Download/MiShare`）。

## Features

- 单个 `.mod`、菜单里一个 `A7C MiShare` 开关：`ON` 同时安装 NFC WSC 改写钩子 + 启动 MiShare 浮层服务；
  `OFF` 恢复原 NFC GOT 并完整销毁 MiShare UI / 线程资源。
- 每次 NFC 触碰先执行相机原生 `create_ndef_data()` 解密最新密码（相机可能每次开启会话换密码），再覆写为 WSC NDEF。
- 发送器自动遍历网卡日志与选 IP：优先无线/热点网卡（`p2p`、`192.168.49.*`、`wlan`），回退任意非回环 IPv4。
- 不改动系统固件文件，只在模块开关打开期间挂接运行时钩子；模块关闭时恢复原函数地址。
- 继承 v1.0.1 的完整 OFF 清理：ON → OFF → ON 不会崩溃或重启。

## Install

1. 相机固件要求：**ILCE-7C FW 2.00**（NFC 偏移只对这份 `libInfraNfc.so` 负责，见下文「兼容范围」）。
2. 把根目录编译好的 `A7C MiShare.mod` 放进 SD 卡 `MODS/`（或相机修改版固件对应的 `mods/` 目录）。
   - **重要：不要同时安装旧的独立版 `A7C NFC WiFi Direct.mod`。** 两个模块会重复钩同一个 GOT，旧独立版已合并进本模块，
     合并后请把旧文件从卡上删掉。
3. 相机开机，进入菜单找到 `A7C MiShare`，切到 **ON**。
4. **相机端前置设置（必须，漏掉会连不上热点或连上后掉线）**：
   - 在相机菜单打开 **「使用智能手机控制」**（网络/连接菜单里）；
   - 把它的连接选项 **「始终连接」开启**（设为 ON），让相机无线连接/热点保持常驻；
   - 确认相机 NFC 功能处于开启状态。小米手机的 NFC 与「小米互传」也保持开启。

## Usage

### 方式 A：NFC 碰一碰直连相机热点再发图（不需要路由器 / 同一个 Wi-Fi）

1. 相机确认已打开 **「使用智能手机控制」** 并开启 **「始终连接」**（见 Install 第 4 步），手机**亮屏并解锁**（锁屏状态下 HyperOS 的 NFC 分发不会执行 Wi-Fi 连接）。
2. 在相机菜单把 `A7C MiShare` 设为 **ON**；如刚改过相机 Wi-Fi / 智能手机控制 / NFC 设置，开关一次模块开关确保钩子已安装（日志确认）。
3. 用手机 NFC 感应区碰相机 NFC 标识处：
   - 手机会弹出系统的 **Wi-Fi 连接确认**（或下拉通知栏出现系统 NFC/WPS 连接提示，点一下「连接」）——这是 HyperOS
     原生 `NfcWifiProtectedSetup` 的标准交互，免的是索尼 App，不是去掉系统自己的确认弹窗。
   - 若提示「此 WLAN 无法访问互联网」，选择**保持连接 / 继续使用**。
4. 手机在小米互传设置里把可发现范围设为**「所有人（10 分钟）」**（过期后需重新进设置刷新一次）。
5. 相机进入**回放页**，选中要传的照片，**长按 OK** → 点「发送到手机」。传完文件位于手机 `Download/MiShare`。

### 方式 B：相机与手机连同一个 Wi-Fi

与 v1.0.1 相同：手机开小米互传「所有人」，相机 `A7C MiShare` 设 ON，回放页长按 OK 发送。模块会发现局域网里的手机并直传。

### 验证与排错日志

- 模块日志会尝试写入 SD 卡 / 内部存储根目录下的 **`nfc_direct.log`**（多个常见挂载点尝试），并在 MiShare 自己的
  **`lyra.log`** 末尾追加 NFC 诊断行；同时发往 UDP `192.168.1.211:55555`（可用根目录 `udp_log_listener.py` 在电脑上监听，
  若你的电脑 IP 不同，改 `src/a7c_mishare.c` 与 `src/nfc_part.h` 顶部的日志 IP 后重新编译）。
- 看到 `NFC hook GOT installed` 说明钩子已挂上；每次触碰成功改写会出现 `NFC ndef_total`（例如 `78` 字节、5 个块）。
- 排错与协议细节见 [`docs/01-nfc-wsc-reverse-engineering.md`](docs/01-nfc-wsc-reverse-engineering.md) 和
  [`docs/03-fw200-nfc-reference.md`](docs/03-fw200-nfc-reference.md)。

## Verified

- **已实机验证（ILCE-7C FW 2.00 + 小米 15 Ultra HyperOS）**：
  - 早期分开的两个模块（NFC WSC 模块 + MiShare v1.0.2 热点适配）：手机碰 NFC 跳过索尼 App 连上相机 `DIRECT-` 热点，
    再通过小米互传成功发送照片。用户原话确认：「目前 NFC 连接还有发送图片，使用小米互传都跑通了」。
  - 合并后的单模块构建：已完成主机端 NDEF/校验和单元测试、ELF/RLC 重定位与 PIC 字面量静态自检、OFF 恢复路径核对，
    并用仓库便携 `build.py` 做到与测试二进制**逐字节一致的可复现构建**。合并版本身的上机复测如发现问题请先回退开关 OFF。
- **原生 NFC 流程的交互边界（手机系统限制，非模块 bug）**：
  - 需要手机亮屏解锁后碰 NFC（锁屏下系统会拦截 NFC intent 或要求解锁）。
  - 手机系统会弹一次系统 Wi-Fi 连接确认（通知或对话框），需要在手机上点一下「连接」。
  - 不打开索尼 App、不输入热点密码、不需要同一个家庭/路由器 Wi-Fi、不需要小米账号或电脑在线。

## Notes and limitations

- **仅支持 ILCE-7C FW 2.00**。`libInfraNfc.so` 的 GOT/代码偏移硬编码对应 FW 2.00 的库（大小 27,216 字节，
  SHA-256 `0aaa5957129381eec1e1af3d109dbcd4640b0d3c10b6e19b2d17bd0db43d535f`）。其它固件版本切勿直接开启 NFC 部分。
- 只保证 WPA2-PSK（`0x0020`）的相机热点配置被手机正确解析；SSID 长度 ≤ 32 字节、密码长度 ≤ 63 字节。
- 相机热点有自身的无操作休眠/超时策略；若碰 NFC 连上后放置太久导致热点关闭，重新触发一次相机 NFC/连接即可。
- 回放长按 OK 与 Fsys_Open 钩子偏移沿用 v1.0.x 的 FW 2.00 配置，勿跨固件版本使用。

## Repository layout

- `A7C MiShare.mod` — 编译好的合并模块（可直接放进相机）。
- `src/a7c_mishare.c` — MiShare UI / Fsys / mDNS / KCP / Lyra 加密与多车道传输主体，以及开关生命周期（集成 NFC 安装与卸载）。
- `src/nfc_part.h` — NFC WSC NDEF 构造函数、Type 3 属性块打包与 `create_ndef_data` GOT 钩子（纯函数部分可在 PC 上做主机测试）。
- `build.py` / `tools/` — 便携构建脚本与 SMOD v2 打包器（`pack_smod.py`、`mod_v2.ld`、FW 2.00 布局参考）。
- `docs/` — 完整逆向分析与探索过程记录：
  - `01-nfc-wsc-reverse-engineering.md`：为什么索尼原 NFC 打不开互传、HyperOS 原生 WSC 分发链路、`libInfraNfc.so` 逆向与实现细节。
  - `02-exploration-journey.md`：从 BLE FCC0 MTU 门禁、Wi-Fi Direct P2P、同 Wi-Fi mDNS 到 NFC 直连的完整探索复盘与踩坑记录。
  - `03-fw200-nfc-reference.md`：FW 2.00 偏移/GOT/映射参考表、SMOD PIC 规则、日志与排错速查。
- `archive/nfc-wsc-standalone/` — 合并前的独立 NFC WSC 原型源码（仅供历史参考，**不要再与合并版同时装入相机**）。

## Build

依赖：Zig（含 C 编译器，实测 Zig 0.16.0）、Python 3、`pyelftools`。

```bat
set ZIG=C:\path\to\zig.exe
rem 如 pyelftools 不在系统路径：set PYTHONPATH=C:\path\to\pyelftools
python build.py
```

输出：`out/A7C MiShare.mod`。

## Artifact（v1.1.0）

- 文件名：`A7C MiShare.mod`（SMOD 内部名称 `A7C MiShare`）
- 大小：`37700` bytes
- SHA-256：`6c7f6f7301db9fd61943f9e34ca5c9d4f4460225eefea4643fb569657b7d1464`
- 其它文件哈希见 `CHECKSUMS.txt`。

## License / credits

GPL-2.0-only。详情与第三方归属见 `NOTICE.md`：
- NekoDrop（GPL-2.0-only，`public.rs`「Everyone」Lyra 公开模式流程）
- LookPicker（MIT，`zvc_sd.h`、UI/Fsys 调用参考）与 PBFocus200 的 FW 2.00 偏移参考
- KCP（MIT，skywind3000）
- NFC WSC NDEF 格式参考 WFA 规范与 Android Open Source Project `NfcWifiProtectedSetup` 的公开 TLV 解析逻辑（协议事实，代码为本项目独立实现）。
