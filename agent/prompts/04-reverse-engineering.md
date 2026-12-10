# 04 · 闭源二进制逆向

```
目标：搞清楚 {{闭源组件，例如 Goodix TA / Gatekeeper service / HAL}} 的 {{接口/协议/校验逻辑}}。

方法（从便宜到贵）：
1. strings：错误信息、路径、格式串、版本串。
2. 符号表：nm -D / readelf -s；注意 ABI 版本后缀。
3. 反汇编：objdump -d（aarch64-linux-gnu-objdump）；先找错误信息引用，再往回看比较/校验。
4. 动态：strace/ltrace、LD_PRELOAD hook（例如 TEEC_InvokeCommand）、/proc/<pid>/syscall。
5. 用真实数据验证：dump 共享内存/回调，逐字节比对，不要只靠读代码猜。

规则：
- 每个结论标注证据（地址、指令、日志行）。
- 区分"代码看起来是"和"运行验证过"。
- 涉及安全边界（TEE、RPMB、签名）时，先说明风险，不要尝试绕过。
- 只做互操作性逆向，不复制、不分发闭源代码。

输出：接口/结构体/字节序/错误码表 + 关键证据 + 一个最小验证程序。
```
