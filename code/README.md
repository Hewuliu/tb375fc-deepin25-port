# 代码说明

所有代码都是**我们自己写的**（MIT），依赖原厂闭源二进制运行（见根目录 `NOTICE.md`）。

## bionic 程序（在 chroot 里跑）

| 文件 | 作用 | 构建 |
|---|---|---|
| `propshim.c` | LD_PRELOAD 库：属性表、liblog、SELinux 模拟、prop_info、KernelLogger、context manager、TEEC trace | 见下 |
| `gkbridge.c` | Gatekeeper 客户端：enroll 密码 / verify(challenge) → HAT | `build_gkb.sh` |
| `fpbridge.c` | 指纹 HAL 桥：info / auth / enroll（enroll 时从 Gatekeeper 取 HAT） | `build_fpb.sh` |
| `crt.S` | 手写入口，调用 bionic `__libc_init` | 被上面两个链接 |

构建需要 bionic 的库目录（从原厂 `vendor_boot` ramdisk 提取的 `system/lib64`）。构建脚本支持环境变量：

```bash
SRC=/path/to/code      # 源码目录（默认脚本所在目录）
BIONIC=/tmp/vrd/system/lib64   # bionic lib64
OUT=/tmp/fpbridge      # 输出文件
```

```bash
# propshim（shared，不链接 libc）
aarch64-linux-gnu-gcc -O2 -fPIC -shared -nostdlib -fno-stack-protector \
  -o libpropshim.so propshim.c

# gkbridge / fpbridge
bash build_gkb.sh
bash build_fpb.sh
```

## 主机侧（deepin）

| 文件 | 作用 |
|---|---|
| `pam_tb375fc_fp.c` | PAM 模块：调 `tb375fc-fp-auth`，成功 `PAM_SUCCESS`，否则 `PAM_IGNORE`；已输入密码时跳过 |
| `tb375fc-fp-auth` | 认证 helper：flock + 检查 `teei_daemon` + 跑 `fpbridge auth` |
| `tb375fc-fp-setup.sh` | 开机准备：加载模块、建 RPMB 节点、刷新 chroot 设备节点 |
| `tb375fc-teei-run.sh` | 启动 `teei_daemon`（参数从 `microtrust.rc` 提取） |
| `systemd/*.service` | 上面两个脚本的服务单元 |
| `pam/*.snippet` | `dde-lock` / `lightdm` / `sudo` 的 PAM 片段 |

```bash
gcc -O2 -fPIC -shared -o pam_tb375fc_fp.so pam_tb375fc_fp.c -lpam
# 安装到 /usr/lib/<arch>/security/ 或 /lib/security/，按发行版
```

## 调试/辅助脚本（来自实际调试过程）

| 文件 | 作用 |
|---|---|
| `teei-up.sh` / `teei-up-rpmb.sh` | 手动起 TEE（RPMB 隔离 / 允许 RPMB 两版） |
| `gksetup.sh` / `gksetup-rpmb.sh` | 一键起 binder + servicemanager + gatekeeper service |
| `fprun.sh` / `fpload.sh` | 跑 fpbridge / 传文件 |
| `gzrun.sh` / `ffabuild3.sh` / `ffaprobe.sh` | GenieZone 日志 / FF-A 探针 |
| `needed_walk.py` | 检查 ELF 依赖闭包 |
| `code/gzlog/` | gzlog.ko 源码 |

## 注意

- `propshim.c` 里的 SELinux/binder 补丁是**为了在没有 SELinux 的内核上跑 Android servicemanager**，不是通用方案；不同 Android 版本可能需要调整。
- `gkbridge.c` 的 AIDL 事务码/响应布局来自本机实测（Android 14 / 该 vendor 镜像），换固件要重新核对。
- `fpbridge.c` 的设备结构体偏移是逆向得到的（见 `docs/technical-notes.md` 8.6）。
