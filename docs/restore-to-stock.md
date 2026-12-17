# 刷回原厂与回锁：收尾记录

项目做完后，平板要回到纯安卓并重新锁定 bootloader。这一步看起来只是“刷个原厂包”，实际走了两轮：第一轮刷回 16.0 并回锁，结果 OTA 装不上；第二轮用最初的原装备份整机还原，才真正收尾。这篇记录完整过程、踩到的坑和心得，给以后想把设备还原的人参考。

> ⚠️ 回锁和整机刷写都会清空数据。回锁前，**每个会被校验的分区都必须是原厂签名镜像**，否则锁定后可能开不了机。

## 一、起点

| 项 | 状态 |
|---|---|
| 系统 | A 槽 ZUI 16.0.20.091（Android 14，init_boot 是 Magisk 修补版）；B 槽 deepin 25 |
| GPT | 改过：`userdata` 缩到 64 GiB，新增第 83 项 `buntos` |
| vbmeta_b | 关闭了 verity/verification |
| preloader | **出厂后升级到的 ZUXOS 1.5（Android 16）版本**。当初为解锁降级到 16.0 时没有刷 preloader |
| 备份 | 动手前用 SP Flash Tool 读回的 83 个分区全备份（不含 userdata），每个都有 sha256 |

## 二、第一轮：刷回 16.0 并回锁

### 1. 写回原始 GPT

改 GPT 前备份过原表的首尾两段（`lba0-7` 主 GPT、磁盘末尾 8 个块的备份 GPT）。先在电脑上校验备份本身：

- 主、备 GPT 头的 CRC 正确；
- 分区项数组 CRC 正确，主备一致；
- 82 项，`userdata` 是原始大小。

然后在 deepin（root）里写回，写完以直接 I/O 回读核对哈希：

```sh
dd if=pgpt.bin of=/dev/sdc bs=4096 seek=0 count=8 conv=fsync,notrunc
dd if=sgpt.bin of=/dev/sdc bs=4096 seek=62480376 count=8 conv=fsync,notrunc
dd if=/dev/sdc bs=4096 count=8 iflag=direct | sha256sum
```

写回后 deepin 的根分区就不存在了，重启只会落进 initramfs 应急 shell（30 秒自动重启、循环）。`systemctl reboot --reboot-argument=bootloader` 在这台机器上**不生效**，最后是让 shell 关机，再手动进 fastboot。

### 2. fastboot 刷 16.0 到 A/B 两槽

把整包里除 preloader 以外的镜像同时刷到 `_a` 和 `_b`（26 种 × 2），再刷 `lenovocust`、`lenovoraw`，然后：

```sh
fastboot erase metadata
fastboot erase userdata
fastboot set_active a
```

坑：

- **原厂 LK 的 fastboot 只有约 0.3 MB/s**（16 MiB 要 51 秒），与线、接口无关。7 GB 的 `super` 用 fastboot 要 6 小时以上。因为 super 本来就是这个整包刷进去的、之后没被写过，所以中断了 super，改为后面开机验证。
- 新版 fastboot 客户端每次 flash 前都会试读 `super`，在 LK 上报 `FAILED (... unknown command)`。这是**无害警告**，判断成败要看 `Writing ... OKAY`，不能简单搜 `FAILED`。
- PowerShell 5.1 会把 fastboot 写到 stderr 的正常输出当错误，脚本里不要用 `$ErrorActionPreference='Stop'` 加 `2>&1`。

### 3. 先不锁，试开机

回锁前先在解锁状态下开一次机：vbmeta 已是原厂，dm-verity 是 enforcing，super 只要有坏块就开不了机。开机后把 `/system`、`/system_ext`、`/product`、`/vendor` 里的 5338 个文件全读一遍，0 个 I/O 错误，再去回锁。

### 4. 回锁

```sh
fastboot flashing lock
```

屏幕会显示：

```
Lock bootloader?
Yes (Volume UP or Volume Down): Lock bootloader.
No  (Auto exit after 5 seconds): Do not lock bootloader.
```

**5 秒内不按音量键就自动取消**，命令照样返回 `OKAY`，但 `getvar unlocked` 仍是 `yes`。第一次就是这样白跑的。`oem lock-go` 在这台机器上不存在（解锁用的是 `oem unlock-go`，回锁不对称）。

回锁后：`flash.locked=1`、`verifiedbootstate=green`。

### 5. 问题：OTA 装不上

系统推送的是增量包，安装失败。`logcat` 里 `update_engine` 写得很清楚：

```
Unrecoverable source hash mismatch found on partition preloader_raw
Expected:   C13EED5F…   Calculated: F1CAFB38…
```

核对后，“期望值”是 16.0 整包里 preloader 的前 4 KiB，“实际值”和 ZUXOS 时期备份的 preloader 一致。**增量 OTA 会逐个校验源分区，包括 preloader**；第一轮刻意没碰 preloader，于是系统能用，但收不到更新。

可选的路：

- 把 preloader 降级到 16.0：改动小，但新 preloader 可能已经在 eFuse 里提高了防回滚版本，旧 preloader 被拒就完全不开机。
- **用最初的原装备份整机还原到 ZUXOS 1.5**：刷的就是它原来跑的版本，不存在降级问题，preloader 也天然配套。选了这个。

## 三、第二轮：用原装备份整机还原

### 1. 先确认备份可用

- 83 个分区文件逐个对照清单 sha256，全部一致；
- 备份时期的 GPT 分区项与现在（已写回原表）完全相同；
- vbmeta、boot、vendor_boot、init_boot 的 AVB 回滚索引两版都是 0。

### 2. SP Flash Tool 命令行

