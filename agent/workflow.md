# 案例：让 Goodix TA 接受 HAT（完整拆解）

这是整个项目最长的一条链：从"录入报 1057"到"锁屏指纹解锁"。把它拆开看，能复用到大多数"闭源 TEE + HAL"的移植任务。

## 起点

现象：指纹 HAL 能 open、能枚举，但 `enroll` 立刻返回 `GF_ERROR_UNTRUSTED_ENROLL`（1057）。

```
[gf_ta][gf_ta_enroll] token authenticate failed
[gf_ta][gf_ta_enroll] exit. err=GF_ERROR_UNTRUSTED_ENROLL, errno=1057
```

**证据**：内核 `dmesg` 里的 `[TZ_LOG] fp_ta` 日志、HAL 的错误码。没有这些，就只能瞎猜。

## 阶段 1：先搞清楚 TA 到底要什么

做法：`strings` + `objdump -d` 指纹 TA（它是可反汇编的 ELF），找错误信息附近的代码。

发现：
- TA 的检查顺序是 `invalid hat version code` → `invalid challenge` → `token authenticate failed`；
- 我们只触发第三条 → 版本和 challenge 都对了，**只有 HMAC 不对**；
- TA 复制 69 字节到栈、清零 mac、用 HMAC-SHA256 对**前 37 字节**算、key 来自另一个 TEE TA（`TEE_InvokeTACommand cmd=1001`）。

**结论**：需要一个由 Gatekeeper 用 TEE 内部密钥签发的 HAT。

## 阶段 2：把原厂 Gatekeeper 跑起来

目标：`/vendor/bin/hw/android.hardware.gatekeeper-service.beanpod` 能启动、能注册到 servicemanager。

依次踩坑：

1. **binderfs**：mknod 出来的 `/dev/binder` open 返回 ENXIO——binderfs 靠 inode 私有数据，必须 `mount --bind`。
2. **SELinux**：servicemanager 的 `Access` 构造里 `selinux_status_open()` 失败直接 `LOG(FATAL)`；propshim 里把 libselinux 相关函数换成 permissive，并让 `selinux_android_service_context_handle()` 返回非 NULL（否则 `CHECK(gSehandle != nullptr)`）。
3. **context manager**：libbinder 固定用 `BINDER_SET_CONTEXT_MGR_EXT + FLAT_BINDER_FLAG_TXN_SECURITY_CTX`；无 SELinux 内核在 `security_secid_to_secctx()` 返回 `-EOPNOTSUPP`，于是**所有事务 -129**（`binder.c` 第 3376 行）。覆盖 `ProcessState::becomeContextManager`，改用老的 `BINDER_SET_CONTEXT_MGR`。
4. **VINTF**：servicemanager 查 manifest，没把 `/system/etc/vintf`、`/vendor/etc/vintf` 拷进 chroot 时 `addService` 返回 -3。
5. **日志**：servicemanager 用 `KernelLogger` 写 `/dev/kmsg`，chroot 没有 → 日志全丢；propshim 覆盖 `KernelLogger` 转到 stderr。
6. **属性等待**：libbinder 的 `defaultServiceManager()` 等 `servicemanager.ready`，用的是 `prop_info` API（不是 `__system_property_get`）→ propshim 覆盖 `__system_property_find/read_callback/serial/wait`。

**验证证据**：`AServiceManager_getService("manager")` 返回非空；servicemanager 日志出现 `Found android.hardware.gatekeeper.IGatekeeper/default in device VINTF manifest.`；gksvc 单元 active。

## 阶段 3：写客户端 gkbridge

做法：libbinder_ndk C API，先用 `AServiceManager_getService` 拿服务，再 `AIBinder_Class_define` + `AIBinder_associateClass` 给 descriptor，最后 `AIBinder_prepareTransaction` + `AIBinder_transact`。

踩坑：
- 不 associate class 时 `prepareTransaction` 返回 -38（没有 interface token）；
- AIDL 事务码：**3=enroll、4=verify**；
- 响应布局和直觉不同：enroll 是 `presence(1) size status pad32 pad64 byte[]`，verify 的 token 是嵌套的 keymint `HardwareAuthToken`（含 `Timestamp` 子 parcelable）。

**验证证据**：`enroll` 返回 status=0、handle 58 字节；`verify` 返回 status=0、69 字节 HAT。

## 阶段 4：HAT 有了，TA 还是拒绝

现象变成只有 `token authenticate failed`。说明 HAT 的 37 字节前缀和 TA 签名时不一致。

做法：在 propshim 里 hook `TEEC_InvokeCommand`，dump Gatekeeper 的共享内存（`value` 参数里是 `TEEC_SharedMemory*`，从中读出 buffer/size）。

**证据**：原始 token 里 `challenge/user_id/authenticator_id` 是小端，但 **`authenticator_type` 和 `timestamp` 是大端**：

```
... 88 77 66 55 44 33 22 11   (challenge, LE)
    99 fa 9f aa 3c 85 fc fe   (user_id, LE)
    df fd b5 23 bc 63 39 e7   (authenticator_id, LE)
    00 00 00 01               (authenticator_type, BE!)
    00 00 00 00 00 00 a8 53   (timestamp, BE!)
```

改 fpbridge/gkbridge 的 HAT 拼装：type/timestamp 按大端写。TA 立刻接受。

**教训**：协议字段的字节序不能假设"统一小端"；用真实数据比对是唯一可靠的办法。

## 阶段 5：录入、识别、持久化

- 录入需要同一根手指按约 20 次，每次换区域；重复区域会被 TA 以 `GF_ERROR_DUPLICATE_AREA`（1045）拒收；
- `remaining=0` 后模板保存（`init_finger_number:1`、`template_num:26`）；
- 重启后模板仍在（RPMB 安全存储），不需要重录；
- `fpbridge auth` 返回 `AUTH_MATCH`，退出码 0。

## 阶段 6：接进系统

- `tb375fc-fp-setup.service` + `tb375fc-teei.service` 开机自启（`Restart=no`，因为 `teei_daemon` 一开机只能启动一次）；
- `pam_tb375fc_fp.so` + `tb375fc-fp-auth`，写进 `dde-lock`/`lightdm`/`sudo`；
- 锁屏：密码框为空按回车 → 提示按指纹 → 通过 → 解锁；已输入密码时跳过指纹。

## 复盘：有效的做法

1. **先读错误信息**：TA 的三段式报错直接告诉我们卡在 HMAC，而不是版本/挑战值。
2. **反汇编 + 字符串**：闭源 TA 也能看出校验逻辑（37 字节、HMAC-SHA256、key 来源）。
3. **trace 真实数据**：TEEC hook 拿到的原始 token 是决定性证据。
4. **小步验证**：每加一层（binder → servicemanager → gatekeeper → gkbridge → HAT）都先用最小测试确认。
5. **写回文档**：每个坑都记进交接文档，下一个会话不用重踩。

## 复盘：绕过的弯路

- 早期以为 HAT 布局是"统一小端"，浪费了一轮；
- 在 servicemanager 的 SELinux 上花了较多时间，其实关键是 `selinux_android_service_context_handle` 和 context manager 两个点；
- 没有第一时间 dump 原始 token，而是先猜字段顺序。
