# 把联想小新 Pad Pro 12.7 装成 deepin 25 平板：双系统、手写笔，以及把闭源指纹也啃下来了

**TL;DR**：联想小新 Pad Pro 12.7（2025，TB375FC，天玑 8300）现在跑 deepin 25，安卓 14 留在另一个分区，双系统可切换。GPU 桌面、触摸、手写笔、Wi-Fi/蓝牙/声音、充电/关机充电/睡眠、VP9 硬解、前摄、EAS 调度都已可用；最费劲的是**原厂 Goodix 指纹**——这台机器的指纹依赖 MicroTrust TEE + 联发科 Gatekeeper，最后把录入、识别、锁屏指纹解锁全跑通了。

> 声明：纯个人折腾。解锁 bootloader、改 GPT、刷 boot 都有风险，数据无价，动手前先备份。文中涉及的闭源二进制（指纹 HAL、TEE 守护进程、TA）属于原厂版权，不随项目分发；**我们自己写的代码、补丁、文档和 Agent 提示词全部开源**，仓库见文末。

![deepin 25 桌面](images/desktop-appstore.png)

## 一、设备与目标

| 项 | 值 |
|---|---|
| 设备 | 联想小新 Pad Pro 12.7 2025（TB375FC，国行） |
| SoC | 联发科天玑 8300（MT6897）：4×A510 + 3×A715 3.2GHz + 1×A715 3.35GHz |
| GPU | Mali-G615 MC6 |
| 内存/存储 | 12 GB / 256 GB UFS |
| 屏幕 | 2944×1840，144 Hz（手写笔需要 120 Hz） |
| 原系统 | ZUI 16.0.20.091（Android 14），A 槽 |
| 现在 | deepin 25 在 B 槽，内核 7.2.12 |

![系统信息](images/about.png)

目标很简单：安卓原样留着，B 槽装 deepin，当一台能写代码、能记笔记、能看视频的 Linux 平板。

## 二、路线：社区内核 + deepin 用户空间

社区已经有 buntos-TB375FC（作者 blackmallangcow）：7.2 内核补丁、设备树、BSP 服务、驱动，但配套的是 Debian 系的自有桌面，没有现成的 deepin 组合。

我们的路线是：**沿用作者的 kernel/BSP，用户空间换成 deepin 25**。这个组合没有参考，适配工作基本都要自己做。

## 三、启动：从循环重启到进系统

一开始 B 槽反复重启，没有任何日志。最后定位到两个必须同时解决的根因：

1. **12 GB 版的内存保留区是猜的。** 作者的设备树按 8 GB 版本写，我们线性 +4 GB，结果安全内存区的位置全错，部分还落进 GenieZone 和 TEE 的安全内存。正确做法是从 root 读实时设备树（`/sys/firmware/fdt`）再生成。
2. **测试镜像没有 AVB 签名尾。** vbmeta 开启校验时，LK 在加载镜像前直接断言失败（`ASSERT g_boot_info.hdr_loaded`），内核根本没有被执行。关掉 vbmeta 的校验解决。

顺带还推翻了一个旧结论：之前"全原厂 B 槽也循环，所以排除内核"是错的，后来用 expdb 日志和分区内容重新核对才纠正。

**教训：读实时数据，不要猜。**

## 四、逐项点亮

