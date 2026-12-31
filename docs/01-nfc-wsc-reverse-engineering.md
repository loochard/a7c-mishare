# 01. NFC WSC 直连热点：逆向分析与实现细节

本文记录「碰一下 NFC 就跳过索尼 App、让手机原生连上索尼 A7C 热点」这条链路的完整技术依据。
所有结论均来自对 **Sony A7C FW 2.00 固件库**与 **小米 HyperOS 系统 NFC 服务**的反汇编/反编译核对，
以及最终的真机联调验收。

## 1. 目标与硬约束

最终要满足的约束由用户逐条明确：

1. 相机与手机**不需要连同一个家庭/路由器 Wi-Fi**（像两台手机之间隔空投送）。
2. **不启动索尼 Imaging Edge（原 Sony PlayMemories / `x-sony-pmm`）App**。
3. **手机端不装任何自建 APK、也不装 LSPosed 模块**（用户原话：「我不想写 app，我想要直接链接」）。
4. 不依赖小米账号，不需要 PC 在线中转（PC 只用于开发和看日志）。
5. 复用已跑通的小米互传（MiShare / Lyra）协议传原图 JPEG，不重复造传输协议。

把这几个约束放在一起看，链路自然拆成两段：

- **建链段**：用 NFC 把「手机加入相机热点」这件事交给手机**操作系统原生能力**完成，绕开索尼私有 App。
- **传片段**：手机加入相机 `DIRECT-` 热点后，二者已经处于同一个直连二层网络，直接复用已在相机上跑通的
  mDNS 发现 + 小米互传（Lyra）加密传输。

关键问题只剩一个：**能不能让手机系统原生 NFC 服务在不启动索尼 App 的前提下直接连热点？**

## 2. 为什么索尼原厂 NFC 标签不能直接满足需求

相机 NFC 外设（NFC 芯片做 Type 3 Tag 仿真）里存放的是一张 NDEF 消息，由固件 `/usr/lib/libInfraNfc.so` 动态生成：

- 记录包含索尼私有 MIME 类型（`application/x-sony-pmm` 等私有记录）以及指向索尼 App 的
  **AAR（Android Application Record）**。
- 手机 NFC 读到这张标签后走标准 Android NDEF 分发：AAR 强制拉起索尼 App，第三方互传应用拿不到控制权。
- **如果只删掉 AAR 但保留索尼私有 MIME**：Android 系统里没有任何原生组件注册处理 `application/x-sony-pmm`
  的 intent-filter，结果只会弹「无应用可处理」或直接丢弃——依然不会连 Wi-Fi。
- 热点 SSID 和密码在库内部由索尼安全模块接口解密后放在全局指针 `m_ssid`、`m_pass_phrase` 指向的缓冲区里；
  密码在会话间可能变化，不能写死一张静态 NFC 标签。

因此正确方向不是「删掉 AAR」，而是**把整张 NDEF 换成手机系统原生就认识的 Wi-Fi 配置格式**。

## 3. 手机侧核对：HyperOS 原生支持 WSC NFC 配网，且优先级高于 AAR

从小米 15 Ultra 系统分区提取 `/system/app/Nfc_st/Nfc_st.apk`（包名 `com.android.nfc`），用 androguard 反编译核对：

### 3.1 分发顺序（`NfcDispatcher.dispatchTag`）

`dispatchTag` 的调用顺序大致是：

1. 检查屏幕与锁屏状态（`mScreenState`、`isKeyguardLocked` 等，锁屏时走 unlock intent / 拒绝分发）。
2. 调用 **`NfcWifiProtectedSetup.parse(message)`**。
   - 返回 `true` 时记录 `"dispatchTag: matched NFC WPS TOKEN"` 并 **直接 `return`**，**不再执行后面的 `tryNdef`（AAR 与第三方 App 分发）**。
   - 因此即便 NDEF 里仍带有索尼 AAR，只要 WSC 记录先被识别，索尼 App 根本不会被启动。
   - 我们的实现干脆整条消息只保留一条干净的 WSC MIME 记录，更无歧义。
3. 后续还有 `NfcWifiProtectedSetup` 创建时的通知/弹窗行为（`Feature.useOptimizedTagDispatch()` 控制走通知还是对话框），
   以及 `mWifiManager` 自动开启 Wi-Fi、添加网络并 `connect` 的流程。

