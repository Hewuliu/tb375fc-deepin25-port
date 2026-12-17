# 技术笔记

> 面向复现和二次开发。设备：联想小新 Pad Pro 12.7 2025（TB375FC，MT6897）。系统：deepin 25 + 安卓 14 双系统。

## 1. 设备

| 项 | 值 |
|---|---|
| SoC | MediaTek MT6897（天玑 8300）：cpu0-3 A510，cpu4-6 A715 3.2 GHz，cpu7 A715 3.35 GHz |
| GPU | Mali-G615 MC6 |
| 内存/存储 | 12 GB / 256 GB UFS（逻辑扇区 4096） |
| 屏幕 | Tianma NT36532，2944×1840，144 Hz（手写笔只在 120 Hz 下有数据） |
| 触摸/笔 | 触控芯片挂在 SPI；笔数据依赖刷新率 |
| 指纹 | Goodix milan（GF3956），SPI1，复位 GPIO134，中断 GPIO8（mt-eint IRQ 23），MT6368 VFP 3.0 V |
| TEE | MicroTrust ISEE 5.10（Soter510），ARM FF-A 通信 |

## 2. 分区与启动

- A 槽：ZUI 16.0.20.091（Android 14）；B 槽：deepin 25，根分区 `buntos`（163 GiB）。
- GPT 修改过：`userdata` 缩小到 64 GiB，新增第 83 项 `buntos`。原表备份保留。
- `boot_b` 是自编译内核（内置 DTB + initramfs）。`vbmeta_b` 用原厂并加 `--disable-verity --disable-verification`，否则 LK 会因为没有 AVB 签名尾而断言失败。
- 回安卓：`fastboot set_active a`；deepin 里的 `tb375fc-slot-keep.service` 会补回 `_b` 的重试次数，避免自动回落。

### 12 GB 内存布局

作者的设备树按 8 GB 写，12 GB 版必须读实时设备树（`/sys/firmware/fdt`）重新生成保留内存，**不要线性平移**，否则会踩到 GenieZone/TEE 的安全内存。

## 3. 内核与设备树

内核：`linux-7.2.12-tb375fc`（基于 buntos 仓库）。构建命令（在仓库根目录）：

```
ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
BUNTOS_BUILD_DIR=/root/tb375fc/build PYTHONPATH=/root/tb375fc/build/pystub \
bash kernel/tb375fc/test-kernel/build-test-12g.sh <输出目录>
```

注意：构建失败时脚本可能不报错、把旧 `boot.img` 拷出来，**务必核对时间戳和 sha256**。

设备树改动（`patches/mt6897-lenovo-tb375fc-test-12g.dts` 和 `patches/dts-tb375fc.patch`）：

- 12 GB 内存保留区；
- `fingerprint` 节点（GPIO134 复位、GPIO8 中断、MT6368 VFP 供电）；
- `spi1` 打开并挂 `goodix_tee@0`，GPIO50-53 设为 SPI1 功能；
- `utos` 节点（microtrust,utos）；
- `cpu7` 的 `capacity-dmips-mhz = <1080>`（EAS）；
- 触摸去掉 `panel` 属性，让触摸跟随面板驱动；
- bootargs：`cma=768M`、`buntos.usbdebug=1`（调试用，正式使用建议关）。

内核模块（不在 boot.img 里，运行时加载）：

| 模块 | 源码 | 作用 |
|---|---|---|
| `ffa-core.ko` / `ffa-module.ko` | `patches/ffa-probe.patch`（上游 arm_ffa 改 `FFA_VERSION_1_0`） | FF-A 通信 |
| `isee-ffa.ko` | `patches/isee-port.patch`（TEEI 510 移植到 7.2） | MicroTrust TEE 驱动 |
| `gf_tee.ko` | `patches/gf-port.patch`（Goodix 驱动移植） | 指纹传感器 |
| `gzlog.ko` | `code/gzlog/` | 读 GenieZone 日志 |

## 4. 服务

作者的 BSP 服务：`buntos-display`、`buntos-gpu`、`buntos-wifi`、`buntos-bluetooth`、`buntos-sound`、`buntos-charge`、`buntos-charging-*`、`buntos-sleep-*` 等。

我们加的：

| 服务 | 作用 |
|---|---|
| `tb375fc-fp-setup.service` | 开机加载模块、建 RPMB 节点、刷新 chroot 设备节点 |
| `tb375fc-teei.service` | 跑 `teei_daemon`（`Restart=no`，一开机只能启动一次） |

## 5. 显示、GPU、触摸、笔

