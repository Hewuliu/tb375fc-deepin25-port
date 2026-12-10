# 补丁说明

| 文件 | 内容 | 基线 |
|---|---|---|
| `mt6897-lenovo-tb375fc-test-12g.dts` | 我们最终使用的完整设备树 | buntos-TB375FC |
| `dts-tb375fc.patch` | 相对 `*.dts.guess.bak` 的 DTS 改动（12GB 内存、指纹、SPI1、utos、EAS、触摸） | 同上 |
| `ffa-probe.patch` | 上游 arm_ffa 驱动：声明 FF-A 1.0 + 调试输出 | 上游 7.2 `drivers/firmware/arm_ffa/driver.c` |
| `isee-port.patch` | MicroTrust TEEI 510 移植到 7.2（`isee-ffa.ko`） | Lenovo mt8792 TEEI 源码 |
| `gf-port.patch` | Goodix 指纹驱动移植到 7.2（`gf_tee.ko`） | Lenovo mt8792 Goodix 源码 |

## 应用

```bash
# 内核/设备树：在 buntos 仓库里
git apply patches/ffa-probe.patch          # 或手工合入对应文件
git apply patches/isee-port.patch
git apply patches/gf-port.patch

# DTS：patch 的基线是 .guess.bak，若基线不同，直接用完整 dts 对比合并
diff -u /path/to/your/base.dts patches/mt6897-lenovo-tb375fc-test-12g.dts
```

## 许可

内核/设备树补丁基于 Linux 与 buntos-TB375FC，遵循 GPL-2.0；随上游一起分发时请保留原作者声明。