### 3.2 WSC 属性 TLV 解析规则（`NfcWifiProtectedSetup.parse` 等）

WSC 属性采用「大端 2 字节 Tag + 大端 2 字节长度 + Value」的 TLV 结构。反编译确认支持/忽略的字段：

| Tag (hex) | 含义 | HyperOS 解析行为 |
|---|---|---|
| `0x100E` | `CREDENTIAL` 凭据容器 | 进入内部循环逐个解析子 TLV（SSID/认证/密钥都在这里） |
| `0x1045` | `SSID` | 原样读取字节数组作为 SSID |
| `0x1003` | `AUTH_TYPE` | 值为 `0x0020`（`0x00 0x20`）时判定为 WPA2-PSK |
| `0x1027` | `NETWORK_KEY` | 若长度恰好为 64 且全为十六进制字符则当十六进制密钥处理；否则直接按 ASCII 字符串密码处理（加引号） |
| `0x100F` | `ENC_TYPE` | 解析循环里**不读取**（未知 tag 走统一 skip 分支，按长度安全跳过） |

要点：
- 由于 `0x100F`（ENC_TYPE）会被跳过，真正决定加密类型匹配的是 `AUTH_TYPE = 0x0020`。我们仍然把
  `0x100F = 0x0008`（AES-CCMP）写进 TLV，完全符合 WFA WSC 规范且被安全跳过。
- 密码是 8 位 ASCII（非 64 位 hex），走普通字符串密码分支，不会误判。
- 这就是不需要给手机写任何 Hook 的根本原因：**手机原厂 NFC 服务本身就是这套 WSC 标准的客户端。**

## 4. WSC NDEF 记录格式与字节布局

整条消息为裸 NDEF Message（**不带** NFC Forum Type 3 标签外层的 `0x03` TLV 包装，Type 3 属性块负责装信封）：

- NDEF 记录头 3 字节：`D2 17 <payload_len>`（`D2` = MB/ME/SR/TNF-well-known MIME 组合下的 `0xD2`；
  payload 长度单字节，类型长度 `0x17` = 23，类型字符串 `"application/vnd.wfa.wsc"`）。
- 紧接着 23 字节 ASCII：`application/vnd.wfa.wsc`。
- Payload 为单个外层 `CREDENTIAL`（`10 0E <cred_len_hi> <cred_len_lo>`），内部子 TLV 依次为：
  - `10 45 <len_hi> <len_lo> <SSID 字节>`
  - `10 03 00 02 00 20`（WPA2-PSK）
  - `10 0F 00 02 00 08`（AES，手机端跳过但保留合规）
  - `10 27 <len_hi> <len_lo> <密码字节>`

### 容量与块数核算

- 典型相机 SSID（形如 `DIRECT-xxxx:SSID` 共约 20 字符）+ 8 位密码：整条 NDEF 共 **78 字节**，占 **5 个 16 字节块**。
- 极限长度：32 字节 SSID + 63 字节密码 → NDEF 共 **145 字节**，占 **10 个块**。
- 相机 Type 3 标签的属性块里块数字段最大支持 12 块（`0x0C`），12 块可放 192 字节，145B < 192B，余量充足。
- 代码中对 `slen > 32` 或 `plen > 63` 直接拒绝并记 `nfc_last_fail` 错误码（返回负错误码），绝不溢出固定缓冲。

## 5. 相机侧 `libInfraNfc.so` 逆向要点（FW 2.00）

### 5.1 运行环境定位

- 通过固件 ext4 分区（`nflasha15` 挂载解析）提取 `/usr/lib/libInfraNfc.so`，大小 **27,216 字节**，
  SHA-256 `0aaa5957129381eec1e1af3d109dbcd4640b0d3c10b6e19b2d17bd0db43d535f`。
- 读取真机 `/proc/<pid>/maps` 确认：`.mod` 宿主进程为 `/usr/bin/im.elf`（UID 0，root），
  且 `libInfraNfc.so` 与模块**加载在同一进程空间**（所以用 `/proc/self/maps` 找基址即可）。
- 每次相机冷启动 `libInfraNfc.so` 的 ASLR 基址都不同（实测如 `0x098d1000`、`0x094d2000`），**绝不能写死基址**。
  代码遍历 `/proc/self/maps` 匹配 `libInfraNfc.so` 路径行，按 `start - offset` 算候选基址并校验 `0x464C457F`（`\x7fELF`）魔数。
