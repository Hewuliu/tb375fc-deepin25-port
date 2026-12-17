# 从零复现（同型号设备）

> ⚠️ 本文是**路线图**，不是一键安装器。解锁 bootloader、改 GPT、刷分区都会导致数据丢失甚至变砖，请先完整备份并确认自己能接受风险。不同固件版本的分区偏移/文件可能不同，务必以自己设备为准。

## 0. 前提

- 同型号设备：联想小新 Pad Pro 12.7 2025（TB375FC），12 GB 版本。
- 已解锁 bootloader（官方 sn.img + `fastboot oem unlock-go`）。
- 一台 Linux 构建机（推荐 Ubuntu 24.04，WSL2 也可以）和 `aarch64-linux-gnu-` 交叉工具链。
- deepin 25 arm64 根文件系统（官方 ISO 或 rootfs）。
- 原厂固件包（用于提取 vendor / boot / vbmeta 等）。

## 1. 备份（必须）

- 备份 GPT（主表 + 备份表）、`boot_b`、`vbmeta_b`、`persist`、`nvdata`、`nvram`、`proinfo`。
- 记录 `fastboot getvar all`。
- **不要**碰 preloader、efuse。

## 2. 内核与 boot_b

1. 用 buntos 的 7.2 内核源码 + 本仓库 `patches/`（DTS、FF-A、TEEI、Goodix 驱动）。
2. 按 `docs/technical-notes.md` 第 3 节的命令构建，**核对 boot.img 的 sha256 和时间戳**。
3. `vbmeta_b` 用原厂并加 `--disable-verity --disable-verification`。
4. 刷 `boot_b`，重启验证能进 deepin（或至少能看到内核日志）。

## 3. GPT 与根分区

1. 缩小 `userdata`，新增 `buntos`（建议 ≥128 GiB）。
2. 改 GPT 前备份原表；只改必要扇区。
3. 把 deepin 根文件系统写入 `buntos`，配置 `/etc/fstab`、`/etc/default/grub` 等。
4. 首次启动后安装 `buntos-*` 服务（见 buntos 仓库）。

## 4. deepin 用户空间适配

按 `docs/technical-notes.md` 逐项：

- 显示/GPU/Mesa（自编译 Mesa + loader.c 补丁 + `/opt/mesa`）；
- 触摸（DTS 去掉 panel 属性 + 显示后重载）；
- CMA 768M、EAS schedutil；
- Wi-Fi/蓝牙/声音/充电/睡眠（BSP 服务）；
- 前摄（libcamera + v4l2loopback）；
- VP9 硬解。

## 5. 指纹

1. 从自己的设备提取闭源二进制（见 `NOTICE.md`），按 `docs/technical-notes.md` 8.2 搭 `/opt/teeiroot`。
2. 编译 `code/propshim.c`（bionic，`-nostdlib -shared`）、`code/gkbridge.c`、`code/fpbridge.c`（bionic，见 `code/build_*.sh`）。
3. 安装 `code/tb375fc-fp-setup.sh`、`code/tb375fc-teei-run.sh` 和 `code/systemd/*.service`。
4. 开机后确认 `teei_daemon` 在跑、`/opt/teeiroot/dev/0:0:0:49476` 存在。
5. 首次录入：`fpbridge enroll`（同一根手指按约 20 次，换区域）。
6. 验证：`fpbridge auth`，出现 `AUTH_MATCH` 即成功。
7. 安装 `code/pam_tb375fc_fp.c` → `pam_tb375fc_fp.so`，把 `code/pam/` 的片段加到 `dde-lock`/`lightdm`/`sudo`。
8. 锁屏测试：密码框为空按回车，再按指纹。

## 6. 验证清单

- [ ] 冷启动进 deepin，GPU 桌面正常
- [ ] 触摸、手写笔（120 Hz）
- [ ] Wi-Fi/蓝牙/声音/充电/睡眠
- [ ] 前摄、VP9 硬解
- [ ] 指纹录入、识别、锁屏解锁
- [ ] 重启后指纹模板仍在

## 7. 回滚

- `fastboot set_active a` 回安卓。
- `fastboot flash boot_b <旧 boot.img>`。
- 单分区回滚见备份目录。
- 整机还原回原厂并回锁见 [restore-to-stock.md](restore-to-stock.md)。**第 1 步的完整备份就是为这一步准备的**：没有它，preloader 版本不配套会导致 OTA 失败。