- **显示 / GPU**：Mali-G615 走 Panthor。deepin 自带的 Mesa 24.3 在 X11 下找不到 mediatek 驱动，退回软件渲染；我们在平板上本机编译了 Mesa 26.3.0-rc3，并修了 `loader.c` 的一个 bug——显示设备没有渲染节点时 `fd_display_gpu` 一直是 -1，`GLX_EXT_texture_from_pixmap` 被关掉，KWin 直接崩。修完后 KWin 用 OpenGL 合成。另外 LK 画的橙色警告图层会盖住 simpledrm，用一个开机服务关掉。
- **触摸**：触摸驱动在等面板驱动，而面板驱动被屏蔽了，所以一直延迟加载。去掉设备树里的 `panel` 属性后解决；但面板点亮时会复位触控芯片，所以要在显示驱动之后重载触摸驱动。
- **CMA**：GPU 合成后，浏览器和窗口管理器的共享缓冲区都从 CMA 分配，默认 256 MB 很快用光，画面冻结、只剩背光。4 GB 以下最大的连续区只有 896 MB，所以定为 `cma=768M`。根本的解决办法是给显示启用 IOMMU（还没做）。
- **EAS 调度**：deepin 的 TLP 把调频器设成 ondemand，EAS 一直没启用；加覆盖文件改成 schedutil，并修正 cpu7 的算力（210/978/1024）。
- **外设**：Wi-Fi、蓝牙、声音直接用作者的 BSP 服务（蓝牙 `btmgmt` 在标准输入为 /dev/null 时不退出导致服务超时，改了脚本）；充电 PD 协商 1.3–1.7 A，加了温度保护；关机充电和睡眠用作者的 target，键盘底座的误唤醒用 udev 规则关掉。
- **前摄**：libcamera 出图，经 v4l2loopback 变成普通摄像头设备给 deepin-camera 用。
- **固件坑**：镜像里 `/usr/lib/firmware/lenovo/tb375fc/` 的 18 个文件内容是 "Permission denied" 文字，全是假的；从 vendor 分区解出真文件替换。

![deepin 应用更新](images/desktop-updates.png)

## 五、指纹：从 0 到 1（重点）

### 5.1 原厂栈长什么样

- 传感器：Goodix milan（GF3956），挂 SPI1，复位 GPIO134，中断 GPIO8，MT6368 VFP 3.0 V 供电。
- 内核：MicroTrust TEEI 510（Soter510），通过 **ARM FF-A** 与 TEE 通信；Goodix 指纹驱动。源码在联想开源仓库，我们移植到 7.2。
- 用户态：`teei_daemon`（TEE 守护进程）、TA（可信应用）、指纹 HAL（`libgf_hal`）。都是闭源二进制。

### 5.2 第一个坑：FF-A 1.0

GenieZone（MTK 的 hypervisor）只认 **FF-A 1.0**。上游 7.2 驱动声明 1.2，`PARTITION_INFO_GET` 返回 -24，GZ 日志里是 `error 433: Un-recognized caller VM FFA verion`。把 `FFA_DRIVER_VERSION` 改成 `FFA_VERSION_1_0` 就好了。GZ 日志可以读（`0x33d600000 + 0x41000`），我们写了个 `gzlog.ko` 导出到 debugfs。

### 5.3 把 Android 用户态搬进 chroot

`teei_daemon` 和 HAL 是 Android bionic 程序，我们搭了一个 `/opt/teeiroot`：

- bionic 运行库来自原厂 vendor_boot 的 ramdisk；
- vendor 库（指纹 HAL、TA、teei_daemon）来自 vendor 分区；
- chroot 里只放 TEE 需要的字符设备，**不放任何块设备**；
- TEE 会做机型校验（读带签名的 `isee_model.json`，再通过 VFS 向守护进程要 `ro.hardware`、`ro.product.device`），所以写了一个 LD_PRELOAD 库 `propshim.so`：在内存里模拟属性表、把 liblog 重定向到 stderr、跳过 Goodix 的 binder 服务注册。

### 5.4 Gatekeeper：最后一道门

录入时 TA 报 `GF_ERROR_UNTRUSTED_ENROLL`（1057）：Goodix TA 要校验认证令牌（HAT）的 HMAC，而这个 HMAC 必须由 Gatekeeper 用 TEE 内部的密钥签。于是我们把原厂 Gatekeeper 也跑起来了：