- 内存布局（ELF `PT_LOAD` 推导，实测一致）：
  - `[base, base + 0x7000)`：代码段（`r-xp`，`offset=0`）。
  - `[base + 0x7000, base + 0xE000)`：`---p` 空洞（无映射权限，**跨这个区间读写会段错误**）。
  - `[base + 0xE000, base + 0xF000)`：RW 数据段（第二个 `PT_LOAD`，`p_offset=0x60f4, p_vaddr=0xe0f4`），
    GOT、`.data`、`.bss` 全部落在这一页内。

### 5.2 关键函数与符号（通过官方重定位表交叉核验）

不是只看 `.dynsym` 的 `st_value` 猜 GOT，而是解析 ELF `.rel.dyn` / `.rel.plt`：
- `R_ARM_GLOB_DAT`（type 21）的 `r_offset` 对应数据对象 GOT 槽；
- `R_ARM_JUMP_SLOT`（type 22）的 `r_offset` 对应函数 PLT GOT 槽；
- 再与符号名和 `st_value` 三方比对一致后才使用。

| 符号 | GOT 槽偏移（相对 base） | 备注 |
|---|---|---|
| `create_ndef_data`（`_ZN8InfraNfc16create_ndef_dataEv`） | `0xE340` | `R_ARM_JUMP_SLOT`；函数代码 VA `0x5194`（Thumb 符号值 `0x5195`，首半字 `0xB5F0`） |
| `m_ndef_data` | `0xE4A8` | NDEF 裸数据缓冲区指针的指针（u8**） |
| `m_ndef_attribute_info` | `0xE4A4` | Type 3 属性块 0（16B）指针的指针（u8**） |
| `m_ndef_blocks` | `0xE460` | 当前 NDEF 占用块数（u16*） |
| `m_ndef_read` | `0xE454` | 读指针/块游标状态区（清前 16 字节复位读游标） |
| `m_ndef_data_created` | `0xE410` | NDEF 已生成标志（u8*，置 1） |
| `m_ssid` | `0xE488` | 解密后的 SSID 字符串指针（u8**） |
| `m_pass_phrase` | `0xE418` | 解密后的密码字符串指针（u8**） |

### 5.3 钩哪里、怎么调原函数（Lazy Binding 大坑）

NFC 轮询读卡流程里，当主机读第 0 块且 `command == 6`（Check 指令）时会调用 `create_ndef_data()`。
因此钩住 `create_ndef_data` 是最干净的单点：原函数负责做索尼安全解密（刷新 `m_ssid`/`m_pass_phrase`）并搭好原缓冲区，
我们在它返回后原地替换 NDEF 字节与属性块。

**三个必须避开的坑：**

1. **Lazy PLT 解析陷阱**：GOT 槽 `*(u32*)(base + 0xE340)` 在函数第一次被调用前保存的是 PLT lazy resolver 地址，
   第一次解析后会被动态链接器改写为真实函数地址。
   - 如果把 GOT 里读出来的初始值当成「原函数地址」保存并在钩子里调用，第一次调用可能触发 PLT resolver
     并把 GOT 写回真地址，导致后续调用绕过我们的钩子（hook 失效）。
   - 做法：**保存初始 GOT 值仅用于 OFF 时原样恢复**；钩子内部调用原函数时固定调用代码地址 `base + 0x5195`
     （即 `base + 0x5194` 的 Thumb 地址 `|1`）。
2. **安装前校验函数指纹**：写 GOT 前先读 `*(u16*)(base + 0x5194)`，确认等于 `0xB5F0`（`push {r4-r7, lr}`），
   确认这确实是 `create_ndef_data` 的函数体而不是别的固件/偏移错位。写入后再回读 GOT 槽确认等于我们的钩子地址，
   成功才置 `ST->nfc_installed = 1`。
3. **不要先读后改导致死循环**：钩子只接管自己保存的原函数指针 `base + 0x5195`，OFF 时把 `0xE340` 写回原 GOT 值，
   并立即回读确认写回成功。函数指针用 `adr` 内联汇编取 PC 相对地址，绝不用 `(u32)&hook` 的绝对重定位字面量。

### 5.4 Type 3 属性块（16 字节）精确规则

