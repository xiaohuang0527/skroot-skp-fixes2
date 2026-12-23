# Build for this device (Xiaomi 25091RP04C / piano, Android 17, kernel 6.6.118-android15-8)

Built 2026-12-23 with:
- SDK: /root/projects/omk_cmk_skp/sdk (SKRoot kernel_module_kit static, md5 04dc2806...)
- clang++-18 (Ubuntu) + NDK r26d sysroot, --target=aarch64-linux-android24
- flags: -std=c++20 -fPIC -shared -fvisibility=hidden -fno-rtti -fno-exceptions
         -ffunction-sections -fdata-sections -Wl,-O2 -Wl,--gc-sections -Wl,-z,max-page-size=16384 -s
- links: libkernel_module_kit_static.a + libc++_static.a + libc++abi.a

Source adjustment:
- SDK 4.7.5 has no kernel_module::run_kernel_shellcode (used by LSPosed module.cpp
  fallback call_kernel_status_update_policyload). Reimplemented with
  arm64_module_asm_func_start/end + Aarch64KernelSymCallHelper::callNameAuto +
  execute_kernel_asm_func (only used when policyload hook install fails).
- NyaZygisk source unchanged (1 harmless warning).

Device checks:
- BTF: selinux_state.policy@72, selinux_policy.latest_granting@624,
  selinux_avc.avc_cache@8, avc_cache.latest_notif@6152 (all present)
- kallsyms: selinux_state, selinux_avc, selinux_status_update_policyload present
- getconf PAGE_SIZE = 4096 (still used 16K max-page-size to match original)

Installed via SKRoot SDK install_module at 2026-12-23 19:27:
- /data/JPk4HheOcNLqgz5TJ/modules/LSPosedSKP20261220aZ9xK7mP3vR8tW
- /data/JPk4HheOcNLqgz5TJ/modules/NyaZygiskSKP20261222aZ9xK7mP3vR8
(system reboot required for SKRoot boot-time module main to run)

## Rebuild 2 (2026-12-23 20:28) — 卡二屏修复版
见 work/FIX-boot-hang-20261223.md。改了两处源码并重打包（同名 device zip，sha256 更新）：
- NyaZygisk: nyaz_skp.cpp（内嵌脚本加日志/策略串行锁/提前 apply sepolicy）+ sepolicy.rule
  （补 <init|shell> -> zygote / system_server process ptrace，及 init -> artd/installd）
- LSPosed: module.cpp（lspd_early.sh 的 ommega-policy 调用加同一把 mkdir 锁 + lspd_early.log）
- sha256:
  LSPosed-SKP-v2.2.3-7983-skp.31-device.zip   dbe4330259d9148ef8a3e39bb5a14c657b3a40cfc5cdcec8f5db77653d96f2ee
  NyaZygiskSKP-v2.7.2-508-conv34-device.zip  1b2a6018760c13bf3166409160e76443b47d99d9fc0b514be254dc46b8c28dc1
- 已就地覆盖 /data/JPk4HheOcNLqgz5TJ/modules/<ID32>/ 下的模块 so 与 NyaZygisk 的 sepolicy.rule
  （备份在 /sdcard/Download/skp_device/backup-before-fix/），下次 SKRoot 开机生效。

## Rebuild 3 (2026-12-23 21:10) — Invalid userId 崩溃修复版（uidguard）
见 work/FIX-invalid-uid-crash-20261223.md。只改了 NyaZygisk SKP：
- 新增 work/uidguard/skp_uidguard.c (aarch64-linux-android24 PIE, 9,176B) → 模块 bin/skp_uidguard
- nyaz_skp.cpp 内嵌脚本：启动时 nohup 起 skp_uidguard（pidof 已在跑则跳过 + 日志 uidguard started）
- 重编译 libNyaZygiskSKP.so 1,199,968B sha256 22769f7a0bd743efc36023b08571cfe0b2e98b0545f8cd170385a098c2f51252
- 新 zip sha256: NyaZygiskSKP-v2.7.2-508-conv34-device.zip e5420c4e877e187801a48cdf4725c67b00fafa024037ea4b4a376681a7686bcb (1,086,578B)
  LSPosed zip 同前 dbe4330259d9148ef8a3e39bb5a14c657b3a40cfc5cdcec8f5db77653d96f2ee
- 设备模块目录已就地更新（主二进制 + bin/skp_uidguard），旧件备份 /sdcard/Download/skp_device/backup-before-uidguard/
- 现场未重启：手动起了 /data/local/tmp/skp_uidguard (pid 30205) + `dumpsys batterystats --reset`
  → dumpsys 里假 uid 行 132 → 0，之后新假 uid 在 ≤100ms 内被删（/data/local/tmp/skp_uidguard.log）
