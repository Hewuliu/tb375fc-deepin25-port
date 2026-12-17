# TB375FC deepin 25 移植：文档、代码与 Agent 工作流

联想小新 Pad Pro 12.7（2025，TB375FC，联发科天玑 8300 / MT6897）运行 **deepin 25** 的开源部分：双系统、内核/设备树补丁、BSP 服务、显示/触摸/GPU 适配、摄像头、指纹（MicroTrust TEE + Goodix 传感器 + 原厂 Gatekeeper）的移植代码，以及把这一整套流程跑通所用的 **AI Agent 提示词与协作规范**。

> 这个仓库只包含**我们自己写的代码、补丁和文档**。原厂闭源二进制（指纹 HAL、`teei_daemon`、TA、vendor 库等）**不在仓库里**，原因见 [NOTICE.md](NOTICE.md)；需要的话请从你自己的设备上提取（见下文"闭源二进制怎么办"）。

![deepin 25 on TB375FC](images/desktop-appstore.png)

## 目录

```
docs/          项目故事、技术笔记、从零开始的步骤、AI 协作说明
code/          我们自己写的代码：propshim / gkbridge / fpbridge / PAM / 服务脚本
code/systemd/  systemd 服务单元（指纹栈开机自启）
code/pam/      PAM 配置片段（dde-lock / lightdm / sudo）
patches/       DTS、FF-A 驱动、TEEI 驱动、Goodix 驱动的补丁
agent/         Agent 角色、协作规范、可复用的提示词模板
scripts/       主机侧辅助脚本（SSH/串口/传文件）
images/        实机截图
```

## 这个项目做了什么

- **双系统**：安卓 14 留在 A 槽，deepin 25 装在 B 槽，可切回安卓。
- **内核/BSP**：基于社区项目 [buntos-TB375FC](https://github.com/blackmallangcow/buntos-TB375FC) 的 7.2 内核，补 12 GB 内存布局、AVB、显示/触摸、GPU。
- **桌面**：Mali-G615 用 Panthor；自编译 Mesa 26.3.0-rc3（带 `loader.c` 补丁）；KWin OpenGL 合成。
- **外设**：Wi-Fi/蓝牙/声音/充电/关机充电/睡眠/前摄/手写笔/VP9 硬解/EAS。
- **指纹（重点）**：把原厂 Android 指纹栈（MicroTrust TEEI 510 + Goodix milan + 原厂 Gatekeeper）搬进 chroot 跑通，实现录入、识别、锁屏 PAM 解锁。

完整故事见 [docs/project-story.md](docs/project-story.md)。

> **后记（2026-12）**：作者的平板已经用动手前的原装备份还原为 ZUXOS 1.5（Android 16）并重新锁定，系统更新正常。过程、踩的坑和心得见 [docs/restore-to-stock.md](docs/restore-to-stock.md)。

## 闭源二进制怎么办

本仓库**不包含**、也不应包含以下文件（版权属于联想/汇顶/MicroTrust）：

- 指纹 HAL：`gf_fingerprint.default.so`、`libgf_hal.so`、`libgf_ca.so`、`libgoodixfingerprint.so`、`libvendor.goodix...cap.so`
- TEE 用户态：`teei_daemon`、`libteei_daemon_vfs.so`、`thh/ta/*.ta`、`isee_model.json`
- 原厂 Gatekeeper：`android.hardware.gatekeeper-service.beanpod`、`android.hardware.gatekeeper-V1-ndk.so`、`libTEECommon.so`、keymint/secureclock NDK 库
- Android bionic 运行库（从原厂 `vendor_boot` ramdisk 提取）

这些都可以**从你自己的设备**（同型号、同固件）上提取：

1. `vendor_boot.img` / `super` 分区里的 `vendor` 镜像（用 `fsck.erofs --extract` 解包）；
2. 指纹相关文件在 `vendor/lib64/`、`vendor/bin/`、`vendor/thh/`；
3. bionic 运行库在 `vendor_boot` 的 ramdisk `system/` 里。

`code/pam`、`code/systemd`、`code/*.c`、`patches/*` 都是可自由分发的内容。

## 快速开始（同型号设备）

> ⚠️ 解锁 bootloader、改 GPT、刷分区都有风险，请先备份。以下只是索引，细节在 `docs/from-zero.md`。

1. 按社区 buntos 项目的方法刷入 7.2 内核（本仓库 `patches/` 里有我们改的 DTS 和驱动补丁）。
2. 装 deepin 25 根文件系统到 `buntos` 分区。
3. 装 `code/systemd/` 里的两个服务，把 `code/` 里的脚本放到 `/usr/local/bin/`。
4. 从自己设备提取闭源二进制，放进 `/opt/teeiroot/`（目录结构见 `docs/technical-notes.md`）。
5. 编译 `propshim.c`、`gkbridge.c`、`fpbridge.c`、`pam_tb375fc_fp.c`（构建脚本在 `code/`）。
6. 首次录入：`fpbridge enroll`；之后 `tb375fc-fp-auth` 验证；PAM 片段按需加到 `dde-lock`/`lightdm`/`sudo`。

## Agent 工作流

这个项目大量使用 AI Agent 完成。`agent/` 里是可直接复用的：

- `agent/README.md`：角色分工、协作约定、循环；
- `agent/workflow.md`：一个完整任务（Gatekeeper）的拆解示例；
- `agent/prompts/`：恢复会话、调查、设备操作、内核/驱动、逆向、验证、写交接文档的提示词模板。

核心原则：**人做危险操作的决策，Agent 读日志/写代码/反汇编/跑命令，所有结论必须有真机证据。**

## 状态

| 功能 | 状态 |
|---|---|
| 双系统启动 | ✅ |
| 显示 / GPU / 触摸 | ✅ |
| Wi-Fi / 蓝牙 / 声音 | ✅ |
| 充电 / 关机充电 / 睡眠 | ✅ |
| 手写笔 | ✅（120 Hz） |
| 视频硬解 | ✅ 仅 VP9 |
| 前摄 | ✅ |
| EAS | ✅ |
| 指纹录入 / 识别 / 锁屏解锁 | ✅ |
| 自动旋转 / 光线传感器 | ❌ |
| 后摄 | ❌ |
| H.264/HEVC/AV1 硬解 | ❌ |
| 显示 IOMMU | ❌ |

## 许可

- 本项目**自己写的代码和文档**：MIT（见 [LICENSE](LICENSE)）。
- `patches/` 里基于 Linux 内核/设备树的补丁：GPL-2.0（随上游）。
- 原厂闭源二进制：不包含、不授权分发。

## 致谢

- [buntos-TB375FC](https://github.com/blackmallangcow/buntos-TB375FC)：内核、BSP、设备树的基础。
- deepin 社区。
- 联想/汇顶/MicroTrust 的原厂实现（仅在本机运行，不在本仓库分发）。