- **Gatekeeper HAL**：`/vendor/bin/hw/android.hardware.gatekeeper-service.beanpod`（AIDL），依赖 `libTEECommon` 和 keymint/secureclock 的 NDK 库。
- **binder**：内核自带 binderfs。mknod 不行（binderfs 靠 inode 私有数据，open 返回 ENXIO），必须 `mount --bind`。
- **servicemanager**：需要 SELinux 支持。libselinux 的 `selinux_status_open` 失败会 `LOG(FATAL)`；我们把相关函数换成 permissive 实现，并让 `selinux_android_service_context_handle` 返回非 NULL。
- **最关键的坑**：libbinder 注册 context manager 时固定用 `BINDER_SET_CONTEXT_MGR_EXT` + `FLAT_BINDER_FLAG_TXN_SECURITY_CTX`。内核对没有 SELinux 的机器在 `security_secid_to_secctx()` 返回 `-EOPNOTSUPP`，于是**所有到 servicemanager 的事务都以 -129 失败**。我们覆盖 `ProcessState::becomeContextManager`，改用老的 `BINDER_SET_CONTEXT_MGR`。
- **VINTF**：servicemanager 会查 manifest，必须把 `/system/etc/vintf` 和 `/vendor/etc/vintf` 拷进 chroot，否则 `addService` 返回 -3。
- 还有 `servicemanager.ready` 属性（libbinder 用 `prop_info` API 等它）——propshim 里也要模拟。

### 5.5 拿到 HAT

写了一个 `gkbridge`（libbinder_ndk C API）：enroll 一个密码 → verify(challenge) → 拿到 keymint 的 `HardwareAuthToken` → 拼成 69 字节的 `hw_auth_token_t`。踩的坑：

- AIDL 事务码 **3=enroll、4=verify**；
- `AIBinder_prepareTransaction` 需要先 associate 一个 descriptor 为接口名的 class；
- 响应布局和想象的不一样（enroll 有额外的 int32+int64 字段，verify 的 token 是嵌套的 keymint parcelable）。

### 5.6 字节序：真相只有一个

拿到 HAT 后 Goodix TA 还是拒绝，但报错从"版本不对/挑战值不对"变成了 `token authenticate failed`——说明版本和 challenge 都对了，只有 HMAC 不对。

反汇编 Goodix TA（它是可反汇编的 ELF）确认：它把 69 字节复制到栈上，把 mac 清零，用 **HMAC-SHA256 对前 37 字节**计算，key 来自另一个 TEE TA（命令 1001）。

我们又在 propshim 里 hook `TEEC_InvokeCommand`，把 Gatekeeper 的共享内存 dump 出来，终于看到原始 token：

- `challenge`、`user_id`、`authenticator_id` 是小端；
- **`authenticator_type` 和 `timestamp` 是大端**（`00 00 00 01` / `00 00 00 00 00 00 a8 53`）。

我们之前按小端拼，37 字节前缀和 TA 签名时不一致，HMAC 当然对不上。改成大端后，TA 立刻放行——这一刻是整个项目最爽的瞬间。

### 5.7 录入、识别、持久化

- **录入**：`fpbridge enroll`，同一根手指按约 20 次（每次换区域，重复区域会被 TA 以 1045 拒收），`remaining=0` 后保存成功（`template_num=26`）。
- **识别**：`fpbridge auth` 返回 `MATCH`，退出码 0。
- **持久化**：重启后模板还在（RPMB 安全存储），不需要重录。
- 注意：RPMB 与安卓共用，这一步经过用户明确同意；之前把 RPMB 隔离时，Gatekeeper TA 一打开就会让 `teei_daemon` 崩掉。

### 5.8 接进系统

- **开机自启**：`tb375fc-fp-setup.service`（加载模块、建 RPMB 节点、刷新 chroot 设备节点）+ `tb375fc-teei.service`（跑 `teei_daemon`，`Restart=no`）。
- **PAM**：写了一个 `pam_tb375fc_fp.so`，调用 `/usr/local/bin/tb375fc-fp-auth`（chroot 里跑 `fpbridge auth`），成功返回 `PAM_SUCCESS`，否则 `PAM_IGNORE` 回落密码。已加进 `dde-lock`、`lightdm`、`sudo`。
- **锁屏实测**：密码框为空按回车 → 提示 `Place your finger…` → 按手指 → 解锁成功。已经输入密码时，模块检测到 `PAM_AUTHTOK` 非空会跳过指纹，不阻塞密码。
- `teei_daemon` 一开机只能启动一次，崩了要重启平板，所以 unit 设了 `Restart=no`。

## 六、现状

