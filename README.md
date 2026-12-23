# SKP SDK — SKRoot Pro 模块修复记录与产物

2026-12-23 对 **LSPosed SKP** 和 **NyaZygisk SKP** 两个 SKRoot Pro 模块的排查、修复与产物
（真机：Xiaomi Pad 8 Pro `25091RP04C` / piano，Android 17 / API 37，
kernel 6.6.118-android15-8，SKRoot Pro 环境）。

## 修复内容

| 问题 | 根因 | 修复 |
|---|---|---|
| 卡二屏（`hyos_spawner` 起不来，开机卡死） | NyaZygisk monitor 用 PTRACE_SEIZE 附着 init 的子进程后，`hyos_spawner` 从 `u:r:init` 到 `u:r:zygote` 的域跃迁触发 SELinux `LSM_UNSAFE_PTRACE` 检查，sepolicy.rule 缺 `process:ptrace` 规则 | `sepolicy.rule` 补 6 条 ptrace 规则；脚本把 `ommega-policy --live --apply` 提到 zygiskd 之前并多次 apply；`ommega-policy` 加 mkdir 锁（两个模块并发 apply 会互相覆盖） |
| system_server 反复崩（`IllegalArgumentException: Invalid userId N`，软重启） | SKRoot 的 `su` 切 cred 瞬间，sched_switch 上的 BPF time_in_state 程序用 `bpf_get_current_uid_gid()` 读到垃圾 uid 并写进 `/sys/fs/bpf/cputimeinstate/` 三张 map；BatteryStats 建出假 uid 条目 → `AppBatteryTracker.checkBatteryUsageStats()` → `getPackagesForUid()` → userId 越界 | NyaZygisk SKP 新内置 `skp_uidguard` 守护进程：每 100ms 扫 3 张 pinned map，删掉 `uid >= 1000000` 的 key（实测 132 条假 uid → 0，重启后不再崩） |

详细取证：见 `docs/`。

## 产物

- `dist/LSPosed-SKP-v2.2.3-7983-skp.31-device.zip`
  - sha256 `dbe4330259d9148ef8a3e39bb5a14c657b3a40cfc5cdcec8f5db77653d96f2ee`
- `dist/NyaZygiskSKP-v2.7.2-508-conv34-device.zip`（含 uidguard，最新）
  - sha256 `4f2e6636f623a16561616aca4baa87e3e6faf5285824de8a6d8c1d524436678d`
  - 内含：`bin/skp_uidguard`；`libNyaZygiskSKP.so` = 1,201,648 B
    sha256 `c808335737353b1115c5fb514e522b067ae4284192f6d542d6797bb8daf15a74`
- `SHA256SUMS`

## 目录

```
docs/   FIX-boot-hang / FIX-invalid-uid-crash / NOTE-faker-compat / BUILD-DEVICE
src/nya/     NyaZygisk SKP 源（nyaz_skp.cpp 内嵌开机脚本, sepolicy.rule, aaalspfix）
src/lsp/     LSPosed SKP 源（module.cpp）
src/uidguard/  skp_uidguard.c（BPF map 假 uid 清理守护）
tools/analyze_events.py  假 uid 时间点 vs logcat 对照脚本
dist/   成品 zip
```

## 构建

参见 `docs/BUILD-DEVICE.md`（NDK r26d clang-18，`--target=aarch64-linux-android24`，
链接 SKRoot SDK `libkernel_module_kit_static.a` + libc++_static）。uidguard 为独立 PIE：

```sh
clang-18 --target=aarch64-linux-android24 \
  --sysroot=$NDK/sysroot -resource-dir=$NDK/lib/clang/17 \
  --rtlib=compiler-rt --unwindlib=libunwind --ld-path=/usr/bin/ld.lld-18 \
  -O2 -o skp_uidguard src/uidguard/skp_uidguard.c
```

## 备注

- `NOTE-faker-compat-20261223.md`：SKdevice_faker Pro 适配记录。faker 的 zygisk 部件通过
  `getModuleDir()` 读 `/data/adb/modules/<id>/` 下的 `config/config.toml`、`data/*`；
  NyaZygisk 开机脚本现把 SKRoot 模块的 `config/data/cache` 软链进该目录并 chcon system_file，
  sepolicy 增补 zygote 读 `build_bootimage_prop`/`vendor_default_prop`，zygisk 侧 hook 已生效；
  faker 主 so 的 kernel_getprop_sync 仍需 SKZygisk Pro host。
- 设备侧改动：NyaZygisk SKP 开机脚本会在 `/data/adb/modules/` 下自动挂载 SKRoot 里带
  `zygisk/arm64-v8a.so` 的模块（和 zygisk_lsposed 同机制）。