做一个专用目录：复制整包的 `flash.xml`、DA、auth，改写 scatter，让要写的分区指向备份文件（用硬链接，不额外占空间），其余分区一律 `is_download=false`。然后：

```bat
SPFlashToolV6.exe -c download -f restore\flash.xml -b
```

写入清单最终是 55 项：A/B 两槽的 vbmeta×3、spmfw、audio_dsp、pi_img、dpm、scp、ccu、vcp、sspm、mcupm、gpueb、apusys、mvpu_algo、gz、lk、boot、vendor_boot、init_boot、dtbo、tee、connsys×3、logo，加上 `lenovocust`、`lenovoraw`、`super`。

**不写**：preloader（已经是 ZUXOS 版）、GPT、seccfg、lenovolock、nvdata/nvcfg/nvram、persist、proinfo、efuse、otp、protect1/2、md_sec 等。

### 3. 踩到的坑

| 现象 | 原因与处理 |
|---|---|
| `create_directories: 拒绝访问`（日志目录） | 默认日志在 `C:\ProgramData`，没有权限。把 `tool\option.ini` 的 `LogPath` 改成工具目录下的 `logs` |
| `GPT layout change. FW upgrade or Format all first.` | 把 `userdata` 的 `operation_type` 从 `NEEDRESIZE` 改成了别的，scatter 里它就成了固定 3 GiB，和设备对不上。**userdata 必须保持 `NEEDRESIZE`**。这个检查在写入前做，设备没有被改动 |
| `Security deny [metadata] Signature(Entity) invalid` | 设备已锁定时，DA 只接受原厂签名镜像。用全零文件清 metadata/userdata 被拒。改为开机后在系统里恢复出厂 |
| `Security deny [pvmfw_a] ...` | 原装备份里 pvmfw 全是 0（这台机器没用这个分区），同样被拒。跳过 |
| `Create COM File failed` | 一次失败后平板卡在 DA 连接里，或者正在循环重启，preloader 的 COM 口只存在一两秒，工具刚找到就消失。要反复重试，或断电后按住音量上插线进 BROM（`0E8D:0003`，端口会一直停着） |
| `data_mux receive timeout` | USB 传输中断（线松或被碰）。已经写过的分区重写一遍没有问题 |

中途刷了一半时，A 槽是两个版本混在一起，平板会一直重启、长按电源也关不掉。**这是预期内的**，BROM 和 preloader 刷机模式不依赖系统，刷完就好。最后是用一个循环脚本反复启动 SP Flash Tool，在某次重启时抓住了 preloader 口；之后 super 以约 40 MB/s 写入，9 GiB 约 4 分钟。

### 4. 结果

开机后在系统里恢复出厂，再用 adb 检查：

| 项 | 结果 |
|---|---|
| 系统 | ZUXOS 1.5.10.123（Android 16），安全补丁 2026-08-05 |
| 锁定 | `flash.locked=1`、`vbmeta.device_state=locked`、`verifiedbootstate=green`、verity enforcing |
| 存储 | /data 227 GiB，文件级加密 |
| 硬件 | Wi-Fi、蓝牙、21 个传感器、指纹 HAL、前后摄像头、电池都正常 |
| 稳定性 | 0 次应用崩溃、0 次 ANR |

## 四、心得

1. **最初那份完整备份才是真正的退路。** 第一轮卡在 preloader 上之后，能干净收尾全靠动手前那份 83 个分区、逐个校验过 sha256 的原装备份。没有它，就只能去冒 preloader 降级的风险。
2. **“能开机”不等于“还原好了”。** 第一轮结束时锁定、green、开机正常，看起来已经完美，但 OTA 一跑就暴露了 preloader 不配套。验收清单里要有“能正常收系统更新”。
3. **降级时跳过的分区，回去时都要算账。** 当初为解锁降级没刷 preloader，那时是最稳妥的做法，代价被推迟到了还原这一步。做任何“只刷一部分”的操作，都要记下哪些分区和其他分区版本不一致。
4. **先量速度，再决定工具。** fastboot 0.3 MB/s 和 BROM 40 MB/s 差了一百多倍。刷大分区之前先看历史数据或用小分区测一下，能省下几十分钟的空等。
5. **回锁前先不锁试开机。** 在解锁状态下用原厂 vbmeta 开一次机，dm-verity 就已经帮你校验了系统分区；确认没问题再锁，比锁完开不了机安全得多。
6. **读屏幕上的每个字。** 回锁的 5 秒超时只写在确认画面上，命令行看不出来。设备端需要人确认的操作，要提前告诉操作的人看哪里、按哪个键、有多少时间。
7. **锁定状态下刷机工具会做签名检查。** 想清数据、写非原厂内容，要么在锁定前做，要么在系统里做（恢复出厂）。
8. **AI 能干活，但关键判断仍要人来拍板。** 这次所有写设备的操作都是先说明风险、等确认再执行；AI 自己也犯过错（OTA 风险提示不够醒目、没先量 fastboot 速度、脚本判错规则过粗）。把这些写下来，比假装一路顺利更有用。

## 五、给后来者的最短路径

如果你也要把 TB375FC 从这个项目还原回原厂，而且手里有动手前的完整备份：

1. 先在电脑上校验备份（sha256、GPT CRC）。
2. 写回原始 GPT。
3. **直接用 SP Flash Tool + 原装备份整机还原**（跳过 preloader 和校准类分区，userdata 保持 `NEEDRESIZE`），不必先刷 16.0 再折腾一轮。
4. 解锁状态下先开机验证，再 `fastboot flashing lock`，5 秒内按音量键。
   - 如果先回锁再刷（像这次一样），记得锁定后 DA 不让写无签名数据，清数据改在系统里恢复出厂。
5. 恢复出厂，检查 `verifiedbootstate=green`，并实际跑一次系统更新。
