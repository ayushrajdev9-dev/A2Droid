# A2Droid Architecture & Implementation Plan

## Design Principles

1. **Zero bloat**: Qt 6 Widgets + pure C++20 core (`a2droid_core` has zero Qt dependency).
2. **Event-driven, zero idle polling**: Resource monitor polls only when its screen is visible (or on manual refresh). No background daemons.
3. **Honest capability reporting**: Never assume Binder, KVM, WHPX, GPU acceleration, or Android images exist. Never silently fall back to TCG software emulation.
4. **No hardcoded paths**: All config/data/log paths resolve via XDG (`XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_STATE_HOME`) on Linux and `%APPDATA%`/`%LOCALAPPDATA%` on Windows. Tool lookups resolve through `PATH`.
5. **Safe process management**: RAII `ProcessRunner` uses `argv` arrays (`posix_spawn` / `CreateProcessW`), never shells out, enforces timeouts, and cleans up process groups.

## Layer Overview

```
ui/                 Qt 6 Widgets dark UI (thin presentation layer)
 └── src/runtime/   RuntimeManager + IRuntimeBackend
      ├── linux/    LinuxContainerBackend (Binder/namespaces/cgroups/LXC/Wayland)
      └── windows/  WindowsQemuBackend (QEMU + WHPX + VirtIO)
 ├── src/platform/  CapabilityDetector (Linux /proc+/sys+/dev, Windows Win32/WHPX)
 ├── src/process/   ProcessRunner (RAII argv executor, timeout, group kill)
 ├── src/monitoring/ResourceMonitor (on-demand RSS/CPU/host RAM)
 └── src/core/      Types, Result<T>, Logger, Config
```

## Roadmap

- **Phase 1 — Foundation** *(current)*: Repo, CMake+Ninja, `a2droid_core`, Logger, Config, Result, ProcessRunner, ResourceMonitor, Linux/Windows CapabilityDetector, RuntimeManager + backend preflight skeletons (no fake starts), Qt 6 dark UI (6 screens), GTest suite, baseline RAM/CPU measurement.
- **Phase 2 — Runtime**: Full Linux container launch/teardown (Wayland socket bind, binderfs check/helper, cgroups v2 memory/CPU limits, storage overlay), Windows QEMU+WHPX lifecycle (QMP socket control, VirtIO-blk/net/gpu/input, snapshot/clean shutdown). Optional Linux QEMU+KVM backend when Binder is absent.
- **Phase 3 — Android Integration**: Async `AdbClient` (over `adb` CLI or direct ADB TCP protocol), APK install/uninstall, package listing, push/pull file transfer, clipboard sync, persistent `userdata` image management.
- **Phase 4 — Graphics**: VirGL / Vulkan / OpenGL acceleration negotiation, SDL3 or Wayland subsurface display integration, dynamic resolution & DPI scaling, keyboard/mouse/touch forwarding.
- **Phase 5 — Optimization**: Profile RSS/PSS/heap, eliminate wakes/allocations, optimize startup time, benchmark frame times, audit leaks (ASan/LSan).
- **Phase 6 — Distribution**: AppImage / Arch PKGBUILD / deb/rpm, Windows MSI/portable zip, reproducible builds, user & packaging docs.