- 显示：panthor + mediatek-drm（DSI-1）。
- Mesa：自编译 26.3.0-rc3 在 `/opt/mesa`，`loader.c` 补丁：`loader_get_user_preferred_fd()` 开头加 `if (original_fd) *original_fd = *fd_render_gpu;`，否则 KWin 崩。
- KWin 用 OpenGL 合成。
- LK 的橙色警告图层：`buntos-lk-overlay-off.service` 关掉。
- 触摸：去掉 DTS 的 `panel` 属性；面板点亮会复位触控芯片，所以要在显示驱动之后重载触摸驱动。
- 笔：控制中心设 120 Hz。

## 6. CMA 与 EAS

- `cma=768M`：4 GB 以下最大连续区只有 896 MB；根因是显示没启用 IOMMU（未做）。
- EAS：`/etc/tlp.d/99-tb375fc-schedutil.conf` 把 AC/电池都设为 `schedutil`，覆盖 deepin 生成的 ondemand。
- DTS 里 cpu7 的 `capacity-dmips-mhz` 改为 1080（算力 210/978/1024）。

## 7. 外设

- Wi-Fi/蓝牙/声音：作者 BSP 服务；蓝牙 `bluetooth-up` 改成 `< <(sleep 6)` 并加 `TimeoutStartSec=90`。
- 充电：PD 1.3–1.7 A；温度保护 40 °C 或接口 ADC 异常停充。
- 关机充电：`buntos-charging-generator`、`buntos-charging.target`、`charging-screen`。
- 睡眠：s2idle；键盘底座的唤醒用 udev 规则关掉。
- 前摄：libcamera 0.7.2（`/opt/libcamera`）→ v4l2loopback → `/dev/video20` → deepin-camera。
- 视频硬解：VA-API 驱动 `mt6897_vdec_drv_video.so`，仅 VP9。
- 固件：原镜像里 `/usr/lib/firmware/lenovo/tb375fc/` 的文件是假的（内容是 "Permission denied"），必须从 vendor 分区解出真文件。

## 8. 指纹栈（重点）

### 8.1 组成

```
内核：ffa-core/ffa-module → isee-ffa → gf_tee
用户态（chroot /opt/teeiroot）：
  teei_daemon（TEE 守护进程）
  vendor/thh/ta/*.ta（Goodix 指纹 TA 等）
  vendor/lib64/hw/gf_fingerprint.default.so + libgf_hal.so + libgf_ca.so
  system/（bionic 运行库，来自 vendor_boot ramdisk）
  vendor/bin/hw/android.hardware.gatekeeper-service.beanpod（原厂 Gatekeeper）
```

### 8.2 chroot 里的设备节点

只放字符设备，不放块设备：

`teei_config`、`tz_vfs`、`teei_client`、`isee_tee0`、`ut_keymaster`、`teei_fp`、`goodix_fp`、`uinput`、`binder`（binderfs bind mount）。

RPMB：`/dev/bsg/0:0:0:49476`（UFS RPMB），`mknod c 242 1` + `chmod 666`（teei_daemon 会降权到 uid 1000）。**这一步需要用户明确同意**，因为 RPMB 与安卓共用。

### 8.3 propshim（LD_PRELOAD）

`code/propshim.c` 做这些事：

1. 内存属性表（`ro.hardware=mt6897`、`ro.product.device=TB375FC` 等）——TEE 的机型校验要用；
2. liblog → stderr；
3. 跳过 Goodix 的 `registerService()`；
4. **SELinux 模拟**：`selinux_status_open/updated`、`selinux_check_access`、`selabel_lookup`、`getcon/getpidcon/freecon`、`selinux_android_service_context_handle`——没有 selinuxfs 的内核上让 servicemanager 能跑；
5. `prop_info` API（`__system_property_find/read_callback/serial/wait`）——libbinder 等 `servicemanager.ready` 用；
6. `KernelLogger` 重定向；
7. **context manager 修复**：覆盖 `ProcessState::becomeContextManager`，用老的 `BINDER_SET_CONTEXT_MGR`（0x40046207）。原因：libbinder 固定用 `BINDER_SET_CONTEXT_MGR_EXT` + `FLAT_BINDER_FLAG_TXN_SECURITY_CTX`，而无 SELinux 内核在 `security_secid_to_secctx()` 返回 `-EOPNOTSUPP`，导致所有到 servicemanager 的事务失败（-129）；
8. TEEC trace（可选）：hook `TEEC_InvokeCommand` dump 共享内存，用于调试。

### 8.4 Gatekeeper → HAT