| 功能 | 状态 |
|---|---|
| 系统启动、双系统切换 | ✅ |
| 显示 / GPU / 触摸 | ✅ |
| Wi-Fi / 蓝牙 / 声音 | ✅ |
| 充电 / 关机充电 / 睡眠 | ✅ |
| 手写笔 | ✅（控制中心设 120 Hz） |
| 视频硬解 | ✅ 仅 VP9 |
| 前摄像头 | ✅ |
| EAS 调度 | ✅ |
| 指纹 | ✅ 录入 / 识别 / 锁屏解锁 |
| 自动旋转、光线传感器 | ❌（挂在 SCP 后面，工程量大） |
| 后摄像头 | ❌ |
| H.264 / HEVC / AV1 硬解 | ❌ |
| 显示 IOMMU | ❌（CMA 问题的根本解） |

![系统监视器](images/system-monitor.png)

## 七、工具链与 AI 协作

这个项目前后用了三代 AI 工具，如实记录：

- **Qoder + Qwen4.0 max**：起步阶段，梳理资料、写第一版脚本、查文档。
- **Claude Code + Opus 5.5**：啃内核、驱动、逆向的主力，启动根因和指纹前半程基本在这个阶段完成。
- **DeepSeek Harness + DeepSeek V4.1 Flash**：后期接管，跑设备、改代码、做 Gatekeeper 接入和 HAT 字节序这种长链路调试；锁屏 PAM 集成也是在这个阶段完成的。

分工是：人定方向、做危险操作（刷机、分区、RPMB）的决策；AI 负责读日志、写代码、反汇编、查文档、跑命令。AI 也会犯错——比如早期"排除内核"的错误结论——所以关键结论都要真机验证。

## 八、几条经验

1. **读实时数据，不要猜。** 12 GB 的内存布局是猜的，导致全部失败；读实时设备树后迎刃而解。
2. **假的成功比失败更难发现。** 固件文件存在、系统日志看起来正常，但内容是报错文字。检查内容比检查存在更可靠。
3. **二进制逆向能走很远。** TA 的错误信息、反汇编、TEEC hook，能一路查到字节序。
4. **安全边界要守住。** RPMB 与安卓共用，必须当作"先问用户"的边界，而不是技术细节。
5. **一次开机只能启动一次的守护进程，要有相应设计。** 崩了别自动拉起，直接重启。
6. **复杂栈要分层验证。** 内核 → TEE → TA → HAL → 上层，每层都有独立的证据。

## 九、还没做的

- 自动旋转和光线传感器（SCP nanohub，工程量大）
- 后摄像头
- H.264 / HEVC / AV1 硬解
- 显示 IOMMU（CMA 的根本解决办法）
- 登录界面的指纹实测、免回车触发、指纹图标状态

## 十、开源

这个项目的**自研部分**都开源了（MIT，内核/设备树补丁 GPL-2.0）：

- 文档：项目故事、技术笔记、从零复现、AI 工作流
- 代码：`propshim`、`gkbridge`、`fpbridge`、PAM 模块、开机服务脚本
- 补丁：DTS、FF-A 驱动、TEEI 驱动、Goodix 驱动
- Agent：角色分工、协作规范、7 个可复用的提示词模板

仓库地址：`https://github.com/Hewuliu/tb375fc-deepin25-port`（Gitee 同步待补）

原厂闭源二进制（指纹 HAL、`teei_daemon`、TA、vendor 库）因为版权原因不在仓库里，`NOTICE.md` 说明了怎么从你自己的设备上提取。

## 十一、致谢

- buntos-TB375FC 的作者 blackmallangcow：没有这个项目，这台平板不可能跑 Linux。
- deepin 社区：25 的桌面和生态体验很好。
- 原厂实现（MicroTrust TEE、Goodix HAL、联发科 Gatekeeper）：只在本人设备上运行，仅作个人研究。
- 三代 AI 工具：确实把"一个人做一个移植项目"变成了可能。

如果你也在折腾 TB375FC 或类似的 MTK 平板，欢迎交流。指纹部分的思路（尤其是 Gatekeeper 的 binder/SELinux/VINTF 坑和 HAT 字节序）应该对其他 MTK + MicroTrust 设备也有参考价值。
