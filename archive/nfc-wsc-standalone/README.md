# 历史归档：独立 NFC WSC 模块（已合并，勿同时安装）

这是合并前的单功能验证原型源码（编译产物 `A7C NFC WiFi Direct.mod` 约 2.6 KB，v1.0.0 原型 SHA-256 为
`CB04A9276E287BC3BF86D6105E0CECF0F080C8D7815C0AAEBE9BEAD22800AB3C`）。

它的唯一作用是钩住 `create_ndef_data` 并把 NFC NDEF 改写成 WSC 格式，不包含任何传图协议，需要与旧版
MiShare 模块搭配使用。**v1.1.0 起这两部分已经合并进根目录唯一的 `A7C MiShare.mod`**（见 `src/nfc_part.h`）：

- 合并版开关 ON 就同时挂 NFC 钩子和 MiShare 服务，OFF 同时恢复两者；
- 合并版的钩子额外检查 `ST->nfc_installed`，OFF 卸载期间即使 NFC 任务并发触发也直接放行原函数；
- 独立版与合并版同时放进 `mods/` 会双重改写同一个 GOT，导致恢复链错乱。**请只用根目录的合并模块。**

此处保留源码仅作逆向与演进过程的历史参考。`nfc_direct.c` 需配合仓库根目录 `src/bssaddr.c` 与 `tools/` 的链接脚本编译。