对照原固件 `create_ndef_data` 反汇编逐字节还原，写完后手机端（以及相机的 NFC 前端芯片固件）才能按正确长度读块：

- `[0] = 0x10`（版本/属性标识）
- `[1] = [2] = min(nb, 12)`（nb 为 NDEF 总块数，属性里写满块数；实测与固件原写法一致）
- `[4] = nb`（总块数低 8 位）
- `[12] = 0`，`[13] = total_len & 0xFF`（长度低 8 位放在 `[13]`，高 8 位为 0——这是逆向中反复比对原固件属性块得出的位置，**不是** `[12]` 放低字节）
- `[14..15]` = 对 `[0..13]` 逐字节累加的 **大端 16 位校验和**（`sum >> 8` 放 `[14]`，`sum & 0xFF` 放 `[15]`）
- 同步写入：`*m_ndef_blocks = nb`、`*m_ndef_data_created = 1`、清空 `m_ndef_read` 前 16 字节游标状态。

纯函数 `nfc_build_wsc_ndef` 与 `nfc_apply_wsc_to_tag` 在宿主机（PC x86_64）上通过 `#ifdef NFC_HOST_TEST`
独立编译做了单元测试：验证 NDEF 总长 78B、5 块、各 TLV 字段与长度字节、属性块校验和全部正确，且极限 32+63 字符不越界。

## 6. 为什么还做了 MiShare 侧的两处小改

NFC 只是把手机连到了相机热点（典型网段 `192.168.49.x`），后面传图靠 MiShare：

- 原 MiShare v1.0.1 的 `get_local_ip()` 选第一个非回环 IPv4 网卡，在热点/多网卡并存时可能拿到非热点网卡地址，
  导致 mDNS 通告或连接源 IP 不对。
- v1.0.2 调整优先顺序：先找 `p2p*` 网卡或 IP 以 `192.168.49.` 开头的地址，其次 `wlan*`，再回退任意非回环 IPv4，
  并在日志里打印所有候选网卡 IP，方便排错。

## 7. 真机验证结果与系统交互边界

- **相机端必须的前置开关（实测必要设置）**：
  - 必须在相机菜单中开启 **「使用智能手机控制」**（让相机的 Wi-Fi 直连/无线控制子系统工作起来，NFC 仿真发出的热点才是可连状态）；
  - 同时必须把 **「始终连接」** 设为开启。不开启「始终连接」时，相机未连手机一段时间后会自行关闭无线连接，表现为碰 NFC 搜不到 `DIRECT-` 热点、或连上后放一会儿热点就消失导致互传中断。
  - 修改过这两项相机设置后，建议把模块开关 OFF → ON 一次，让 NFC 钩子在最新无线状态下重新就绪。
- **实测结论**：先用「独立 NFC WSC 模块 + MiShare v1.0.2」双模块组合上机，用户实机反馈 NFC 碰一碰直连与小米互传发图
  全部跑通。随后合并为当前仓库单模块 `A7C MiShare.mod`（v1.1.0）。
- **用户侧看到的原生流程（需要如实预期）**：
  1. 手机必须**亮屏解锁**（Android 锁屏下会拦截 NFC 标签分发以保护安全）。
  2. 碰 NFC 后手机弹一次**系统 Wi-Fi 连接确认对话框**（或通知栏 NFC 连接通知），用户点一下「连接」。
     - 如果手机配置为自动连接该 WPS 网络则无需再输密码；我们免掉的是索尼 App、手动输密码和切到相机 App 的流程，
       不伪造或绕过 Android 系统自身的联网确认弹窗。
  3. 连上 `DIRECT-` 热点后若弹「无法访问互联网」，选「保持连接」。
  4. 在相机回放页长按 OK 即可传当前原图到手机 `Download/MiShare`。

## 8. 合规与可复现说明

- 本仓库不包含 `libInfraNfc.so`、`Nfc_st.apk` 等任何索尼或小米专有二进制或反编译源码，只记录公开协议 TLV 格式、
  ABI/偏移事实与独立编写的 C 代码。
- 代码与偏移仅在 ILCE-7C FW 2.00 与上述 `libInfraNfc.so` 哈希上核对过。其他固件版本如要使用，需重新解析对应
  `libInfraNfc.so` 的符号/GOT/函数入口偏移，不可直接照搬。
