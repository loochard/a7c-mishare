# 03. FW 2.00 NFC 偏移参考、SMOD 构建规则与排错速查

本文是开发/移植时随手查的速查表。仅适用于 **Sony ILCE-7C FW 2.00**。

## 1. 版本指纹（动手前先核对）

- 目标库：固件根文件系统 `/usr/lib/libInfraNfc.so`（ELF32 ARM，stripped，动态符号可见）
- 大小：`27,216` bytes
- SHA-256：`0aaa5957129381eec1e1af3d109dbcd4640b0d3c10b6e19b2d17bd0db43d535f`
- 宿主进程：`/usr/bin/im.elf`（模块与 `libInfraNfc.so` 在同一进程，`/proc/self/maps` 可查库基址）

## 2. `libInfraNfc.so` 偏移与 GOT 速查表（相对运行时库基址 `base`）

运行时 `base` 通过读取 `/proc/self/maps` 中包含 `libInfraNfc.so` 的映射行计算 `start - file_offset`，并校验 `*(u32*)base == 0x464C457F`。

| 名称 | 偏移（相对 base） | 类型/用途 |
|---|---|---|
| `create_ndef_data` 代码 VA（Thumb 位另加 1） | `0x5194`（调用用 `base + 0x5195`） | 原函数入口；首半字指纹 `0xB5F0` |
| `create_ndef_data` PLT 入口 | `0x33E0` | PLT stub（不要直接钩 PLT 当成最终函数体） |
| `create_ndef_data` JUMP_SLOT GOT 槽 | `0xE340` | 本模块写入/恢复的 GOT 地址 `base + 0xE340` |
| `m_ndef_data` GLOB_DAT GOT 槽 | `0xE4A8` | 解引用得到 NDEF 缓冲区指针（u8*） |
| `m_ndef_attribute_info` GOT 槽 | `0xE4A4` | 解引用得到属性块 0 指针（16B） |
| `m_ndef_blocks` GOT 槽 | `0xE460` | 解引用得到块数指针（u16*） |
| `m_ndef_read` GOT 槽 | `0xE454` | 解引用得到读游标缓冲区（清前 16B） |
| `m_ndef_data_created` GOT 槽 | `0xE410` | 解引用得到就绪标志指针（u8*，置 1） |
| `m_ssid` GOT 槽 | `0xE488` | 解引用得到已解密 SSID 字符串（u8*） |
| `m_pass_phrase` GOT 槽 | `0xE418` | 解引用得到已解密密码字符串（u8*） |

映射权限区间（`PT_LOAD`）：
- 代码段 `[base + 0x0000, base + 0x7000)`（RX）
- 空洞 `[base + 0x7000, base + 0xE000)`（未映射 `---p`，禁止读写）
- 数据段 `[base + 0xE000, base + 0xF000)`（RW，上表所有 GOT/数据槽都在此页内；对应 ELF `p_offset=0x60f4, p_vaddr=0xe0f4`）

注意：
- `GLOB_DAT` 数据符号在 `.data` 文件内容里存的值可能是 0 或文件偏移，**必须读运行时 GOT 槽里的值**才能得到已重定位的指针。
- 函数 `st_value` 为奇数（Thumb 位），算代码地址时要 `& ~1` 或直接用 `base + 0x5195` 函数指针调用；查指令指纹按 `base + 0x5194` 半字对齐地址读。

## 3. WSC NDEF 结构速查（以 20 字符 SSID + 8 字符密码为例，共 78 字节 / 5 块）

```
D2 17 <payload_len>                          ; NDEF record header (3B): TNF=2(MIME), type len=0x17(23), payload 长度单字节
"application/vnd.wfa.wsc"                    ; 23 字节 ASCII MIME 类型，后面紧接 CREDENTIAL TLV
  10 0E <cred_len_hi> <cred_len_lo>         ; CREDENTIAL TLV
     10 45 <s_hi> <s_lo>  <SSID ...>        ; SSID
     10 03 00 02 00 20                     ; AUTH_TYPE = WPA2-PSK
     10 0F 00 02 00 08                     ; ENC_TYPE = AES (手机跳过此 TLV)
     10 27 <p_hi> <p_lo>  <Password ...>    ; NETWORK_KEY (非 64 hex 字符按普通 ASCII 密码处理)
```

属性块（`m_ndef_attribute_info` 指向的 16 字节）关键字节：
- `[0]=0x10`、`[1]=[2]=min(nb,12)`、`[4]=nb`
- 长度字段：`[12]=0`、`[13]=total & 0xFF`
- 校验和：`sum = Σ block[0..13]`，`block[14]=sum>>8`、`block[15]=sum&0xFF`

## 4. SMOD v2 模块开发与 PIC（位置无关）规则

### 链接与 BSS 约定

- 链接脚本 `tools/mod_v2.ld` 把 `.text`、`.rodata` 合并进同一 `.text` 段，符号虚拟地址从 `0` 开始（`expected_code_addr=0`）。
- 模块不直接声明大数组静态变量，而是通过 `bssaddr.c` 的固定偏移访问模块运行时的 BSS 区域（`bss_size = 0x60000`）：
  - `0x00000`：MiShare `struct State` 区
  - `0x08000`：`MAPBUF`
  - `0x18000`：`KHEAP`
  - `0x28000`：`FILEBUF`
  - `0x38000`：`WORK`
  - `0x58000`：UI 缓冲区