- 服务：`android.hardware.gatekeeper-service.beanpod`（AIDL），依赖 `android.hardware.gatekeeper-V1-ndk.so`、`libTEECommon.so`、keymint/secureclock NDK 库。
- 需要 VINTF manifest：`/system/etc/vintf/` 和 `/vendor/etc/vintf/`（含 `manifest/*.xml` 片段），否则 `addService` 返回 -3。
- 客户端 `code/gkbridge.c`：libbinder_ndk C API，AIDL 事务码 **3=enroll、4=verify**；需要 `AIBinder_Class_define` + `AIBinder_associateClass` 提供 descriptor。
- 响应布局：
  - enroll：`presence(1) size int32, status int32, pad int32, pad int64, byte[] data`（handle 约 58 字节）；
  - verify：`presence, size, status, timeout, @nullable HardwareAuthToken{ size, challenge i64, userId i64, authenticatorId i64, authenticatorType i32, @nullable Timestamp{size, i64 ms}, byte[] mac }`。
- **HAT 69 字节**：`version(1) + challenge(8) + user_id(8) + authenticator_id(8) + authenticator_type(4) + timestamp(8) + hmac(32)`。
- **字节序（本项目最重要的坑）**：challenge/user_id/authenticator_id 是小端，**authenticator_type 和 timestamp 是大端**。按小端拼会让 Goodix TA 的 HMAC 校验失败（`GF_ERROR_UNTRUSTED_ENROLL` 1057）。

### 8.5 Goodix TA 的 HAT 校验

反汇编 `vendor/thh/ta/<uuid>.ta` 可见：复制 69 字节到栈、清零 mac、用 HMAC-SHA256 对**前 37 字节**计算、key 来自 Soter TA（`TEE_InvokeTACommand cmd=1001`）。错误信息分三种：`invalid hat version code`、`invalid challenge`、`token authenticate failed`——可以据此判断卡在哪一步。

### 8.6 指纹 HAL 调用约定

`hw_module_t` 符号 `HMI`，设备结构体 0xf8 字节：

| 偏移 | 成员 |
|---|---|
| 0x70 | close |
| 0x78 | notify 回调槽 |
| 0x80 | set_notify |
| 0x88 | pre_enroll（返回 0，挑战值在 type 7 回调） |
| 0x90 | post_enroll(ch) |
| 0x98 | enroll(hat, gid, timeout) |
| 0xa0 | get_auth_id |
| 0xb0 | cancel |
| 0xb8 | enumerate |
| 0xc8 | set_active_group |
| 0xd0 | authenticate |

回调：+0 type，+8 fid，+12 附加；type 3 录入（+12 剩余次数），5 识别，7 挑战值（+8 u64）。

### 8.7 指纹接入系统

- `code/tb375fc-fp-auth`（安装到 `/usr/local/bin/`）：flock + 检查 `teei_daemon` + 跑 `fpbridge auth`，`AUTH_MATCH` 退出 0。
- `code/pam_tb375fc_fp.c`：PAM 模块，fork 上面的 helper，成功返回 `PAM_SUCCESS`，否则 `PAM_IGNORE`；如果 `PAM_AUTHTOK` 非空（用户已输密码）立即放行。
- PAM 片段：`code/pam/`。
- 锁屏实测：密码框为空按回车 → 提示按指纹 → 通过 → 解锁。登录界面同逻辑（未真机验证）。

## 9. 已知坑（速查）

1. `teei_daemon` 一开机只能启动一次，崩了只能重启；所以 unit 用 `Restart=no`。
2. RPMB 隔离时 Gatekeeper TA 一打开 RPMB 就会让 `teei_daemon` SIGSEGV。
3. 停 `gksvc` 会让 servicemanager 段错误；要重启 service 时连 svmgr 一起重启。
4. binderfs 设备不能 mknod（ENXIO），必须 bind mount。
5. 无 SELinux 内核的 binder 事务坑（见 8.3 第 7 条）。
6. 构建脚本失败可能输出旧 boot.img，必须核对 sha256。
7. USB NCM 在电脑崩溃/平板睡眠后可能链路卡死，重启平板可恢复。
8. 原厂固件文件可能是假的，检查内容而不是存在性。

## 10. 恢复

- 回安卓：`fastboot set_active a`。
- boot_b 回滚：`fastboot flash boot_b <旧镜像>`，或平板上的 `/root/boot_b-before-*.img`。
- 单分区回滚：备份在电脑 `backup/partitions/`。
- **永远不写**：preloader、efuse；GPT 除非有方案；nvdata/nvram/persist/proinfo（MAC/校准）。
- 整机还原回原厂并回锁：见 [restore-to-stock.md](restore-to-stock.md)（要点：用原装备份 + SP Flash Tool，userdata 保持 `NEEDRESIZE`，回锁确认画面 5 秒超时）。
