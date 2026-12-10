# NOTICE / 第三方组件与分发边界

## 为什么不包含原厂二进制

这个仓库里的代码、补丁和文档是我们自己写的，采用 MIT（补丁部分 GPL-2.0）。
但整个移植依赖一些**联想 / 汇顶（Goodix）/ MicroTrust 的闭源二进制**，它们：

1. **版权不属于我们**，没有授权就不能再分发（放到 GitHub/Gitee 会被 DMCA/投诉下架，也可能给作者和论坛带来麻烦）；
2. 通常是**从用户自己的设备分区里提取**的，不同固件版本还不一样；
3. 部分文件（TA、TEE 守护进程）与设备的安全启动/密钥体系绑定，分发没有意义。

所以本仓库只提供**代码、补丁、文档和方法**，不提供这些文件。你需要从**你自己的同型号设备**上提取。

## 需要用户自备的组件（本仓库不包含）

| 组件 | 来源 | 用途 |
|---|---|---|
| `gf_fingerprint.default.so`、`libgf_hal.so`、`libgf_ca.so`、`libgoodixfingerprint.so` 等 | 原厂 vendor 分区 | Goodix 指纹 HAL |
| `teei_daemon`、`libteei_daemon_vfs.so` | 原厂 vendor 分区 | MicroTrust TEE 守护进程 |
| `vendor/thh/ta/*.ta`、`isee_model.json` | 原厂 vendor 分区 | TEE 可信应用、机型白名单 |
| `android.hardware.gatekeeper-service.beanpod`、`android.hardware.gatekeeper-V1-ndk.so`、`libTEECommon.so`、keymint/secureclock NDK 库 | 原厂 vendor 分区 | 原厂 Gatekeeper HAL |
| Android bionic 运行库 | 原厂 `vendor_boot` ramdisk | 运行上述 Android 程序 |

## 开源组件

| 组件 | 许可 |
|---|---|
| Linux 内核、buntos-TB375FC 的 BSP/设备树 | GPL-2.0 |
| Mesa | MIT |
| libcamera | LGPL-2.1+ |
| v4l2loopback | GPL-2.0 |
| deepin 25 根文件系统 | 各自开源许可 |
| 本仓库的 C 代码/脚本/文档 | MIT |
| `patches/` 下的补丁 | GPL-2.0 |

## 逆向与安全声明

- 指纹部分涉及对原厂 HAL/TA 的**互操作性逆向**（结构体偏移、协议、错误码），目的只是让设备在自己的系统上使用自己的硬件。
- 仓库不包含、也不提供绕过任何 DRM/付费内容的方法。
- **RPMB 与安卓共用**：让 TEE 访问真实 RPMB 可能影响安卓侧的指纹/密钥库数据，操作前必须自行评估并自担风险；本仓库的脚本默认不主动写 RPMB。
- 解锁 bootloader、改 GPT、刷分区都可能导致设备变砖、数据丢失、保修失效，作者不承担任何责任。

## 商标

Lenovo、小新、Goodix、MicroTrust、MediaTek、deepin 等名称和商标归各自所有者。本项目与这些公司无关联，未获其背书。