- **重要教训**：不要凭猜测把新缓冲区塞到固定偏移（例如曾误把 `0x18000` 当空闲区，实际它是 `KHEAP` 堆起点，写进去会踩坏堆）。
  给 NFC 新增的小状态字段直接**追加在 `struct State` 结构体末尾**，保持前面所有字段偏移不变（总大小远小于 `0x8000`），
  既安全又不改变 MiShare 既有布局。若新增大缓冲需求，必须显式扩大 `bss_size` 并重新分配不重叠区间。
- `ON → OFF → ON` 时核心会清零 BSS：所有需要在 ON 时恢复的句柄/状态都在 `on` 里重新初始化；NFC 的 `nfc_installed`
  在 `off` 成功恢复 GOT 后清零，下次 ON 重新扫描基址并安装。

### PIC 字面量自检（上机前必须过）

ARM Thumb 编译在 `-fpie` + `-nostdlib` 下仍可能生成**绝对地址字面量**：
- ❌ `const char *paths[] = {"/mnt/sd/...", "/tmp/..."};` → 字符串指针数组在链接期产生绝对重定位字面量。
- ❌ `(long)"/literal string"` → 直接取整型常量地址，同样产生绝对地址。
- ✅ 函数参数传字符串：`open_path_rw("/mnt/sd/...")` 在函数体内使用 PC 相对加载字符串内容；或用局部变量逐个 `const char *p = "...";`
  由编译器生成 PC 相对寻址（`add rx, pc`），编译后用反汇编核对。
- ✅ 函数入口地址用内联汇编：`__asm__ volatile("adr %0, a7c_nfc_wsc_hook" : "=r"(fn));`，反汇编确认是
  `subw r0, pc, #...` 这类 PC 相对指令，而不是 `ldr.w r0, [pc, ...]` 加载一个绝对地址常量池。
- `build.py` 里的 `reloc_table` 只根据汇编器 `$d` mapping symbol 和布局表收集跨库重定位；对硬编码函数地址的字面量
  （如 `0x06599FA9` 等）在 `build.py` 中单独手工加入 RLC1 表。**新增任何外部函数绝对地址字面量时，RLC 表和自检必须同步检查**，
  否则加载后地址不随宿主库 ASLR 修正，一跳就崩。

本模块当前的静态自检清单：
1. 链接后 ELF 无残留动态/未处理的绝对重定位 section。
2. `.text` 中不存在钩子函数或日志字符串的 32 位绝对地址字。
3. `rlc report` 中除预期 3 个手工跨库字面量外无多余重定位项。
4. `pack_smod_v2` 产物的 `on_off`/`off_off` 与符号表一致（当前 `on_off = 0x83d`、`off_off = 0x13f5`），
   `bss_size = 0x60000`，SMOD 名称 `"A7C MiShare"`。

## 5. 日志位置与排错速查

### 日志输出渠道（三路并行）

1. `nfc_direct.log`：尝试多个路径写入（如 SD 卡挂载目录、内部存储挂载目录等，具体见 `src/nfc_part.h` 的候选列表）。
2. MiShare 原有日志文件末尾（`lyra.log`）：NFC 安装/卸载与每次改写统计也会追加到这里，方便只看一个文件。
3. UDP 日志：目标 `192.168.1.211:55555`（电脑端运行仓库根目录 `udp_log_listener.py` 监听；如电脑不是这个 IP，
   改 `src/a7c_mishare.c` 和 `src/nfc_part.h` 中的 IP 后重新 `python build.py`）。

### 常见问题对照

| 现象 | 最可能原因 | 处理办法 |
|---|---|---|
| 碰 NFC 仍打开索尼 App | NFC 钩子未安装（开关 OFF 后没重新 ON、或固件不是 FW 2.00 指纹不符） | 确认相机 FW 2.00；在菜单把开关 OFF→ON，查日志是否有 `NFC hook GOT installed` |
| 碰 NFC 没反应、手机没弹窗 | 手机锁屏熄屏；或相机 NFC 开关未开；或相机当前不在支持 NFC 仿真的状态 | 手机亮屏解锁、相机开启 NFC；重新开关模块后贴近 NFC 区停留 1 秒 |
| 碰 NFC 手机搜不到 `DIRECT-` 热点，或连上后闲置一会儿热点就断 | 相机没有开启「使用智能手机控制」，或没开启「始终连接」导致无线连接被相机自动关闭 | 相机菜单开启「使用智能手机控制」，并把「始终连接」设为 ON；再把模块 OFF→ON 一次后重试 |
| 日志显示 `NFC hook_calls` 增加但连上热点后找不到手机 | 手机连上热点后自动切回移动数据（「无互联网网络」被系统判死刑断开）或相机热点休眠 | 手机 WLAN 详情里关闭「自动切换/智能网络切换」，提示无互联网时选「保持连接」；保持相机屏幕亮着或重新触发连接 |
| 传图到一半失败 | 小米互传「所有人 10 分钟」过期 | 手机重新进入互传设置开启一次「所有人」再长按 OK |
| 菜单开关 OFF 后碰 NFC 又触发 WSC | 卡上同时装了旧 `A7C NFC WiFi Direct.mod` 与合并版模块，两个钩子互相接管 | 从 SD 卡 `mods/` 删除独立旧模块，只保留合并版 `A7C MiShare.mod` |
| ON → OFF → ON 重启 | 用了 v1.0.0 之前的旧二进制 | 使用仓库根目录最新的 `A7C MiShare.mod`（含 v1.0.1 完整 UI 析构修复） |
